/* Included by the native launcher after its existing loader and Vulkan helpers. */
#include "split-audio.h"
#include "split-layout.h"
#include "split-nro-audio.h"
#include "split-compositor.h"
#include "split-windows.h"
#include "split-input.h"
#include "split-eligibility.h"
#include "../status/menu-idle.h"
#include "split-runtime-host.h"
#include <stdio.h>

#ifdef __SWITCH__
#include "split-files-switch.h"
#include "split-policy.h"
extern bool iz_ounce_apps_split_candidate(u32, const char *);
#endif

extern void iz2_split_trace(const char *phase, const char *app, unsigned panes,
                            u32 result, u64 frames);
extern void iz_ounce_split_status(const char *title, const char *instructions);

enum {
    SPLIT_PAD_A = 1u << 0,
    SPLIT_PAD_B = 1u << 1,
    SPLIT_PAD_X = 1u << 2,
    SPLIT_PAD_Y = 1u << 3,
    SPLIT_PAD_R = 1u << 7,
    SPLIT_PAD_UP = 1u << 13,
    SPLIT_TOGGLE = SPLIT_PAD_R | SPLIT_PAD_UP,
    SPLIT_UNAVAILABLE = 0xe91a,
    SPLIT_STOP_TIMEOUT = 0xe91b,
    /* No surfaces are being presented in the final drain. Poll cooperative
     * shutdown more often than vsync, with the same 5s/10s sleep budgets. */
    SPLIT_DRAIN_DELAY_NS = 5000000,
    SPLIT_SHUTDOWN_POLLS = 1000,
    SPLIT_DRAIN_POLLS = 2000,
    SPLIT_CLOSING_FRAMES = 600,
    SPLIT_DISPLAY_RETRIES = 180,
    SPLIT_FIRST_FRAME_SECONDS = 30,
    SPLIT_CANCEL_SECONDS = 2,
    SPLIT_STEADY_FRAMES = 120,
};

typedef struct {
    Gpu views[2];
    Gpu alternate_controls;
    /* NROs never borrow the menu's control block, including the pane
     * opposite an IZA. Touch normalization and focus affect only that pane. */
    _Alignas(u64) u8 nro_input[2][128 + SPLIT_TOUCH_BYTES];
    Gpu commands[SPLIT_BOTH];
    Gpu uploads[2];
    IzSplitCompositor compositor;
    IzNative left_native;
    IzCheckpointSession checkpoints[2];
    IzSplitInput input;
    IzSplitContainer container;
    IzSplitNroAudio nro_audio[2];
    IzSplitStaging staging[2];
    unsigned stop_failed;
    u32 stop_error;
    const char *app_id[2];
    bool nro_pair_reported;
    unsigned progress_reported;
    u64 presented[SPLIT_BOTH + 1];
} IzSplitSession;

_Static_assert((unsigned)SPLIT_READBACK_WIDTH == NS1_SPLIT_WIDTH &&
               (unsigned)SPLIT_READBACK_HEIGHT == NS1_SPLIT_HEIGHT, "NRO frame extent");

static IzSplitRuntimeProvider split_runtime;

bool iz_ounce_set_split_runtime(const IzSplitRuntimeProvider *provider)
{
    if (split_input) return false;
    if (provider && (!provider->supports || !provider->start || !provider->poll || !provider->join ||
                     (provider->check && !provider->mount) ||
                     (provider->mount == NULL) != (provider->unmount == NULL)))
        return false;
    split_runtime = provider ? *provider : (IzSplitRuntimeProvider){0};
#ifdef __SWITCH__
    if (provider && !split_runtime.mount) {
        split_runtime.check = iz_split_files_switch_check;
        split_runtime.mount = iz_split_files_switch_mount;
        split_runtime.unmount = iz_split_files_switch_unmount;
    }
#endif
    return true;
}

static bool split_supported(const Entry *entry)
{
    if (!entry) return false;
    if (entry->host == 3) {
#ifdef __SWITCH__
        if (!iz_ounce_apps_split_candidate(entry->platform_token, entry->h.id)) return false;
#endif
        return entry->platform_token && split_runtime.supports &&
               split_runtime.supports(split_runtime.context, entry->platform_token);
    }
    return split_iza_eligible(entry);
}

typedef struct {
    Entry left;
    bool pending;
} IzSplitSelection;

enum {
    /* A menu word after the clock and battery, before the wave data. */
    SPLIT_MENU_STATUS_AT = 1024u + 0xf0090u,
    SPLIT_MENU_UNAVAILABLE = 0u,
    SPLIT_MENU_OFF = 1u,
    SPLIT_MENU_PICK_FIRST = 2u,
    SPLIT_MENU_PICK_SECOND = 3u,
};

static inline bool split_menu_publish(u8 *controls, u8 *snapshot, bool available,
                                      bool enabled, const IzSplitSelection *selection)
{
    u32 status = SPLIT_MENU_UNAVAILABLE;
    if (available)
        status = !enabled ? SPLIT_MENU_OFF :
                 selection->pending ? SPLIT_MENU_PICK_SECOND : SPLIT_MENU_PICK_FIRST;
    const bool changed = GET(controls, SPLIT_MENU_STATUS_AT) != status;
    if (changed) W(controls, SPLIT_MENU_STATUS_AT, status);
    if (GET(snapshot, SPLIT_MENU_STATUS_AT) != status)
        W(snapshot, SPLIT_MENU_STATUS_AT, status);
    return changed;
}

typedef enum {
    SPLIT_PICK_UNSUPPORTED,
    SPLIT_PICK_LEFT,
    SPLIT_PICK_DUPLICATE,
    SPLIT_PICK_PAIR,
} IzSplitPick;

typedef enum { SPLIT_COMMAND_NONE, SPLIT_COMMAND_TOGGLE,
               SPLIT_COMMAND_CANCEL, SPLIT_COMMAND_PICK } IzSplitCommand;

static inline IzSplitCommand split_menu_command(bool enabled, bool ready,
                                                u64 held, u64 previous)
{
    if (!ready) return SPLIT_COMMAND_NONE;
    if ((held & SPLIT_TOGGLE) == SPLIT_TOGGLE && (previous & SPLIT_TOGGLE) != SPLIT_TOGGLE)
        return SPLIT_COMMAND_TOGGLE;
    if (!enabled) return SPLIT_COMMAND_NONE;
    const u64 pressed = held & ~previous;
    if (pressed & SPLIT_PAD_B) return SPLIT_COMMAND_CANCEL;
    if (pressed & SPLIT_PAD_A) return SPLIT_COMMAND_PICK;
    return SPLIT_COMMAND_NONE;
}

static IzSplitPick split_pick(IzSplitSelection *selection, const Entry *app,
                              Entry pair[2])
{
    if (selection->pending && !split_supported(&selection->left)) {
        selection->pending = false;
        return SPLIT_PICK_UNSUPPORTED;
    }
    if (!split_supported(app)) return SPLIT_PICK_UNSUPPORTED;
    if (!selection->pending) {
        selection->left = *app;
        selection->pending = true;
        return SPLIT_PICK_LEFT;
    }
    if (!strcmp(selection->left.h.id, app->h.id)) return SPLIT_PICK_DUPLICATE;
    pair[0] = selection->left;
    pair[1] = *app;
    selection->pending = false;
    return SPLIT_PICK_PAIR;
}

static u32 split_record(IzContext *c, IzSplitSession *split,
                        const Entry entries[2], unsigned visible)
{
    Gpu *commands = &split->commands[visible - 1];
    for (unsigned image = 0; image < c->image_count; image++) {
        u32 result = command_allocate(c, &commands->commands[image], 0);
        if (result) return result;
        u64 command = commands->commands[image];
        u8 info[72];
        st(info, 32, 42);
        result = VK(c, F_BEGIN_COMMAND, command, info, 0, 0, 0, 0, 0, 0);
        if (result) return result;

        memory_barrier(c, command, 0x4888, 0x4060, 0x800, 0x60);
        for (unsigned slot = 0; slot < 2; slot++) {
            if (!(visible & (1u << slot)) || (split->container.mask & (1u << slot))) continue;
            Gpu *view = &split->views[slot];
            const u32 *groups = entries[slot].h.groups;
            bind_set(c, view, command);
            dispatch(c, command, view->compute[3], 1, 1, 1);
            memory_barrier(c, command, 0x800, 0x40, 0x800, 0x60);
            dispatch(c, command, view->compute[0], groups[0], groups[1], groups[2]);
        }
        memory_barrier(c, command, 0x800, 0x40, 0x88, 0x20);

        const VkCommandBuffer vk_command = (VkCommandBuffer)(uintptr_t)command;
        for (unsigned slot = 0; slot < 2; slot++) {
            if (!(visible & (1u << slot)) || (split->container.mask & (1u << slot))) continue;
            Gpu *view = &split->views[slot];
            const IzSplitTarget *target = &split->compositor.targets[slot];
            image_barrier(c, command, P(target->image), VK_IMAGE_LAYOUT_UNDEFINED,
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          0, 0, 0x400, 0x100);
            split_begin_render(vk_command, target->view);
            bind_set(c, view, command);
            CALL(c, F_BIND_PIPELINE, command, 0, view->pipeline, 0, 0, 0, 0, 0);
            CALL(c, F_DRAW, command, 3, 1, 0, 0, 0, 0, 0);
            vkCmdEndRendering(vk_command);
            image_barrier(c, command, P(target->image),
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          0x400, 0x100, 0x80, 0x20);
        }
        /* present_at waits for the acquired image at COLOR_ATTACHMENT_OUTPUT.
         * Chain the layout transition to that wait, while compute can run early. */
        image_barrier(c, command, c->images[image], VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        split_begin_render(vk_command, (VkImageView)(uintptr_t)c->views[image]);
        split_compose(vk_command, &split->compositor, visible);
        vkCmdEndRendering(vk_command);
        image_barrier(c, command, c->images[image], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, 0x400, 0x100, 0, 0);
        memory_barrier(c, command, 0x800, 0x40, 0x4000, 0x2000);
        result = VK(c, F_END_COMMAND, command, 0, 0, 0, 0, 0, 0, 0);
        if (result) return result;
    }
    return 0;
}

static u32 split_record_upload(IzContext *c, IzSplitSession *split, unsigned slot)
{
    u64 *command = split->uploads[slot].commands;
    u32 result = command_allocate(c, command, 0);
    if (result) return result;
    const VkCommandBufferBeginInfo info = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    result = VK(c, F_BEGIN_COMMAND, *command, &info, 0, 0, 0, 0, 0, 0);
    if (result) return result;
    split_upload_readback((VkCommandBuffer)(uintptr_t)*command,
                          &split->compositor.targets[slot], split->staging[slot].buffer, 0);
    return VK(c, F_END_COMMAND, *command, 0, 0, 0, 0, 0, 0, 0);
}

static u32 split_frame(IzNative *native)
{
    if (!native->initialized || native->stopping) return SPLIT_UNAVAILABLE;
    native->app.frames++;
    return iz_native_event(native, IZ_NATIVE_FRAME);
}

static bool split_display_lost(u32 result)
{
    return result == (u32)VK_ERROR_OUT_OF_DATE_KHR ||
           result == (u32)VK_ERROR_SURFACE_LOST_KHR;
}

static u32 split_stop_step(IzContext *c, IzNative *native)
{
    if (c->poisoned || native->unknown) return SPLIT_UNAVAILABLE;
    if (native->initialized) {
        if (!native->stopping)
            iz2_split_trace("split-stop-begin", "", native == &c->owner.native ?
                            SPLIT_RIGHT : SPLIT_LEFT, 0, native->app.frames);
        native->stopping = 1;
        u32 result = iz_native_event(native, IZ_NATIVE_STOP);
        if (result == IZ_NATIVE_STOP_PENDING && native->app.version < 4)
            return SPLIT_UNAVAILABLE;
        if (result) return result;
        native->initialized = 0;
    }
    IzSplitSoundSource slot = native == &c->owner.native ?
        IZ_SPLIT_SOUND_RIGHT : IZ_SPLIT_SOUND_LEFT;
    /* The service must no longer own PCM before the loader frees app memory. */
    bool draining = false;
    u32 result = iz_split_audio_retire(slot, &draining);
    if (result) return result;
    if (draining) return IZ_NATIVE_STOP_PENDING;

    /* HID is process-wide. Restore it once at split-session shutdown. */
    u32 (*restore)(void) = c->platform_restore_hid;
    c->platform_restore_hid = NULL;
    result = iz_native_unload(native);
    c->platform_restore_hid = restore;
    return result;
}

static void split_release_pane(IzContext *c, IzSplitSession *split, unsigned slot)
{
    const unsigned pane = 1u << slot;
    /* present_at has drained the last submission. Retire every command that
     * references this pane before freeing its image or private memory. */
    free_frame_commands(c, &split->commands[SPLIT_BOTH - 1]);
    free_frame_commands(c, &split->commands[pane - 1]);
    free_frame_commands(c, &split->uploads[slot]);
    split_target_destroy((VkDevice)(uintptr_t)c->device, &split->compositor.targets[slot]);
    split_staging_destroy((VkDevice)(uintptr_t)c->device, &split->staging[slot]);
    destroy(c, &split->views[slot]);
    if (pane == SPLIT_LEFT) destroy(c, &split->alternate_controls);
}

/* Signal all guest producers before waiting for any consumer. Closing one
 * window must not silence its surviving sibling. */
static void split_request_stops(IzSplitSession *split, unsigned mask)
{
    unsigned requested = mask & split->container.mask & ~split->container.stopping;
    for (unsigned slot = 0; slot < 2; ++slot) {
        const unsigned pane = 1u << slot;
        if (!(requested & pane)) continue;
        Ns1SplitMailbox *frames = split->container.pane[slot].frames;
        if (!frames) continue;
        ns1_split_enable_audio(frames, false);
        ns1_split_request_stop(frames);
        split->container.stopping |= pane;
    }
}

static u32 split_retire_windows(IzContext *c, IzSplitSession *split,
                                IzNative *natives[2], unsigned *retiring)
{
    split_request_stops(split, *retiring);
    for (unsigned slot = 0; slot < 2; slot++) {
        const unsigned pane = 1u << slot;
        if (!(*retiring & pane) || (split->stop_failed & pane)) continue;
        const char *id = split->app_id[slot] ? split->app_id[slot] : "";
        u32 result;
        if (split->container.mask & pane) {
            IzSplitNro *guest = &split->container.pane[slot];
            result = split_nro_stop(&split_runtime, guest, IZ_NATIVE_STOP_PENDING);
            if (!result) {
                bool pending;
                result = split_nro_audio_retire(&split->nro_audio[slot], slot + 1, &pending);
                if (!result && pending) result = IZ_NATIVE_STOP_PENDING;
            }
        } else {
            result = split_stop_step(c, natives[slot]);
        }
        if (result == IZ_NATIVE_STOP_PENDING) continue;
        if (result) {
            /* A failed join is not permission to destroy this pane. Still
             * give the other pane its STOP and finish its cleanup. */
            iz2_split_trace("split-stop-failed", id, pane, result, split->presented[SPLIT_BOTH]);
            split->stop_failed |= pane;
            if (!split->stop_error) split->stop_error = result;
            continue;
        }
        split_release_pane(c, split, slot);
        *retiring &= ~pane;
        iz2_split_trace("split-closed", id, pane, split->container.pane[slot].exit_code,
                        split->presented[SPLIT_BOTH]);
        fprintf(stderr, "IZ2S_SPLIT_CLOSED slot=%u\n", slot);
    }
    return split->stop_error;
}

static u32 split_drain(IzContext *c, IzSplitSession *split,
                       IzNative *natives[2], unsigned retiring)
{
    /* If a worker stops acknowledging us, leave its resources owned by
     * the process. Never unmap code or recycle a live audio descriptor. */
    for (unsigned polls = 0; retiring; ++polls) {
        if (polls >= (stopping(c) ? SPLIT_SHUTDOWN_POLLS : SPLIT_DRAIN_POLLS)) {
            iz2_split_trace("split-stop-timeout", "", retiring, SPLIT_STOP_TIMEOUT, polls);
            return SPLIT_STOP_TIMEOUT;
        }
        u32 result = split_retire_windows(c, split, natives, &retiring);
        if (result && !(retiring & ~split->stop_failed)) return result;
        if (!retiring) break;
        CALL(c, F_TICK, 0, 0, 0, 0, 0, 0, 0, 0);
        CALL(c, F_SLEEP, SPLIT_DRAIN_DELAY_NS, 0, 0, 0, 0, 0, 0, 0);
    }
    return 0;
}

static void split_neutral_input(u8 *controls)
{
    memset(controls + 8, 0, 24);
    memset(controls + 128, 0, SPLIT_TOUCH_BYTES);
    W(controls, IZ_SDK_INPUT_AT, 0);
}

static void split_publish_nro_touch(IzSplitNro *guest, const uint8_t *routed)
{
    Ns1SplitTouch touch;
    touch.count = split_touch_word(routed, 8);
    if (touch.count > NS1_SPLIT_TOUCH_LIMIT) touch.count = 0;
    for (unsigned i = 0; i < touch.count; i++) {
        const uint8_t *point = routed + 16 + 40 * i;
        touch.points[i] = (Ns1SplitTouchPoint){
            .id = split_touch_word(point, 12),
            .x = split_touch_word(point, 16),
            .y = split_touch_word(point, 20),
        };
    }
    const size_t bytes = touch.count * sizeof touch.points[0];
    if (touch.count == guest->last_touch.count &&
        !memcmp(touch.points, guest->last_touch.points, bytes)) return;
    guest->last_touch.count = touch.count;
    memcpy(guest->last_touch.points, touch.points, bytes);
    ns1_split_publish_touch(guest->frames, &touch);
}

static void split_select_sound(IzSplitSoundSource source)
{
    const u32 result = iz_split_audio_select(source);
    fprintf(stderr, "IZ2S_SPLIT_SOUND window=%u result=0x%08x\n",
            iz_split_audio_source(), result);
}

#ifdef LIB_AT
static bool split_float_start;
#endif
static u32 run_split(IzContext *c, IzFs *fs, Entry pair[2], Gpu *normal_gpu,
                     u64 held)
{
    if (!split_supported(&pair[0]) || !split_supported(&pair[1]) ||
        !strcmp(pair[0].h.id, pair[1].h.id) || split_input || c->host_mode || c->ram_only ||
        !c->platform_map || !c->sb4_compat || c->owner.native.fs)
        return SPLIT_UNAVAILABLE;

    IzSplitSession *split = calloc(1, sizeof *split);
    if (!split) return SPLIT_UNAVAILABLE;
    const Sb4Compat *normal_compat = c->sb4_compat;
    if (!split_input_start(&split->input, normal_compat)) {
        free(split);
        return SPLIT_UNAVAILABLE;
    }
    if (!iz_split_audio_switch_begin()) {
        split_input = NULL;
        free(split);
        return SPLIT_UNAVAILABLE;
    }
    iz2_menu_cache_retire();
    iz2_split_trace("split-begin", "", SPLIT_BOTH, 0, 0);

    const u64 normal_controls = c->controls;
    const u64 normal_buffer = c->controls_buffer;
    u64 normal_audio[SB4_AUDIO_FUNCTIONS];
    memcpy(normal_audio, c->audio_functions, sizeof normal_audio);
    const u32 normal_checkpoint = c->checkpoint_enabled;
    c->checkpoint_enabled = 0;
    destroy(c, normal_gpu);

    IzNative *natives[] = { &split->left_native, &c->owner.native };
    for (unsigned slot = 0; slot < 2; slot++) {
        split->app_id[slot] = pair[slot].h.id;
        if (pair[slot].host == 3) split->container.mask |= 1u << slot;
    }
    const bool needs_gpu_controls = split->container.mask == 0;
    u32 result = (u32)split_compositor_create_sources(c, &split->compositor, split->container.mask);
    if (!result) for (unsigned slot = 0; slot < 2; slot++)
        split_status_name(&split->compositor, slot, pair[slot].h.name);
    if (!result && needs_gpu_controls) {
        const IzAppHeader storage = { .private_bytes = IZ_SHARED_BYTES };
        result = private_buffer(c, &storage, &split->alternate_controls);
    }
    u8 *menu_controls = (void *)(uintptr_t)normal_controls;
    u8 *app_controls[2];
    for (unsigned slot = 0; slot < 2; ++slot) {
        if (split->container.mask & (1u << slot))
            app_controls[slot] = split->nro_input[slot];
        else if (needs_gpu_controls && slot == 0)
            app_controls[slot] = (void *)(uintptr_t)split->alternate_controls.mapped;
        else
            app_controls[slot] = menu_controls;
    }
    if (!result) {
        for (unsigned slot = 0; slot < 2; slot++) {
            const unsigned pane = 1u << slot;
            if (split->container.mask & pane) {
                iz2_split_trace("split-app-start", pair[slot].h.id, pane, 0, 0);
                result = (u32)split_staging_create(c, &split->staging[slot]);
                if (!result) result = split_container_open(&split_runtime, &split->container, slot,
                                                     pair[slot].platform_token, SPLIT_UNAVAILABLE);
                iz2_split_trace("split-nro-prepared", pair[slot].h.id, pane, result, 0);
                if (result) break;
                continue;
            }
            c->controls = P(app_controls[slot]);
            c->controls_buffer = c->controls == normal_controls ? normal_buffer : split->alternate_controls.buffer;
            c->sb4_compat = &split->input.compat[slot];
            const Sb4AudioFunction *functions = iz_split_audio_functions(slot + 1);
            for (unsigned i = 0; i < SB4_AUDIO_FUNCTIONS; i++)
                c->audio_functions[i] = (uintptr_t)functions[i];
            iz2_split_trace("split-app-start", pair[slot].h.id, 1u << slot, 0, 0);
            result = launch_application(fs, &pair[slot], slot,
                &split->views[slot], natives[slot], &split->checkpoints[slot], true);
            iz2_split_trace("split-app-ready", pair[slot].h.id, 1u << slot, result, 0);
            if (result) break;
        }
    }
    c->controls = normal_controls;
    c->controls_buffer = normal_buffer;
    c->sb4_compat = normal_compat;
    c->checkpoint_enabled = normal_checkpoint;
    memcpy(c->audio_functions, normal_audio, sizeof normal_audio);

    for (unsigned visible = SPLIT_LEFT; visible <= SPLIT_BOTH && !result; visible++)
        result = split_record(c, split, pair, visible);
    for (unsigned slot = 0; slot < 2 && !result; slot++)
        if (split->container.mask & (1u << slot)) result = split_record_upload(c, split, slot);
    if (!result) fprintf(stderr, "IZ2S_SPLIT_READY left=%.48s right=%.48s\n",
                         pair[0].h.id, pair[1].h.id);

    IzSplitWindows windows = { .visible = SPLIT_BOTH, .focus = SPLIT_RIGHT };
    unsigned pending_uploads = split->container.mask; /* Seed the textures from zeroed staging. */
    IzSplitUi ui = { .corner = 3, .size = 2 };
#ifdef LIB_AT
    ui.floating=split_float_start;
    ui.pip_slot=1;
    windows.focus=iz_preferences()[6]?SPLIT_LEFT:SPLIT_RIGHT;
    unsigned source=iz_preferences()[7];
    if(!result)split_select_sound(source==2?IZ_SPLIT_SOUND_NONE:source?IZ_SPLIT_SOUND_LEFT:IZ_SPLIT_SOUND_RIGHT);
#endif
    Iz2MenuIdle redraw = {0};
    bool suppress = true; /* The opening chord also contains a game button. */
    bool opening = true;
    bool display_paused = false;
    unsigned pad_focus = 0;
    uint32_t pad_generation = 0, pad_frame[2] = {0};
    u32 startup_error = 0;
    u64 waiting_since = 0, cancel_since = 0;
    unsigned display_retries = 0, closing_polls = 0;
    bool checking = split->container.mask != 0;
    u64 last_buttons = held, shortcut_history = 0, shortcut_tick = 0;
    while (!result && !stopping(c)) {
        input_at(c, menu_controls, &shortcut_history, &shortcut_tick, 0);
        if (stopping(c)) break;
        const u64 buttons = WG(menu_controls, 8);
        // Keep polling applet events in HOME without touching the display.
        if (split->input.hardware_focus && !split->input.hardware_focus()) {
            if (!display_paused) {
                pad_focus = 0;
                split_input_set_focus(&split->input, 0);
                /* Guest threads continue polling their own mailboxes under HOME. */
                for (unsigned i = 0; i < 2; ++i) {
                    if (!(split->container.mask & windows.visible & (1u << i))) continue;
                    static const int32_t axes[4] = {0};
                    static const uint8_t released[SPLIT_TOUCH_BYTES] = {0};
                    ns1_input_publish(&split->container.pane[i].input, 0, axes, 0);
                    split_publish_nro_touch(&split->container.pane[i], released);
                }
                iz2_split_trace("split-display-paused", "", windows.visible, 0,
                                split->presented[windows.visible]);
                display_paused = true;
            }
            /* HOME is a pause for visible apps, not for workers already
             * quitting. No new frame is submitted while hidden. */
            if (windows.retiring) {
                result = split_retire_windows(c, split, natives, &windows.retiring);
                if (result) break;
            }
            CALL(c, F_SLEEP, 16666667, 0, 0, 0, 0, 0, 0, 0);
            continue;
        }
        if (display_paused) {
            if (!windows.visible && !windows.retiring) break;
            iz2_split_trace("split-display-resumed", "", windows.visible, 0,
                            split->presented[windows.visible]);
            display_paused = false;
            waiting_since = cancel_since = 0;
            split->container.since[0] = split->container.since[1] = 0;
            display_retries = 0;
            redraw = (Iz2MenuIdle){0};
            last_buttons = buttons;
            suppress = true;
            ui.dragging = false;
        }
        const u64 now = WG(menu_controls, 0x700d70);
        if (!waiting_since || now < waiting_since) waiting_since = now;
        const bool expired = c->tick_hz &&
            now - waiting_since >= (u64)c->tick_hz * SPLIT_FIRST_FRAME_SECONDS;
        /* Short press still toggles the overlay. A sustained chord works
         * even while there are no frames or the overlay is invisible. */
        if (opening || (buttons & SPLIT_PAD_MENU) != SPLIT_PAD_MENU) cancel_since = 0;
        else if (!cancel_since || now < cancel_since) cancel_since = now;
        else if (c->tick_hz && now - cancel_since >= (u64)c->tick_hz * SPLIT_CANCEL_SECONDS) {
            iz2_split_trace("split-cancel", "", windows.visible, 0, 0);
            break;
        }
        if (checking) {
            unsigned slot = 0;
            result = split_container_begin(&split_runtime, &split->container, &slot, SPLIT_UNAVAILABLE);
            checking = split->container.unchecked != 0;
            if (checking && expired && !result) result = SPLIT_UNAVAILABLE;
            if (result) {
                iz2_split_trace(checking ? "split-file-check-failed" : "split-start-failed",
                                pair[slot].h.id, 1u << slot, result, c->frames);
                break;
            }
            if (!checking)
                iz2_split_trace("split-container-ready", "", split->container.mask, 0, c->frames);
        }
        uint8_t raw_touch[SPLIT_TOUCH_BYTES];
        memcpy(raw_touch, menu_controls + 128, sizeof raw_touch);
        if (!buttons) suppress = opening = false;
        unsigned sound_choice = iz_split_audio_source();
        const u64 down = buttons & ~last_buttons;
        bool menu_changed = false;
        if (!opening && (buttons & SPLIT_PAD_MENU) == SPLIT_PAD_MENU &&
            (last_buttons & SPLIT_PAD_MENU) != SPLIT_PAD_MENU) {
            ui.menu = !ui.menu;
            menu_changed = suppress = true;
        } else if (ui.menu && (down & SPLIT_PAD_B)) {
            ui.menu = false;
            menu_changed = suppress = true;
        } else if (ui.menu) {
            if (down & (1u << 12)) ui.selected = (ui.selected + SPLIT_BUTTONS - 1) % SPLIT_BUTTONS;
            if (down & (1u << 14)) ui.selected = (ui.selected + 1) % SPLIT_BUTTONS;
            unsigned action = SPLIT_BUTTONS;
            if (down & SPLIT_PAD_X) action = SPLIT_UI_FOCUS;
            else if (down & SPLIT_PAD_Y) action = SPLIT_UI_SOUND;
            else if (down & SPLIT_PAD_A) action = ui.selected;
            if (action < SPLIT_BUTTONS) split_ui_action(&ui, &windows, &sound_choice, action);
        }
        const u32 touch_count = split_touch_word(raw_touch, 8);
        if (opening || menu_changed) {
            ui.dragging = false;
            // Keep a held UI contact blocked until the finger leaves the screen.
            if (touch_count) {
                ui.held = ui.consumed = true;
                ui.touch_pane = 0;
            }
        } else if (touch_count || ui.held) {
            split_ui_touch(&ui, &windows, &sound_choice, raw_touch);
        }
        if (sound_choice != iz_split_audio_source()) split_select_sound(sound_choice);
        last_buttons = buttons;
        const bool neutral = suppress || ui.menu;

        const unsigned input_mask = neutral ? 0 : windows.focus;
        if (pad_focus != input_mask) {
            pad_generation = (pad_generation + 0x10000u) & NS1_SPLIT_PAD_GENERATION;
            pad_focus = input_mask;
        }
        split_input_set_focus(&split->input, input_mask);
        /* Snapshot both producers before neutralizing the IZA that may
         * occupy the menu buffer. The NRO scratch block is deliberately
         * small and must never receive SDK offsets from the GPU block. */
        const unsigned active = windows.visible | windows.retiring;
        for (unsigned slot = 0; slot < 2; ++slot) {
            unsigned pane = 1u << slot;
            u8 *dst = app_controls[slot];
            if (!(active & pane) || dst == menu_controls) continue;
            memcpy(dst, menu_controls, 64);
            if (!(split->container.mask & pane)) {
                Q(dst, 0x700d70, WG(menu_controls, 0x700d70));
                W(dst, 0x700d78, c->tick_hz);
                W(dst, IZ_SDK_INPUT_AT, 0);
            }
            if (!(input_mask & pane)) memset(dst + 8, 0, 24);
        }
        for (unsigned slot = 0; slot < 2; ++slot) {
            if (app_controls[slot] == menu_controls && !(input_mask & (1u << slot)))
                split_neutral_input(menu_controls);
        }
        const unsigned routed_windows = windows.visible;
        IzSplitLayout layout = split_layout(&ui, routed_windows);
        for (unsigned slot = 0; slot < 2; slot++) {
            const unsigned pane = 1u << slot;
            if ((windows.visible | windows.retiring) & pane)
                split_route_touch(&ui, &layout, windows.visible, pane, raw_touch,
                                  app_controls[slot] + 128, !(input_mask & pane));
        }

        for (unsigned slot = 0; slot < 2 && !c->poisoned && !stopping(c); slot++) {
            const unsigned pane = 1u << slot;
            if (!(windows.visible & pane)) continue;
            u32 app_error = 0;
            bool finished = false;
            if (split->container.mask & pane) {
                if (checking) continue;
                IzSplitNro *guest = &split->container.pane[slot];
                int32_t axes[4];
                memcpy(axes, app_controls[slot] + 16, sizeof axes);
                bool motion = split_touch_word(app_controls[slot] + 128, 8) != 0;
                for (unsigned i = 0; i < 4; ++i)
                    if (axes[i] > 8192 || axes[i] < -8192) motion = true;
                ns1_input_publish(&guest->input, WG(app_controls[slot], 8), axes,
                                  (GET(app_controls[slot], 32) & ~NS1_SPLIT_PAD_ROUTE) |
                                  pad_frame[slot] | (motion ? NS1_SPLIT_PAD_MOTION : 0) |
                                  pad_generation | ((input_mask & pane) ? NS1_SPLIT_PAD_ACTIVE : 0));
                split_publish_nro_touch(guest, app_controls[slot] + 128);
                IzSplitNroAudio *output = &split->nro_audio[slot];
                const u32 audio_error = split_nro_audio_frame(output, guest->frames, slot + 1);
                if (audio_error) {
                    output->unavailable = true;
                    ns1_split_enable_audio(guest->frames, false);
                    if (iz_split_audio_source() == slot + 1) split_select_sound(IZ_SPLIT_SOUND_NONE);
                    iz2_split_trace("split-audio-failed", pair[slot].h.id, pane, audio_error, 0);
                }
                /* The preceding present_batch has drained the staging buffer. */
                const IzSplitFrame event = split_container_poll(&split_runtime, &split->container,
                    slot, now, (u64)c->tick_hz * SPLIT_FIRST_FRAME_SECONDS,
                    split->staging[slot].mapped, SPLIT_UNAVAILABLE);
                app_error = event.error;
                finished = event.finished;
                if (event.began)
                    iz2_split_trace("split-runtime-started", pair[slot].h.id, pane, 0, c->frames);
                if (event.uploaded) pending_uploads |= pane;
                if (event.first_frame)
                    iz2_split_trace("split-first-frame", pair[slot].h.id, pane, 0, c->frames);
                if (event.failure)
                    iz2_split_trace(event.failure, pair[slot].h.id, pane, app_error, c->frames);
                if (app_error && !startup_error) startup_error = app_error;
            } else {
                finished = GET(app_controls[slot], 1016) != 0;
                if ((pair[slot].h.flags & IZ_APP_NATIVE) && !finished)
                    app_error = split_frame(natives[slot]);
                finished = GET(app_controls[slot], 1016) != 0;
            }
            if (app_error || finished) {
                split_window_exit(&windows, pane);
                iz2_split_trace("split-app-exit", pair[slot].h.id, pane, app_error,
                                split->presented[SPLIT_BOTH]);
                fprintf(stderr, "IZ2S_SPLIT_EXIT slot=%u result=0x%08x\n",
                        slot, app_error);
            }
        }
        if (c->poisoned || stopping(c)) break;

        result = split_retire_windows(c, split, natives, &windows.retiring);
        if (result) break; /* Drain the sibling before leaving the session. */

        const IzSplitSoundSource sound = iz_split_audio_source();
        const IzSplitSoundSource remaining_sound = split_sound_after_exit(windows.visible, sound);
        if (remaining_sound != sound) split_select_sound(remaining_sound);
        /* Keep pumping applet events while both panes retire. Never time
         * out a healthy survivor just because its partner is slow to exit. */
        if (!windows.visible) {
            if (!windows.retiring) break;
            if (++closing_polls >= SPLIT_CLOSING_FRAMES) {
                result = SPLIT_STOP_TIMEOUT;
                iz2_split_trace("split-stop-timeout", "", windows.retiring, result, closing_polls);
                c->poisoned = 1;
                break;
            }
        }
        if (stopping(c)) break;
        if (windows.visible && windows.visible != routed_windows)
            layout = split_layout(&ui, windows.visible);
        const bool status_changed = windows.visible &&
            split_status_update(&split->compositor, windows.focus, iz_split_audio_source(),
                                &ui, windows.visible, &layout);
        /* IZA executes its render/compute work inside present_batch. NRO
         * produces frames independently, so an unchanged NRO view can wait. */
        const bool draw = windows.visible &&
            iz2_draw_at_rate(&redraw, WG(menu_controls, 0x700d70), c->tick_hz,
                          !(windows.visible & ~split->container.mask), false,
                          status_changed || (pending_uploads & windows.visible), 1);
        if (draw) {
            u64 uploads[2];
            unsigned upload_count = 0;
            for (unsigned slot = 0; slot < 2; slot++)
                if (pending_uploads & windows.visible & (1u << slot))
                    uploads[upload_count++] = split->uploads[slot].commands[0];
            result = present_at_mode(c, split->commands[windows.visible - 1].commands,
                                   normal_controls, 0, true, uploads, upload_count);
            if (result == VK_TIMEOUT || result == VK_NOT_READY) {
                if (++display_retries >= SPLIT_DISPLAY_RETRIES) {
                    iz2_split_trace("split-display-timeout", "", windows.visible, result, display_retries);
                    __atomic_store_n(&c->stop, 1, __ATOMIC_RELEASE);
                    break;
                }
                redraw = (Iz2MenuIdle){0};
                if (result == VK_NOT_READY) CALL(c, F_SLEEP, 16666667, 0, 0, 0, 0, 0, 0, 0);
                result = 0;
                continue;
            }
            if (split_display_lost(result)) {
                iz2_split_trace("split-display-lost", "", windows.visible, result,
                                split->presented[windows.visible]);
                __atomic_store_n(&c->stop, 1, __ATOMIC_RELEASE);
                result = 0;
                break;
            }
            if (result) {
                iz2_split_trace("split-present-failed", "", windows.visible, result,
                                split->presented[windows.visible]);
                c->poisoned = 1;
            } else {
                display_retries = 0;
                const unsigned submitted = pending_uploads & windows.visible;
                // Count successful guest uploads only. An overlay redraw or
                // a frame from the other pane cannot advance this clock.
                for (unsigned i = 0; i < 2; ++i)
                    if (submitted & split->container.seen & (1u << i))
                        pad_frame[i] = (pad_frame[i] + NS1_SPLIT_PAD_FRAME_STEP) & NS1_SPLIT_PAD_FRAME;
                pending_uploads = 0;
                u64 frames = ++split->presented[windows.visible];
                if (!split->nro_pair_reported && windows.visible == SPLIT_BOTH && split->container.mask &&
                    split->container.seen == split->container.mask) {
                    iz2_split_trace("split-nro-pair-live", "", windows.visible, 0, frames);
                    split->nro_pair_reported = true;
                } else if (split->nro_pair_reported && windows.visible == SPLIT_BOTH &&
                           split->container.mask == SPLIT_BOTH) {
                    // Require a fresh upload after both panes were presented.
                    // Idle redraws, seeded textures and failed presents do not
                    // count. Emit once per pane, even for a static menu.
                    unsigned fresh = submitted & ~split->progress_reported;
                    for (unsigned slot = 0; slot < 2; ++slot) {
                        const unsigned pane = 1u << slot;
                        if (!(fresh & pane)) continue;
                        iz2_split_trace("split-nro-refresh", pair[slot].h.id, pane, 0, frames);
                        split->progress_reported |= pane;
                    }
                }
                if (frames == 1 || (windows.visible == SPLIT_BOTH && frames == SPLIT_STEADY_FRAMES))
                    iz2_split_trace("split-present", "", windows.visible, 0, frames);
            }
        } else {
            CALL(c, F_SLEEP, IZ2_MENU_IDLE_POLL_NS, 0, 0, 0, 0, 0, 0, 0);
        }
        c->frames++;
    }

    if (c->poisoned) {
        split_request_stops(split, SPLIT_BOTH);
        iz2_split_trace("split-abandon", "", windows.visible, result ? result : SPLIT_UNAVAILABLE,
                        split->presented[SPLIT_BOTH]);
        return result ? result : SPLIT_UNAVAILABLE;
    }
    split_input_set_focus(&split->input, 0);
    if (stopping(c))
        iz2_split_trace("split-shutdown", "", windows.visible | windows.retiring, 0,
                        split->presented[SPLIT_BOTH]);
    /* Stop both while their control and GPU buffers are still live. */
    split_request_stops(split, windows.visible | windows.retiring);
    u32 stop_error = split_drain(c, split, natives, windows.visible | windows.retiring);
    if (!stop_error) stop_error = iz_split_audio_end();
    if (!stop_error && c->platform_restore_hid)
        stop_error = c->platform_restore_hid();
    if (stop_error) {
        c->poisoned = 1;
        iz2_split_trace("split-cleanup-failed", "", windows.visible, stop_error,
                        split->presented[SPLIT_BOTH]);
        return stop_error;
    }
    split_compositor_destroy((VkDevice)(uintptr_t)c->device, &split->compositor);
    const u64 both_frames = split->presented[SPLIT_BOTH];
    split_input = NULL;
    free(split);
    c->active = 0;
    c->checkpoint_time_bias = 0;
    if (!result) result = startup_error;
    iz2_split_trace("split-return", "", 0, result, both_frames);
    fprintf(stderr, "IZ2S_SPLIT_RETURN result=0x%08x\n", result);
    return result;
}
