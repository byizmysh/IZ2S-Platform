// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "resident_adapter.hpp"
#include "resident_package.hpp"
#include "resident_memory_layout.h"
#include "storage_identity.hpp"
#include "storage_bindings.hpp"
#if defined(LAYEREDFS_BUILTIN)
#include "romfs_mount_bindings.hpp"
#endif

#include <limits>

#if defined(__aarch64__)
extern "C" std::uint32_t layeredfsProbeSetHeapSize(void**, std::uint64_t);
extern "C" std::uint32_t layeredfsProbeExecute(std::uint64_t, std::uint64_t,
                                                 std::uint64_t);
extern "C" void layeredfsProbeFlushCodePage(std::uint64_t);
extern "C" std::uint32_t layeredfsProbeQueryMemory(void*, std::uint32_t*,
                                                     std::uint64_t);
extern "C" std::uint32_t layeredfsProbeSetPermission(std::uint64_t,
                                                       std::uint32_t);
#endif

namespace LayeredFs {

namespace {

#if !defined(LAYEREDFS_BOOTSTRAP_ONLY)
struct OriginalReadContext {
    void* storage;
    OriginalReadFunction read;
};

std::uint32_t readOriginalRange(void* context, std::uint64_t offset,
                                void* destination, std::uint64_t size) {
    OriginalReadContext& original = *static_cast<OriginalReadContext*>(context);
    const Buffer buffer = {destination, size};
    return original.read(original.storage, static_cast<std::int64_t>(offset),
                         &buffer, static_cast<std::int64_t>(size));
}

bool matches(const ResidentContext& context, const MountedView& mount,
             void* storage, std::uint64_t original_size) {
    if (mount.view.original_size != original_size ||
        !mount.samples || !mount.sample_count) {
        return false;
    }

    std::uint8_t actual[0x80];
    for (std::size_t index = 0; index < mount.sample_count; index++) {
        const IdentitySample& sample = mount.samples[index];
        if (!sample.bytes || !sample.size || sample.size > sizeof(actual) ||
            sample.offset > original_size ||
            sample.size > original_size - sample.offset ||
            sample.offset > static_cast<std::uint64_t>(
                std::numeric_limits<std::int64_t>::max())) {
            return false;
        }
        const Buffer buffer = {actual, sample.size};
        if (context.original_read(storage,
                                  static_cast<std::int64_t>(sample.offset),
                                  &buffer, sample.size)) {
            return false;
        }
        for (std::size_t byte = 0; byte < sample.size; byte++) {
            if (actual[byte] != sample.bytes[byte])
                return false;
        }
    }
    return true;
}

const MountedView* findView(const ResidentContext& context, void* storage,
                            std::uint64_t original_size,
                            std::uint64_t program_id = 0) {
    const std::uint64_t base_id = baseApplicationId(program_id);
    for (unsigned priority = 0; priority < 3; priority++) {
        const std::uint64_t selected_id = priority == 0 ? program_id :
            priority == 1 ? base_id : 0;
        if (!selected_id && priority != 2)
            continue;
        for (std::size_t index = 0; index < context.mount_count; index++) {
            const MountedView& mount = context.mounts[index];
            if (mount.program_id != selected_id)
                continue;
            if (mount.view.original_size != original_size)
                continue;
            if (matches(context, mount, storage, original_size))
                return &mount;
        }
    }
    return nullptr;
}
#endif

} // namespace

std::uint32_t readMemorySource(void* source, std::uint64_t offset,
                               void* destination, std::uint64_t size) {
    const MemorySource& memory = *static_cast<MemorySource*>(source);
    if (!memory.bytes || !destination || offset > memory.size ||
        size > memory.size - offset) {
        return 0xd401;
    }
    const std::uint8_t* input = memory.bytes + offset;
    std::uint8_t* output = static_cast<std::uint8_t*>(destination);
    for (std::uint64_t index = 0; index < size; index++)
        output[index] = input[index];
    return 0;
}

std::uint32_t readFileSource(void* source, std::uint64_t offset,
                             void* destination, std::uint64_t size) {
    if (!source || (!destination && size))
        return 0xd401;

    const FileSource& file = *static_cast<const FileSource*>(source);
    if (!file.file || !file.read || offset > file.size ||
        size > file.size - offset ||
        file.base_offset > static_cast<std::uint64_t>(
                               std::numeric_limits<std::int64_t>::max()) ||
        offset > static_cast<std::uint64_t>(
                     std::numeric_limits<std::int64_t>::max()) -
                     file.base_offset ||
        size > static_cast<std::uint64_t>(
                   std::numeric_limits<std::int64_t>::max()) -
                   file.base_offset - offset) {
        return 0xd401;
    }

    std::uint64_t completed = 0;
    while (completed < size) {
        std::uint64_t read = 0;
        const FileBuffer buffer = {
            static_cast<std::uint8_t*>(destination) + completed,
            size - completed,
        };
        const std::uint32_t result = file.read(
            file.file, &read,
            static_cast<std::int64_t>(file.base_offset + offset + completed),
            &buffer, static_cast<std::int64_t>(size - completed), 0);
        if (result)
            return result;
        if (!read || read > size - completed)
            return 0xd401;
        completed += read;
    }
    return 0;
}

} // namespace LayeredFs

#if defined(LAYEREDFS_VERSIONED)
namespace {

struct ResidentEntry {
    LayeredFs::ResidentRoot* root;

    ResidentEntry() : root(reinterpret_cast<LayeredFs::ResidentRoot*>(
        const_cast<LayeredFs::ResidentContext*>(layeredfsContext))) {
        if (root)
            __atomic_fetch_add(&root->in_flight, 1, __ATOMIC_ACQ_REL);
    }

    ~ResidentEntry() {
        if (!root) return;
        const std::uint64_t prior = __atomic_fetch_sub(
            &root->in_flight, 1, __ATOMIC_ACQ_REL);
        if (prior != 1 || !root->fallback) return;
#if defined(LAYEREDFS_BUILTIN)
        if (!root->fallback->romfs_mounts) return;
        LayeredFs::drainRetiredRomfsMounts(
            root->fallback->romfs_mounts, &root->in_flight);
#endif
    }
};

bool freezeBindings(LayeredFs::ResidentRoot* root) {
    std::uint64_t empty = 0;
    return __atomic_compare_exchange_n(
        &root->binding_state, &empty, LayeredFs::ResidentBindingsFrozen,
        false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

bool thawBindings(LayeredFs::ResidentRoot* root) {
    std::uint64_t frozen = LayeredFs::ResidentBindingsFrozen;
    return __atomic_compare_exchange_n(
        &root->binding_state, &frozen, 0ull,
        false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

} // namespace
#endif

std::uint64_t LayeredFs::nextResidentRequest(std::uint64_t completed,
                                              std::uint64_t kind) {
    const std::uint64_t sequence =
        (completed & ResidentRequestSequenceMask) + 1;
    if (sequence > ResidentRequestSequenceMask ||
        (kind & ~ResidentRequestKindMask))
        return 0;
    return sequence | kind;
}

bool LayeredFs::reserveResidentBinding(ResidentRoot* root) {
    if (!root)
        return false;
    std::uint64_t state = __atomic_load_n(&root->binding_state,
                                          __ATOMIC_ACQUIRE);
    for (;;) {
        if (state & ResidentBindingsFrozen ||
            state == ResidentRequestSequenceMask)
            return false;
        if (__atomic_compare_exchange_n(&root->binding_state, &state,
                                        state + 1, false, __ATOMIC_ACQ_REL,
                                        __ATOMIC_ACQUIRE))
            return true;
    }
}

void LayeredFs::releaseResidentBinding(ResidentRoot* root) {
    if (root)
        __atomic_fetch_sub(&root->binding_state, 1, __ATOMIC_ACQ_REL);
}

const LayeredFs::ResidentContext* LayeredFs::currentResidentContext() {
#if defined(LAYEREDFS_VERSIONED)
    auto* root = reinterpret_cast<ResidentRoot*>(
        const_cast<ResidentContext*>(layeredfsContext));
    if (!root)
        return nullptr;
    const std::uint64_t request = __atomic_load_n(&root->request, __ATOMIC_ACQUIRE);
    if (request && request != __atomic_load_n(&root->completed, __ATOMIC_ACQUIRE)) {
        std::uint64_t idle = 0;
        if (__atomic_compare_exchange_n(&root->processing, &idle, request,
                                        false, __ATOMIC_ACQ_REL,
                                        __ATOMIC_ACQUIRE)) {
            bool succeeded = false;
            const std::uint64_t kind = request & ResidentRequestKindMask;
            if (kind == ResidentRequestFreeze) {
                succeeded = freezeBindings(root);
            } else if (kind == ResidentRequestThaw) {
                succeeded = thawBindings(root);
            } else if (kind == ResidentRequestQuiesce) {
                // This hooked entry counts itself. Other entries that could
                // still hold an old view make the count greater than one.
                succeeded = __atomic_load_n(&root->binding_state,
                    __ATOMIC_ACQUIRE) == ResidentBindingsFrozen &&
                    __atomic_load_n(&root->in_flight,
                    __ATOMIC_ACQUIRE) == 1;
            } else if (kind == ResidentRequestPublish) {
                const ResidentContext* expected = root->expected;
                const ResidentContext* desired = root->desired;
                succeeded = desired &&
                    (__atomic_compare_exchange_n(
                        &root->active, &expected, desired, false,
                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ||
                     expected == desired);
            }
            __atomic_store_n(&root->result, succeeded ? 0u : 1u,
                             __ATOMIC_RELAXED);
            __atomic_store_n(&root->completed, request, __ATOMIC_RELEASE);
            __atomic_store_n(&root->processing, 0ull, __ATOMIC_RELEASE);
        }
    }
    return __atomic_load_n(&root->active, __ATOMIC_ACQUIRE);
#else
    return layeredfsContext;
#endif
}

#if defined(LAYEREDFS_VERSIONED)
// Returns the program ID of the CodeFS owner of a storage, or zero.
static std::uint64_t storageOwnerProgramId(void* storage) {
    const auto* root =
        reinterpret_cast<const LayeredFs::ResidentRoot*>(layeredfsContext);
    if (!root || !root->wrapper_vtable)
        return 0;

    // The wrapper-vtable check qualified this outer object before
    // following its program-backed child pointers.
    const LayeredFs::StorageIdentityLayout layout = {
        root->wrapper_vtable, root->program_backing_vtable,
    };
    std::uint64_t program_id = 0;
    if (!LayeredFs::storageProgramId(storage, layout, &program_id))
        return 0;
    return program_id;
}

// The open hooks run after the native RomFS open (current program, program
// ID and program index). w0 is the open Result and x19 is its output slot.
// the successfully opened native object untouched.
extern "C" void layeredfsBindOpenResult(std::uint32_t result,
                                          void** output_slot) {
    ResidentEntry entry;
    LayeredFs::currentResidentContext();
    if (!entry.root ||
        (__atomic_load_n(&entry.root->binding_state, __ATOMIC_ACQUIRE) &
         LayeredFs::ResidentBindingsFrozen))
        return;
    const LayeredFs::ResidentContext* context =
        __atomic_load_n(&entry.root->active, __ATOMIC_ACQUIRE);
    if (!context || !context->bindings)
        return;
    if (result || !output_slot || !*output_slot ||
        !context->original_size ||
        !context->original_read)
        return;
    const std::uint64_t program_id = storageOwnerProgramId(*output_slot);
    if (!program_id)
        return;
    // The callback selects only a fully published view. Catalog scanning,
    // file opening, and RomFS parsing run outside FS's open callback.
    if (!context->mount_count)
        return;
    std::uint64_t original_size = 0;
    if (context->original_size(*output_slot, &original_size))
        return;
    // An explicit refresh takes precedence over the startup SD snapshot.
    const LayeredFs::MountedView* mount = LayeredFs::findView(
        *context, *output_slot, original_size, program_id);
    if (mount && LayeredFs::reserveResidentBinding(entry.root)) {
        if (!LayeredFs::bindStorage(context->bindings, *output_slot,
                                    program_id, mount))
            LayeredFs::releaseResidentBinding(entry.root);
    }
}

// The retire hook is the final-release branch after the native atomic
// decrement.
extern "C" void layeredfsRetireStorage(void* storage) {
    ResidentEntry entry;
    const LayeredFs::ResidentContext* fallback =
        entry.root ? entry.root->fallback : nullptr;
#if defined(LAYEREDFS_BUILTIN)
    if (fallback && fallback->romfs_mounts)
        LayeredFs::retireRomfsMount(fallback->romfs_mounts, storage);
#endif
    if (fallback && fallback->bindings &&
        LayeredFs::releaseStorage(fallback->bindings, storage))
        LayeredFs::releaseResidentBinding(entry.root);
}
#endif

extern "C" std::uint32_t layeredfsReadMemorySource(
    void* source, std::uint64_t offset, void* destination, std::uint64_t size) {
    return LayeredFs::readMemorySource(source, offset, destination, size);
}

// The temporary resident checks progress on both GetSize and Read. The
// game may retain a mounted RomFS object across launches and only issue Read.
#if !defined(LAYEREDFS_VERSIONED)
static std::uint32_t runProbe(const LayeredFs::ResidentContext& context) {
#if defined(__aarch64__)
    constexpr std::uint64_t ReadyMarker = 0x4b48464c4d415030ull;
    constexpr std::uint64_t CleaningMarker = 0x4b48464c4d415031ull;
    constexpr std::uint64_t PreparedMarker = 0x4b48464c4d415032ull;
    constexpr std::uint64_t TestingMarker = 0x4b48464c4d415033ull;
    constexpr std::uint64_t DoneMarker = 0x4b48464c4d415034ull;
    if (context.heap_target_size && context.probe_source &&
        context.executable_probe && context.probe_control &&
        context.probe_mapping_base) {
        struct ProbeMemoryInfo {
            std::uint64_t address;
            std::uint64_t size;
            std::uint32_t type;
            std::uint32_t attributes;
            std::uint32_t permissions;
            std::uint32_t ipc_refs;
            std::uint32_t device_refs;
            std::uint32_t padding;
        } source = {}, destination = {};
        std::uint32_t page = 0;
        std::uint32_t rc = layeredfsProbeQueryMemory(
            &source, &page, context.probe_source);
        if (rc)
            return rc;
        if (source.type == 0) {
            // The tail executes inside FS, so it can grow FS's own heap.
            void* heap_base = nullptr;
            rc = layeredfsProbeSetHeapSize(&heap_base,
                                            context.heap_target_size);
            if (rc)
                return rc;
            rc = layeredfsProbeQueryMemory(&source, &page,
                                           context.probe_source);
            if (rc)
                return rc;
        }
        rc = layeredfsProbeQueryMemory(&destination, &page,
                                       context.executable_probe);
        if (rc)
            return rc;
        std::uint64_t* status = nullptr;
        std::uint64_t* marker = nullptr;
        if (source.type == 5) {
            marker = reinterpret_cast<std::uint64_t*>(
                context.probe_source + LAYEREDFS_RESIDENT_DATA_OFFSET + 0xff0);
            // Staging writes the marker last. Do not touch the data page
            // while the plugin is still writing and checking that page.
            const std::uint64_t marker_state =
                __atomic_load_n(marker, __ATOMIC_ACQUIRE);
            if (marker_state >= ReadyMarker && marker_state <= DoneMarker) {
                status = reinterpret_cast<std::uint64_t*>(
                    context.probe_source + LAYEREDFS_RESIDENT_DATA_OFFSET + 0xfe0);
                __atomic_fetch_add(status, 1, __ATOMIC_RELAXED);
            }
        }
        if (destination.type == 0 && source.type == 5 &&
            source.permissions == 3 && source.attributes == 0) {
            // The plugin writes this marker last, after reading the staged
            // code and data back. Only an FS worker can clean its own page.
            std::uint64_t expected = ReadyMarker;
            if (status &&
                __atomic_compare_exchange_n(marker, &expected, CleaningMarker,
                                            false, __ATOMIC_ACQ_REL,
                                            __ATOMIC_ACQUIRE)) {
                __atomic_store_n(status + 1, 4, __ATOMIC_RELEASE);
                layeredfsProbeFlushCodePage(context.probe_source);
                rc = layeredfsProbeSetPermission(context.probe_control, 1);
                if (rc) {
                    __atomic_store_n(status + 1, 6, __ATOMIC_RELEASE);
                    return rc;
                }
                __atomic_store_n(marker, PreparedMarker, __ATOMIC_RELEASE);
                __atomic_store_n(status + 1, 5, __ATOMIC_RELEASE);
            }
        } else if (destination.permissions == 5 && status) {
            std::uint64_t expected = PreparedMarker;
            if (!__atomic_compare_exchange_n(marker, &expected, TestingMarker,
                                             false, __ATOMIC_ACQ_REL,
                                             __ATOMIC_ACQUIRE))
                return 0;
            __atomic_store_n(status + 1, 7, __ATOMIC_RELEASE);
            rc = layeredfsProbeSetPermission(context.probe_control, 1);
            if (rc) {
                __atomic_store_n(status + 1, 9, __ATOMIC_RELEASE);
                return rc;
            }
            rc = layeredfsProbeExecute(context.probe_mapping_base,
                                       context.executable_probe,
                                       context.probe_control);
            if (rc) {
                __atomic_store_n(status + 1, 9, __ATOMIC_RELEASE);
                return rc;
            }
            __atomic_store_n(marker, DoneMarker, __ATOMIC_RELEASE);
            __atomic_store_n(status + 1, 8, __ATOMIC_RELEASE);
        } else if (status) {
            __atomic_store_n(status + 1, 2, __ATOMIC_RELEASE);
        }
    }
#else
    (void)context;
#endif
    return 0;
}
#endif

extern "C" std::uint32_t layeredfsReadDispatch(
    void* storage, std::int64_t offset, const LayeredFs::Buffer* buffer,
    std::int64_t size) {
#if defined(LAYEREDFS_VERSIONED)
    ResidentEntry entry;
    const auto* root = entry.root;
    LayeredFs::currentResidentContext();
    if (root &&
        ((__atomic_load_n(&root->binding_state, __ATOMIC_ACQUIRE) &
          LayeredFs::ResidentBindingsFrozen) ||
         (__atomic_load_n(&root->result, __ATOMIC_ACQUIRE) &
          LayeredFs::ResidentForwardingOnly))) {
        const auto* original = root->fallback;
        return original && original->original_read
            ? original->original_read(storage, offset, buffer, size) : 0xd401;
    }
    const LayeredFs::ResidentContext* context = root
        ? __atomic_load_n(&root->active, __ATOMIC_ACQUIRE) : nullptr;
#else
    const LayeredFs::ResidentContext* context =
        LayeredFs::currentResidentContext();
#endif
    if (!context || !context->original_read || !context->original_size)
        return 0xd401;

#if defined(LAYEREDFS_BOOTSTRAP_ONLY)
    const std::uint32_t probe_result = runProbe(*context);
    if (probe_result)
        return probe_result;
    return context->original_read(storage, offset, buffer, size);
#else
    if (!buffer || !buffer->data || offset < 0 || size <= 0 ||
        static_cast<std::uint64_t>(size) > buffer->capacity) {
        return context->original_read(storage, offset, buffer, size);
    }

#if defined(LAYEREDFS_VERSIONED)
    // The successful-open hook did the identity and signature work.
    // An unbound storage uses the native path without another size query.
    const LayeredFs::MountedView* mount = nullptr;
#if defined(LAYEREDFS_BUILTIN)
    mount = LayeredFs::lookupRomfsMount(context->romfs_mounts, storage);
#endif
    if (!mount) mount = LayeredFs::lookupStorage(context->bindings, storage);
#else
    std::uint64_t original_size = 0;
    if (context->original_size(storage, &original_size))
        return context->original_read(storage, offset, buffer, size);
    const std::uint32_t probe_result = runProbe(*context);
    if (probe_result)
        return probe_result;
    const LayeredFs::MountedView* mount =
        LayeredFs::findView(*context, storage, original_size);
#endif
    if (!mount)
        return context->original_read(storage, offset, buffer, size);

    LayeredFs::OriginalReadContext original = {
        storage, context->original_read,
    };
    LayeredFs::View view = mount->view;
    view.original = &original;
    view.read_original = LayeredFs::readOriginalRange;

    std::uint32_t result = 0;
    if (LayeredFs::readOverlay(view, static_cast<std::uint64_t>(offset),
                               buffer->data, static_cast<std::uint64_t>(size),
                               &result)) {
        return result;
    }
    return context->original_read(storage, offset, buffer, size);
#endif
}

extern "C" std::uint32_t layeredfsSizeDispatch(void* storage,
                                                   std::uint64_t* out_size) {
#if defined(LAYEREDFS_VERSIONED)
    ResidentEntry entry;
    const auto* root = entry.root;
    LayeredFs::currentResidentContext();
    if (root &&
        ((__atomic_load_n(&root->binding_state, __ATOMIC_ACQUIRE) &
          LayeredFs::ResidentBindingsFrozen) ||
         (__atomic_load_n(&root->result, __ATOMIC_ACQUIRE) &
          LayeredFs::ResidentForwardingOnly))) {
        const auto* original = root->fallback;
        return original && original->original_size
            ? original->original_size(storage, out_size) : 0xd401;
    }
    const LayeredFs::ResidentContext* context = root
        ? __atomic_load_n(&root->active, __ATOMIC_ACQUIRE) : nullptr;
#else
    const LayeredFs::ResidentContext* context =
        LayeredFs::currentResidentContext();
#endif
    if (!context || !context->original_size || !context->original_read)
        return 0xd401;

#if defined(LAYEREDFS_VERSIONED)
    const LayeredFs::MountedView* mount = nullptr;
#if defined(LAYEREDFS_BUILTIN)
    mount = LayeredFs::lookupRomfsMount(context->romfs_mounts, storage);
#endif
    if (!mount) mount = LayeredFs::lookupStorage(context->bindings, storage);
    if (mount) {
        *out_size = mount->view.virtual_size;
        return 0;
    }
    return context->original_size(storage, out_size);
#else
    std::uint64_t original_size = 0;
    const std::uint32_t result = context->original_size(storage, &original_size);
    if (result)
        return result;
    const std::uint32_t probe_result = runProbe(*context);
    if (probe_result)
        return probe_result;
#if defined(LAYEREDFS_BOOTSTRAP_ONLY)
    *out_size = original_size;
#else
    const LayeredFs::MountedView* mount =
        LayeredFs::findView(*context, storage, original_size);
    *out_size = mount ? mount->view.virtual_size : original_size;
#endif
    return 0;
#endif
}
