/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NS1_SPLIT_FILE_MAILBOX_H
#define NS1_SPLIT_FILE_MAILBOX_H

#include <stdint.h>

#define NS1_FILE_MAGIC UINT32_C(0x3146534e)
#define NS1_FILE_VERSION 2u
#define NS1_FILE_PATH_BYTES 1024u
#define NS1_FILE_DATA_BYTES (256u * 1024u)

/* Operations use the same payloads as the portable runtime's file protocol. */
enum {
    NS1_FILE_HELLO = 1, NS1_FILE_OPEN, NS1_FILE_CLOSE, NS1_FILE_READ, NS1_FILE_WRITE,
    NS1_FILE_STAT, NS1_FILE_FSTAT, NS1_FILE_LIST, NS1_FILE_LOG, NS1_FILE_MKDIR,
    NS1_FILE_UNLINK, NS1_FILE_RENAME, NS1_FILE_TRUNCATE, NS1_FILE_CHDIR,
    NS1_FILE_CHMOD, NS1_FILE_FCHMOD, NS1_FILE_SYNC,
};
enum { NS1_FILE_IDLE, NS1_FILE_REQUESTED, NS1_FILE_WORKING, NS1_FILE_REPLIED };

typedef struct {
    uint32_t magic, version, bytes, state;
    uint32_t operation, argument_bytes, input_bytes, output_capacity;
    int32_t status;
    uint32_t output_bytes;
    uint8_t arguments[NS1_FILE_PATH_BYTES];
    uint8_t data[NS1_FILE_DATA_BYTES];
    /* Launcher-owned wake function and event, shared with the trusted runtime. */
    uint64_t request_wake, request_event;
} Ns1SplitFileMailbox;

static inline int ns1_file_valid(const Ns1SplitFileMailbox *mailbox)
{
    return mailbox && (uintptr_t)mailbox % 8 == 0 && mailbox->magic == NS1_FILE_MAGIC &&
           mailbox->version == NS1_FILE_VERSION && mailbox->bytes == sizeof *mailbox &&
           !!mailbox->request_wake == !!mailbox->request_event;
}

static inline uint32_t ns1_file_state(const Ns1SplitFileMailbox *mailbox)
{
    return __atomic_load_n(&mailbox->state, __ATOMIC_ACQUIRE);
}

static inline void ns1_file_set_state(Ns1SplitFileMailbox *mailbox, uint32_t state)
{
    __atomic_store_n(&mailbox->state, state, __ATOMIC_RELEASE);
}

static inline void ns1_file_submit(Ns1SplitFileMailbox *mailbox)
{
    ns1_file_set_state(mailbox, NS1_FILE_REQUESTED);
    if (mailbox->request_wake) {
        void (*wake)(void *) = (void (*)(void *))(uintptr_t)mailbox->request_wake;
        wake((void *)(uintptr_t)mailbox->request_event);
    }
}

#endif
