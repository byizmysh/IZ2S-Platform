#include "split-engine-switch.h"
#include "split-receipt.h"
#include "split-files.h"
#include "split_host_services.h"
#include "split-runtime-host.h"
#include "launch_args.h"
#include "runtime_exit.h"
#include "../relocatable/loader.h"
#include "split-engine-prepare.h"

#include <vulkan/vulkan.h>
#include "hbx_vk.h"
#include <switch.h>
#include <stdio.h>
#include <sys/stat.h>

/* The private RAM filesystem has its own module namespace. */
#define ENGINE_PATH IZ_SD_ROOT "/split-runtime.izdata"
#define ENGINE_SD "sdmc:/iz2s/assets/split-runtime.izdata"
enum {
    ENGINE_UNAVAILABLE = 0xe980, ENGINE_INVALID = 0xe981, ENGINE_RETAINED = 0xe982,
    ENGINE_CHUNK = 65536, ENGINE_READ_BATCH = 4 * ENGINE_CHUNK, ENGINE_MAP_BUDGET = 12,
    ENGINE_PLACEMENT_BUDGET = 48, ENGINE_WORKER_PRIORITY = 0x2c, ENGINE_WORKER_STACK = 512 * 1024,
};

typedef struct {
    IzContext *launcher;
    IzContext image_context;
    /* The verified bytes are shared read-only. Only the menu thread
     * advances preparation and releases the two reader references. */
    const void *preparing;
    IzRamFile *snapshot;
    FILE *stream;
    Sha256Context digest;
    size_t loaded, bytes;
    uint32_t load_error;
    unsigned tickets, readers;
    bool verified;
} SplitEngineHost;

typedef struct {
    /* One mutable file table and scratch area per pane, like an IZA
     * session. The table must stay alive until the SDK closes the image. */
    IzFs files;
    uint8_t scratch[ENGINE_CHUNK];
    IzImage image;
    struct hbx_ctx context;
    struct hbx_vk_dispatch dispatch;
    Ns1PortableLaunchArgs args;
    Ns1SplitMailbox *frames;
    Thread thread;
    uint32_t done;
    int result;
    IzSplitPreparation preparation;
    size_t verified_bytes;
    unsigned pane;
    bool reading, created, started, joined, finished;
} SplitEngineWorker;

static SplitEngineHost host;
extern void iz2_split_trace(const char *phase, const char *app, unsigned panes,
                            u32 result, u64 frames);
extern bool iz_ounce_set_split_runtime(const IzSplitRuntimeProvider *provider);

static bool engine_file(const struct stat *info)
{
    return S_ISREG(info->st_mode) && (info->st_size == IZ_SPLIT_ENGINE_BYTES ||
                                     info->st_size == IZ_SPLIT_V51_BYTES ||
                                     info->st_size == IZ_SPLIT_DISPLAY_BYTES);
}

static bool engine_supports(void *context, uint32_t token)
{
    SplitEngineHost *engine = context;
    struct stat info;
    return token && !engine->image_context.poisoned &&
           !stat(ENGINE_SD, &info) && engine_file(&info);
}

static uint32_t engine_read(SplitEngineHost *engine)
{
    if (!engine->snapshot) {
        struct stat info;
        engine->stream = fopen(ENGINE_SD, "rb");
        if (!engine->stream || fstat(fileno(engine->stream), &info) || !engine_file(&info))
            return ENGINE_UNAVAILABLE;
        engine->bytes = (size_t)info.st_size;
        IzRamFile *snapshot = malloc(sizeof *snapshot + engine->bytes);
        if (!snapshot) return ENGINE_UNAVAILABLE;
        /* The payload is filled by fread and stays private until verified. */
        *snapshot = (IzRamFile){
            .path = ENGINE_PATH,
            .address = (uintptr_t)(snapshot + 1),
            .bytes = engine->bytes,
        };
        engine->snapshot = snapshot;
        sha256ContextCreate(&engine->digest);
    }
    size_t bytes = engine->bytes - engine->loaded;
    if (bytes > ENGINE_READ_BATCH) bytes = ENGINE_READ_BATCH;
    uint8_t *output = (uint8_t *)(uintptr_t)engine->snapshot->address + engine->loaded;
    if (fread(output, 1, bytes, engine->stream) != bytes) return ENGINE_INVALID;
    sha256ContextUpdate(&engine->digest, output, bytes);
    engine->loaded += bytes;
    if (engine->loaded != engine->bytes) return 0;

    uint8_t digest[32];
    sha256ContextGetHash(&engine->digest, digest);
    const unsigned char *expected = engine->bytes == IZ_SPLIT_DISPLAY_BYTES ?
        iz_split_display_sha256 : engine->bytes == IZ_SPLIT_V51_BYTES ?
        iz_split_v51_sha256 : iz_split_engine_sha256;
    if (memcmp(digest, expected, sizeof digest) ||
        fgetc(engine->stream) != EOF || ferror(engine->stream)) return ENGINE_INVALID;
    int closed = fclose(engine->stream);
    engine->stream = NULL;
    if (closed) return ENGINE_INVALID;
    engine->image_context.ram_base = engine->image_context.ram_files = (uintptr_t)engine->snapshot;
    engine->image_context.ram_bytes = sizeof *engine->snapshot + engine->bytes;
    engine->image_context.ram_file_count = 1;
    engine->verified = true;
    return 0;
}

static void engine_release_input(SplitEngineHost *engine, SplitEngineWorker *worker)
{
    if (!worker->reading) return;
    if (engine->preparing == worker) engine->preparing = NULL;
    worker->reading = false;
    if (--engine->readers) return;
    if (engine->stream) fclose(engine->stream);
    engine->stream = NULL;
    free(engine->snapshot);
    engine->snapshot = NULL;
    engine->verified = false;
    engine->loaded = engine->bytes = 0;
    engine->image_context.ram_base = engine->image_context.ram_files = 0;
    engine->image_context.ram_bytes = engine->image_context.ram_file_count = 0;
}

static void engine_entry(void *argument)
{
    SplitEngineWorker *worker = argument;
    armICacheInvalidate((void *)(uintptr_t)worker->context.code_base, worker->context.code_size);
    hbx_app_entry entry = (hbx_app_entry)(uintptr_t)worker->image.entry;
    worker->result = entry(&worker->context);
    __atomic_store_n(&worker->done, 1, __ATOMIC_RELEASE);
}

static uint32_t engine_run(SplitEngineWorker *worker)
{
    const IzImage *image = &worker->image;
    const size_t bytes = image->header.memory_bytes[1];
    SplitReceiptLayout layout;
    if (!image->ready || image->entry != image->destination ||
        !split_receipt_layout(worker->verified_bytes, bytes, &layout)) return ENGINE_INVALID;

    worker->context.code_base = image->destination;
    worker->context.code_size = image->header.memory_bytes[0];
    worker->context.data_base = image->data;
    worker->context.data_size = bytes;
    uint32_t result = threadCreate(&worker->thread, engine_entry, worker, NULL,
                                   ENGINE_WORKER_STACK, ENGINE_WORKER_PRIORITY, -2);
    if (result) return result;
    worker->created = true;
    result = threadStart(&worker->thread);
    worker->started = !result;
    return result;
}

static uint32_t engine_start(void *context, uint32_t token, Ns1SplitMailbox *frames,
                             Ns1NativeInputMailbox *input, void **ticket)
{
    SplitEngineHost *engine = context;
    const Ns1SplitHostServices *services = (const void *)(uintptr_t)frames->host_services;
    if (!token || !frames->file_mailbox || !ns1_split_host_valid(services) ||
        !services->vulkan_resolver || engine->tickets >= 2)
        return ENGINE_UNAVAILABLE;
    SplitEngineWorker *worker = calloc(1, sizeof *worker);
    if (!worker) return ENGINE_UNAVAILABLE;
    worker->files.c = &engine->image_context;
    worker->files.buffer = worker->scratch;
    static const char *const args[] = { "iz2s-split", IZ_SPLIT_NRO_PATH, IZ_SPLIT_NRO_WORK };
    worker->args = (Ns1PortableLaunchArgs){
        .magic = NS1_PORTABLE_ARGS_MAGIC, .version = 1, .bytes = sizeof worker->args, .argc = 3,
    };
    for (unsigned i = 0, offset = 0; i < 3; i++) {
        const size_t size = strlen(args[i]);
        worker->args.offsets[i] = offset;
        worker->args.lengths[i] = size;
        memcpy(worker->args.text + offset, args[i], size + 1);
        offset += size + 1;
    }
    IzContext *launcher = engine->launcher;
    worker->dispatch = (struct hbx_vk_dispatch){
        .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
        .vkGetPhysicalDeviceMemoryProperties = vkGetPhysicalDeviceMemoryProperties,
        .vkAllocateMemory = vkAllocateMemory, .vkFreeMemory = vkFreeMemory,
        .vkMapMemory = vkMapMemory, .vkUnmapMemory = vkUnmapMemory,
    };
    worker->context = (struct hbx_ctx){
        .magic = HBX_ABI_MAGIC, .abi_version = HBX_ABI_VERSION, .size = sizeof worker->context,
        .tick_hz = launcher->tick_hz,
        .gpu = {
            .instance = launcher->graphics_instance, .physical = launcher->graphics_physical,
            .device = launcher->device, .dispatch = (uintptr_t)&worker->dispatch,
        },
        .args = {
            (uintptr_t)&worker->args, sizeof worker->args, 0, 0,
            (uintptr_t)input, sizeof *input, (uintptr_t)frames, sizeof *frames,
        },
    };
    worker->frames = frames;
    worker->reading = true;
    worker->pane = 1u << engine->tickets;
    ++engine->tickets;
    ++engine->readers;
    *ticket = worker;
    return 0;
}

static uint32_t engine_poll(void *context, void *ticket, bool *finished)
{
    SplitEngineHost *engine = context;
    SplitEngineWorker *worker = ticket;
    if (worker->started) {
        *finished = __atomic_load_n(&worker->done, __ATOMIC_ACQUIRE) != 0;
        /* Report an early runtime exit even if the guest never published a
         * terminal phase. Poll must still succeed so join can run. */
        if (*finished && worker->result && !ns1_split_stop_requested(worker->frames))
            ns1_split_set_phase(worker->frames, NS1_SPLIT_FAILED, (uint32_t)worker->result);
        return 0;
    }
    *finished = false;
    if (worker->finished || ns1_split_stop_requested(worker->frames)) {
        *finished = worker->finished = true;
        return 0;
    }
    uint32_t result = 0;
    if (worker->reading) {
        if (!engine->verified && !engine->load_error) engine->load_error = engine_read(engine);
        result = engine->load_error;
        if (!result && !engine->verified) return 0;
        if (!result) {
            /* Finish preparing one window before starting the other.
             * Never wait here: input and cancellation still run each tick. */
            if (engine->preparing && engine->preparing != worker) return 0;
            engine->preparing = worker;
            worker->verified_bytes = engine->bytes;
            bool complete = false;
            const uint32_t budget = worker->preparation.open ?
                ENGINE_MAP_BUDGET : ENGINE_PLACEMENT_BUDGET;
            result = split_prepare_image(&worker->preparation, &worker->files,
                                         &worker->image, ENGINE_PATH,
                                         budget, &complete);
            if (!result && !complete) {
                if (!worker->preparation.open) {
                    /* Let the other pane make progress between reservations. */
                    engine->preparing = NULL;
                    if (worker->preparation.attempts == 1)
                        iz2_split_trace("split-retry-placement", "", worker->pane,
                                        IZ_SPLIT_OUT_OF_REACH, 1);
                }
                return 0;
            }
            iz2_split_trace("split-placement", "", worker->pane, result,
                            worker->preparation.attempts);
        }
        if (worker->image.pending) return result ? result : ENGINE_RETAINED;
        if (worker->image.file) return ENGINE_RETAINED;
        engine_release_input(engine, worker);
    }
    /* Both NROs have passed validation. A prepared worker uses its own
     * instance and can run while the peer finishes consuming the snapshot. */
    if (!result) result = engine_run(worker);
    if (result) {
        /* Startup can fail before the guest owns a thread. Preserve that
         * reason separately from join: stop must still release its ticket. */
        ns1_split_set_phase(worker->frames, NS1_SPLIT_FAILED, result);
        worker->result = (int)result;
        *finished = worker->finished = true;
    }
    return 0;
}

static bool engine_cleanup_complete(const SplitEngineWorker *worker)
{
    const uint8_t *data = (const void *)(uintptr_t)worker->image.data;
    return split_receipt_complete(worker->verified_bytes, data,
                                  worker->image.header.memory_bytes[1], worker->result);
}

static uint32_t engine_join(void *context, void *ticket, uint32_t *exit_code)
{
    SplitEngineHost *engine = context;
    SplitEngineWorker *worker = ticket;
    if (worker->image.pending) return ENGINE_RETAINED;
    if (worker->started && !worker->joined) {
        if (!__atomic_load_n(&worker->done, __ATOMIC_ACQUIRE)) return IZ_NATIVE_STOP_PENDING;
        uint32_t result = threadWaitForExit(&worker->thread);
        if (result) return result;
        worker->joined = true;
    }
    if (worker->created) {
        if (worker->started && !engine_cleanup_complete(worker)) return ENGINE_RETAINED;
        uint32_t result = threadClose(&worker->thread);
        if (result) return result;
        worker->created = false;
    }
    if (worker->preparation.open) {
        uint32_t result = iz_image_close_begin(&worker->image, 0);
        uint32_t done = 0;
        if (!result) result = iz_image_step(&worker->image, ENGINE_MAP_BUDGET, &done);
        if (result) return result;
        if (!done) return IZ_NATIVE_STOP_PENDING;
    }
    engine_release_input(engine, worker);
    *exit_code = (uint32_t)worker->result;
    free(worker);
    if (!--engine->tickets) engine->load_error = 0;
    return 0;
}

bool iz_split_bind_engine(IzContext *launcher)
{
    if (host.tickets) return false;
    if (!launcher->platform_reserve || !launcher->platform_publish || !launcher->platform_unmap ||
        !launcher->functions[F_ALLOCATE] || !launcher->functions[F_FREE] || !launcher->tick_hz)
        return iz_ounce_set_split_runtime(NULL);
    /* Admit only SDK-backed mappings and the verified, read-only RAM file. */
    host = (SplitEngineHost){ .launcher = launcher };
    host.image_context.ram_only = 1;
    host.image_context.platform_reserve = launcher->platform_reserve;
    host.image_context.platform_publish = launcher->platform_publish;
    host.image_context.platform_unmap = launcher->platform_unmap;
    host.image_context.functions[F_ALLOCATE] = launcher->functions[F_ALLOCATE];
    host.image_context.functions[F_FREE] = launcher->functions[F_FREE];
    const IzSplitRuntimeProvider provider = {
        .context = &host, .supports = engine_supports, .start = engine_start,
        .poll = engine_poll, .join = engine_join,
    };
    return iz_ounce_set_split_runtime(&provider);
}
