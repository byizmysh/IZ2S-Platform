/* Exercise the real session loop with simulated native apps and platforms.
 * split-compositor.c separately submits the real Vulkan compositor. */
#include "../../native/split-audio.h"
#include "../../native/split-layout.h"
#include "../../native/split-runtime-host.h"

#include <assert.h>
#ifdef IZ_SPLIT_LIVE_TEST
#include <time.h>
#endif
#include <sb4/compat.h>
#include <sb4/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
#define P(pointer) ((u64)(uintptr_t)(pointer))
#define W(base, offset, value) (*(u32 *)((u8 *)(base) + (offset)) = (value))
#define Q(base, offset, value) (*(u64 *)((u8 *)(base) + (offset)) = (value))
#define GET(base, offset) (*(u32 *)((u8 *)(base) + (offset)))
#define WG(base, offset) (*(u64 *)((u8 *)(base) + (offset)))
#define IZ_SHARED_BYTES 8388608u
#define IZ_SDK_INPUT_AT 0x7e0000u
enum {
    IZ_APP_NATIVE = 1, IZ_APP_AUDIO_OUT = 2, IZ_APP_ASSETS = 4,
    IZ_APP_ENGINE_IMAGE = 8, IZ_APP_COOPERATIVE = 16, IZ_APP_SB4_COMPAT = 32,
    IZ_APP_PRIVATE_128 = 64,
    IZ_NATIVE_FRAME = 2, IZ_NATIVE_STOP = 3, IZ_NATIVE_STOP_PENDING = 0x2042,
};

typedef struct {
    u32 flags, version, repeat, private_bytes, groups[3];
    char id[48], name[64];
} IzAppHeader;
typedef struct { IzAppHeader h; unsigned host, platform_token; } Entry;
typedef struct { u64 commands[8], mapped, buffer, compute[4], pipeline; } Gpu;
typedef struct { unsigned unused; } IzCheckpointSession;
typedef struct IzContext IzContext;
typedef struct { IzContext *c; } IzFs;
typedef struct {
    IzFs *fs;
    struct { unsigned version; u64 frames; } app;
    bool initialized, unknown, stopping;
    unsigned slot;
    u8 *controls;
    const Sb4Compat *compat;
    Sb4AudioFunction audio[SB4_AUDIO_FUNCTIONS];
} IzNative;
struct IzContext {
    struct { IzNative native; } owner;
    u32 count, host_mode, ram_only, checkpoint_enabled, image_count, active, poisoned, stop;
    u64 audio_functions[SB4_AUDIO_FUNCTIONS], controls, controls_buffer;
    u64 device, images[8], views[8], tick_hz, frames, checkpoint_time_bias;
    bool platform_map;
    const Sb4Compat *sb4_compat;
    u32 (*platform_restore_hid)(void);
};

enum { TEST_FRAMES = 24000, TEST_START_FAILURE = 0x9999u };
typedef enum { START_OK, FAIL_COMPOSITOR, FAIL_CONTROLS, FAIL_RECORDING } StartCase;
static struct {
    int exit_slot, frame_error_slot, fail_launch_slot, fail_mount_slot;
    StartCase start_case;
    bool fail_after_init;
    unsigned exit_on_input, pending_polls[2], input_count, input_limit, restores;
    unsigned launches, app_frames[2], stops[2], first_stop[2], unloaded_at[2];
    unsigned unloads[2], commands, destroyed;
    unsigned retired_commands, target_freed_at[2], private_freed_at[2], controls_freed_at;
    unsigned focus_at[TEST_FRAMES], sound_at[TEST_FRAMES];
    bool menu_at[TEST_FRAMES];
    unsigned traced_present[4], traced_closed, traced_return, cache_retirements;
    unsigned traced_paused, traced_resumed, traced_shutdown, traced_display_lost;
    unsigned render_masks[4], presented[TEST_FRAMES], presentations, swapchain_transitions;
    bool open[2], audible[2], retain_on_stop, hold_release, hardware_focus;
    unsigned physical_mutations, system_close_poll;
    unsigned focus_lost_at, focus_regained_at, close_in_left_frame, present_error_at;
    u32 present_error;
    u64 pending_pcm[2];
    u64 input[TEST_FRAMES], current_buttons, forwarded[2][TEST_FRAMES];
    unsigned nro_mask, staging_mask, uploaded_mask, joined_mask;
    unsigned start_at[2], video_at[2], ready_trace, prepare_timeout, frame_timeout, frame_timeout_at;
    unsigned started_mask, mounted_mask, unmounted_mask, checked_left;
    unsigned refreshed_mask;
    u64 paired_at;
    unsigned readback_present_mask, readback_presentations[2];
    u64 upload_handle[2];
    unsigned submitted_uploads[TEST_FRAMES];
    bool texture_ready[2], texture_color[2];
    bool live, observe_pair, touch_input, audio_input, quiet_nro;
    unsigned app_frames_received[2];
    unsigned check_at, check_error, polled, missing_video, fail_phase_at;
    bool display_stall, stuck;
    unsigned fail_join_mask, observed_stops, renderer_failure, traced_frame, closed_under_home;
    bool draw_at[TEST_FRAMES];
    unsigned touch_mask[TEST_FRAMES], pcm_mask[TEST_FRAMES];
    uint8_t *staging[2];
} test;

#define IZ_SPLIT_COMPOSITOR_H
typedef struct { VkImage image; VkImageView view; } IzSplitTarget;
typedef struct {
    IzSplitTarget targets[2];
    IzSplitLayout last_layout;
    unsigned last_status[6];
} IzSplitCompositor;
typedef struct { VkBuffer buffer; void *mapped; } IzSplitStaging;
enum { SPLIT_READBACK_WIDTH = 320, SPLIT_READBACK_HEIGHT = 180 };
static VkResult split_compositor_create_sources(IzContext *c, IzSplitCompositor *compositor,
                                                unsigned nro_mask)
{
    (void)c;
    assert(nro_mask == test.nro_mask && test.cache_retirements == 1);
    for (unsigned slot = 0; slot < 2; slot++) {
        if (slot == 1 && test.start_case == FAIL_COMPOSITOR) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
        compositor->targets[slot].image = (VkImage)(uintptr_t)(slot + 2);
    }
    return VK_SUCCESS;
}
static VkResult split_staging_create(IzContext *c, IzSplitStaging *staging)
{
    (void)c;
    const unsigned unused = test.nro_mask & ~test.staging_mask;
    assert(unused);
    const unsigned slot = unused & SPLIT_LEFT ? 0 : 1;
    test.staging_mask |= 1u << slot;
    test.staging[slot] = staging->mapped = calloc(1, NS1_SPLIT_FRAME_BYTES);
    assert(staging->mapped);
    staging->buffer = (VkBuffer)(uintptr_t)(slot + 1);
    return VK_SUCCESS;
}
static void split_staging_destroy(VkDevice device, IzSplitStaging *staging)
{
    (void)device;
    if (!staging->mapped) return;
    const unsigned slot = P(staging->buffer) - 1;
    assert(test.staging[slot] == staging->mapped);
    free(staging->mapped);
    staging->mapped = NULL;
    test.staging[slot] = NULL;
}
static void split_upload_readback(VkCommandBuffer command, const IzSplitTarget *target,
                                  VkBuffer buffer, VkDeviceSize offset)
{
    const unsigned slot = P(target->image) - 2;
    assert(slot < 2 && !offset && P(buffer) == slot + 1 && test.staging[slot]);
    assert(!test.upload_handle[slot]);
    test.upload_handle[slot] = P(command);
    test.uploaded_mask |= 1u << slot;
}
static void split_target_destroy(VkDevice device, IzSplitTarget *target)
{
    (void)device;
    if (!target->image) return;
    const unsigned slot = P(target->image) - 2;
    assert(slot < 2 && !test.target_freed_at[slot]);
    unsigned commands = (1u << (slot + 1)) | (1u << 3);
    if (test.upload_handle[slot]) commands |= 1u << test.upload_handle[slot];
    if (test.presentations) assert((test.retired_commands & commands) == commands);
    test.target_freed_at[slot] = test.input_count + 1;
    target->image = VK_NULL_HANDLE;
}
static void split_compositor_destroy(VkDevice device, IzSplitCompositor *compositor)
{
    (void)device;
    assert(!compositor->targets[0].image && !compositor->targets[1].image);
    test.destroyed++;
}
static bool split_status_update(IzSplitCompositor *compositor, unsigned focus, unsigned sound,
                                 const IzSplitUi *ui, unsigned visible, const IzSplitLayout *layout)
{
    test.focus_at[test.presentations] = focus;
    test.sound_at[test.presentations] = sound;
    test.menu_at[test.presentations] = ui->menu;
    const IzSplitLayout expected_layout = split_layout(ui, visible);
    assert(!memcmp(layout, &expected_layout, sizeof *layout));
    const unsigned status[] = { focus, sound, visible, ui->menu, ui->selected, ui->pip_slot };
    const bool changed = memcmp(status, compositor->last_status, sizeof status) ||
                         memcmp(layout, &compositor->last_layout, sizeof *layout);
    memcpy(compositor->last_status, status, sizeof status);
    compositor->last_layout = *layout;
    return changed;
}
static void split_status_name(IzSplitCompositor *compositor, unsigned slot, const char *name)
{ (void)compositor; (void)slot; (void)name; }
static void split_begin_render(VkCommandBuffer command, VkImageView view)
{
    (void)command; (void)view;
}
VKAPI_ATTR void VKAPI_CALL vkCmdEndRendering(VkCommandBuffer command)
{
    (void)command;
}
static void split_compose(VkCommandBuffer command, const IzSplitCompositor *compositor,
                          unsigned visible)
{
    (void)compositor;
    assert(P(command) > 0 && P(command) <= 3);
    test.render_masks[P(command)] = visible;
}

#define CALL(c, name, ...) ((void)(c))
#define VK(c, name, a, b, ...) ((void)(c), (void)(a), (void)(b), 0u)
static void st(void *p, size_t size, u32 value) { memset(p, 0, size); W(p, 0, value); }
static u32 command_allocate(IzContext *c, u64 *command, int secondary)
{
    (void)c; (void)secondary;
    if (test.commands == 2 && test.start_case == FAIL_RECORDING) return TEST_START_FAILURE;
    *command = ++test.commands;
    return 0;
}
static void memory_barrier(IzContext *c, u64 cmd, u64 a, u64 b, u64 d, u64 e)
{
    (void)c; (void)cmd; (void)a; (void)b; (void)d; (void)e;
}
static void image_barrier(IzContext *c, u64 cmd, u64 img, u32 from, u32 to,
                          u64 a, u64 b, u64 d, u64 e)
{
    (void)cmd; (void)b;
    if (img == c->images[0] && from == VK_IMAGE_LAYOUT_UNDEFINED) {
        assert(to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        assert(a == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        assert(d == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        assert(e == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        test.swapchain_transitions++;
    }
}
static void bind_set(IzContext *c, Gpu *view, u64 command)
{
    (void)c; (void)view; (void)command;
}
static void dispatch(IzContext *c, u64 cmd, u64 compute, u32 x, u32 y, u32 z)
{
    (void)c; (void)cmd; (void)compute; (void)x; (void)y; (void)z;
}
static u32 private_buffer(IzContext *c, const IzAppHeader *h, Gpu *gpu)
{
    (void)c;
    assert(!test.nro_mask && h->private_bytes == IZ_SHARED_BYTES);
    gpu->mapped = P(calloc(1, h->private_bytes));
    assert(gpu->mapped);
    gpu->buffer = 2;
    return test.start_case == FAIL_CONTROLS ? TEST_START_FAILURE : 0;
}
static void free_frame_commands(IzContext *c, Gpu *commands)
{
    (void)c;
    if (commands->commands[0])
        test.retired_commands |= 1u << commands->commands[0];
    memset(commands->commands, 0, sizeof commands->commands);
}
static void destroy(IzContext *c, Gpu *gpu)
{
    (void)c;
    if (gpu->buffer == 2) {
        assert(!test.controls_freed_at && !test.open[0]);
        test.controls_freed_at = test.input_count + 1;
    } else if (gpu->buffer >= 3) {
        const unsigned slot = gpu->buffer - 3;
        assert(slot < 2 && test.unloads[slot] && !test.private_freed_at[slot]);
        test.private_freed_at[slot] = test.input_count + 1;
    }
    free((void *)(uintptr_t)gpu->mapped);
    *gpu = (Gpu){0};
}
static bool stopping(IzContext *c)
{
    if (c->stop) return true;
    if (test.observe_pair && test.refreshed_mask==SPLIT_BOTH && test.input_count>=32*60) return true;
    if (test.system_close_poll && test.input_count >= test.system_close_poll) return true;
    return test.input_count >= test.input_limit;
}
static u32 input_at(IzContext *c, u8 *controls, u64 *previous, u64 *tick, u32 epoch)
{
    (void)previous; (void)tick; (void)epoch;
    assert(test.input_count + 1 < TEST_FRAMES);
#ifdef IZ_SPLIT_LIVE_TEST
    if (test.observe_pair) {
        const struct timespec period = {0, 16666667};
        nanosleep(&period, NULL);
    }
#endif
    test.current_buttons = test.input[test.input_count++];
    if (test.input_count == test.focus_lost_at) test.hardware_focus = false;
    if (test.input_count == test.focus_regained_at) test.hardware_focus = true;
    Q(controls, 8, test.current_buttons);
    Q(controls, 0x700d70, c->tick_hz * test.input_count / 60u);
    if (test.touch_input) {
        uint8_t *touch = controls + 128;
        memset(touch, 0, SPLIT_TOUCH_BYTES);
        const unsigned frame = test.input_count;
        if (frame == 2 || frame == 3 || frame == 6 || frame == 8) {
            split_touch_put(touch, 8, 1);
            split_touch_put(touch, 28, 9);
            split_touch_put(touch, 32, frame < 6 ? 854 : 215);
            split_touch_put(touch, 36, 360);
        }
    }
    return 0;
}
static u32 present_at_mode(IzContext *c, const u64 *commands, u64 controls, u32 epoch, bool split_mode,
                         const u64 *uploads, unsigned upload_count)
{
    assert(controls == c->controls && epoch == 0 && split_mode && test.hardware_focus);
    if (test.display_stall || test.input_count == test.present_error_at) return test.present_error;
    assert(*commands > 0 && *commands <= 3);
    assert(!(test.retired_commands & (1u << *commands)));
    unsigned mask = test.render_masks[*commands];
    assert(mask && !(mask & 1 && test.stops[0]) && !(mask & 2 && test.stops[1]));
    assert(upload_count <= 2);
    unsigned uploaded = 0;
    for (unsigned i = 0; i < upload_count; i++) {
        const u64 command = uploads[i];
        assert(command > 3 && !(test.retired_commands & (1u << command)));
        const unsigned slot = command == test.upload_handle[0] ? 0 : 1;
        const unsigned pane = 1u << slot;
        assert(command == test.upload_handle[slot] && (mask & pane) &&
               !(uploaded & pane) && test.staging[slot]);
        uploaded |= pane;
        bool color_ok = test.staging[slot][0] == 40 + slot;
        if (test.observe_pair && (test.traced_frame & pane))
            ++test.app_frames_received[slot];
        if (test.live) {
            unsigned matches = 0;
            for (unsigned x = 0; x < NS1_SPLIT_WIDTH; x++) {
                const uint8_t *pixel = test.staging[slot] + 4 * x + NS1_SPLIT_STRIDE * (NS1_SPLIT_HEIGHT / 2);
                matches += slot == 0 ? pixel[0] > pixel[2] + 40 : pixel[2] > pixel[0] + 40;
            }
            color_ok = matches > NS1_SPLIT_WIDTH / 2;
        }
        test.texture_ready[slot] = true;
        test.texture_color[slot] = color_ok;
    }
    test.submitted_uploads[test.presentations] = uploaded;
    for (unsigned slot = 0; slot < 2; slot++) {
        if (!(mask & test.nro_mask & (1u << slot))) continue;
        assert(test.texture_ready[slot]);
        if (test.texture_color[slot]) {
            test.readback_present_mask |= 1u << slot;
            test.readback_presentations[slot]++;
        }
    }
    test.presented[test.presentations++] = mask;
    if (test.system_close_poll && test.input_count >= test.system_close_poll)
        return (u32)VK_ERROR_SURFACE_LOST_KHR;
    test.draw_at[test.input_count] = true;
    return 0;
}

static u64 hardware_pad(u64 a, u64 b, u64 d, u64 e, u64 f, u64 g, u64 h, u64 i)
{
    (void)d; (void)e; (void)f; (void)g; (void)h; (void)i;
    assert(b);
    const Sb4PadSample sample = { .sample = 19, .buttons = test.current_buttons,
        .lx = 100, .ry = -100, .attributes = SB4_PAD_CONNECTED };
    memcpy((void *)(uintptr_t)a, &sample, sizeof sample);
    return 0;
}
static u64 hardware_styles(u64 a, u64 b, u64 d, u64 e, u64 f, u64 g, u64 h, u64 i)
{
    (void)b; (void)d; (void)e; (void)f; (void)g; (void)h; (void)i;
    *(u32 *)(uintptr_t)a = 31;
    return 0;
}
static u64 mutate_hardware(u64 a, u64 b, u64 d, u64 e, u64 f, u64 g, u64 h, u64 i)
{
    (void)a; (void)b; (void)d; (void)e; (void)f; (void)g; (void)h; (void)i;
    test.physical_mutations++;
    return SB4_PAD_INVALID;
}
static IzServiceFunction resolve_hid(u32 module, u32 offset)
{
    if (module != 5) return NULL;
    switch (offset) {
    case SB4_HID_GET_SUPPORTED_STYLES: return hardware_styles;
    case SB4_HID_SET_SUPPORTED_STYLES:
    case SB4_HID_SET_SUPPORTED_IDS:
    case SB4_HID_DISCONNECT_PAD: return mutate_hardware;
    case SB4_HID_READ_FULL_KEY:
    case SB4_HID_READ_HANDHELD:
    case SB4_HID_READ_JOY_DUAL:
    case SB4_HID_READ_JOY_LEFT:
    case SB4_HID_READ_JOY_RIGHT: return hardware_pad;
    }
    return NULL;
}
static u32 hardware_focus(void) { return test.hardware_focus; }
static u32 hardware_read(u32 style, u32 id, Sb4PadSample *sample)
{
    (void)style;
    *sample = (Sb4PadSample){0};
    if (!test.hardware_focus) return 0;
    return hardware_pad(P(sample), P(&id), 0, 0, 0, 0, 0, 0);
}
static Sb4CFunction resolve_input(const char *name)
{
    if (!strcmp(name, "sb4ReadPad")) return (Sb4CFunction)hardware_read;
    if (!strcmp(name, "sb4InputFocused")) return (Sb4CFunction)hardware_focus;
    return NULL;
}
static const Sb4Compat hardware = { .resolve_service = resolve_hid, .resolve_c = resolve_input };
static u32 restore_hid(void) { test.restores++; return 0; }

static u32 output_audible(void *unused, unsigned slot, bool audible)
{
    (void)unused;
    assert(test.open[slot]);
    test.audible[slot] = audible;
    assert(!test.audible[0] || !test.audible[1]);
    return 0;
}
static u32 output_open(void *unused, unsigned slot, bool audible)
{
    assert(!test.open[slot]);
    test.open[slot] = true;
    return output_audible(unused, slot, audible);
}
static u32 output_close(void *unused, unsigned slot)
{
    (void)unused;
    assert(test.open[slot] && !test.pending_pcm[slot]);
    test.open[slot] = test.audible[slot] = false;
    return 0;
}
static u32 output_simple(void *unused, unsigned slot)
{
    (void)unused;
    assert(test.open[slot]);
    return 0;
}
static u32 output_append(void *unused, unsigned slot, const IzSplitPcm *pcm)
{
    assert(!test.pending_pcm[slot]);
    if (test.audio_input && (test.nro_mask & (1u << slot))) {
        const int16_t *samples = (const void *)(uintptr_t)pcm->samples;
        assert(test.audible[slot] && pcm->bytes == NS1_SPLIT_PCM_BYTES);
        assert(samples[0] == 17 + (int)slot && samples[NS1_SPLIT_PCM_SAMPLES - 1] == 17 + (int)slot);
        test.pcm_mask[test.input_count] |= 1u << slot;
    }
    test.pending_pcm[slot] = P(pcm);
    return output_simple(unused, slot);
}
static u32 output_flush(void *unused, unsigned slot, bool *flushed)
{
    *flushed = true;
    return output_simple(unused, slot);
}
static u32 output_released(void *unused, unsigned slot, u64 *buffer, u32 *count)
{
    *buffer = test.hold_release ? 0 : test.pending_pcm[slot];
    *count = *buffer != 0;
    if (*count) test.pending_pcm[slot] = 0;
    return output_simple(unused, slot);
}
static u32 output_count(void *unused, unsigned slot, u32 *count)
{
    /* Model the service dequeuing the PCM before returning its key. */
    *count = 0;
    return output_simple(unused, slot);
}
bool iz_split_audio_switch_begin(void)
{
    static const IzSplitAudioBackend backend = {
        output_open, output_close, output_audible, output_append, output_simple,
        output_simple, output_flush, output_released, output_count,
    };
    return iz_split_audio_begin(&backend, NULL);
}

static u32 launch_application(IzFs *fs, Entry *entry, unsigned slot, Gpu *gpu,
                              IzNative *native, IzCheckpointSession *checkpoint,
                              bool split_mode)
{
    (void)entry; (void)checkpoint;
    assert(split_mode && slot < 2);
    assert(fs->c->checkpoint_enabled == 0);
    assert(fs->c->controls_buffer == (test.nro_mask || slot ? 1u : 2u));
    test.launches++;
    const bool fails = (int)slot == test.fail_launch_slot;
    if (fails && !test.fail_after_init) return TEST_START_FAILURE;
    gpu->mapped = P(calloc(1, 4096));
    assert(gpu->mapped);
    gpu->buffer = 3 + slot;
    native->fs = fs;
    native->app.version = 7;
    native->initialized = true;
    native->slot = slot;
    native->controls = (void *)(uintptr_t)fs->c->controls;
    native->compat = fs->c->sb4_compat;
    for (unsigned i = 0; i < SB4_AUDIO_FUNCTIONS; i++)
        native->audio[i] = (Sb4AudioFunction)(uintptr_t)fs->c->audio_functions[i];
    u64 parameters = 0;
    assert(!native->audio[0](P(&parameters), 0, 0, 0));
    assert(!native->audio[1](P(native), P(&parameters), 0, 0));
    fs->c->active = slot + 1;
    return fails ? TEST_START_FAILURE : 0;
}
static u32 iz_native_event(IzNative *native, u32 event)
{
    const unsigned slot = native->slot;
    assert(native->initialized && test.open[slot]);
    if (event == IZ_NATIVE_FRAME) {
        assert(test.hardware_focus && !test.stops[slot] &&
               native->app.frames == ++test.app_frames[slot]);
        if (slot == 0 && test.input_count == test.close_in_left_frame)
            native->fs->c->stop = 1;
        const u32 handheld = SB4_PAD_HANDHELD_ID;
        Sb4PadSample sampled = {0};
        IzServiceFunction pad = native->compat->resolve_service(5, SB4_HID_READ_HANDHELD);
        assert(!pad(P(&sampled), P(&handheld), 0, 0, 0, 0, 0, 0));
        assert(sampled.buttons == WG(native->controls, 8));
        test.forwarded[slot][test.input_count] = sampled.buttons;
        if ((int)slot == test.exit_slot && test.input_count == test.exit_on_input)
            W(native->controls, 1016, 1);
        if ((int)slot == test.frame_error_slot && test.input_count == test.exit_on_input)
            return 0x9876;
        return 0;
    }
    assert(event == IZ_NATIVE_STOP && native->stopping);
    assert(!test.unloads[slot]);
    if (!test.stops[slot]) test.first_stop[slot] = test.input_count;
    if (++test.stops[slot] <= test.pending_polls[slot]) return IZ_NATIVE_STOP_PENDING;
    if (!test.retain_on_stop)
        assert(!native->audio[12](P(native), 0, 0, 0));
    return 0;
}
static u32 iz_native_unload(IzNative *native)
{
    if (!native->fs) return 0;
    assert(!native->initialized && !test.open[native->slot]);
    assert(native->fs->c->platform_restore_hid == NULL);
    test.unloads[native->slot]++;
    test.unloaded_at[native->slot] = test.input_count;
    memset(native, 0, sizeof *native);
    return 0;
}

void iz2_split_trace(const char *phase, const char *app, unsigned panes, u32 result, u64 frames)
{
    (void)app;
    if (!strcmp(phase, "split-present")) {
        assert(panes && panes < 4 && !result);
        assert(test.presentations && test.presented[test.presentations - 1] == panes);
        unsigned matching = 0;
        for (unsigned i = 0; i < test.presentations; i++) matching += test.presented[i] == panes;
        assert(frames == matching);
        test.traced_present[panes]++;
    }
    if (!strcmp(phase, "split-runtime-started")) {
        assert(!(test.ready_trace & panes));
        test.ready_trace |= panes;
    }
    if (!strcmp(phase, "split-prepare-timeout")) test.prepare_timeout |= panes;
    if (!strcmp(phase, "split-frame-timeout")) {
        test.frame_timeout |= panes;
        test.frame_timeout_at = test.input_count;
    }
    if (!strcmp(phase, "split-first-frame")) test.traced_frame |= panes;
    if (!strcmp(phase, "split-nro-pair-live")) {
        assert(!test.paired_at && frames && panes == SPLIT_BOTH);
        test.paired_at = frames;
    }
    if (!strcmp(phase, "split-nro-refresh")) {
        assert(test.paired_at && frames > test.paired_at && test.nro_mask == SPLIT_BOTH);
        assert(panes == SPLIT_LEFT || panes == SPLIT_RIGHT);
        assert(!(test.refreshed_mask & panes) && !result);
        assert(test.presentations && test.presented[test.presentations-1] == SPLIT_BOTH);
        test.refreshed_mask |= panes;
    }
    if (!strcmp(phase, "split-closed")) {
        test.traced_closed |= panes;
        if (!test.hardware_focus) test.closed_under_home |= panes;
    }
    if (!strcmp(phase, "split-return")) test.traced_return++;
    if (!strcmp(phase, "split-display-paused")) test.traced_paused++;
    if (!strcmp(phase, "split-display-resumed")) test.traced_resumed++;
    if (!strcmp(phase, "split-shutdown")) test.traced_shutdown++;
    if (!strcmp(phase, "split-display-lost")) test.traced_display_lost++;
}

static void iz2_menu_cache_retire(void)
{
    assert(!test.commands && !test.staging_mask);
    ++test.cache_retirements;
}

#include "../../native/split-mode.h"

typedef enum { CLOSE_FAST, CLOSE_SLOW_ONE, CLOSE_SLOW_BOTH } CloseCase;

static IzContext make_context(void *controls)
{
    IzContext context = {
        .count = 2, .checkpoint_enabled = 1, .image_count = 1, .images = {1},
        .controls = P(controls), .controls_buffer = 1, .tick_hz = 19200000,
        .platform_map = true, .sb4_compat = &hardware, .platform_restore_hid = restore_hid,
    };
    for (unsigned i = 0; i < SB4_AUDIO_FUNCTIONS; i++) context.audio_functions[i] = i + 8;
    return context;
}

static const Entry split_apps[2] = {
    { .h = { .flags = IZ_APP_NATIVE | IZ_APP_AUDIO_OUT | IZ_APP_ASSETS | IZ_APP_ENGINE_IMAGE |
                    IZ_APP_COOPERATIVE | IZ_APP_SB4_COMPAT,
             .version = 2, .private_bytes = 1, .id = "iztwins2" } },
    { .h = { .flags = IZ_APP_NATIVE | IZ_APP_AUDIO_OUT | IZ_APP_ASSETS | IZ_APP_ENGINE_IMAGE |
                    IZ_APP_COOPERATIVE | IZ_APP_SB4_COMPAT,
             .version = 2, .private_bytes = 1, .id = "izpsx" } },
};

static struct {
    Ns1SplitMailbox *frames;
    Ns1NativeInputMailbox *input;
    Ns1SplitTouch touch;
    unsigned slot;
} nro_workers[2];

static struct {
    Ns1SplitMailbox *frames;
    unsigned slot, polls;
} nro_storage[2];

static bool test_nro_supports(void *context, uint32_t token)
{
    (void)context;
    return token && token <= 2 && (test.nro_mask & (1u << (token - 1)));
}

static uint32_t test_nro_mount(uint32_t token, Ns1SplitMailbox *frames, void **owned)
{
    assert(test_nro_supports(NULL, token));
    const unsigned slot = token - 1;
    typeof(nro_storage[0]) *storage = &nro_storage[slot];
    assert(!(test.mounted_mask & (1u << slot)));
    *storage = (typeof(*storage)){ .frames = frames, .slot = slot };
    test.mounted_mask |= 1u << slot;
    *owned = storage;
    if ((int)slot == test.fail_mount_slot) return TEST_START_FAILURE;
    frames->file_mailbox = P(storage);
    return 0;
}

static uint32_t test_nro_unmount(void *owned, bool *finished)
{
    typeof(nro_storage[0]) *storage = owned;
    const unsigned pane = 1u << storage->slot;
    assert(!(test.unmounted_mask & pane));
    assert(!(test.started_mask & pane) || (test.joined_mask & pane));
    assert(storage->frames && ns1_split_valid(storage->frames) && test.staging[storage->slot]);
    *finished = ++storage->polls == 2;
    if (*finished) test.unmounted_mask |= pane;
    return 0;
}

static uint32_t test_nro_start(void *context, uint32_t token, Ns1SplitMailbox *frames,
                               Ns1NativeInputMailbox *input, void **ticket)
{
    (void)context;
    assert(test_nro_supports(context, token) && ns1_split_valid(frames) && ns1_input_valid(input));
    const unsigned slot = token - 1;
    assert(frames->file_mailbox == P(&nro_storage[slot]));
    assert(test.input_count >= test.check_at);
    assert(test.mounted_mask == test.nro_mask);
    assert(!(test.started_mask & (1u << slot)));
    test.started_mask |= 1u << slot;
    nro_workers[slot] = (typeof(nro_workers[slot])){.frames = frames, .input = input, .slot = slot};
    *ticket = &nro_workers[slot];
    return (int)slot == test.fail_launch_slot ? TEST_START_FAILURE : 0;
}

static uint32_t test_nro_poll(void *context, void *ticket, bool *finished)
{
    (void)context;
    typeof(nro_workers[0]) *worker = ticket;
    const unsigned slot = worker->slot;
    assert(worker->frames && worker->input && test.staging[slot]);
    if (ns1_split_stop_requested(worker->frames)) {
        if (test.fail_join_mask && !test.observed_stops) {
            for (unsigned i=0; i<2; ++i)
                assert(ns1_split_stop_requested(nro_workers[i].frames));
        }
        test.observed_stops |= 1u << slot;
        *finished = ++test.stops[slot] >= (test.fail_join_mask && slot ? 6 : 3) && !test.stuck;
        return 0;
    }
    ++test.polled;
    assert(test.input_count >= test.check_at);
    if (test.start_at[slot] && test.input_count < test.start_at[slot])
        ns1_split_set_phase(worker->frames, NS1_SPLIT_STARTING, 0);
    if (test.start_at[slot] && test.input_count >= test.start_at[slot])
        ns1_split_set_phase(worker->frames, NS1_SPLIT_RUNNING, 0);
    if (test.input_count < test.video_at[slot]) {
        *finished = false;
        return 0;
    }
    if (test.renderer_failure & (1u << slot)) {
        ns1_split_set_phase(worker->frames, NS1_SPLIT_FAILED, 0xe606);
        *finished = true;
        return 0;
    }
    if (!slot && test.fail_phase_at == test.input_count)
        ns1_split_set_phase(worker->frames, NS1_SPLIT_FAILED, TEST_START_FAILURE);
    Ns1NativeInputSample sample;
    assert(ns1_input_read(worker->input, &sample));
    test.forwarded[slot][test.input_count] = sample.buttons;
    if (test.touch_input) {
        Ns1SplitTouch touch = {0};
        if (ns1_split_read_touch(worker->frames, &touch, worker->touch.epoch))
            worker->touch = touch;
        if (worker->touch.count) {
            assert(worker->touch.count == 1 && worker->touch.points[0].id == 9);
            assert(worker->touch.points[0].x >= 636 && worker->touch.points[0].x <= 640);
            assert(worker->touch.points[0].y == 360);
            test.touch_mask[test.input_count] |= 1u << slot;
        }
    }
    *finished = (int)slot == test.exit_slot && test.input_count == test.exit_on_input;
    if (test.audio_input && !*finished) {
        int16_t samples[NS1_SPLIT_PCM_SAMPLES];
        for (unsigned i = 0; i < NS1_SPLIT_PCM_SAMPLES; i++) samples[i] = 17 + slot;
        const uint32_t epoch = ns1_split_audio_epoch(worker->frames);
        assert(!!ns1_split_publish_audio(worker->frames, epoch, samples) == !!(epoch & 1u));
    }
    const bool next_frame = test.quiet_nro
        ? test.input_count == 1 || (slot == 0 && test.input_count == 137)
        : test.input_count % (slot + 2) == 1;
    if (!*finished && next_frame && !(test.missing_video & (1u << slot)) &&
        ns1_split_begin_frame(worker->frames)) {
        memset(worker->frames->bgra, 40 + slot, NS1_SPLIT_FRAME_BYTES);
        ns1_split_complete_frame(worker->frames);
    }
    return 0;
}

static uint32_t test_nro_join(void *context, void *ticket, uint32_t *exit_code)
{
    (void)context;
    typeof(nro_workers[0]) *worker = ticket;
    const unsigned slot = worker->slot;
    assert(test.stops[slot] >= 3 && test.staging[slot] && test.target_freed_at[slot] == 0);
    assert(ns1_split_valid(worker->frames) && ns1_input_valid(worker->input));
    assert(!(test.unmounted_mask & (1u << slot)) && worker->frames->file_mailbox);
    if (test.fail_join_mask & (1u << slot)) return TEST_START_FAILURE;
    test.joined_mask |= 1u << slot;
    worker->frames = NULL;
    worker->input = NULL;
    *exit_code = 0;
    return 0;
}

static void exercise_nro_touch_updates(void)
{
    IzSplitNro pane = {.frames = malloc(sizeof(Ns1SplitMailbox))};
    assert(pane.frames);
    ns1_split_initialize(pane.frames);
    uint8_t routed[SPLIT_TOUCH_BYTES] = {0};
    for (unsigned poll = 0; poll < 600; poll++) split_publish_nro_touch(&pane, routed);
    assert(pane.frames->touch_epoch == 0);

    split_touch_put(routed, 8, 1);
    split_touch_put(routed, 28, 9);
    split_touch_put(routed, 32, 320);
    split_touch_put(routed, 36, 180);
    split_publish_nro_touch(&pane, routed);
    Ns1SplitTouch sample;
    assert(ns1_split_read_touch(pane.frames, &sample, 0));
    assert(sample.epoch == 2 && sample.count == 1 && sample.points[0].id == 9);
    assert(sample.points[0].x == 320 && sample.points[0].y == 180);
    for (unsigned poll = 0; poll < 600; poll++) {
        split_touch_put(routed, 0, poll);
        split_publish_nro_touch(&pane, routed);
    }
    assert(!ns1_split_read_touch(pane.frames, &sample, 2));
    assert(pane.frames->touch_epoch == 2 && pane.frames->touch_count == 1);

    split_touch_put(routed, 32, 640);
    split_publish_nro_touch(&pane, routed);
    assert(ns1_split_read_touch(pane.frames, &sample, 2));
    assert(sample.epoch == 4 && sample.count == 1 && sample.points[0].x == 640);
    split_touch_put(routed, 8, 0);
    split_publish_nro_touch(&pane, routed);
    for (unsigned poll = 0; poll < 600; poll++) split_publish_nro_touch(&pane, routed);
    assert(ns1_split_read_touch(pane.frames, &sample, 4));
    assert(sample.epoch == 6 && !sample.count);
    free(pane.frames);
    puts("PASS: 1800 identical touch polls publish no snapshots; press, motion and release each publish once");
}

static void exercise_nro_audio_switch(void)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    Ns1SplitMailbox *mailbox = malloc(sizeof *mailbox);
    assert(mailbox);
    ns1_split_initialize(mailbox);
    assert(iz_split_audio_switch_begin());

    IzSplitNroAudio audio = {0};
    assert(!split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT));
    const uint32_t first_epoch = ns1_split_audio_epoch(mailbox);
    int16_t block[NS1_SPLIT_PCM_SAMPLES] = {0};
    int16_t received[NS1_SPLIT_PCM_SAMPLES];
    mailbox->audio_read = mailbox->audio_write = UINT32_MAX - 1;
    for (unsigned i = 0; i < NS1_SPLIT_PCM_BLOCKS; i++) {
        block[0] = i + 1;
        assert(ns1_split_publish_audio(mailbox, first_epoch, block));
    }
    assert(!ns1_split_publish_audio(mailbox, first_epoch, block));
    for (unsigned i = 0; i < NS1_SPLIT_PCM_BLOCKS; i++) {
        assert(ns1_split_take_audio(mailbox, received) && received[0] == (int)i + 1);
    }
    assert(!ns1_split_audio_ready(mailbox));

    block[0] = 91;
    assert(ns1_split_publish_audio(mailbox, first_epoch, block));
    assert(!split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT));
    assert(test.audible[1] && test.pending_pcm[1]);
    test.hold_release = true;
    assert(!iz_split_audio_select(IZ_SPLIT_SOUND_LEFT));
    assert(!split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT));
    assert(!test.audible[1] && audio.draining && audio.storage && test.pending_pcm[1]);
    assert(!iz_split_audio_select(IZ_SPLIT_SOUND_RIGHT));
    assert(!test.audible[1] && !split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT));
    assert(!(ns1_split_audio_epoch(mailbox) & 1u));
    assert(!ns1_split_publish_audio(mailbox, first_epoch, block));

    test.hold_release = false;
    assert(!split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT));
    assert(!test.pending_pcm[1] && !audio.storage && !audio.draining);
    assert(!split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT));
    assert(!ns1_split_publish_audio(mailbox, first_epoch, block));
    block[0] = 92;
    assert(ns1_split_publish_audio(mailbox, ns1_split_audio_epoch(mailbox), block));
    assert(!split_nro_audio_frame(&audio, mailbox, IZ_SPLIT_SOUND_RIGHT) && test.audible[1]);
    const IzSplitPcm *pending_pcm = (const IzSplitPcm *)(uintptr_t)test.pending_pcm[1];
    assert(pending_pcm && *(const int16_t *)(uintptr_t)pending_pcm->samples == 92);

    bool pending;
    assert(!split_nro_audio_retire(&audio, IZ_SPLIT_SOUND_RIGHT, &pending) && !pending);
    assert(!audio.storage && !test.pending_pcm[1] && !iz_split_audio_end());
    free(mailbox);
}

static void exercise_nro(unsigned mask, bool fail_after_start, bool fail_mount)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.nro_mask = mask;
    test.fail_launch_slot = fail_after_start ? 1 : -1;
    test.fail_mount_slot = fail_mount ? 1 : -1;
    test.exit_slot = mask & SPLIT_LEFT ? 0 : 1;
    test.frame_error_slot = -1;
    test.exit_on_input = 5;
    test.input_limit = 10;
    test.input[1] = SPLIT_PAD_PLUS;
    test.hardware_focus = true;
    if (mask == SPLIT_BOTH && !fail_after_start && !fail_mount) {
        test.touch_input = true;
        test.audio_input = true;
        test.exit_on_input = 9;
        test.input_limit = 12;
        test.input[2] = SPLIT_PAD_MENU;
        test.input[3] = SPLIT_PAD_Y;
        test.input[4] = SPLIT_PAD_B;
    }
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu ordinary = {0};
    Entry pair[2] = {split_apps[0], split_apps[1]};
    for (unsigned slot = 0; slot < 2; slot++) {
        if (!(mask & (1u << slot))) continue;
        pair[slot].host = 3;
        pair[slot].platform_token = slot + 1;
        pair[slot].h.flags = 0;
        assert(!split_supported(&pair[slot]));
    }
    const IzSplitRuntimeProvider provider = {
        .supports = test_nro_supports, .start = test_nro_start, .poll = test_nro_poll, .join = test_nro_join,
        .mount = test_nro_mount, .unmount = test_nro_unmount,
    };
    assert(iz_ounce_set_split_runtime(&provider));
    const u32 result = run_split(&context, &fs, pair, &ordinary, 0);
    assert(iz_ounce_set_split_runtime(NULL));
    assert(result == (fail_after_start || fail_mount ? TEST_START_FAILURE : 0));
    assert(!context.poisoned && !split_input && !context.active);
    assert(test.joined_mask == (fail_mount ? 0u : mask));
    assert(test.mounted_mask == mask && test.unmounted_mask == mask);
    assert(test.staging_mask == mask && test.traced_closed == SPLIT_BOTH);
    assert(!test.controls_freed_at);
    assert(!test.staging[0] && !test.staging[1]);
    if (!fail_after_start && !fail_mount) {
        unsigned survivor = SPLIT_BOTH & ~(1u << test.exit_slot);
        assert(test.uploaded_mask == mask && test.readback_present_mask == mask);
        assert(test.presentations + 1 == test.input_limit && test.presented[0] == SPLIT_BOTH);
        assert(test.presented[test.presentations - 1] == survivor);
        assert(test.submitted_uploads[0] == mask && !test.submitted_uploads[1]);
        assert(test.submitted_uploads[2] == (mask & SPLIT_LEFT));
        assert(test.submitted_uploads[3] == (mask & SPLIT_RIGHT));
        assert(!test.forwarded[0][2] && test.forwarded[1][2] == SPLIT_PAD_PLUS);
        if (test.touch_input) {
            assert(test.touch_mask[2] == SPLIT_RIGHT && test.touch_mask[3] == 0);
            assert(test.touch_mask[6] == 0 && test.touch_mask[8] == SPLIT_LEFT);
            assert(test.touch_mask[9] == 0);
        }
        if (test.audio_input) {
            assert(test.pcm_mask[2] == SPLIT_RIGHT && test.pcm_mask[4] == 0);
            assert(test.pcm_mask[5] == SPLIT_LEFT && test.pcm_mask[8] == SPLIT_LEFT);
            assert(test.pcm_mask[10] == 0 && test.pcm_mask[11] == SPLIT_RIGHT);
            assert(!test.open[0] && !test.open[1] && !test.pending_pcm[0] && !test.pending_pcm[1]);
        }
    } else {
        assert(!test.presentations);
    }
    free(controls);
}

static uint32_t test_check(void *ticket, bool *ready)
{
    typeof(nro_storage[0]) *storage = ticket;
    assert(!test.started_mask);
    if (!storage->slot && test.nro_mask == SPLIT_BOTH) assert(!test.checked_left++);
    *ready = (storage->slot == 0 && test.nro_mask == SPLIT_BOTH) || test.input_count >= test.check_at;
    return *ready && storage->slot ? test.check_error : 0;
}

static void exercise_nro_failures(void)
{
    enum { CHECK_DELAY, BAD_FILE, NO_CHECK, NO_VIDEO, ONE_FAILED, CANCEL, HOME,
           NO_DISPLAY, BOTH_CLOSE, CLOSING_HOME, LATE_LEFT, LATE_RIGHT, LATE_STUCK, EARLY_EXIT, SCENARIOS };
    const IzSplitRuntimeProvider provider = {
        .supports=test_nro_supports, .start=test_nro_start, .poll=test_nro_poll,
        .join=test_nro_join, .mount=test_nro_mount, .unmount=test_nro_unmount,
        .check=test_check
    };
    for (unsigned scenario = 0; scenario < SCENARIOS; ++scenario) {
        memset(&test, 0, sizeof test);
        test.hardware_focus = true;
        test.nro_mask = SPLIT_BOTH;
        test.exit_slot = test.fail_launch_slot = test.fail_mount_slot = -1;
        test.input_limit = 16;
        test.check_at = 4;
        u32 expected = 0;
        switch (scenario) {
        case LATE_LEFT: case LATE_RIGHT: case LATE_STUCK: {
            unsigned late = scenario != LATE_LEFT;
            test.start_at[late] = 1650;
            test.video_at[late] = 1850;
            test.start_at[1-late] = 5;
            test.input_limit = 1920;
            if (scenario == LATE_STUCK) {
                test.missing_video = 1u << late;
                test.input_limit = 3520;
                expected = IZ_SPLIT_NO_FRAME;
            }
            break;
        }
        case EARLY_EXIT:
            test.exit_slot = 0;
            test.exit_on_input = 7;
            test.missing_video = SPLIT_LEFT;
            test.input_limit = 80;
            expected = IZ_SPLIT_EARLY_EXIT; break;
        case BAD_FILE: test.check_error = expected = 0xe975; break;
        case NO_CHECK:
            test.check_at = 5000; test.input_limit = 2100;
            expected = SPLIT_UNAVAILABLE; break;
        case NO_VIDEO:
            test.missing_video = SPLIT_BOTH; test.input_limit = 2100;
            expected = SPLIT_UNAVAILABLE; break;
        case ONE_FAILED: test.fail_phase_at = 7; expected = TEST_START_FAILURE; break;
        case CANCEL:
            test.check_at = 500; test.input_limit = 250;
            for (unsigned i=1;i<230;++i) test.input[i] = SPLIT_PAD_MENU;
            break;
        case HOME:
            test.focus_lost_at = 6; test.focus_regained_at = 2100;
            test.input_limit = 2110; break;
        case NO_DISPLAY:
            test.display_stall = true; test.present_error = expected = VK_TIMEOUT;
            test.input_limit = 240; break;
        case CLOSING_HOME:
            test.focus_lost_at = 10; test.focus_regained_at = 30;
            /* fall through */
        case BOTH_CLOSE:
            test.input[6] = SPLIT_PAD_MENU;
            test.input[7] = 1u << 12;
            test.input[8] = SPLIT_PAD_A;
            test.input_limit = 80; break;
        }
        u8 *controls = calloc(1, IZ_SHARED_BYTES);
        assert(controls);
        IzContext context = make_context(controls);
        IzFs fs = {&context};
        Gpu menu = {0};
        Entry pair[2] = {
            {.h = {.id="blue"}, .host=3, .platform_token=1},
            {.h = {.id="orange"}, .host=3, .platform_token=2},
        };
        assert(iz_ounce_set_split_runtime(&provider));
        u32 rc=run_split(&context,&fs,pair,&menu,0);
        assert(rc == expected && !context.poisoned && !context.active);
        bool aborted = scenario == BAD_FILE || scenario == NO_CHECK || scenario == CANCEL;
        assert(test.started_mask == (aborted ? 0u : SPLIT_BOTH));
        assert(test.joined_mask == test.started_mask && test.unmounted_mask == SPLIT_BOTH);
        assert(test.traced_closed == SPLIT_BOTH && test.restores == 1);
        if (scenario == BAD_FILE || scenario == NO_CHECK || scenario == CANCEL)
            assert(test.polled == 0);
        if (scenario == LATE_LEFT || scenario == LATE_RIGHT) {
            assert(test.refreshed_mask == SPLIT_BOTH);
            assert(test.ready_trace == SPLIT_BOTH && test.traced_frame == SPLIT_BOTH);
            assert(!test.prepare_timeout && !test.frame_timeout);
        }
        if (scenario == LATE_STUCK) {
            assert(!test.paired_at && !test.refreshed_mask);
            assert(test.frame_timeout == SPLIT_RIGHT && !test.prepare_timeout);
            assert(test.traced_frame == SPLIT_LEFT && test.ready_trace == SPLIT_BOTH);
            assert(test.frame_timeout_at >= 3449 && test.frame_timeout_at <= 3452);
        }
        if (scenario == NO_VIDEO) assert(test.prepare_timeout == SPLIT_BOTH);
        if (scenario == CHECK_DELAY)
            assert(test.polled && test.readback_present_mask == SPLIT_BOTH);
        if (scenario == NO_CHECK || scenario == NO_VIDEO)
            assert(test.input_count >= 1800 && test.input_count < 1830);
        if (scenario == CANCEL) assert(test.input_count >= 122 && test.input_count < 125);
        if (scenario == HOME) assert(test.traced_paused && test.traced_resumed);
        if (scenario == ONE_FAILED) assert(test.presented[test.presentations-1] == SPLIT_RIGHT);
        if (scenario == NO_DISPLAY) assert(context.stop && test.input_count == SPLIT_DISPLAY_RETRIES);
        if (scenario == BOTH_CLOSE) assert(test.input_count < 25);
        if (scenario == CLOSING_HOME) {
            assert(test.closed_under_home == SPLIT_BOTH);
            assert(test.input_count == test.focus_regained_at);
        }
        free(controls);
    }
    puts("PASS: delayed runtime in either pane gets an independent deadline, a stuck pane times out once");
    /* Replay both logged orders: a renderer fails before producing a
     * frame. HOME closes the surviving player while it is still draining. */
    for (unsigned fail = 1; fail <= SPLIT_BOTH; ++fail) {
        memset(&test, 0, sizeof test);
        test.hardware_focus = true;
        test.renderer_failure = test.nro_mask = fail;
        test.exit_slot = test.fail_launch_slot = test.fail_mount_slot = test.frame_error_slot = -1;
        test.input_limit = 200;
        test.check_at = 4;
        test.focus_lost_at = 8;
        test.system_close_poll = 12;
        test.pending_polls[0] = test.pending_polls[1] = 45;
        u8 *controls = calloc(1, IZ_SHARED_BYTES);
        assert(controls);
        IzContext context = make_context(controls);
        IzFs fs = {&context};
        Gpu menu = {0};
        Entry pair[2] = {split_apps[0], split_apps[1]};
        for (unsigned i=0; i<2; ++i) {
            if (fail & (1u<<i))
                pair[i] = (Entry){.host=3, .platform_token=i+1};
            else strcpy(pair[i].h.id,"iztwins2");
            if (pair[i].host==3) strcpy(pair[i].h.id,i?"orange":"blue");
        }
        assert(iz_ounce_set_split_runtime(&provider));
        assert(run_split(&context,&fs,pair,&menu,0) == 0xe606);
        assert(!context.poisoned && !context.active && !split_input && !test.traced_frame);
        assert(test.joined_mask == fail && test.unmounted_mask == fail);
        assert(test.traced_closed == SPLIT_BOTH && test.restores == 1);
        if (fail != SPLIT_BOTH) {
            unsigned player = fail == SPLIT_LEFT;
            assert(test.traced_paused && test.traced_shutdown);
            assert(test.stops[player] == 46 && test.unloads[player] == 1);
        }
        free(controls);
    }
    puts("PASS: E606 before first frame, two failing guests and HOME during mixed player shutdown in both orders");
    /* A delayed exit must leave storage, memory and the thread ticket
     * owned until an actual join, even if shutdown runs out of time. */
    memset(&test,0,sizeof test);
    IzContext ctx = {0};
    IzSplitSession split = {0};
    IzNative *natives[2] = {0};
    test.input_limit = 100;
    test.nro_mask = split.container.mask = SPLIT_LEFT;
    test.fail_mount_slot = test.fail_launch_slot = -1;
    test.stuck = true;
    test.staging[0] = (uint8_t *)&ctx;
    unsigned slot_error;
    assert(!split_container_open(&provider,&split.container,0,1,SPLIT_UNAVAILABLE));
    assert(!split_container_begin(&provider,&split.container,&slot_error,SPLIT_UNAVAILABLE));
    assert(split_drain(&ctx,&split,natives,SPLIT_LEFT) == SPLIT_STOP_TIMEOUT);
    assert(test.stops[0] == SPLIT_DRAIN_POLLS && !test.joined_mask && !test.unmounted_mask);
    assert(split.container.pane[0].frames && split.container.pane[0].storage && split.container.pane[0].ticket);
    test.stuck = false;
    assert(split_nro_stop(&provider, &split.container.pane[0], IZ_NATIVE_STOP_PENDING) == IZ_NATIVE_STOP_PENDING);
    assert(!split_nro_stop(&provider, &split.container.pane[0], IZ_NATIVE_STOP_PENDING));
    assert(test.joined_mask == SPLIT_LEFT && test.unmounted_mask == SPLIT_LEFT);
    memset(&test, 0, sizeof test);
    split = (IzSplitSession){0};
    test.input_limit = 100;
    test.nro_mask = split.container.mask = SPLIT_BOTH;
    test.fail_mount_slot = test.fail_launch_slot = -1;
    test.fail_join_mask = SPLIT_LEFT;
    for (unsigned i=0; i<2; ++i) {
        assert(!split_staging_create(&ctx, &split.staging[i]));
        assert(!split_container_open(&provider,&split.container,i,i+1,SPLIT_UNAVAILABLE));
    }
    assert(!split_container_begin(&provider,&split.container,&slot_error,SPLIT_UNAVAILABLE));
    assert(split_drain(&ctx,&split,natives,SPLIT_BOTH) == TEST_START_FAILURE);
    assert(test.observed_stops == SPLIT_BOTH && test.stops[1] == 6);
    assert(test.traced_closed == SPLIT_RIGHT && split.stop_failed == SPLIT_LEFT);
    assert(test.joined_mask == SPLIT_RIGHT && test.unmounted_mask == SPLIT_RIGHT);
    assert(test.staging[0] && !test.staging[1] && split.container.pane[0].ticket);
    /* Release the simulated failed worker only after it becomes joinable. */
    test.fail_join_mask = 0;
    assert(split_nro_stop(&provider,&split.container.pane[0],IZ_NATIVE_STOP_PENDING) == IZ_NATIVE_STOP_PENDING);
    assert(!split_nro_stop(&provider,&split.container.pane[0],IZ_NATIVE_STOP_PENDING));
    split_staging_destroy(0, &split.staging[0]);
    assert(iz_ounce_set_split_runtime(NULL));
    puts("PASS: broadcast STOP and drain a slow peer after failed join");
    puts("PASS: delayed/failed verification, missing frames, sibling survival, held cancel, HOME, display loss, close and stalled stop");
}

/* Drive both switches through the overlay. Check the actual samples read by
 * each NRO, including the release after closing the overlay with B held. */
static void exercise_focus_roundtrip(void)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.nro_mask = SPLIT_BOTH;
    test.fail_launch_slot = test.fail_mount_slot = test.frame_error_slot = test.exit_slot = -1;
    test.input_limit = 25;
    test.input[1] = SPLIT_PAD_A;
    for (unsigned start = 3; start <= 13; start += 10) {
        test.input[start] = SPLIT_PAD_MENU;
        test.input[start + 2] = SPLIT_PAD_X;
        test.input[start + 4] = test.input[start + 5] = SPLIT_PAD_B;
        test.input[start + 7] = start == 3 ? SPLIT_PAD_X : SPLIT_PAD_A;
    }

    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu ordinary = {0};
    Entry pair[2] = {
        {.h = {.id = "app-left"}, .host = 3, .platform_token = 1},
        {.h = {.id = "app-right"}, .host = 3, .platform_token = 2},
    };
    const IzSplitRuntimeProvider provider = {
        .supports = test_nro_supports, .start = test_nro_start, .poll = test_nro_poll, .join = test_nro_join,
        .mount = test_nro_mount, .unmount = test_nro_unmount,
    };
    assert(iz_ounce_set_split_runtime(&provider));
    assert(!run_split(&context, &fs, pair, &ordinary, 0));
    assert(iz_ounce_set_split_runtime(NULL));
    assert(test.paired_at && test.refreshed_mask == SPLIT_BOTH);
    assert(test.joined_mask == SPLIT_BOTH && test.unmounted_mask == SPLIT_BOTH);
    for (unsigned poll = 1; poll < test.input_limit; ++poll) {
        assert(test.forwarded[0][poll] == (poll == 11 ? SPLIT_PAD_X : 0));
        assert(test.forwarded[1][poll] == (poll == 2 || poll == 21 ? SPLIT_PAD_A : 0));
    }
    free(controls);
    puts("PASS: NRO focus right-left-right isolates input and consumes overlay buttons");
}

static void exercise_quiet_split(unsigned nro_mask)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    const bool nro_only = nro_mask == SPLIT_BOTH;
    test.nro_mask = nro_mask;
    test.quiet_nro = test.audio_input = test.hardware_focus = true;
    test.fail_launch_slot = test.fail_mount_slot = test.frame_error_slot = -1;
    test.exit_slot = nro_only ? 0 : -1;
    test.exit_on_input = 200;
    test.input_limit = 310;
    test.input[129] = SPLIT_PAD_PLUS;
    test.input[149] = SPLIT_PAD_MENU;
    test.input[150] = SPLIT_PAD_Y;

    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu ordinary = {0};
    Entry pair[2] = {split_apps[0], split_apps[1]};
    for (unsigned slot = 0; slot < 2; slot++) {
        if (!(nro_mask & (1u << slot))) continue;
        pair[slot].host = 3;
        pair[slot].platform_token = slot + 1;
        pair[slot].h.flags = 0;
    }
    const IzSplitRuntimeProvider provider = {
        .supports = test_nro_supports, .start = test_nro_start, .poll = test_nro_poll, .join = test_nro_join,
        .mount = test_nro_mount, .unmount = test_nro_unmount,
    };
    assert(iz_ounce_set_split_runtime(&provider));
    assert(!run_split(&context, &fs, pair, &ordinary, 0));
    assert(iz_ounce_set_split_runtime(NULL));
    assert(!context.poisoned && !split_input && !context.active);
    assert(test.input_count == 310 && test.forwarded[1][130] == SPLIT_PAD_PLUS);
    assert(test.pcm_mask[130] == SPLIT_RIGHT && test.joined_mask == nro_mask);
    if (nro_only) {
        assert(test.paired_at && test.refreshed_mask == SPLIT_LEFT);
        puts("PASS: distinguish joint presentation from later per-pane uploads and idle redraws");
        assert(test.presentations == 126 && !test.draw_at[130]);
        assert(test.draw_at[137] && test.draw_at[150] && test.draw_at[151]);
        assert(test.pcm_mask[160] == SPLIT_LEFT && !test.draw_at[160]);
        assert(test.draw_at[200] && test.draw_at[260] && !test.draw_at[261]);
        assert(test.presented[test.presentations - 1] == SPLIT_RIGHT);
        puts("PASS: static NRO pair and survivor present 126 times in 310 polls, with immediate video/UI refresh and uninterrupted input and audio");
    } else {
        assert(test.presentations == 309 && test.app_frames[0] == 309);
        puts("PASS: all 309 frames rendered before shutdown with an IZA pane visible");
    }
    free(controls);
}

static void exercise(int exit_slot, int frame_error_slot, int fail_launch_slot,
                     bool swapped, CloseCase closing)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.exit_slot = exit_slot;
    test.frame_error_slot = frame_error_slot;
    test.fail_launch_slot = fail_launch_slot;
    test.exit_on_input = 7;
    test.pending_polls[0] = closing == CLOSE_FAST ? 2 : 320;
    test.pending_polls[1] = 2;
    test.input_limit = closing == CLOSE_FAST ? 10 : 345;
    test.input[1] = 0x1000;
    test.input[2] = SPLIT_PAD_MENU;
    test.input[3] = SPLIT_PAD_X;
    test.input[4] = SPLIT_PAD_Y;
    test.input[5] = closing == CLOSE_SLOW_BOTH ? 1u << 12 : SPLIT_PAD_B;
    test.input[7] = closing == CLOSE_SLOW_BOTH ? SPLIT_PAD_A : 0x2000;
    test.hardware_focus = true;
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = { &context };
    Gpu ordinary = {0};
    Entry pair[2];
    IzSplitSelection selection = {0};
    assert(split_pick(&selection, &split_apps[swapped], pair) == SPLIT_PICK_LEFT);
    assert(split_pick(&selection, &split_apps[!swapped], pair) == SPLIT_PICK_PAIR);
    assert(!strcmp(pair[0].h.id, split_apps[swapped].h.id));
    u32 result = run_split(&context, &fs, pair, &ordinary, SPLIT_PAD_A);
    assert(result == (fail_launch_slot < 0 ? 0u : TEST_START_FAILURE));
    assert(!context.poisoned && !context.active && !split_input);
    assert(context.controls == P(controls) && context.controls_buffer == 1);
    assert(context.sb4_compat == &hardware && context.checkpoint_enabled == 1);
    assert(context.platform_restore_hid == restore_hid && test.restores == 1);
    for (unsigned i = 0; i < SB4_AUDIO_FUNCTIONS; i++) assert(context.audio_functions[i] == i + 8);
    assert(!test.open[0] && !test.open[1]);
    assert(test.launches == 2 && test.destroyed == 1 && test.unloads[0] == 1);
    assert(test.controls_freed_at == test.unloaded_at[0] + 1);
    for (unsigned slot = 0; slot < 2; slot++) {
        assert(test.target_freed_at[slot]);
        if (test.unloads[slot]) {
            assert(test.private_freed_at[slot] == test.unloaded_at[slot] + 1);
            assert(test.target_freed_at[slot] == test.private_freed_at[slot]);
        }
    }
    if (closing == CLOSE_SLOW_BOTH) {
        assert(test.unloads[1] == 1 && test.presentations == 7);
        assert(test.first_stop[0] == 8 && test.first_stop[1] == 8);
        assert(test.unloaded_at[0] == 328 && test.unloaded_at[1] == 10);
    } else if (fail_launch_slot < 0) {
        assert(test.swapchain_transitions == 3);
        const unsigned left_only = SPLIT_LEFT, right_only = SPLIT_RIGHT;
        const unsigned survivor = exit_slot == 1 || frame_error_slot == 1 ? left_only : right_only;
        assert(test.unloads[1] == 1 && test.presentations + 1 == test.input_limit);
        for (unsigned i = 0; i < 6; i++) assert(test.presented[i] == SPLIT_BOTH);
        for (unsigned i = 6; i < test.presentations; i++) assert(test.presented[i] == survivor);
        assert(test.forwarded[0][2] == 0 && test.forwarded[1][2] == 0x1000);
        assert(test.forwarded[0][5] == 0 && test.forwarded[1][5] == 0);
        assert(test.forwarded[0][6] == 0 && test.forwarded[1][6] == 0);
        assert(test.forwarded[0][8] == (survivor == SPLIT_LEFT ? 0x2000 : 0));
        assert(test.forwarded[1][8] == (survivor == SPLIT_RIGHT ? 0x2000 : 0));
        assert(!test.menu_at[1] && test.menu_at[2] && test.menu_at[4] && !test.menu_at[5]);
        assert(test.focus_at[3] == SPLIT_LEFT && test.sound_at[3] == IZ_SPLIT_SOUND_RIGHT);
        assert(test.focus_at[5] == SPLIT_LEFT && test.sound_at[5] == IZ_SPLIT_SOUND_LEFT);
        assert(test.focus_at[6] == survivor && test.sound_at[6] == survivor);
    } else {
        assert(test.swapchain_transitions == 0);
        assert(test.presentations == 0 && test.unloads[1] == 0);
    }
    free(controls);
}

static void exercise_repeated_recovery(void)
{
    const struct {
        StartCase failure;
        int init_failure;
        unsigned started;
        u32 result;
    } cases[] = {
        { FAIL_COMPOSITOR, -1, 0, (u32)VK_ERROR_OUT_OF_DEVICE_MEMORY },
        { FAIL_CONTROLS, -1, 0, TEST_START_FAILURE },
        { START_OK, 0, 1, TEST_START_FAILURE },
        { START_OK, 1, 2, TEST_START_FAILURE },
        { FAIL_RECORDING, -1, 2, TEST_START_FAILURE },
        { START_OK, -1, 2, 0 },
    };
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = { &context };
    Gpu ordinary = {0};
    for (unsigned cycle = 0; cycle < 40; cycle++) {
        for (unsigned step = 0; step < sizeof cases / sizeof cases[0]; step++) {
            memset(&test, 0, sizeof test);
    test.hardware_focus = true;
            memset(controls, 0, IZ_SHARED_BYTES);
            test.start_case = cases[step].failure;
            test.fail_launch_slot = cases[step].init_failure;
            test.fail_after_init = true;
            test.exit_slot = test.frame_error_slot = -1;
            test.pending_polls[0] = 2;
            test.input_limit = 12;
            test.input[1] = SPLIT_PAD_MENU;
            test.input[2] = 1u << 12;
            test.input[4] = SPLIT_PAD_A;
            test.hardware_focus = true;
            Entry pair[2] = {split_apps[cycle % 2], split_apps[1 - cycle % 2]};
            const u32 result = run_split(&context, &fs, pair, &ordinary, 0);
            assert(result == cases[step].result);
            assert(!context.poisoned && !context.active && !split_input && !context.owner.native.fs);
            assert(context.controls == P(controls) && context.controls_buffer == 1);
            assert(context.sb4_compat == &hardware && context.checkpoint_enabled == 1);
            assert(context.platform_restore_hid == restore_hid && test.restores == 1);
            assert(!test.open[0] && !test.open[1] && test.destroyed == 1);
            assert(test.target_freed_at[0]);
            assert((test.target_freed_at[1] != 0) == (test.start_case != FAIL_COMPOSITOR));
            assert((test.controls_freed_at != 0) == (test.start_case != FAIL_COMPOSITOR));
            assert(test.unloads[0] + test.unloads[1] == cases[step].started);
            for (unsigned i = 0; i < SB4_AUDIO_FUNCTIONS; i++) assert(context.audio_functions[i] == i + 8);
            assert(test.presentations == (result ? 0u : 4u));
        }
    }
    free(controls);
    puts("PASS: 240 sessions in one launcher context, including 200 interrupted starts and 40 clean relaunches");
}

static void exercise_hardware_trace_sequence(void)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.exit_slot = 0;
    test.frame_error_slot = test.fail_launch_slot = -1;
    test.exit_on_input = SPLIT_STEADY_FRAMES + 2;
    test.input_limit = test.exit_on_input + 3;
    test.input[1] = SPLIT_PAD_MINUS;
    test.input[3] = SPLIT_PAD_PLUS;
    test.input[5] = test.input[6] = SPLIT_PAD_MENU;
    test.input[9] = SPLIT_PAD_MENU;
    test.hardware_focus = true;
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu ordinary = {0};
    Entry pair[] = {split_apps[0], split_apps[1]};
    assert(!run_split(&context, &fs, pair, &ordinary, 0));
    assert(!test.menu_at[1] && !test.menu_at[3]);
    assert(test.forwarded[1][2] == SPLIT_PAD_MINUS && test.forwarded[1][4] == SPLIT_PAD_PLUS);
    assert(test.menu_at[5] && test.menu_at[6] && !test.menu_at[9]);
    assert(!test.forwarded[1][6] && !test.forwarded[1][10]);
    assert(test.traced_present[SPLIT_BOTH] == 2);
    assert(test.traced_present[SPLIT_RIGHT] == 1 && !test.traced_present[SPLIT_LEFT]);
    assert(test.traced_closed == SPLIT_BOTH && test.traced_return == 1 && !context.poisoned);
    free(controls);
    puts("PASS: trace records actual dual-frame milestone, surviving pane, retirement and return");
}

static void exercise_selection(void)
{
    assert(split_menu_command(false, true, SPLIT_PAD_A, 0) == SPLIT_COMMAND_NONE);
    assert(split_menu_command(false, true, SPLIT_TOGGLE, SPLIT_PAD_R) == SPLIT_COMMAND_TOGGLE);
    assert(split_menu_command(false, true, SPLIT_TOGGLE, SPLIT_PAD_UP) == SPLIT_COMMAND_TOGGLE);
    assert(split_menu_command(true, true, SPLIT_TOGGLE, SPLIT_TOGGLE) == SPLIT_COMMAND_NONE);
    assert(split_menu_command(true, true, SPLIT_PAD_A, 0) == SPLIT_COMMAND_PICK);
    assert(split_menu_command(true, true, SPLIT_PAD_A, SPLIT_PAD_A) == SPLIT_COMMAND_NONE);
    assert(split_menu_command(true, true, SPLIT_PAD_B, 0) == SPLIT_COMMAND_CANCEL);
    assert(split_menu_command(true, false, SPLIT_PAD_B, 0) == SPLIT_COMMAND_NONE);
    Entry left = { .h = { .flags = IZ_APP_PRIVATE_128, .version = 2,
        .private_bytes = 8, .id = "left" } };
    Entry right = { .h = { .version = 1, .private_bytes = 16, .id = "right" } };
    Entry missing_private_storage = { .h = { .version = 1, .id = "shared" } };
    Entry exclusive = { .h = { .flags = IZ_APP_NATIVE, .version = 2,
        .private_bytes = 8, .id = "exclusive" } };
    Entry nro = {.host = 3};
    IzSplitSelection selection = {0};
    Entry pair[2];
    assert(split_pick(&selection, NULL, pair) == SPLIT_PICK_UNSUPPORTED);
    assert(split_pick(&selection, &nro, pair) == SPLIT_PICK_UNSUPPORTED);
    assert(split_pick(&selection, &missing_private_storage, pair) == SPLIT_PICK_UNSUPPORTED);
    assert(!selection.pending);
    assert(split_pick(&selection, &left, pair) == SPLIT_PICK_LEFT);
    assert(split_pick(&selection, &left, pair) == SPLIT_PICK_DUPLICATE);
    assert(split_pick(&selection, &exclusive, pair) == SPLIT_PICK_UNSUPPORTED);
    assert(selection.pending);
    memset(&left, 0, sizeof left); /* The catalog may change pages before the second pick. */
    assert(split_pick(&selection, &right, pair) == SPLIT_PICK_PAIR);
    assert(!selection.pending);
    assert(!strcmp(pair[0].h.id, "left") && !strcmp(pair[1].h.id, "right"));
}

static u64 hid_call(const Sb4Compat *app, u32 service, u64 a, u64 b)
{
    return app->resolve_service(5, service)(a, b, 0, 0, 0, 0, 0, 0);
}

static void exercise_pad_policies(void)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.hardware_focus = true;
    test.current_buttons = 0x1000;
    IzSplitInput input;
    assert(split_input_start(&input, &hardware));
    const Sb4Compat *left = &input.compat[0], *right = &input.compat[1];
    const u32 handheld = SB4_PAD_HANDHELD_ID, player1 = 0;
    const u32 duplicate[] = {0, 0};
    u32 styles = 0;
    Sb4PadSample sample;
    Sb4PadReader left_read = (Sb4PadReader)left->resolve_c("sb4ReadPad");
    Sb4PadReader right_read = (Sb4PadReader)right->resolve_c("sb4ReadPad");
    Sb4InputFocusReader left_focus = (Sb4InputFocusReader)left->resolve_c("sb4InputFocused");
    Sb4InputFocusReader right_focus = (Sb4InputFocusReader)right->resolve_c("sb4InputFocused");

    split_input_set_focus(&input, SPLIT_RIGHT);
    assert(!left_focus() && right_focus());
    assert(!right_read(SB4_PAD_HANDHELD, handheld, &sample) && sample.buttons == 0x1000);
    assert(!left_read(SB4_PAD_HANDHELD, handheld, &sample) && !sample.attributes);
    assert(!hid_call(left, SB4_HID_READ_HANDHELD, P(&sample), P(&handheld)) &&
           !sample.buttons && !sample.lx && !sample.ry && sample.attributes == SB4_PAD_CONNECTED);

    assert(!hid_call(left, SB4_HID_SET_SUPPORTED_STYLES, 1, 0));
    assert(!hid_call(left, SB4_HID_SET_SUPPORTED_IDS, P(&player1), 1));
    assert(hid_call(left, SB4_HID_SET_SUPPORTED_IDS, P(duplicate), 2) == SB4_PAD_INVALID);
    assert(!hid_call(left, SB4_HID_GET_SUPPORTED_STYLES, P(&styles), 0) && styles == 1);
    assert(!hid_call(right, SB4_HID_GET_SUPPORTED_STYLES, P(&styles), 0) && styles == 31);
    assert(!hid_call(left, SB4_HID_READ_HANDHELD, P(&sample), P(&handheld)) && !sample.attributes);
    assert(!hid_call(right, SB4_HID_READ_HANDHELD, P(&sample), P(&handheld)) && sample.buttons == 0x1000);

    split_input_set_focus(&input, SPLIT_LEFT);
    assert(left_focus() && !right_focus());
    assert(!left_read(SB4_PAD_FULL, player1, &sample) && sample.buttons == 0x1000);
    assert(!hid_call(left, SB4_HID_DISCONNECT_PAD, P(&player1), 0));
    assert(!left_read(SB4_PAD_FULL, player1, &sample) && !sample.attributes);
    assert(!hid_call(right, SB4_HID_READ_FULL_KEY, P(&sample), P(&player1)) &&
           sample.attributes == SB4_PAD_CONNECTED);
    split_input_set_focus(&input, SPLIT_RIGHT);
    test.hardware_focus = false;
    assert(!right_focus());
    assert(!right_read(SB4_PAD_FULL, player1, &sample) && !sample.attributes);
    assert(!hid_call(right, SB4_HID_READ_FULL_KEY, P(&sample), P(&player1)) && !sample.buttons);
    assert(!test.physical_mutations);
    split_input = NULL;
}

static void exercise_stop_with_retained_output(void)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.retain_on_stop = true;
    test.hold_release = true;
    assert(iz_split_audio_switch_begin());
    IzContext context = { .platform_restore_hid = restore_hid };
    IzFs fs = { &context };
    IzNative native = { .fs = &fs, .initialized = true, .app.version = 7 };
    const Sb4AudioFunction *audio = iz_split_audio_functions(IZ_SPLIT_SOUND_LEFT);
    memcpy(native.audio, audio, sizeof native.audio);
    u64 parameters = 0;
    assert(!audio[0](P(&parameters), 0, 0, 0));
    assert(!audio[1](P(&native), P(&parameters), 0, 0));
    void *samples = aligned_alloc(4096, 4096);
    assert(samples);
    IzSplitPcm buffer;
    assert(!audio[5](P(&buffer), P(samples), 4096, 512));
    assert(audio[6](P(&native), P(&buffer), 0, 0) == 1);
    assert(!audio[7](P(&native), 0, 0, 0));
    assert(split_stop_step(&context, &native) == IZ_NATIVE_STOP_PENDING);
    assert(native.fs == &fs && !native.initialized && native.stopping);
    assert(test.open[0] && !test.unloads[0] && !test.restores);
    assert(test.pending_pcm[0] == P(&buffer));

    /* When the service returns its key, the launcher can finish the close. */
    test.hold_release = false;
    assert(!split_stop_step(&context, &native) && test.unloads[0] == 1);
    assert(!test.open[0] && !test.pending_pcm[0] && test.stops[0] == 1);
    assert(!iz_split_audio_end());
    free(samples);
}

static void exercise_system_close_after_left_exit(void)
{
    memset(&test, 0, sizeof test);
    test.hardware_focus = true;
    test.exit_slot = 0;
    test.frame_error_slot = test.fail_launch_slot = -1;
    test.exit_on_input = 3;
    test.input_limit = 10;
    test.system_close_poll = 5;
    test.hardware_focus = true;
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu menu = {0};
    Entry pair[2] = {split_apps[0], split_apps[1]};

    assert(run_split(&context, &fs, pair, &menu, 0) == 0);
    assert(!context.poisoned && !split_input);
    assert(test.presentations == 4);
    assert(test.presented[2] == SPLIT_RIGHT && test.presented[3] == SPLIT_RIGHT);
    assert(test.unloads[0] == 1 && test.unloads[1] == 1 && test.restores == 1);
    free(controls);
}

static void exercise_home_close(void)
{
    enum { HOME_AT = 10801 };
    const struct {
        unsigned home_at, resume_at, close_poll, close_in_frame, error_at;
        u32 error;
        unsigned paused, resumed, display_lost, presentations;
    } cases[] = {
        { HOME_AT, 0, HOME_AT + 30, 0, 0, 0, 1, 0, 0, HOME_AT - 1 },
        { HOME_AT, HOME_AT + 30, HOME_AT + 34, 0, 0, 0, 1, 1, 0, HOME_AT + 3 },
        { 0, 0, HOME_AT + 1, 0, HOME_AT, VK_TIMEOUT, 0, 0, 0, HOME_AT - 1 },
        { 0, 0, 0, 0, HOME_AT, (u32)VK_ERROR_OUT_OF_DATE_KHR, 0, 0, 1, HOME_AT - 1 },
        { 0, 0, 0, 0, HOME_AT, (u32)VK_ERROR_SURFACE_LOST_KHR, 0, 0, 1, HOME_AT - 1 },
        { 0, 0, 0, HOME_AT, 0, 0, 0, 0, 0, HOME_AT - 1 },
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        memset(&test, 0, sizeof test);
    test.hardware_focus = true;
        test.exit_slot = test.frame_error_slot = test.fail_launch_slot = -1;
        test.input_limit = HOME_AT + 60;
        test.hardware_focus = true;
        test.focus_lost_at = cases[i].home_at;
        test.focus_regained_at = cases[i].resume_at;
        test.system_close_poll = cases[i].close_poll;
        test.close_in_left_frame = cases[i].close_in_frame;
        test.present_error_at = cases[i].error_at;
        test.present_error = cases[i].error;
        test.pending_polls[0] = 3;
        test.pending_polls[1] = 2;
        u8 *controls = calloc(1, IZ_SHARED_BYTES);
        assert(controls);
        IzContext context = make_context(controls);
        IzFs fs = {&context};
        Gpu menu = {0};
        Entry pair[2] = {split_apps[i % 2], split_apps[1 - i % 2]};
        assert(!run_split(&context, &fs, pair, &menu, 0));
        assert(!context.poisoned && !context.active && !split_input);
        assert(test.presentations == cases[i].presentations);
        assert(test.traced_paused == cases[i].paused && test.traced_resumed == cases[i].resumed);
        assert(test.traced_display_lost == cases[i].display_lost && test.traced_shutdown == 1);
        assert(test.app_frames[0] == test.app_frames[1] + !!cases[i].close_in_frame);
        assert(test.traced_closed == SPLIT_BOTH && test.unloads[0] == 1 && test.unloads[1] == 1);
        assert(test.restores == 1 && test.destroyed == 1 && !test.open[0] && !test.open[1]);
        free(controls);
    }
    puts("PASS: HOME pause/resume and system close after 10,800 frames, including WSI and native callback races");
}

#ifdef IZ_SPLIT_LIVE_TEST
/* Run unmodified app inputs through run_split itself. No scripted color,
 * activity, PCM or exit sequence is required. Keep production per-pane deadlines. */
unsigned iz_test_app_pair(const IzSplitRuntimeProvider *provider, unsigned out[7])
{
    memset(&test, 0, sizeof test);
    test.observe_pair = true;
    test.nro_mask = SPLIT_BOTH;
    test.input_limit = 390 * 60;
    test.hardware_focus = true;
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu ordinary = {0};
    Entry pair[2] = {
        {.h = {.id = "app-left"}, .host = 3, .platform_token = 1},
        {.h = {.id = "app-right"}, .host = 3, .platform_token = 2},
    };
    assert(iz_ounce_set_split_runtime(provider));
    u32 rc = run_split(&context, &fs, pair, &ordinary, 0);
    assert(!context.poisoned && !context.active && !split_input);
    assert(iz_ounce_set_split_runtime(NULL));
    free(controls);
    out[0] = test.app_frames_received[0];
    out[1] = test.app_frames_received[1];
    out[2] = test.traced_closed;
    out[3] = test.frame_timeout;
    out[4] = test.prepare_timeout;
    out[5] = test.ready_trace;
    out[6] = test.input_count;

    /* Separate readbacks can be sequential. Only a completed presentation
     * containing both live NROs establishes overlap. Keep later uploads
     * separate because a static pane may legitimately stay unchanged. */
    FILE *evidence = fopen("launcher-pair.json", "wx");
    assert(evidence);
    int written = fprintf(evidence,
        "{\"jointPresentation\":%llu,\"refreshMask\":%u,\"firstFrameMask\":%u,"
        "\"firstFrameDeadlineSeconds\":%u,\"firstFrameLimitSeconds\":%u,\"launcherResult\":%u}\n",
        (unsigned long long)test.paired_at, test.refreshed_mask, test.traced_frame,
        (unsigned)SPLIT_FIRST_FRAME_SECONDS, (unsigned)SPLIT_FIRST_FRAME_SECONDS*IZ_SPLIT_STARTUP_LIMIT, rc);
    int closed = fclose(evidence);
    assert(written > 0 && !closed);
    if (!rc && out[0] && out[1] && !test.paired_at) {
        fputs("Split test saw separate readbacks without joint presentation\n", stderr);
        return TEST_START_FAILURE;
    }
    return rc;
}

int iz_test_live_split(const IzSplitRuntimeProvider *provider)
{
    memset(&test, 0, sizeof test);
    test.live = true;
    test.audio_input = true;
    test.nro_mask = SPLIT_BOTH;
    test.input_limit = 9; /* Eight complete frames, then HOME close. */
    test.input[2] = SPLIT_PAD_MENU;
    test.input[3] = SPLIT_PAD_Y;
    test.hardware_focus = true;
    u8 *controls = calloc(1, IZ_SHARED_BYTES);
    assert(controls);
    IzContext context = make_context(controls);
    IzFs fs = {&context};
    Gpu ordinary = {0};
    Entry pair[2] = {
        {.h = {.id = "nro-blue"}, .host = 3, .platform_token = 1},
        {.h = {.id = "nro-orange"}, .host = 3, .platform_token = 2},
    };
    assert(iz_ounce_set_split_runtime(provider));
    const u32 result = run_split(&context, &fs, pair, &ordinary, 0);
    assert(iz_ounce_set_split_runtime(NULL));
    free(controls);
    assert(!result && !context.poisoned && !split_input && !context.active);
    assert(test.traced_closed == SPLIT_BOTH && test.readback_present_mask == SPLIT_BOTH);
    assert(test.presentations + 1 == test.input_limit && test.presented[0] == SPLIT_BOTH);
    assert(test.presented[test.presentations - 1] == SPLIT_RIGHT);
    assert(test.readback_presentations[0] >= 2 && test.readback_presentations[1] > test.readback_presentations[0]);
    assert(test.pcm_mask[2] == SPLIT_RIGHT && test.pcm_mask[4] == 0);
    assert(test.pcm_mask[5] == SPLIT_LEFT && test.pcm_mask[8] == SPLIT_RIGHT);
    assert(!test.open[0] && !test.open[1] && !test.pending_pcm[0] && !test.pending_pcm[1]);
    printf("PASS: live NRO frames in launcher loop, left=%u right=%u\n",
           test.readback_presentations[0], test.readback_presentations[1]);
    puts("PASS: test PCM from both guest audio sinks, selected independently and drained on exit");
    return 0;
}
#else
int main(void)
{
    exercise_home_close();
    exercise_system_close_after_left_exit();
    exercise_selection();
    exercise_pad_policies();
    exercise(0, -1, -1, false, CLOSE_FAST);
    exercise(1, -1, -1, true, CLOSE_FAST);
    exercise(-1, 1, -1, false, CLOSE_FAST);
    exercise(-1, -1, 1, true, CLOSE_FAST);
    exercise(-1, -1, 1, true, CLOSE_SLOW_ONE);
    exercise(0, -1, -1, true, CLOSE_SLOW_ONE);
    exercise(-1, -1, -1, false, CLOSE_SLOW_BOTH);
    exercise_stop_with_retained_output();
    exercise_hardware_trace_sequence();
    exercise_repeated_recovery();
    exercise_nro(SPLIT_LEFT, false, false);
    exercise_nro(SPLIT_RIGHT, false, false);
    exercise_nro(SPLIT_BOTH, false, false);
    exercise_nro(SPLIT_BOTH, true, false);
    exercise_nro(SPLIT_BOTH, false, true);
    exercise_nro_failures();
    exercise_focus_roundtrip();
    exercise_quiet_split(SPLIT_BOTH);
    exercise_quiet_split(SPLIT_RIGHT);
    exercise_nro_touch_updates();
    exercise_nro_audio_switch();
    puts("PASS: NRO+IZA in both orders, two NRO sources, joined rollback, isolated pad, touch and frames");
    puts("PASS: sessions with NRO avoid the extra 8 MiB GPU controls buffer");
    puts("PASS: NRO PCM follows sound selection, waits for delayed release and discards old blocks");
    puts("PASS: file worker releases only after the guest join, including partial mount and start failures");
    puts("PASS: independent STOP, delayed audio, early GPU release, surviving pane, startup rollback and re-entry");
}
#endif
