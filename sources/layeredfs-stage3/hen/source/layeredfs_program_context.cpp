// SPDX-License-Identifier: GPL-2.0-only
#include "layeredfs_program_context.hpp"
#include <kaihen/patch.h>

namespace {

constexpr Result InvalidContext =
    MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr u64 DomainEntrySize = 0x30;

bool isFsPointer(u64 address) {
    return address >= 0x100000000ull && address < 0x8000000000ull &&
           (address & 7) == 0;
}

struct ProcessFields {
    u64 root_address;
    u64 nca_address;
    u64 root_process;
    u64 nca_process;
};

class FsObjectMemory {
  public:
    FsObjectMemory(Service* ro, Handle fs_process, GameMemory& code_memory,
                   const ounce::RetainedMemoryConfig& channel)
        : ro_(ro), fs_process_(fs_process), code_memory_(code_memory),
          channel_(channel) {
        serviceCreate(&storage_.s, channel.storage);
    }

    Result read(u64 address, void* output, u64 size) {
        MemoryInfo info = {};
        R_TRY(ouncehenQueryFsMemory(ro_, fs_process_, address, &info));
        if (info.type == MemType_Heap)
            return ouncehenReadFsHeap(ro_, fs_process_, address,
                                      output, size);
        if (info.type == MemType_CodeMutable ||
            info.type == MemType_CodeStatic) {
            const Result result = ouncehenReadFsCode(
                ro_, fs_process_, address, output, size);
            if (result == InvalidContext &&
                info.type == MemType_CodeMutable)
                return readThroughStorage(address, output, size);
            return result;
        }
        if (info.type == MemType_MappedMemory)
            return readThroughStorage(address, output, size);
        return InvalidContext;
    }

    Result replace(u64 address, const void* expected,
                   const void* replacement, u64 size) {
        MemoryInfo info = {};
        R_TRY(ouncehenQueryFsMemory(ro_, fs_process_, address, &info));
        if (info.type == MemType_Heap)
            return ouncehenReplaceFsHeap(ro_, fs_process_, address,
                                         expected, replacement, size);
        if (info.type == MemType_CodeMutable) {
            u64 observed = 0;
            if (size != sizeof(observed)) return InvalidContext;
            const Result preflight = ouncehenReadFsCode(
                ro_, fs_process_, address, &observed, size);
            if (preflight == InvalidContext)
                return replaceThroughStorage(address, expected,
                                             replacement, size);
            R_TRY(preflight);
            return code_memory_.replace(address, expected,
                                        replacement, size);
        }
        if (info.type == MemType_MappedMemory)
            return replaceThroughStorage(address, expected,
                                         replacement, size);
        return InvalidContext;
    }

  private:
    Result readThroughStorage(u64 address, void* output, u64 size) {
        u64 prior = 0;
        R_TRY(fsStorageRead(&storage_, channel_.pointer_offset,
                            &prior, sizeof(prior)));
        Result result = fsStorageWrite(&storage_, channel_.pointer_offset,
                                       &address, sizeof(address));
        if (R_SUCCEEDED(result))
            result = fsStorageRead(&storage_, channel_.data_offset,
                                   output, size);
        const Result restore = fsStorageWrite(&storage_,
            channel_.pointer_offset, &prior, sizeof(prior));
        return R_FAILED(result) ? result : restore;
    }

    Result replaceThroughStorage(u64 address, const void* expected,
                                 const void* replacement, u64 size) {
        if (size != sizeof(u64)) return InvalidContext;
        u64 observed = 0;
        u64 prior = 0;
        R_TRY(fsStorageRead(&storage_, channel_.pointer_offset,
                            &prior, sizeof(prior)));
        Result result = fsStorageWrite(&storage_, channel_.pointer_offset,
                                       &address, sizeof(address));
        if (R_SUCCEEDED(result))
            result = fsStorageRead(&storage_, channel_.data_offset,
                                   &observed, size);
        if (R_SUCCEEDED(result) &&
            __builtin_memcmp(&observed, expected, size) != 0)
            result = InvalidContext;
        if (R_SUCCEEDED(result))
            result = fsStorageWrite(&storage_, channel_.data_offset,
                                    replacement, size);
        if (R_SUCCEEDED(result)) {
            result = fsStorageRead(&storage_, channel_.data_offset,
                                   &observed, size);
            if (R_SUCCEEDED(result) &&
                __builtin_memcmp(&observed, replacement, size) != 0)
                result = InvalidContext;
        }
        const Result restore = fsStorageWrite(&storage_,
            channel_.pointer_offset, &prior, sizeof(prior));
        return R_FAILED(result) ? result : restore;
    }

    Service* ro_;
    Handle fs_process_;
    GameMemory& code_memory_;
    const ounce::RetainedMemoryConfig& channel_;
    FsStorage storage_ = {};
};

template <typename Memory>
Result locateProcessFields(Memory& memory, u64 domain_table,
                           u32 object_id, ProcessFields* fields) {
    if (!fields || !isFsPointer(domain_table) ||
        !object_id || object_id > 0x10000)
        return InvalidContext;

    const u64 entry = domain_table +
        (static_cast<u64>(object_id) - 1) * DomainEntrySize;
    u64 root = 0;
    R_TRY(memory.read(entry + 0x20, &root, sizeof(root)));
    if (!isFsPointer(root)) return InvalidContext;

    u64 root_process = 0;
    R_TRY(memory.read(root + 0x30, &root_process, sizeof(root_process)));

    // FS root +0x10 is its NCA resolver. FS records the root's process ID
    // when the root is set up, and command 200 needs both identities to
    // match the paused game's process ID.
    u64 nca = 0;
    R_TRY(memory.read(root + 0x10, &nca, sizeof(nca)));
    if (!isFsPointer(nca)) return InvalidContext;

    u64 nca_process = 0;
    R_TRY(memory.read(nca + 0x20, &nca_process, sizeof(nca_process)));
    *fields = {root + 0x30, nca + 0x20, root_process, nca_process};
    return 0;
}

template <typename Memory>
Result restoreProcessField(Memory& memory, u64 address,
                           u64 changed, u64 original) {
    u64 current = 0;
    R_TRY(memory.read(address, &current, sizeof(current)));
    if (current == original) return 0;
    if (current != changed) return InvalidContext;
    return memory.replace(address, &changed, &original,
                          sizeof(original));
}

} // namespace

Result layeredFsOpenRetainedGameRomfs(Service* root, GameMemory& memory,
                                     Service* ro, Handle fs_process,
                                     const ounce::RetainedMemoryConfig& channel,
                                     u64 domain_table, u64 process_id,
                                     LayeredFsGameRomfsRoute route,
                                     FsStorage* storage) {
    if (!root || !serviceIsActive(root) || !ro ||
        !serviceIsActive(ro) || fs_process == INVALID_HANDLE ||
        !process_id || !storage ||
        serviceIsActive(&storage->s))
        return InvalidContext;

    R_TRY(serviceConvertToDomain(root));
    FsObjectMemory field_memory(ro, fs_process, memory, channel);
    ProcessFields fields = {};
    R_TRY(locateProcessFields(field_memory, domain_table, root->object_id,
                             &fields));
    // The retained root is owned by FS. These values were observed on the
    // current console and must be qualified before touching either field.
    if (fields.root_process != 1 ||
        (fields.nca_process != 0 && fields.nca_process != 1))
        return InvalidContext;

    Result result = field_memory.replace(fields.root_address,
                                         &fields.root_process, &process_id,
                                         sizeof(process_id));
    if (R_FAILED(result)) {
        const Result restore = restoreProcessField(
            field_memory, fields.root_address, process_id,
            fields.root_process);
        return R_FAILED(restore) ? restore : result;
    }

    result = field_memory.replace(fields.nca_address, &fields.nca_process,
                                  &process_id, sizeof(process_id));
    if (R_SUCCEEDED(result)) {
        if (route == LayeredFsGameRomfsRoute::ProgramIndexZero) {
            const u8 program_index = 0;
            result = serviceDispatchIn(root, static_cast<u32>(route),
                program_index,
                .out_num_objects = 1,
                .out_objects = &storage->s);
        } else {
            result = serviceDispatch(root, static_cast<u32>(route),
                .out_num_objects = 1,
                .out_objects = &storage->s);
        }
    }
    const Result restore_nca = restoreProcessField(
        field_memory, fields.nca_address, process_id,
        fields.nca_process);
    if (R_FAILED(restore_nca)) result = restore_nca;
    const Result restore_root = restoreProcessField(
        field_memory, fields.root_address, process_id,
        fields.root_process);
    if (R_FAILED(restore_root)) result = restore_root;
    if (R_FAILED(result) && serviceIsActive(&storage->s))
        fsStorageClose(storage);
    return result;
}
