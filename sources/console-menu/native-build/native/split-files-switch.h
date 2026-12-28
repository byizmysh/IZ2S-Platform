#ifndef IZ_SPLIT_FILES_SWITCH_H
#define IZ_SPLIT_FILES_SWITCH_H

#include <stdbool.h>
#include "split_runtime_mailbox.h"

uint32_t iz_split_files_switch_mount(uint32_t token, Ns1SplitMailbox *frames, void **storage);
uint32_t iz_split_files_switch_check(void *storage, bool *ready);
uint32_t iz_split_files_switch_unmount(void *storage, bool *finished);

#endif
