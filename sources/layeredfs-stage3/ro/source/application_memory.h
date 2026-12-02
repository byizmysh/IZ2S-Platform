// SPDX-License-Identifier: GPL-2.0-only
// RO's commands for the running application's memory on ro:dmnt
// (KaihenRoMemoryCommand in libkaihen/include/kaihen/protocol.h): a cheat
// or mod program's view of the game, as Atmosphère's dmnt:cht gives one.
#pragma once

#include <switch/types.h>
#include "session.h"

/**
 * @brief Answers a KaihenRoMemoryCommand request on an ro:dmnt session and
 *        closes the handles that it copied.
 * @param clients RO's ldr:ro client contexts, where GetApplicationProcess
 *        finds the application's process handle.
 * @return false, with the message untouched, for any other command.
 */
bool roServeApplicationMemory(void* message, const RoSession* clients, u32 num_clients);
