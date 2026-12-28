/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NS1_SPLIT_HOST_SERVICES_H
#define NS1_SPLIT_HOST_SERVICES_H

#include <stdint.h>

#define NS1_SPLIT_HOST_MAGIC UINT32_C(0x3148534e)
#define NS1_SPLIT_HOST_VERSION 2u

/* Borrowed from the launcher for the whole worker lifetime. These functions
 * run with the launcher platform's native services and are never given to the
 * emulated NRO. Thread storage and the supplied stack stay live until join.
 * A failed start leaves the thread unstarted. Failed wait/close calls leave
 * it owned by the caller and prohibit releasing the thread storage. */
typedef struct {
    uint32_t magic, version, bytes, reserved;
    int (*allocate)(void **address, uint64_t alignment, uint64_t bytes);
    void (*release)(void *address);
    int (*thread_create)(void *thread, void (*entry)(void *), void *arg, void *stack,
                         uint64_t stack_bytes, int priority, int core);
    int (*thread_start)(void *thread);
    int (*thread_wait)(void *thread);
    int (*thread_destroy)(void *thread);
    void *(*thread_current)(void);
    int (*thread_priority)(void *thread);
    int (*thread_core)(void);
    uint64_t (*thread_mask)(void);
    uint64_t vulkan_resolver;
} Ns1SplitHostServices;

static inline int ns1_split_host_valid(const Ns1SplitHostServices *host)
{
    return host && (uintptr_t)host % 8 == 0 && host->magic == NS1_SPLIT_HOST_MAGIC &&
           host->version == NS1_SPLIT_HOST_VERSION && host->bytes == sizeof *host && !host->reserved &&
           host->allocate && host->release && host->thread_create && host->thread_start &&
           host->thread_wait && host->thread_destroy && host->thread_current &&
           host->thread_priority && host->thread_core && host->thread_mask;
}

#endif
