#ifndef IZ_SPLIT_FILES_H
#define IZ_SPLIT_FILES_H

#include <stdbool.h>
#include <stddef.h>
#include "split_file_mailbox.h"

#define IZ_SPLIT_NRO_PATH "/app.nro"
#define IZ_SPLIT_NRO_WORK "/work"

typedef struct IzSplitFiles IzSplitFiles;

/* The caller supplies an existing trusted work root and a catalog-verified path. */
IzSplitFiles *iz_split_files_create(const char *work_root, const char *nro);
uint32_t iz_split_files_check_cancelable(IzSplitFiles *, const void *, size_t, const uint32_t *);
uint32_t iz_split_files_check_nro(IzSplitFiles *files, const void *header, size_t bytes);
bool iz_split_files_matches(IzSplitFiles *files, const void *header, size_t bytes);
Ns1SplitFileMailbox *iz_split_files_mailbox(IzSplitFiles *files);
/* Serve a request on the launcher-owned filesystem worker, never the frame thread. */
bool iz_split_files_serve(IzSplitFiles *files);
/* After the guest and the filesystem worker have both joined. */
void iz_split_files_destroy(IzSplitFiles *files);

#endif
