// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_bindings.hpp"

namespace LayeredFs {
namespace {

uint32_t value(CodeFsBindingState state) {
    return static_cast<uint32_t>(state);
}

uint32_t value(CodeFsDirectoryState state) {
    return static_cast<uint32_t>(state);
}

uint32_t value(CodeFsFileState state) {
    return static_cast<uint32_t>(state);
}

void finishRetirement(CodeFsBinding* slot) {
    if (__atomic_load_n(&slot->readers, __ATOMIC_ACQUIRE) != 0) return;
    uint32_t retiring = value(CodeFsBindingState::Retiring);
    __atomic_compare_exchange_n(&slot->state, &retiring,
                                value(CodeFsBindingState::Empty), false,
                                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void finishDirectoryRetirement(CodeFsDirectoryBinding* slot) {
    if (__atomic_load_n(&slot->readers, __ATOMIC_ACQUIRE) != 0) return;
    uint32_t retiring = value(CodeFsDirectoryState::Retiring);
    __atomic_compare_exchange_n(&slot->state, &retiring,
                                value(CodeFsDirectoryState::Empty), false,
                                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void cleanRetiredFile(CodeFsFileBinding* slot) {
    if (__atomic_load_n(&slot->readers, __ATOMIC_ACQUIRE) != 0 ||
        __atomic_load_n(&slot->external_released, __ATOMIC_ACQUIRE) == 0)
        return;
    uint32_t retiring = value(CodeFsFileState::Retiring);
    if (!__atomic_compare_exchange_n(&slot->state, &retiring,
                                     value(CodeFsFileState::Cleaning), false,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return;
    void* view = slot->view;
    void (*destroy)(void*) = slot->ops.destroy;
    if (destroy) destroy(view);
    slot->view = nullptr;
    slot->ops.read = nullptr;
    slot->ops.get_size = nullptr;
    slot->ops.destroy = nullptr;
    __atomic_store_n(&slot->file, nullptr, __ATOMIC_RELEASE);
    __atomic_store_n(&slot->state, value(CodeFsFileState::Empty),
                     __ATOMIC_RELEASE);
}

} // namespace

CodeFsBinding* claimCodeFsBinding(CodeFsBindingTable* table,
                                  void* filesystem) {
    if (!table || !filesystem) return nullptr;
    uint32_t unlocked = 0;
    if (!__atomic_compare_exchange_n(&table->claim_lock, &unlocked, 1,
                                     false, __ATOMIC_ACQUIRE,
                                     __ATOMIC_RELAXED)) return nullptr;

    CodeFsBinding* available = nullptr;
    for (CodeFsBinding& slot : table->slots) {
        if (__atomic_load_n(&slot.filesystem, __ATOMIC_ACQUIRE) == filesystem) {
            __atomic_store_n(&table->claim_lock, 0, __ATOMIC_RELEASE);
            return nullptr;
        }
        if (!available && __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) ==
                              value(CodeFsBindingState::Empty)) {
            available = &slot;
        }
    }
    if (available) {
        uint32_t empty = value(CodeFsBindingState::Empty);
        if (!__atomic_compare_exchange_n(&available->state, &empty,
                                         value(CodeFsBindingState::Building),
                                         false, __ATOMIC_ACQ_REL,
                                         __ATOMIC_ACQUIRE)) {
            available = nullptr;
        } else {
            __atomic_store_n(&available->filesystem, filesystem,
                             __ATOMIC_RELEASE);
        }
    }
    __atomic_store_n(&table->claim_lock, 0, __ATOMIC_RELEASE);
    return available;
}

bool publishCodeFsBinding(CodeFsBinding* slot, bool ready) {
    if (!slot || !__atomic_load_n(&slot->filesystem, __ATOMIC_ACQUIRE))
        return false;
    uint32_t building = value(CodeFsBindingState::Building);
    return __atomic_compare_exchange_n(
        &slot->state, &building,
        value(ready ? CodeFsBindingState::Ready :
                      CodeFsBindingState::NativeOnly),
        false, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE);
}

CodeFsBindingLookup lookupCodeFsBinding(CodeFsBindingTable* table,
                                        void* filesystem,
                                        CodeFsBindingLease* lease) {
    if (!table || !filesystem || !lease || lease->slot)
        return CodeFsBindingLookup::Missing;
    *lease = {};

    for (CodeFsBinding& slot : table->slots) {
        if (__atomic_load_n(&slot.filesystem, __ATOMIC_ACQUIRE) != filesystem)
            continue;
        const uint32_t state = __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE);
        if (state == value(CodeFsBindingState::Building))
            return CodeFsBindingLookup::Building;
        if (state == value(CodeFsBindingState::NativeOnly))
            return CodeFsBindingLookup::NativeOnly;
        if (state != value(CodeFsBindingState::Ready))
            return CodeFsBindingLookup::Missing;

        __atomic_fetch_add(&slot.readers, 1, __ATOMIC_ACQ_REL);
        if (__atomic_load_n(&slot.filesystem, __ATOMIC_ACQUIRE) == filesystem &&
            __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) == state) {
            *lease = {&slot, &slot.workspace};
            return CodeFsBindingLookup::Ready;
        }
        CodeFsBindingLease abandoned = {&slot, nullptr};
        releaseCodeFsBinding(&abandoned);
        return CodeFsBindingLookup::Missing;
    }
    return CodeFsBindingLookup::Missing;
}

void releaseCodeFsBinding(CodeFsBindingLease* lease) {
    if (!lease || !lease->slot) return;
    CodeFsBinding* slot = lease->slot;
    *lease = {};
    const uint32_t previous = __atomic_fetch_sub(&slot->readers, 1,
                                                  __ATOMIC_ACQ_REL);
    if (previous == 1) finishRetirement(slot);
}

bool retireCodeFsBinding(CodeFsBindingTable* table, void* filesystem) {
    if (!table || !filesystem) return false;
    for (CodeFsBinding& slot : table->slots) {
        if (__atomic_load_n(&slot.filesystem, __ATOMIC_ACQUIRE) != filesystem)
            continue;
        uint32_t state = __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE);
        for (;;) {
            if (state == value(CodeFsBindingState::Empty) ||
                state == value(CodeFsBindingState::Retiring)) return false;
            if (__atomic_compare_exchange_n(&slot.state, &state,
                    value(CodeFsBindingState::Retiring), false,
                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) break;
        }
        __atomic_store_n(&slot.filesystem, nullptr, __ATOMIC_RELEASE);
        finishRetirement(&slot);
        return true;
    }
    return false;
}

bool codeFsAttachesModule(const CodeFsBindingTable* table, uint64_t program_id) {
    const CodeFsModuleSettings& settings = table->modules;
    const uint32_t count = settings.override_count < CodeFsModuleOverrideCapacity
        ? settings.override_count : static_cast<uint32_t>(CodeFsModuleOverrideCapacity);
    for (uint32_t index = 0; index < count; index++) {
        if (settings.overrides[index].program_id == program_id)
            return settings.overrides[index].attach != 0;
    }
    return settings.attach != 0;
}

bool isCodeFsPackageDonor(const CodeFsBindingTable* table,
                          const void* filesystem_interface) {
    if (!table || !filesystem_interface) return false;
    const uint64_t donor = __atomic_load_n(&table->excluded_donor_object,
                                           __ATOMIC_ACQUIRE);
    return donor != 0 &&
           reinterpret_cast<uint64_t>(filesystem_interface) == donor + 8;
}

bool claimCodeFsDirectory(CodeFsBindingTable* table, void* directory,
                          void* filesystem, uint32_t mode) {
    if (!table || !directory || !filesystem) return false;
    uint32_t unlocked = 0;
    if (!__atomic_compare_exchange_n(&table->directory_claim_lock, &unlocked,
                                     1, false, __ATOMIC_ACQUIRE,
                                     __ATOMIC_RELAXED)) return false;

    CodeFsDirectoryBinding* available = nullptr;
    for (CodeFsDirectoryBinding& slot : table->directories) {
        if (__atomic_load_n(&slot.directory, __ATOMIC_ACQUIRE) == directory) {
            __atomic_store_n(&table->directory_claim_lock, 0,
                             __ATOMIC_RELEASE);
            return false;
        }
        if (!available && __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) ==
                              value(CodeFsDirectoryState::Empty)) {
            available = &slot;
        }
    }
    if (available) {
        available->filesystem = filesystem;
        available->mode = mode;
        available->cursor = 0;
        __atomic_store_n(&available->directory, directory, __ATOMIC_RELEASE);
        __atomic_store_n(&available->state,
                         value(CodeFsDirectoryState::Ready),
                         __ATOMIC_RELEASE);
    }
    __atomic_store_n(&table->directory_claim_lock, 0, __ATOMIC_RELEASE);
    return available != nullptr;
}

bool lookupCodeFsDirectory(CodeFsBindingTable* table, void* directory,
                           CodeFsDirectoryLease* lease) {
    if (!table || !directory || !lease || lease->slot) return false;
    *lease = {};
    for (CodeFsDirectoryBinding& slot : table->directories) {
        if (__atomic_load_n(&slot.directory, __ATOMIC_ACQUIRE) != directory ||
            __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) !=
                value(CodeFsDirectoryState::Ready)) continue;
        __atomic_fetch_add(&slot.readers, 1, __ATOMIC_ACQ_REL);
        if (__atomic_load_n(&slot.directory, __ATOMIC_ACQUIRE) == directory &&
            __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) ==
                value(CodeFsDirectoryState::Ready)) {
            *lease = {&slot, slot.filesystem, slot.mode};
            return true;
        }
        CodeFsDirectoryLease abandoned = {&slot, nullptr, 0};
        releaseCodeFsDirectory(&abandoned);
    }
    return false;
}

void releaseCodeFsDirectory(CodeFsDirectoryLease* lease) {
    if (!lease || !lease->slot) return;
    CodeFsDirectoryBinding* slot = lease->slot;
    *lease = {};
    const uint32_t previous = __atomic_fetch_sub(&slot->readers, 1,
                                                  __ATOMIC_ACQ_REL);
    if (previous == 1) finishDirectoryRetirement(slot);
}

bool retireCodeFsDirectory(CodeFsBindingTable* table, void* directory) {
    if (!table || !directory) return false;
    for (CodeFsDirectoryBinding& slot : table->directories) {
        if (__atomic_load_n(&slot.directory, __ATOMIC_ACQUIRE) != directory)
            continue;
        uint32_t ready = value(CodeFsDirectoryState::Ready);
        if (!__atomic_compare_exchange_n(
                &slot.state, &ready,
                value(CodeFsDirectoryState::Retiring), false,
                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return false;
        __atomic_store_n(&slot.directory, nullptr, __ATOMIC_RELEASE);
        finishDirectoryRetirement(&slot);
        return true;
    }
    return false;
}

CodeFsFileBinding* claimCodeFsFile(CodeFsBindingTable* table, void* file,
                                   void* view,
                                   const CodeFsVirtualFileOps& ops) {
    if (!table || !file || !view || !ops.read || !ops.get_size ||
        !ops.destroy) return nullptr;
    uint32_t unlocked = 0;
    if (!__atomic_compare_exchange_n(&table->file_claim_lock, &unlocked, 1,
                                     false, __ATOMIC_ACQUIRE,
                                     __ATOMIC_RELAXED)) return nullptr;
    CodeFsFileBinding* available = nullptr;
    for (CodeFsFileBinding& slot : table->files) {
        if (__atomic_load_n(&slot.file, __ATOMIC_ACQUIRE) == file) {
            __atomic_store_n(&table->file_claim_lock, 0, __ATOMIC_RELEASE);
            return nullptr;
        }
        if (!available && __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) ==
                              value(CodeFsFileState::Empty)) available = &slot;
    }
    if (available) {
        uint32_t empty = value(CodeFsFileState::Empty);
        if (!__atomic_compare_exchange_n(&available->state, &empty,
                                         value(CodeFsFileState::Building),
                                         false, __ATOMIC_ACQ_REL,
                                         __ATOMIC_ACQUIRE)) {
            available = nullptr;
        } else {
            available->view = view;
            available->ops.read = ops.read;
            available->ops.get_size = ops.get_size;
            available->ops.destroy = ops.destroy;
            available->external_released = 0;
            available->readers = 0;
            __atomic_store_n(&available->file, file, __ATOMIC_RELEASE);
        }
    }
    __atomic_store_n(&table->file_claim_lock, 0, __ATOMIC_RELEASE);
    return available;
}

bool publishCodeFsFile(CodeFsFileBinding* slot) {
    if (!slot || !slot->file || !slot->view) return false;
    uint32_t building = value(CodeFsFileState::Building);
    return __atomic_compare_exchange_n(&slot->state, &building,
                                       value(CodeFsFileState::Ready), false,
                                       __ATOMIC_RELEASE, __ATOMIC_ACQUIRE);
}

CodeFsFileBinding* findCodeFsFile(CodeFsBindingTable* table, void* file) {
    if (!table || !file) return nullptr;
    for (CodeFsFileBinding& slot : table->files) {
        if (__atomic_load_n(&slot.file, __ATOMIC_ACQUIRE) == file &&
            __atomic_load_n(&slot.state, __ATOMIC_ACQUIRE) ==
                value(CodeFsFileState::Ready)) return &slot;
    }
    return nullptr;
}

bool lookupCodeFsFile(CodeFsBindingTable* table, void* file,
                      CodeFsFileLease* lease) {
    if (!lease || lease->slot) return false;
    *lease = {};
    CodeFsFileBinding* slot = findCodeFsFile(table, file);
    if (!slot) return false;
    __atomic_fetch_add(&slot->readers, 1, __ATOMIC_ACQ_REL);
    if (__atomic_load_n(&slot->file, __ATOMIC_ACQUIRE) == file &&
        __atomic_load_n(&slot->state, __ATOMIC_ACQUIRE) ==
            value(CodeFsFileState::Ready)) {
        *lease = {slot, slot->view};
        return true;
    }
    CodeFsFileLease abandoned = {slot, nullptr};
    releaseCodeFsFileLease(&abandoned);
    return false;
}

void releaseCodeFsFileLease(CodeFsFileLease* lease) {
    if (!lease || !lease->slot) return;
    CodeFsFileBinding* slot = lease->slot;
    *lease = {};
    if (__atomic_fetch_sub(&slot->readers, 1, __ATOMIC_ACQ_REL) == 1)
        cleanRetiredFile(slot);
}

bool beginCodeFsFileRetirement(CodeFsFileBinding* slot, void* file) {
    if (!slot || __atomic_load_n(&slot->file, __ATOMIC_ACQUIRE) != file)
        return false;
    uint32_t ready = value(CodeFsFileState::Ready);
    return __atomic_compare_exchange_n(&slot->state, &ready,
                                       value(CodeFsFileState::Retiring), false,
                                       __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void finishCodeFsFileRetirement(CodeFsFileBinding* slot) {
    if (!slot) return;
    __atomic_store_n(&slot->external_released, 1, __ATOMIC_RELEASE);
    cleanRetiredFile(slot);
}

} // namespace LayeredFs
