import coreRuntime from "../runtime.mjs";

const {read32, roleSendCode} = coreRuntime;

// Failure-only reads of existing reply buffers. A signalled gate does not
// establish that the preceding request succeeded. Never inspect a packet
// still owned by an unfinished worker or left unchanged by a transport error.
export function captureCanaryFailureOutcomes(wave, frames, packets, sendIndices) {
    const pending = wave.workerFailure?.workers;
    if (!Array.isArray(pending) || !wave.workers) return [];
    const outcomes = [];
    for (const role of [9, 12]) {
        const worker = wave.workers[role];
        if (!worker || !frames[role]) continue;
        const stalled = pending.find(item => item.role === role);
        const joined = worker.started === true &&
            (worker.joined ?? !stalled);
        const transport = worker.started === true
            ? roleSendCode(frames, role, sendIndices[role]) : null;
        const outcome = {role, joined, transport,
            sendState: transport !== null ? "returned" :
                stalled?.sendState || "not-started",
            replyKind: transport === null && worker.started ? "pending" : "unavailable",
            result: null, entryType: null, raw: []};
        if (joined && transport === 0 && packets[role]) {
            try {
                readFailureReply(packets[role], role, outcome);
            } catch (_) {
                // Diagnostic failure must not change the cleanup path.
                outcome.replyKind = "unavailable";
                outcome.result = null;
                outcome.entryType = null;
            }
        }
        outcomes.push(outcome);
    }
    return outcomes;
}

function readFailureReply(packet, role, outcome) {
    const word = offset => Number(read32(packet + BigInt(offset))) >>> 0;
    const header = word(0), flags = word(4);
    let rawStart = 8;
    if (flags >>> 31) {
        const special = word(8);
        rawStart = 12 + ((special & 1) ? 8 : 0) +
            (((special >>> 1) & 15) + ((special >>> 5) & 15)) * 4;
    }
    rawStart += ((header >>> 16) & 15) * 8 +
        (((header >>> 20) & 15) + ((header >>> 24) & 15) +
            ((header >>> 28) & 15)) * 12;
    const rawEnd = rawStart + (flags & 0x3ff) * 4;
    const aligned = (rawStart + 15) & ~15;
    if (rawEnd > 0x1000 || aligned > rawEnd) return;
    outcome.replyKind = "raw";
    for (let offset = aligned; offset + 4 <= rawEnd && outcome.raw.length < 4; offset += 4)
        outcome.raw.push(word(offset));
    // Domain CloseObject may have no SFCO header/result. Do not interpret
    // zeros or request leftovers as success. Accept only a complete SFCO
    // header, directly or behind the 16-byte domain response header.
    for (const offset of role === 9 ? [aligned, aligned + 16] : [aligned]) {
        if (offset + 16 > rawEnd || word(offset) !== 0x4f434653) continue;
        outcome.replyKind = "sfco";
        outcome.result = word(offset + 8);
        if (role === 12 && outcome.result === 0 && offset + 20 <= rawEnd)
            outcome.entryType = word(offset + 16);
        break;
    }
}
