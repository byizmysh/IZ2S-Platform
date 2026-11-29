// SPDX-License-Identifier: GPL-2.0-or-later
#include <switch.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "status.h"

static bool write_report(const IzLayeredFsSnapshot *s) {
    const char *tmp = "sdmc:/iz2s/layeredfs/probe-status.json.tmp";
    const char *dest = "sdmc:/iz2s/layeredfs/probe-status.json";
    mkdir("sdmc:/iz2s", 0777);
    mkdir("sdmc:/iz2s/layeredfs", 0777);
    FILE *f = fopen(tmp, "w");
    if (!f) return false;
    // A stored snapshot has no boot freshness guarantee. Do not export any
    // system memory addresses from the status union.
    fprintf(f, "{\n  \"format\":\"iz2s.layeredfs.snapshot.v1\",\n"
        "  \"probeVersion\":\"0.1.0\",\n  \"historicalOnly\":true,\n"
        "  \"stateAtCapture\":\"%s\",\n  \"readyAtCapture\":%s,\n"
        "  \"capturedSystemTick\":\"%" PRIu64 "\",\n"
        "  \"protocol\":%u,\n  \"sessionResult\":%u,\n"
        "  \"statusQueried\":%s,\n  \"statusResult\":%u,\n"
        "  \"henInitializationResult\":%u,\n"
        "  \"layeredFsQueried\":%s,\n  \"layeredFsQueryResult\":%u,\n"
        "  \"phase\":%u,\n  \"layeredFsResult\":%u,\n"
        "  \"disabledReason\":%" PRIu64 ",\n"
        "  \"launchQueried\":%s,\n  \"launchQueryResult\":%u,\n"
        "  \"lastProgramId\":\"%016" PRIx64 "\",\n"
        "  \"lastFolderId\":\"%016" PRIx64 "\",\n"
        "  \"overlayResult\":%u,\n  \"overlayFiles\":%u,\n"
        "  \"overlayPublishedCount\":%u,\n  \"gameCompatibilityVerified\":false\n}\n",
        s->state, s->ready ? "true" : "false", armGetSystemTick(),
        s->hen.protocol_version, s->session_rc,
        s->status_queried ? "true" : "false", s->status_rc, s->hen.initialization_result,
        s->layeredfs_queried ? "true" : "false", s->layeredfs_rc,
        (unsigned)s->layeredfs.phase, s->layeredfs.result,
        s->layeredfs.phase == HenLayeredFsPhase_Disabled ? s->layeredfs.disabled_reason : 0,
        s->launch_queried ? "true" : "false", s->launch_rc,
        s->launch.program_id, s->launch.program_id & ~UINT64_C(0xfff),
        s->launch.overlay_result, s->launch.overlay_files, s->launch.overlay_published);
    bool ok = !ferror(f);
    if (fflush(f) != 0) ok = false;
    if (fsync(fileno(f)) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (ok && rename(tmp, dest) == 0) return true;
    remove(tmp);
    // An older report, if retained, remains explicitly historical.
    return false;
}

static void show(void) {
    const IzLayeredFsSnapshot s = izLayeredFsQuery();
    consoleClear();
    printf("IZ2S LayeredFS status 0.1.0\n\n");
    printf("Live API state: %s\n", s.state);
    printf("HEN protocol: %u (supported: %u)\n", s.hen.protocol_version, HEN_PROTOCOL_VERSION);
    printf("Environment ready at query: %s\n", s.ready ? "YES" : "NO / unavailable");
    printf("Session/status results: %08x / %08x\n", s.session_rc, s.status_rc);
    if (s.layeredfs_queried)
        printf("LayeredFS query/result: %08x / %08x\n", s.layeredfs_rc, s.layeredfs.result);
    if (s.layeredfs.phase == HenLayeredFsPhase_Disabled)
        printf("Disabled reason: %" PRIu64 "\n", s.layeredfs.disabled_reason);
    if (s.launch_queried && R_SUCCEEDED(s.launch_rc)) {
        printf("Last observed program: %016" PRIx64 "\n", s.launch.program_id);
        printf("Folder ID: %016" PRIx64 "\n", s.launch.program_id & ~UINT64_C(0xfff));
        printf("Last overlay result/files: %08x / %u\n", s.launch.overlay_result, s.launch.overlay_files);
        printf("Published views (counter): %u\n", s.launch.overlay_published);
    }
    printf("\nReady does not prove that a game's mod was applied.\n");
    printf("This tool does not install LayeredFS.\n");
    printf("Snapshot save: %s\n", write_report(&s) ? "OK (historical only)" : "FAILED (old report may remain)");
    printf("SD:/iz2s/layeredfs/probe-status.json\n\n");
    printf("X: query again   PLUS/B: return to IZ2S\n");
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    show();
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        if (down & (HidNpadButton_Plus | HidNpadButton_B)) break;
        if (down & HidNpadButton_X) show();
        consoleUpdate(NULL);
        svcSleepThread(50000000);
    }
    consoleExit(NULL);
    return 0;
}
