// SPDX-License-Identifier: GPL-2.0-only
// KaihenRoCommand_WriteCode: writes into a client's own code through a view
// in RO, as a mod that hooks the program's functions needs.
#pragma once

#include <switch/types.h>

/// A WriteCode request: its ranges and the bytes that follow them.
struct RoCodeWriteRequest {
    const void* ranges; ///< KaihenCodeWrite[count].
    u64 ranges_size;
    const void* payload;
    u64 payload_size;
    u64 count;
};

/**
 * @brief Writes each range of @p request into @p process's code, in list
 *        order, and publishes the written instructions.
 *
 * Every range is checked before any is written: it lies within one region of
 * static code (CodeStatic or ModuleCodeStatic) that the process cannot
 * write, and its expected bytes, when it has them, match. A write failure
 * after that point leaves the earlier ranges written.
 *
 * @param[out] out_written The number of ranges written.
 * @return KAIHEN_RESULT_CODE_MISMATCH when expected bytes differ, and
 *         RoResult_BadRequest for a malformed request or another region.
 */
Result roWriteProcessCode(Handle process, const RoCodeWriteRequest& request, u64* out_written);
