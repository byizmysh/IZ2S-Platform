#ifndef NS1_PORTABLE_RUNTIME_EXIT_H
#define NS1_PORTABLE_RUNTIME_EXIT_H
#include <stdint.h>
enum {
 NS1_EXIT_CLEANING = 1,
 NS1_EXIT_MAIN_CLOSED = 2,
 NS1_EXIT_STARTUP_CLOSED = 3,
};
typedef struct {
 uint32_t version,bytes;
 uint64_t entered,cleanup_stage,live_threads,memory_release_returned,result;
} Ns1PortableRuntimeExit;
#if defined(__cplusplus)
static_assert(sizeof(Ns1PortableRuntimeExit)==48);
extern "C" {
#else
_Static_assert(sizeof(Ns1PortableRuntimeExit)==48,"Native runtime exit metadata");
#endif
extern Ns1PortableRuntimeExit ns1_portable_runtime_exit;
extern uint64_t ns1_portable_main_returned;
extern uint64_t ns1_portable_gpu_cleanup_error;
void ns1_portable_gpu_cleanup_result(uint32_t result);
int ns1_portable_stop_requested(void);
#if defined(__cplusplus)
}
#endif
/* MAIN_CLOSED is published after the normal shutdown path.
 * STARTUP_CLOSED is published only before entering libc or starting any guest
 * user. It proves that every acquired startup resource was rolled back.
 * memory_release_returned=1 confirms that no allocator resources remain.
 * These are evidence only after the actual outer worker has joined.
 * The controller separately checks nested worker/device/GPU cleanup. */
#endif
