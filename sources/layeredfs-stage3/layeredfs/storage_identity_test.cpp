// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "storage_identity.hpp"

#include <array>
#include <cassert>

int main() {
    constexpr std::uint64_t WrapperVtable = 0x56ca0b0ce0ull;
    constexpr std::uint64_t ProgramBackingVtable = 0x56ca0aabd8ull;
    constexpr std::uint64_t ExplicitBackingVtable = 0x56ca0aac58ull;
    constexpr std::uint64_t IndexBackingVtable = 0x56ca0aac98ull;
    constexpr std::uint64_t PathBackingVtable = 0x56ca0aac18ull;
    const LayeredFs::StorageIdentityLayout layout = {
        WrapperVtable, ProgramBackingVtable,
    };

    std::array<std::uint64_t, 7> backing = {};
    std::array<std::uint64_t, 11> intermediate = {};
    std::array<std::uint64_t, 4> wrapper = {};
    backing[0] = ProgramBackingVtable;
    backing[5] = 0x0100f2c0115b6000ull;
    intermediate[10] = reinterpret_cast<std::uintptr_t>(backing.data());
    wrapper[0] = WrapperVtable;
    wrapper[2] = reinterpret_cast<std::uintptr_t>(intermediate.data());

    std::uint64_t program_id = 0;
    assert(LayeredFs::storageProgramId(wrapper.data(), layout, &program_id));
    assert(program_id == 0x0100f2c0115b6000ull);

    backing[0] = ExplicitBackingVtable;
    assert(LayeredFs::storageProgramId(wrapper.data(), layout, &program_id));
    assert(program_id == 0x0100f2c0115b6000ull);
    backing[0] = IndexBackingVtable;
    assert(LayeredFs::storageProgramId(wrapper.data(), layout, &program_id));
    assert(program_id == 0x0100f2c0115b6000ull);

    backing[0] = PathBackingVtable;
    assert(!LayeredFs::storageProgramId(wrapper.data(), layout, &program_id));
    backing[0] = ProgramBackingVtable;
    wrapper[2] = 0;
    assert(!LayeredFs::storageProgramId(wrapper.data(), layout, &program_id));
    assert(program_id == 0x0100f2c0115b6000ull);
}
