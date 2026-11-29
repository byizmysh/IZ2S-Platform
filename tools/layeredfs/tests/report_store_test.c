// SPDX-License-Identifier: GPL-2.0-or-later
#include <assert.h>
#include <stdbool.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

// Model Switch RenameFile: an existing destination returns EEXIST.
// Values identify complete snapshots; these tests never access a real file.
static int files[3], fail_stat, fail_rename, fail_remove, directory;
static unsigned checks;
static int index_of(const char *name) {
    if (!strcmp(name, "tmp")) return 0;
    if (!strcmp(name, "dest")) return 1;
    assert(!strcmp(name, "previous")); return 2;
}
static int mock_stat(const char *name, struct stat *s) {
    const int i = index_of(name);
    if (fail_stat == i) {errno = EIO; return -1;}
    if (!files[i]) {errno = ENOENT; return -1;}
    memset(s, 0, sizeof(*s)); s->st_mode = directory == i ? S_IFDIR : S_IFREG;
    return 0;
}
static int mock_remove(const char *name) {
    const int i = index_of(name);
    if (fail_remove == i) {errno = EACCES; return -1;}
    if (!files[i]) {errno = ENOENT; return -1;}
    files[i] = 0; return 0;
}
static int mock_rename(const char *from, const char *to) {
    const int a = index_of(from), b = index_of(to);
    if (fail_rename & (1 << a)) {errno = EIO; return -1;}
    if (!files[a]) {errno = ENOENT; return -1;}
    if (files[b]) {errno = EEXIST; return -1;}
    files[b] = files[a]; files[a] = 0; return 0;
}
#define stat(...) mock_stat(__VA_ARGS__)
#define rename mock_rename
#define remove mock_remove
#include "../probe/report-store.h"
#undef stat
#undef rename
#undef remove

static void reset(void) {
    files[0] = 2; files[1] = 1; files[2] = 0;
    fail_stat = fail_remove = directory = -1; fail_rename = 0;
}
static IzReportSaveResult publish(void) {
    checks++; return izReportPublish("tmp", "dest", "previous");
}
int main(void) {
    reset(); assert(mock_rename("tmp", "dest") == -1 && errno == EEXIST);
    assert(files[0] == 2 && files[1] == 1); // old direct rename cannot refresh
    reset(); files[1] = 0; assert(publish().ok && files[1] == 2 && !files[0]);
    reset(); assert(publish().ok && files[1] == 2 && files[2] == 1 && !files[0]);
    files[0] = 3; assert(publish().ok && files[1] == 3 && files[2] == 2);
    reset(); fail_stat = 1; assert(!publish().ok && files[1] == 1);
    reset(); fail_stat = 2; assert(!publish().ok && files[1] == 1);
    reset(); files[2] = 3; fail_remove = 2;
    assert(!publish().ok && files[1] == 1 && files[2] == 3);
    reset(); fail_rename = 1 << 1;
    assert(!publish().ok && files[1] == 1 && !files[2]);
    reset(); fail_rename = 1 << 0;
    IzReportSaveResult r = publish();
    assert(!r.ok && r.error == EIO && !r.restore_error && files[1] == 1 && !files[2]);
    reset(); fail_rename = (1 << 0) | (1 << 2); r = publish();
    assert(!r.ok && r.error == EIO && r.restore_error == EIO && files[2] == 1 && !files[1]);
    reset(); directory = 1; assert(!publish().ok && files[1] == 1);
    reset(); files[2] = 3; directory = 2;
    assert(!publish().ok && files[1] == 1 && files[2] == 3);
    reset(); files[1] = 0; files[2] = 1;
    assert(publish().ok && files[1] == 2 && files[2] == 1); // interrupted previous publish
    printf("report publication: %u scenarios passed, including repeated save and rollback\n", checks);
}
