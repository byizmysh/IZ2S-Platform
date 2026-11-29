// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "fs_plan.hpp"

#include "plans/fs-exfat.h"
#include "plans/fs-nonexfat.h"
#include "tail_image.hpp"

namespace LayeredFs {
namespace {

/// The installers place the spans in this order (install_hooks.cpp,
/// tail_image.cpp): the mapped gateways directly precede the tail resident,
/// which ends where the open gateways begin, and the last open continuation
/// ends the text. RO makes only the text's last page readable for staging,
/// so the first span, the CodeFS gateways, must start in that page.
constexpr bool hasTailLayout(const FsPlan& plan) {
    const FsTailLayout& tail = plan.tail;
    const FsContinuationHook& last_open = plan.open_hooks[FsOpenHookCount - 1];
    return tail.end == plan.text_size &&
           plan.codefs_hooks[0].gateway >= plan.text_size - 0x1000 &&
           tail.mapped_gateways[1] + 32 == tail.resident_start &&
           tail.end - tail.resident_start == TailImageSize &&
           tail.open_start == tail.end - TailOpenGatewaySize &&
           plan.open_hooks[0].gateway == tail.open_start &&
           last_open.continuation + 32 == tail.end;
}

static_assert(hasTailLayout(FsPlans::Exfat));
static_assert(hasTailLayout(FsPlans::NonExfat));
static_assert(FsPlans::Exfat.text_size != FsPlans::NonExfat.text_size,
              "findFsPlan tells the images apart by their text size");

constexpr const FsPlan* KnownPlans[] = {&FsPlans::Exfat, &FsPlans::NonExfat};

} // namespace

const FsPlan* findFsPlan(u64 text_size) {
    for (const FsPlan* plan : KnownPlans) {
        if (plan->text_size == text_size) return plan;
    }
    return nullptr;
}

} // namespace LayeredFs
