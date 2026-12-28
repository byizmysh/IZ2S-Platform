#include "split-files-switch.h"
#include "split-files.h"
#include "split_host_services.h"
#include "split_vulkan_host.h"

#include <switch.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "apps.h"

#define SPLIT_STORAGE_ROOT "sdmc:/iz2s/split-data"
enum { STORAGE_UNAVAILABLE = 0xe974, FILE_STACK_BYTES = 65536, FILE_PRIORITY = 0x2c };
_Static_assert(sizeof(Thread) <= 4096 && _Alignof(Thread) <= 64, "Split runtime thread storage");

static int host_allocate(void **output, uint64_t alignment, uint64_t bytes)
{
    return posix_memalign(output, alignment, bytes);
}

static int host_thread_create(void *thread, void (*entry)(void *), void *arg, void *stack,
                              uint64_t bytes, int priority, int core)
{
    return threadCreate(thread, entry, arg, stack, bytes, priority, core);
}

static int host_thread_start(void *thread) { return threadStart(thread); }
static int host_thread_wait(void *thread) { return threadWaitForExit(thread); }
static int host_thread_destroy(void *thread) { return threadClose(thread); }
static void *host_thread_current(void) { return threadGetSelf(); }
static int host_thread_core(void) { return svcGetCurrentProcessorNumber(); }

static int host_thread_priority(void *thread)
{
    (void)thread;
    s32 priority = FILE_PRIORITY;
    if (R_FAILED(svcGetThreadPriority(&priority, CUR_THREAD_HANDLE))) return FILE_PRIORITY;
    return priority;
}

static uint64_t host_thread_mask(void)
{
    s32 preferred;
    u64 mask;
    if (R_SUCCEEDED(svcGetThreadCoreMask(&preferred, &mask, CUR_THREAD_HANDLE)) && mask) return mask;
    const unsigned core = svcGetCurrentProcessorNumber();
    return core < 64 ? UINT64_C(1) << core : 0;
}

static const Ns1SplitHostServices host_services = {
    .magic = NS1_SPLIT_HOST_MAGIC, .version = NS1_SPLIT_HOST_VERSION, .bytes = sizeof(Ns1SplitHostServices),
    .allocate = host_allocate, .release = free,
    .thread_create = host_thread_create, .thread_start = host_thread_start,
    .thread_wait = host_thread_wait, .thread_destroy = host_thread_destroy,
    .thread_current = host_thread_current, .thread_priority = host_thread_priority,
    .thread_core = host_thread_core, .thread_mask = host_thread_mask,
    .vulkan_resolver = (uintptr_t)vkGetInstanceProcAddr,
};

typedef struct {
    IzSplitFiles *files;
    Thread worker;
    UEvent request;
    uint32_t stop, done, checked, error;
    uint8_t header[sizeof(((IzOunceLaunch *)0)->header)];
    size_t header_bytes;
    bool started;
} SplitStorage;

static bool directory(const char *path)
{
    struct stat st;
    if (lstat(path, &st)) {
        if (errno != ENOENT || (mkdir(path, 0700) && errno != EEXIST) || lstat(path, &st))
            return false;
    }
    return S_ISDIR(st.st_mode);
}

static void signal_request(void *event) { ueventSignal(event); }

static void file_worker(void *arg)
{
    SplitStorage *storage = arg;
    /* Use the existing storage worker. No guest can request files until
     * the launcher has observed successful checks for both panes. */
    storage->error = iz_split_files_check_cancelable(storage->files, storage->header,
                                                     storage->header_bytes, &storage->stop);
    __atomic_store_n(&storage->checked, 1, __ATOMIC_RELEASE);
    while (!storage->error && !__atomic_load_n(&storage->stop, __ATOMIC_ACQUIRE)) {
        waitSingle(waiterForUEvent(&storage->request), UINT64_MAX);
        if (!__atomic_load_n(&storage->stop, __ATOMIC_ACQUIRE))
            iz_split_files_serve(storage->files);
    }
    __atomic_store_n(&storage->done, 1, __ATOMIC_RELEASE);
}

uint32_t iz_split_files_switch_mount(uint32_t token, Ns1SplitMailbox *frames, void **ticket)
{
    IzOunceLaunch app;
    Result result = iz_ounce_apps_prepare(token, &app);
    if (R_FAILED(result)) return result;
    if (!ns1_split_vulkan_available(vkGetInstanceProcAddr)) return STORAGE_UNAVAILABLE;
    if (strncmp(app.path, "sdmc:/", 6) || !directory(SPLIT_STORAGE_ROOT)) return STORAGE_UNAVAILABLE;

    /* Catalog tokens can change after a rescan. The SD path keeps storage stable. */
    uint8_t hash[SHA256_HASH_SIZE];
    sha256CalculateHash(hash, app.path, strlen(app.path));
    static const char hex[] = "0123456789abcdef";
    char root[sizeof SPLIT_STORAGE_ROOT + 1 + 2 * SHA256_HASH_SIZE] = SPLIT_STORAGE_ROOT "/";
    for (unsigned i = 0; i < sizeof hash; i++) {
        root[sizeof SPLIT_STORAGE_ROOT + 2 * i] = hex[hash[i] >> 4];
        root[sizeof SPLIT_STORAGE_ROOT + 2 * i + 1] = hex[hash[i] & 15];
    }
    if (!directory(root)) return STORAGE_UNAVAILABLE;
    SplitStorage *storage = calloc(1, sizeof *storage);
    if (!storage) return STORAGE_UNAVAILABLE;
    storage->files = iz_split_files_create(root, app.path);
    if (!storage->files || app.header_bytes > sizeof storage->header) {
        iz_split_files_destroy(storage->files);
        free(storage);
        return STORAGE_UNAVAILABLE;
    }
    storage->header_bytes = app.header_bytes;
    memcpy(storage->header, app.header, app.header_bytes);
    ueventCreate(&storage->request, true);
    Ns1SplitFileMailbox *mailbox = iz_split_files_mailbox(storage->files);
    mailbox->request_wake = (uintptr_t)signal_request;
    mailbox->request_event = (uintptr_t)&storage->request;
    result = threadCreate(&storage->worker, file_worker, storage, NULL, FILE_STACK_BYTES, FILE_PRIORITY, -2);
    if (R_FAILED(result)) {
        iz_split_files_destroy(storage->files);
        free(storage);
        return result;
    }
    *ticket = storage;
    result = threadStart(&storage->worker);
    if (R_FAILED(result)) return result;
    storage->started = true;
    frames->file_mailbox = (uintptr_t)mailbox;
    frames->host_services = (uintptr_t)&host_services;
    return 0;
}

uint32_t iz_split_files_switch_check(void *ticket, bool *ready)
{
    SplitStorage *storage = ticket;
    *ready = __atomic_load_n(&storage->checked, __ATOMIC_ACQUIRE) != 0;
    return *ready ? storage->error : 0;
}

uint32_t iz_split_files_switch_unmount(void *ticket, bool *finished)
{
    SplitStorage *storage = ticket;
    *finished = false;
    if (storage->started) {
        if (!__atomic_exchange_n(&storage->stop, 1, __ATOMIC_ACQ_REL))
            ueventSignal(&storage->request);
        if (!__atomic_load_n(&storage->done, __ATOMIC_ACQUIRE)) return 0;
        Result result = threadWaitForExit(&storage->worker);
        if (R_FAILED(result)) return result;
        storage->started = false;
    }
    Result result = threadClose(&storage->worker);
    if (R_FAILED(result)) return result;
    iz_split_files_destroy(storage->files);
    free(storage);
    *finished = true;
    return 0;
}
