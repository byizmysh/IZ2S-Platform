// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "resident_adapter.hpp"
#include "storage_bindings.hpp"

#include <array>
#include <cassert>
#include <cstring>
#if defined(LAYEREDFS_VERSIONED)
#include <atomic>
#include <thread>
#endif

extern "C" {
const LayeredFs::ResidentContext* layeredfsContext = nullptr;
}

namespace {

struct Storage {
    const char* bytes;
    std::uint64_t size;
    unsigned reads;
};

std::uint32_t originalRead(void* object, std::int64_t offset,
                           const LayeredFs::Buffer* buffer, std::int64_t size) {
    Storage& storage = *static_cast<Storage*>(object);
    storage.reads++;
    if (!buffer || !buffer->data || offset < 0 || size < 0 ||
        static_cast<std::uint64_t>(offset) > storage.size ||
        static_cast<std::uint64_t>(size) >
            storage.size - static_cast<std::uint64_t>(offset) ||
        static_cast<std::uint64_t>(size) > buffer->capacity) {
        return 0x1234;
    }
    std::memcpy(buffer->data, storage.bytes + offset,
                static_cast<std::size_t>(size));
    return 0;
}

std::uint32_t originalSize(void* object, std::uint64_t* out) {
    *out = static_cast<Storage*>(object)->size;
    return 0;
}

struct FakeFile {
    const char* bytes;
    std::uint64_t size;
    std::uint64_t max_read;
    unsigned calls;
    unsigned fail_on_call;
};

std::uint32_t fakeFileRead(void* object, std::uint64_t* out_read,
                           std::int64_t offset,
                           const LayeredFs::FileBuffer* buffer,
                           std::int64_t size, std::uint32_t option) {
    FakeFile& file = *static_cast<FakeFile*>(object);
    file.calls++;
    assert(offset >= 0 && size >= 0 && option == 0);
    assert(buffer && buffer->capacity >= static_cast<std::uint64_t>(size));
    if (file.calls == file.fail_on_call)
        return 0xabba;
    *out_read = 0;
    if (static_cast<std::uint64_t>(offset) >= file.size)
        return 0;
    const std::uint64_t available = file.size - offset;
    const std::uint64_t count = static_cast<std::uint64_t>(size) < available ?
        static_cast<std::uint64_t>(size) : available;
    *out_read = count < file.max_read ? count : file.max_read;
    std::memcpy(buffer->data, file.bytes + offset,
                static_cast<std::size_t>(*out_read));
    return 0;
}

void testFileSource() {
    FakeFile file = {"prefix0123456789", 16, 3, 0, 0};
    LayeredFs::FileSource source = {&file, fakeFileRead, 6, 10};
    std::array<char, 8> output = {};
    assert(LayeredFs::readFileSource(&source, 2, output.data(), 7) == 0);
    assert(std::memcmp(output.data(), "2345678", 7) == 0);
    assert(file.calls == 3);

    file.calls = 0;
    file.fail_on_call = 2;
    assert(LayeredFs::readFileSource(&source, 0, output.data(), 7) ==
           0xabba);
    assert(file.calls == 2);

    file.calls = 0;
    file.fail_on_call = 0;
    file.size = 8;
    assert(LayeredFs::readFileSource(&source, 0, output.data(), 7) != 0);
    assert(LayeredFs::readFileSource(&source, 11, output.data(), 1) != 0);

    file.size = 16;
    LayeredFs::MemorySource original = {
        reinterpret_cast<const std::uint8_t*>("ABCDEFGH"), 8,
    };
    LayeredFs::MemorySource metadata = {
        reinterpret_cast<const std::uint8_t*>("xy"), 2,
    };
    const LayeredFs::Segment segments[] = {
        {2, 4, 1, &source, LayeredFs::readFileSource},
        {10, 2, 0, &metadata, LayeredFs::readMemorySource},
    };
    const LayeredFs::View view = {
        8, 12, segments, 2, &original, LayeredFs::readMemorySource,
    };
    assert(LayeredFs::validateView(view));
    std::array<char, 12> mixed = {};
    std::uint32_t result = 0xffff;
    assert(LayeredFs::readOverlay(view, 0, mixed.data(), mixed.size(),
                                  &result));
    assert(result == 0);
    const char expected[] = {'A', 'B', '1', '2', '3', '4', 'G', 'H',
                             0, 0, 'x', 'y'};
    assert(std::memcmp(mixed.data(), expected, sizeof(expected)) == 0);
}

#if defined(LAYEREDFS_VERSIONED)
struct NativeStorage {
    std::uint64_t wrapper[4];
    std::array<std::uint8_t, 0x200> romfs;
};

std::uint32_t nativeRead(void* object, std::int64_t offset,
                         const LayeredFs::Buffer* buffer,
                         std::int64_t size) {
    const auto& storage = *static_cast<const NativeStorage*>(object);
    if (!buffer || !buffer->data || offset < 0 || size < 0 ||
        static_cast<std::uint64_t>(offset) > storage.romfs.size() ||
        static_cast<std::uint64_t>(size) >
            storage.romfs.size() - static_cast<std::uint64_t>(offset))
        return 0x1234;
    std::memcpy(buffer->data, storage.romfs.data() + offset, size);
    return 0;
}

std::uint32_t nativeSize(void*, std::uint64_t* out) {
    *out = 0x200;
    return 0;
}

std::uint32_t fixedSize(void*, std::uint64_t* out) {
    *out = 8;
    return 0;
}

std::uint32_t identityRead(void*, std::int64_t offset,
                           const LayeredFs::Buffer* buffer,
                           std::int64_t size) {
    static constexpr char Original[] = "ROMFSabc";
    if (!buffer || !buffer->data || offset < 0 || size < 0 ||
        static_cast<std::uint64_t>(offset) > 8 ||
        static_cast<std::uint64_t>(size) >
            8 - static_cast<std::uint64_t>(offset) ||
        static_cast<std::uint64_t>(size) > buffer->capacity)
        return 0x1234;
    std::memcpy(buffer->data, Original + offset, size);
    return 0;
}

void testBindingFreezeRace(const LayeredFs::ResidentContext* fallback) {
    for (unsigned trial = 0; trial < 500; trial++) {
        LayeredFs::ResidentRoot root = {};
        root.active = fallback;
        root.fallback = fallback;
        layeredfsContext = reinterpret_cast<const LayeredFs::ResidentContext*>(
            &root);
        std::atomic<bool> start = false;
        bool reserved = false;
        std::thread binder([&] {
            while (!start.load(std::memory_order_acquire))
                std::this_thread::yield();
            reserved = LayeredFs::reserveResidentBinding(&root);
        });
        std::thread freezer([&] {
            while (!start.load(std::memory_order_acquire))
                std::this_thread::yield();
            const std::uint64_t request = LayeredFs::nextResidentRequest(
                0, LayeredFs::ResidentRequestFreeze);
            __atomic_store_n(&root.request, request, __ATOMIC_RELEASE);
            LayeredFs::currentResidentContext();
        });
        start.store(true, std::memory_order_release);
        binder.join();
        freezer.join();

        const std::uint64_t state = root.binding_state;
        assert(root.processing == 0 && root.completed == root.request);
        if (reserved) {
            assert(state == 1 && root.result == 1);
            LayeredFs::releaseResidentBinding(&root);
            const std::uint64_t request = LayeredFs::nextResidentRequest(
                root.completed, LayeredFs::ResidentRequestFreeze);
            __atomic_store_n(&root.request, request, __ATOMIC_RELEASE);
            LayeredFs::currentResidentContext();
            assert(root.result == 0);
        } else {
            assert(state == LayeredFs::ResidentBindingsFrozen &&
                   root.result == 0);
        }
        assert(root.binding_state == LayeredFs::ResidentBindingsFrozen);
        Storage matching = {"ROMFSabc", 8, 0};
        std::uint64_t size = 0;
        std::uint64_t request = LayeredFs::nextResidentRequest(
            root.completed, LayeredFs::ResidentRequestQuiesce);
        __atomic_store_n(&root.request, request, __ATOMIC_RELEASE);
        assert(layeredfsSizeDispatch(&matching, &size) == 0 && size == 8);
        assert(root.result == 0);
        assert(root.in_flight == 0);

        // A separate hook entry still using an old view prevents recycling.
        root.in_flight = 1;
        request = LayeredFs::nextResidentRequest(
            root.completed, LayeredFs::ResidentRequestQuiesce);
        __atomic_store_n(&root.request, request, __ATOMIC_RELEASE);
        assert(layeredfsSizeDispatch(&matching, &size) == 0 && size == 8);
        assert(root.result == 1);
        assert(root.in_flight == 1);
        root.in_flight = 0;
        request = LayeredFs::nextResidentRequest(
            root.completed, LayeredFs::ResidentRequestThaw);
        __atomic_store_n(&root.request, request, __ATOMIC_RELEASE);
        LayeredFs::currentResidentContext();
        assert(root.binding_state == 0 && root.result == 0);
    }
}
#endif

} // namespace

int main() {
    testFileSource();
    Storage matching = {"ROMFSabc", 8, 0};
    Storage unrelated = {"OTHERabc", 8, 0};
    const std::uint8_t replacement[] = {'x', 'y'};
    LayeredFs::MemorySource source = {replacement, sizeof(replacement)};
    const LayeredFs::Segment segment = {2, 2, 0,
        &source, LayeredFs::readMemorySource};
    const std::uint8_t signature[] = {'R', 'O', 'M', 'F', 'S'};
    const LayeredFs::IdentitySample sample = {0, signature, sizeof(signature)};
    const LayeredFs::MountedView mount = {
        {8, 10, &segment, 1, nullptr, nullptr}, &sample, 1,
    };
    const std::uint8_t other_replacement[] = {'z', 'z'};
    LayeredFs::MemorySource other_source = {
        other_replacement, sizeof(other_replacement),
    };
    const LayeredFs::Segment other_segment = {
        2, 2, 0, &other_source, LayeredFs::readMemorySource,
    };
    const std::uint8_t other_signature[] = {'O', 'T', 'H', 'E', 'R'};
    const LayeredFs::IdentitySample other_sample = {
        0, other_signature, sizeof(other_signature),
    };
    const LayeredFs::MountedView other_mount = {
        {8, 8, &other_segment, 1, nullptr, nullptr}, &other_sample, 1,
    };
#if defined(LAYEREDFS_VERSIONED)
    LayeredFs::StorageBindingTable initial_bindings = {};
    LayeredFs::MountedView initial_mount = mount;
    initial_mount.program_id = 1;
    const LayeredFs::ResidentContext context = {
        originalRead, originalSize, &initial_mount, 1, 0, 0, 0, 0,
        &initial_bindings,
    };
#else
    const LayeredFs::MountedView mounts[] = {mount, other_mount};
    const LayeredFs::ResidentContext context = {
        originalRead, originalSize, mounts, 2, 0, 0, 0, 0,
    };
#endif
    const LayeredFs::View valid_view = {
        8, 10, &segment, 1, &source, LayeredFs::readMemorySource,
    };
    assert(LayeredFs::validateView(valid_view));
#if defined(LAYEREDFS_VERSIONED)
    testBindingFreezeRace(&context);
    LayeredFs::ResidentRoot root = {};
    root.active = &context;
    root.fallback = &context;
    layeredfsContext = reinterpret_cast<const LayeredFs::ResidentContext*>(
        &root);
    assert(LayeredFs::bindStorage(&initial_bindings, &matching, 1,
                                  &initial_mount));
#else
    layeredfsContext = &context;
#endif

    std::uint64_t size = 0;
    assert(layeredfsSizeDispatch(&matching, &size) == 0 && size == 10);
    assert(layeredfsSizeDispatch(&unrelated, &size) == 0 && size == 8);

    std::array<char, 10> output = {};
    const LayeredFs::Buffer buffer = {output.data(), output.size()};
#if defined(LAYEREDFS_VERSIONED)
    root.result = LayeredFs::ResidentForwardingOnly;
    assert(layeredfsSizeDispatch(&matching, &size) == 0 && size == 8);
    assert(layeredfsReadDispatch(&matching, 0, &buffer, 8) == 0);
    assert(std::memcmp(output.data(), "ROMFSabc", 8) == 0);
    root.result = 0;
    // A recycler may already have overwritten the old active table. A
    // frozen entry must use the permanent context without dereferencing it.
    root.binding_state = LayeredFs::ResidentBindingsFrozen;
    root.active = reinterpret_cast<const LayeredFs::ResidentContext*>(1);
    assert(layeredfsSizeDispatch(&matching, &size) == 0 && size == 8);
    assert(layeredfsReadDispatch(&matching, 0, &buffer, 8) == 0);
    assert(std::memcmp(output.data(), "ROMFSabc", 8) == 0);
    root.active = &context;
    root.binding_state = 0;
#endif
    assert(layeredfsReadDispatch(&matching, 0, &buffer, 10) == 0);
    const char expected[] = {'R', 'O', 'x', 'y', 'S', 'a', 'b', 'c', 0, 0};
    assert(std::memcmp(output.data(), expected, sizeof(expected)) == 0);

    assert(layeredfsReadDispatch(&unrelated, 0, &buffer, 8) == 0);
#if defined(LAYEREDFS_VERSIONED)
    assert(std::memcmp(output.data(), "OTHERabc", 8) == 0);
#else
    assert(std::memcmp(output.data(), "OTzzRabc", 8) == 0);
#endif
    assert(layeredfsReadDispatch(&matching, -1, &buffer, 1) == 0x1234);
#if defined(LAYEREDFS_VERSIONED)
    const std::uint8_t newer_bytes[] = {'q', 'r'};
    LayeredFs::MemorySource newer_source = {newer_bytes, sizeof(newer_bytes)};
    LayeredFs::Segment newer_segment = {2, 2, 0,
        &newer_source, LayeredFs::readMemorySource};
    LayeredFs::MountedView newer_mount = mount;
    newer_mount.view.segments = &newer_segment;
    LayeredFs::ResidentContext newer_context = context;
    newer_context.mounts = &newer_mount;
    root.expected = &context;
    root.desired = &newer_context;
    __atomic_store_n(&root.request, 1, __ATOMIC_RELEASE);
    assert(layeredfsReadDispatch(&matching, 0, &buffer, 8) == 0);
    assert(std::memcmp(output.data(), "ROMFSabc", 8) != 0);
    assert(std::memcmp(output.data(), "ROxySabc", 8) == 0);
    assert(root.active == &newer_context);
    assert(root.completed == 1 && root.result == 0);

    root.expected = &context;
    root.desired = &context;
    __atomic_store_n(&root.request, 2, __ATOMIC_RELEASE);
    assert(layeredfsReadDispatch(&matching, 0, &buffer, 8) == 0);
    assert(root.active == &newer_context);
    assert(root.completed == 2 && root.result == 1);
    assert(LayeredFs::releaseStorage(&initial_bindings, &matching));

    std::array<std::uint64_t, 7> backing = {};
    std::array<std::uint64_t, 11> intermediate = {};
    std::array<std::uint64_t, 4> wrapper = {};
    root.wrapper_vtable = 0x56ca0b0ce0ull;
    root.program_backing_vtable = 0x56ca0aabd8ull;
    backing[0] = root.program_backing_vtable;
    backing[5] = 0x0100f2c0115b6000ull;
    intermediate[10] = reinterpret_cast<std::uintptr_t>(backing.data());
    wrapper[0] = root.wrapper_vtable;
    wrapper[2] = reinterpret_cast<std::uintptr_t>(intermediate.data());
    // A successful open binds the view matching the complete owner ID. A
    // later publication cannot change the view held by that storage object.
    LayeredFs::StorageBindingTable bindings = {};
    LayeredFs::MountedView bound_a = mount;
    LayeredFs::MountedView bound_b = other_mount;
    bound_a.program_id = 0x0100f2c0115b6000ull;
    bound_b.program_id = 0x0100c9100b06a000ull;
    bound_b.samples = &sample;
    bound_b.view.original_size = 8;
    bound_b.view.virtual_size = 8;
    const LayeredFs::MountedView bound_mounts[] = {bound_a, bound_b};
    LayeredFs::ResidentContext binding_context = {
        identityRead, fixedSize, bound_mounts, 2, 0, 0, 0, 0, &bindings,
    };
    LayeredFs::ResidentContext empty_context = {
        identityRead, fixedSize, nullptr, 0, 0, 0, 0, 0, &bindings,
    };
    root.active = &binding_context;
    root.fallback = &binding_context;
    wrapper[0] = root.wrapper_vtable;
    backing[5] = bound_a.program_id;
    void* output_slot = wrapper.data();
    layeredfsBindOpenResult(0x1234, &output_slot);
    assert(!LayeredFs::lookupStorage(&bindings, output_slot));
    // An object without the qualified wrapper vtable has no program
    // identity, so a successful open leaves it unbound.
    wrapper[0] = 0x56ca0b0e60ull;
    layeredfsBindOpenResult(0, &output_slot);
    assert(!LayeredFs::lookupStorage(&bindings, output_slot));
    wrapper[0] = root.wrapper_vtable;
    layeredfsBindOpenResult(0, &output_slot);
    assert(LayeredFs::lookupStorage(&bindings, output_slot) ==
           &bound_mounts[0]);
    root.active = &empty_context;
    backing[5] = bound_b.program_id;
    assert(layeredfsSizeDispatch(output_slot, &size) == 0 && size == 10);
    assert(layeredfsReadDispatch(output_slot, 0, &buffer, 8) == 0);
    assert(std::memcmp(output.data(), "ROxySabc", 8) == 0);

    layeredfsRetireStorage(output_slot);
    assert(!LayeredFs::lookupStorage(&bindings, output_slot));
    assert(layeredfsSizeDispatch(output_slot, &size) == 0 && size == 8);
    root.active = &binding_context;
    backing[5] = bound_a.program_id;
    assert(layeredfsSizeDispatch(output_slot, &size) == 0 && size == 8);
    assert(layeredfsReadDispatch(output_slot, 0, &buffer, 8) == 0);
    assert(std::memcmp(output.data(), "ROMFSabc", 8) == 0);
    backing[5] = 0x0100000000005000ull;
    assert(layeredfsSizeDispatch(output_slot, &size) == 0 && size == 8);
    assert(layeredfsReadDispatch(output_slot, 0, &buffer, 8) == 0);
    assert(std::memcmp(output.data(), "ROMFSabc", 8) == 0);
    backing[5] = bound_b.program_id;
    layeredfsBindOpenResult(0, &output_slot);
    assert(LayeredFs::lookupStorage(&bindings, output_slot) ==
           &bound_mounts[1]);
    layeredfsRetireStorage(output_slot);

    // A prepared base-application view binds to the native program without
    // copying the view or parsing RomFS in the FS worker.
    NativeStorage native = {};
    native.wrapper[0] = root.wrapper_vtable;
    native.wrapper[2] = reinterpret_cast<std::uintptr_t>(intermediate.data());
    backing[0] = root.program_backing_vtable;
    constexpr std::uint64_t NativeZeldaId = 0x0400f2c0115b6001ull;
    backing[5] = NativeZeldaId;
    std::memcpy(native.romfs.data(), "ROMF", 4);
    std::memcpy(native.romfs.data() + 0x184, "OLD!", 4);
    const std::uint8_t native_replacement[] = {'N', 'E', 'W', '!'};
    LayeredFs::MemorySource native_source = {
        native_replacement, sizeof(native_replacement),
    };
    const LayeredFs::Segment native_segment = {
        0x184, 4, 0, &native_source, LayeredFs::readMemorySource,
    };
    const LayeredFs::IdentitySample identity = {
        0, native.romfs.data(), 4,
    };
    const LayeredFs::MountedView prepared = {
        {0x200, 0x200, &native_segment, 1, nullptr, nullptr},
        &identity, 1, bound_a.program_id,
    };
    LayeredFs::StorageBindingTable native_bindings = {};
    LayeredFs::ResidentContext native_context = {
        nativeRead, nativeSize, &prepared, 1, 0, 0, 0, 0,
        &native_bindings,
    };
    root.active = &native_context;
    root.fallback = &native_context;
    output_slot = &native;
    layeredfsBindOpenResult(0, &output_slot);
    assert(native_bindings.bound_count == 1);
    assert(native_bindings.entries[0].program_id == NativeZeldaId);
    assert(LayeredFs::lookupStorage(&native_bindings, &native) == &prepared);
    std::array<char, 4> native_output = {};
    const LayeredFs::Buffer native_buffer = {
        native_output.data(), native_output.size(),
    };
    assert(layeredfsReadDispatch(&native, 0x184, &native_buffer, 4) == 0);
    assert(std::memcmp(native_output.data(), "NEW!", 4) == 0);
    layeredfsRetireStorage(&native);
    assert(!LayeredFs::lookupStorage(&native_bindings, &native));

    // An unprepared title opens the native storage without a bound view.
    LayeredFs::ResidentContext unprepared = native_context;
    unprepared.mounts = nullptr;
    unprepared.mount_count = 0;
    root.active = &unprepared;
    layeredfsBindOpenResult(0, &output_slot);
    assert(!LayeredFs::lookupStorage(&native_bindings, &native));
#endif
    layeredfsContext = nullptr;
}
