// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdbool.h>
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>

typedef struct {
    bool ok;
    const char *stage;
    int error;
    int restore_error;
} IzReportSaveResult;

static inline IzReportSaveResult izReportError(const char *stage, int error) {
    return (IzReportSaveResult){false, stage, error, 0};
}

// Switch's fsdev rename calls FS RenameFile, which does not replace an
// existing destination. Publish only to a vacant name; retain the previous
// complete snapshot until the new one is in place. The two renames are not
// an atomic replacement: after interruption the old snapshot can be .previous.
static inline IzReportSaveResult izReportPublish(const char *temporary,
                                                 const char *destination,
                                                 const char *previous) {
    struct stat info;
    if (stat(destination, &info) != 0) {
        if (errno != ENOENT) return izReportError("stat report", errno);
        if (rename(temporary, destination) != 0)
            return izReportError("publish first report", errno);
        return (IzReportSaveResult){.ok = true};
    }
    if (!S_ISREG(info.st_mode)) return izReportError("report is not a file", EINVAL);
    if (stat(previous, &info) == 0) {
        if (!S_ISREG(info.st_mode)) return izReportError("backup is not a file", EINVAL);
        if (remove(previous) != 0) return izReportError("remove old backup", errno);
    } else if (errno != ENOENT) {
        return izReportError("stat backup", errno);
    }
    if (rename(destination, previous) != 0)
        return izReportError("keep previous report", errno);
    if (rename(temporary, destination) != 0) {
        IzReportSaveResult result = izReportError("publish replacement", errno);
        if (rename(previous, destination) != 0) result.restore_error = errno;
        return result;
    }
    return (IzReportSaveResult){.ok = true};
}
