// SPDX-License-Identifier: GPL-2.0-only
#include <cstring>
#include <switch.h>
#include "game_arm.hpp"
#include "layeredfs_heap_channel.hpp"
#include "../../layeredfs/codefs_bindings.hpp"
#include "../../layeredfs/program_id.hpp"
#include "../../common/package.hpp"
#include "../../common/result.hpp"
#include "../../libkaihen/source/cmif_server.hpp"
#include "../../libkaihen/include/kaihen/protocol.h"
#include "../../common/policy_package.hpp"
#include "../../common/sd_writer.hpp"
#include <switch/arm/counter.h>
#include <switch/crypto/sha256.h>

namespace {

constexpr Result UnexpectedState = MAKERESULT(Module_Libnx, LibnxError_BadInput);
/// PM's result for a process ID or program ID that no process has.
constexpr Result ProcessNotFound = MAKERESULT(15, 1);
/// FS's result for a path that does not exist.
constexpr Result PathNotFound = MAKERESULT(2, 1);
/// The content attributes of the game's code file system, in Loader's
/// OpenCodeFileSystem request and in readSignedPolicy.
constexpr u32 GameAttributes = 1;
/// The content attributes of a Switch 1 game's code mount.
constexpr u32 Switch1CodeAttributes = 0;
constexpr u32 NativeNpadRevision = 5;
constexpr char GamePackagePath[] = "@Sdcard:/iz2s/core/bin/game/exefs.nsp";
constexpr char GameMainPath[] = "/iz2s/core/bin/game/main";
constexpr char GamePolicyPath[] = "/iz2s/core/bin/game/main.npdm";
constexpr char GamePackageFile[] = "/iz2s/core/bin/game/exefs.nsp";
constexpr char BootModePath[] = "/dualboot/boot-mode.txt";
constexpr char KaihenPinPath[] = "/dualboot/kaihen-loader.sha256";
constexpr char KaihenCompatPath[] = "/dualboot/kaihen-loader-compat.txt";
constexpr char DefaultBootModePath[] = "/dualboot/defaults/boot-mode.txt";
constexpr char DefaultKaihenPinPath[] = "/dualboot/defaults/kaihen-loader.sha256";
constexpr char DefaultKaihenCompatPath[] = "/dualboot/defaults/kaihen-loader-compat.txt";
constexpr char KaihenMainPath[] = "/kaihen/bin/game/main";
constexpr char KaihenPackagePath[] = "@Sdcard:/dualboot/runtime/kaihen-exefs.nsp";
constexpr char KaihenPackageFile[] = "/dualboot/runtime/kaihen-exefs.nsp";
constexpr char KaihenPackageStage[] = "/dualboot/runtime/kaihen-exefs.nsp.iz2s-new";
constexpr char KaihenPackageBackup[] = "/dualboot/runtime/kaihen-exefs.nsp.iz2s-old";
constexpr char KaihenSnapshotFile[] = "/dualboot/runtime/kaihen-main";
constexpr char KaihenSnapshotStage[] = "/dualboot/runtime/kaihen-main.iz2s-new";
constexpr char KaihenSnapshotBackup[] = "/dualboot/runtime/kaihen-main.iz2s-old";
constexpr Result InvalidKaihenLoader = MAKERESULT(Module_Libnx, LibnxError_BadInput);
/// The first launch tries to capture the game's policy this many times, once
/// a second, while the game runs.
constexpr u32 CaptureAttempts = 20;
constexpr u64 CaptureIntervalNs = 1000000000;
/// How long sampleOverrideButton waits for each controller to post a new
/// sample.
constexpr u64 InputSampleIntervalNs = 50000000;

/// Switch 2 games and Switch 2 Editions (04 IDs) and Switch 1 games (01).
bool isApplicationProgram(u64 program_id) {
    return LayeredFs::isApplicationProgramId(program_id);
}

/// The value of a fault trace: the trace point that preceded the fault in the
/// high half, and that point's value (or the gate step that failed) in the low.
u32 faultCause(u32 point, u32 value) {
    return (point << 16) | (value & 0xffff);
}

bool containsEntry(const ounce::DomainEntry entries[ounce::MaxDomainEntries], u32 count,
                   u64 address) {
    for (u32 index = 0; index < count; index++) {
        if (entries[index].address == address) {
            return true;
        }
    }
    return false;
}

Result readSmallSdFile(Handle root, const char* path, char* text, size_t capacity,
                       size_t* out_size) {
    SdReader reader;
    u64 size = 0;
    Result rc = reader.begin(root, path, &size);
    if (R_FAILED(rc)) return rc;
    if (!size || size > capacity) return InvalidKaihenLoader;
    u64 count = 0;
    rc = reader.read(text, static_cast<size_t>(size), &count);
    if (R_SUCCEEDED(rc) && count != size) rc = InvalidKaihenLoader;
    if (R_SUCCEEDED(rc)) *out_size = static_cast<size_t>(size);
    return rc;
}

Iz2sBootMode readBootMode(Handle root) {
    char text[32] = {};
    size_t size = 0;
    Result rc = readSmallSdFile(root, BootModePath, text, sizeof(text), &size);
    // Missing user preference selects the packaged default. A damaged or
    // unreadable preference must not silently turn on another mode.
    if (rc == PathNotFound)
        rc = readSmallSdFile(root, DefaultBootModePath, text, sizeof(text), &size);
    if (R_FAILED(rc))
        return Iz2sBootMode::Iz2s;
    return iz2sParseBootMode(text, size);
}

Result verifyKaihenMain(Handle root, u64* out_size, u8 expected[32]) {
    char pin[65] = {}, compatibility[96] = {};
    size_t pin_size = 0, compatibility_size = 0;
    Result pin_rc = readSmallSdFile(root, KaihenPinPath, pin,
                                    sizeof(pin), &pin_size);
    Result compatibility_rc = readSmallSdFile(root, KaihenCompatPath,
                                              compatibility,
                                              sizeof(compatibility),
                                              &compatibility_size);
    // A user receipt is one pair. Never mix a partial override with static
    // defaults: an old hash and a new protocol must not be joined together.
    const Iz2sReceiptSource source = iz2sSelectReceiptSource(
        pin_rc == PathNotFound, compatibility_rc == PathNotFound);
    if (source == Iz2sReceiptSource::Defaults) {
        pin_rc = readSmallSdFile(root, DefaultKaihenPinPath, pin,
                                 sizeof(pin), &pin_size);
        compatibility_rc = readSmallSdFile(root, DefaultKaihenCompatPath,
                                            compatibility,
                                            sizeof(compatibility),
                                            &compatibility_size);
    } else if (source == Iz2sReceiptSource::Reject) {
        return InvalidKaihenLoader;
    }
    R_TRY(pin_rc);
    R_TRY(compatibility_rc);
    u8 required[32] = {};
    u32 protocol = 0;
    if (!iz2sParseSha256Pin(pin, pin_size, expected) ||
        !iz2sParseCompatReceipt(compatibility, compatibility_size, &protocol,
                                required) ||
        protocol != HEN_PROTOCOL_VERSION || std::memcmp(expected, required, 32))
        return InvalidKaihenLoader;

    SdReader reader;
    u64 size = 0;
    R_TRY(reader.begin(root, KaihenMainPath, &size));
    if (size < 0x100 || size > 32 * 1024 * 1024) return InvalidKaihenLoader;
    u8 header[0x100] = {};
    u64 count = 0;
    Result rc = reader.read(header, sizeof(header), &count);
    if (R_FAILED(rc)) return rc;
    if (count != sizeof(header) || !iz2sValidNsoHeader(header, size))
        return InvalidKaihenLoader;
    Sha256Context hash;
    sha256ContextCreate(&hash);
    sha256ContextUpdate(&hash, header, sizeof(header));
    u8 buffer[0x1000];
    u64 remaining = size - sizeof(header);
    while (remaining) {
        const size_t wanted = remaining < sizeof(buffer)
            ? static_cast<size_t>(remaining) : sizeof(buffer);
        rc = reader.read(buffer, wanted, &count);
        if (R_FAILED(rc)) return rc;
        if (count != wanted) return InvalidKaihenLoader;
        sha256ContextUpdate(&hash, buffer, wanted);
        remaining -= count;
    }
    u8 actual[32] = {};
    sha256ContextGetHash(&hash, actual);
    if (std::memcmp(expected, actual, sizeof(actual))) return InvalidKaihenLoader;
    *out_size = size;
    return 0;
}

Result verifyKaihenPackage(Handle root, const char* path, u64 main_size,
                           const SignedPolicy& policy, const u8 expected[32]) {
    constexpr u64 header_size = 16 + 2 * 24 + sizeof("main") + sizeof("main.npdm");
    const u64 policy_offset = (main_size + 0x1f) & ~u64(0x1f);
    const u64 package_size = header_size + policy_offset + policy.size;
    SdReader reader;
    u64 size = 0;
    R_TRY(reader.begin(root, path, &size));
    if (size != package_size) return InvalidKaihenLoader;
    u8 header[header_size] = {};
    u64 count = 0;
    Result rc = reader.read(header, sizeof(header), &count);
    if (R_FAILED(rc)) return rc;
    if (count != sizeof(header)) return InvalidKaihenLoader;
    // The local package can be reused only when its whole PFS0 header is
    // exactly the one produced by writeExeFsPackage.
    u8 expected_header[header_size] = {};
    std::memcpy(expected_header, "PFS0", 4);
    const u32 files = 2, names_size = 15, policy_name = 5;
    const u64 policy_size = policy.size;
    std::memcpy(expected_header + 4, &files, sizeof(files));
    std::memcpy(expected_header + 8, &names_size, sizeof(names_size));
    std::memcpy(expected_header + 24, &main_size, sizeof(main_size));
    std::memcpy(expected_header + 40, &policy_offset, sizeof(policy_offset));
    std::memcpy(expected_header + 48, &policy_size, sizeof(policy_size));
    std::memcpy(expected_header + 56, &policy_name, sizeof(policy_name));
    std::memcpy(expected_header + 64, "main\0main.npdm\0", names_size);
    if (std::memcmp(header, expected_header, sizeof(header)))
        return InvalidKaihenLoader;

    Sha256Context hash;
    sha256ContextCreate(&hash);
    u8 buffer[0x1000];
    u64 remaining = main_size;
    while (remaining) {
        const size_t wanted = remaining < sizeof(buffer)
            ? static_cast<size_t>(remaining) : sizeof(buffer);
        rc = reader.read(buffer, wanted, &count);
        if (R_FAILED(rc)) return rc;
        if (count != wanted) return InvalidKaihenLoader;
        sha256ContextUpdate(&hash, buffer, wanted);
        remaining -= count;
    }
    u8 actual[32] = {};
    sha256ContextGetHash(&hash, actual);
    if (std::memcmp(actual, expected, sizeof(actual))) return InvalidKaihenLoader;

    remaining = policy_offset - main_size;
    if (remaining) {
        rc = reader.read(buffer, static_cast<size_t>(remaining), &count);
        if (R_FAILED(rc)) return rc;
        if (count != remaining) return InvalidKaihenLoader;
        for (size_t index = 0; index < count; index++)
            if (buffer[index] != 0) return InvalidKaihenLoader;
    }
    remaining = policy.size;
    size_t policy_offset_read = 0;
    while (remaining) {
        const size_t wanted = remaining < sizeof(buffer)
            ? static_cast<size_t>(remaining) : sizeof(buffer);
        rc = reader.read(buffer, wanted, &count);
        if (R_FAILED(rc)) return rc;
        if (count != wanted ||
            std::memcmp(buffer, policy.bytes + policy_offset_read, wanted))
            return InvalidKaihenLoader;
        remaining -= count;
        policy_offset_read += wanted;
    }
    return 0;
}

Result sdFilePresent(FsFileSystem* fs, const char* path, bool* present) {
    FsDirEntryType type = FsDirEntryType_File;
    const Result rc = fsFsGetEntryType(fs, path, &type);
    if (rc == PathNotFound) { *present = false; return 0; }
    if (R_FAILED(rc)) return rc;
    if (type != FsDirEntryType_File) return InvalidKaihenLoader;
    *present = true;
    return 0;
}

Result publishStagedFile(Handle root, const char* stage_path,
                         const char* file_path, const char* backup_path) {
    Service proxy = {};
    serviceCreate(&proxy, root);
    proxy.own_handle = false;
    FsFileSystem fs = {};
    Result rc = serviceDispatch(&proxy, 18,
        .out_num_objects = 1, .out_objects = &fs.s);
    if (R_FAILED(rc)) return rc;
    const Result result = [&]() -> Result {
        bool staged = false, current = false, backup = false;
        R_TRY(sdFilePresent(&fs, stage_path, &staged));
        R_TRY(sdFilePresent(&fs, file_path, &current));
        R_TRY(sdFilePresent(&fs, backup_path, &backup));
        if (!staged) return InvalidKaihenLoader;
        if (current && backup) {
            R_TRY(fsFsDeleteFile(&fs, backup_path));
            backup = false;
        }
        if (current) {
            R_TRY(fsFsRenameFile(&fs, file_path, backup_path));
            backup = true;
        }
        rc = fsFsRenameFile(&fs, stage_path, file_path);
        if (R_FAILED(rc)) {
            if (backup) fsFsRenameFile(&fs, backup_path, file_path);
            fsFsCommit(&fs);
            return rc;
        }
        rc = fsFsCommit(&fs);
        if (R_FAILED(rc)) {
            fsFsDeleteFile(&fs, file_path);
            if (backup) fsFsRenameFile(&fs, backup_path, file_path);
            fsFsCommit(&fs);
            return rc;
        }
        if (backup) {
            R_TRY(fsFsDeleteFile(&fs, backup_path));
            R_TRY(fsFsCommit(&fs));
        }
        return 0;
    }();
    fsFsClose(&fs);
    return result;
}

Result publishKaihenSnapshot(Handle root, u64 size, const u8 expected[32]) {
    // The pinned source has already been checked. An unchanged private
    // snapshot needs no SD write on subsequent launches.
    {
        SdReader existing;
        u64 existing_size = 0;
        const Result open = existing.begin(root, KaihenSnapshotFile, &existing_size);
        if (open != PathNotFound) {
            R_TRY(open);
            if (existing_size == size) {
                Sha256Context hash;
                sha256ContextCreate(&hash);
                u8 buffer[0x1000];
                u64 remaining = size;
                bool complete = true;
                while (remaining) {
                    const size_t wanted = remaining < sizeof(buffer)
                        ? static_cast<size_t>(remaining) : sizeof(buffer);
                    u64 count = 0;
                    R_TRY(existing.read(buffer, wanted, &count));
                    if (count != wanted) { complete = false; break; }
                    sha256ContextUpdate(&hash, buffer, wanted);
                    remaining -= count;
                }
                u8 actual[32] = {};
                if (complete) sha256ContextGetHash(&hash, actual);
                if (complete && !std::memcmp(expected, actual, sizeof(actual)))
                    return 0;
            }
        }
    }
    SdReader source;
    u64 source_size = 0;
    R_TRY(source.begin(root, KaihenMainPath, &source_size));
    if (source_size != size) return InvalidKaihenLoader;
    SdWriter writer;
    R_TRY(writer.begin(root, KaihenSnapshotStage, size));
    u8 buffer[0x1000];
    u64 remaining = size;
    while (remaining) {
        const size_t wanted = remaining < sizeof(buffer)
            ? static_cast<size_t>(remaining) : sizeof(buffer);
        u64 count = 0;
        R_TRY(source.read(buffer, wanted, &count));
        if (count != wanted) return InvalidKaihenLoader;
        R_TRY(writer.write(buffer, wanted));
        remaining -= count;
    }
    R_TRY(writer.finish());
    source.close();

    // Hash bytes read back from SD, rather than the source stream that was
    // copied. Only a complete, verified snapshot may become FS's rtld.
    SdReader staged;
    u64 staged_size = 0;
    R_TRY(staged.begin(root, KaihenSnapshotStage, &staged_size));
    if (staged_size != size) return InvalidKaihenLoader;
    Sha256Context hash;
    sha256ContextCreate(&hash);
    remaining = size;
    while (remaining) {
        const size_t wanted = remaining < sizeof(buffer)
            ? static_cast<size_t>(remaining) : sizeof(buffer);
        u64 count = 0;
        R_TRY(staged.read(buffer, wanted, &count));
        if (count != wanted) return InvalidKaihenLoader;
        sha256ContextUpdate(&hash, buffer, wanted);
        remaining -= count;
    }
    u8 actual[32] = {};
    sha256ContextGetHash(&hash, actual);
    if (std::memcmp(expected, actual, sizeof(actual))) return InvalidKaihenLoader;
    staged.close();
    return publishStagedFile(root, KaihenSnapshotStage, KaihenSnapshotFile,
                             KaihenSnapshotBackup);
}

Result prepareKaihenPackage(Handle root) {
    u64 main_size = 0;
    u8 digest[32] = {};
    R_TRY(verifyKaihenMain(root, &main_size, digest));
    R_TRY(publishKaihenSnapshot(root, main_size, digest));
    SignedPolicy policy = {};
    R_TRY(readSavedPolicy(root, GamePolicyPath, &policy));
    // Reuse a previous HEN-owned package only when both the pinned main and
    // this game's signed policy still match byte for byte. Otherwise rebuild
    // it from the verified private snapshot, not the FTP-updatable source.
    if (R_SUCCEEDED(verifyKaihenPackage(root, KaihenPackageFile,
                                        main_size, policy, digest))) return 0;
    R_TRY(writeExeFsPackage(root, KaihenSnapshotFile, KaihenPackageStage, policy));
    R_TRY(verifyKaihenPackage(root, KaihenPackageStage,
                              main_size, policy, digest));
    return publishStagedFile(root, KaihenPackageStage, KaihenPackageFile,
                             KaihenPackageBackup);
}

} // namespace

GameArm::~GameArm() {
    if (input_ready_) {
        hidExit();
    }
    ounce::closeHandle(&filesystem_root_);
    ounce::closeHandle(&loader_root_);
    ounce::closeHandle(&monitor_);
    ounce::closeHandle(&reader_session_);
    ounce::closeHandle(&filesystem_process_);
    ounce::closeHandle(&filesystem_notifier_);
    ounce::closeHandle(&memory_config_.storage);
    for (Handle& worker : gate_config_.workers) {
        ounce::closeHandle(&worker);
    }
    ounce::closeHandle(&gate_config_.server_copy);
    ounce::closeHandle(&gate_config_.event_read);
    ounce::closeHandle(&gate_config_.event_write);
}

Result GameArm::configure(const HenGameConfig& config) {
    R_UNLESS(!started_, UnexpectedState);
    R_UNLESS(!configured_, UnexpectedState);
    R_UNLESS(config.bootstrap_restore_pending <= 1, UnexpectedState);

    configuration_ = config;
    bootstrap_restore_pending_ = config.bootstrap_restore_pending != 0;
    memory_config_.data_offset = config.data_offset;
    memory_config_.pointer_offset = config.pointer_offset;
    gate_config_.server = config.server;
    gate_config_.vptr = config.vptr;
    gate_config_.domain = config.domain;
    gate_config_.metadata = config.metadata;
    gate_config_.request = config.request;
    gate_config_.receive = config.receive;
    gate_config_.original_wait = config.original_wait;
    gate_config_.park = config.park;
    std::memcpy(gate_config_.waiters, config.waiters, sizeof(config.waiters));
    mount_config_.table = config.table;
    mount_config_.domain = config.domain;
    mount_config_.root_id = config.loader_root_id;
    configured_ = true;
    R_SUCCEED();
}

Result GameArm::adoptHandles0(const Handle handles[8]) {
    R_UNLESS(configured_, UnexpectedState);
    R_UNLESS(!started_, UnexpectedState);
    R_UNLESS(!handles0_, UnexpectedState);

    memory_config_.storage = handles[0];
    std::memcpy(gate_config_.workers, handles + 1, sizeof(gate_config_.workers));
    handles0_ = true;
    R_SUCCEED();
}

Result GameArm::adoptHandles1(const Handle handles[7]) {
    R_UNLESS(configured_, UnexpectedState);
    R_UNLESS(!started_, UnexpectedState);
    R_UNLESS(!handles1_, UnexpectedState);

    gate_config_.server_copy = handles[0];
    gate_config_.event_read = handles[1];
    gate_config_.event_write = handles[2];
    monitor_ = handles[3];
    reader_session_ = handles[4];
    filesystem_process_ = handles[5];
    filesystem_notifier_ = handles[6];
    handles1_ = true;
    R_SUCCEED();
}

bool GameArm::processExists(u64 process_id) {
    if (monitor_ == INVALID_HANDLE) {
        return true;
    }
    // The same session that openPackage installs for game arming.
    serviceCreate(pmdmntGetServiceSession(), monitor_);
    u64 program_id = 0;
    return pmdmntGetProgramId(&program_id, process_id) != ProcessNotFound;
}

Result GameArm::adoptLoaderRoot(Handle root) {
    R_UNLESS(configured_, UnexpectedState);
    R_UNLESS(!started_, UnexpectedState);
    R_UNLESS(loader_root_ == INVALID_HANDLE, UnexpectedState);
    R_UNLESS(root != INVALID_HANDLE, UnexpectedState);

    loader_root_ = root;
    R_SUCCEED();
}

Result GameArm::start(Handle filesystem_root, Handle bootstrap_process) {
    R_UNLESS(configured_, UnexpectedState);
    R_UNLESS(handles0_, UnexpectedState);
    R_UNLESS(handles1_, UnexpectedState);
    R_UNLESS(!started_, UnexpectedState);
    R_UNLESS(loader_root_ != INVALID_HANDLE, UnexpectedState);
    R_UNLESS(filesystem_root != INVALID_HANDLE, UnexpectedState);
    R_UNLESS(bootstrap_process != INVALID_HANDLE, UnexpectedState);

    SignedPolicy saved = {};
    Result rc = readSavedPolicy(filesystem_root, GamePolicyPath, &saved);
    if (R_SUCCEEDED(rc)) {
        R_TRY(writeExeFsPackage(filesystem_root, GameMainPath, GamePackageFile, saved));
        policy_ready_ = true;
        trace_.write(GameTracePoint_SavedPolicyReady);
    } else if (rc != PathNotFound) {
        return rc;
    }
    R_TRY(initializeInput());
    filesystem_root_ = filesystem_root;
    bootstrap_barrier_.adopt(bootstrap_process);
    trace_.write(GameTracePoint_WaitBridgeExit);
    started_ = true;
    state_ = State::OpenPackage;
    status_.phase = HenGamePhase_OpeningPackage;
    return 0;
}

Result GameArm::setLayeredFsBindingTable(u64 address) {
    R_UNLESS(started_ && memory_ && state_ == State::WaitForInput,
             UnexpectedState);
    R_UNLESS(!layeredfs_binding_table_ && address && !(address & 7),
             UnexpectedState);
    layeredfs_binding_table_ = address;
    return 0;
}

bool GameArm::canInstallLayeredFs() const {
    return started_ && memory_ && state_ == State::WaitForInput &&
        !bootstrap_barrier_.pending();
}

Handle GameArm::filesystemProcessHandle() const {
    return filesystem_process_;
}

u64 GameArm::filesystemDomainTable() const {
    return mount_config_.table;
}

const ounce::RetainedMemoryConfig& GameArm::memoryChannel() const {
    return memory_config_;
}

/// Names the Switch 1 game whose code mounts serve nx-hbloader as rtld, or
/// clears it with zero (codefs_bindings.hpp homebrew_program_id).
Result GameArm::publishHomebrewProgram(u64 program_id, bool kaihen) {
    if (!layeredfs_binding_table_) {
        return program_id ? MAKERESULT(Module_Libnx, LibnxError_NotInitialized) : 0;
    }
    const u64 address = layeredfs_binding_table_ +
        offsetof(LayeredFs::CodeFsBindingTable, homebrew_program_id);
    const u64 published = LayeredFs::encodeHomebrewProgram(program_id, kaihen);
    LayeredFsHeapChannel channel(memory_config_.storage,
                                 memory_config_.pointer_offset,
                                 memory_config_.data_offset);
    R_TRY(channel.begin());
    Result rc = channel.write(address, &published, sizeof(published));
    if (R_SUCCEEDED(rc)) {
        u64 observed = 0;
        rc = channel.read(address, &observed, sizeof(observed));
        if (R_SUCCEEDED(rc) && observed != published) rc = UnexpectedState;
    }
    const Result restore = channel.restore();
    if (R_FAILED(rc)) return rc;
    if (R_FAILED(restore)) return restore;
    published_homebrew_program_ = published;
    return 0;
}

Result GameArm::publishCodeFsDonor(u64 object) {
    if (!layeredfs_binding_table_) return 0;
    const u64 address = layeredfs_binding_table_ +
        offsetof(LayeredFs::CodeFsBindingTable, excluded_donor_object);
    LayeredFsHeapChannel channel(memory_config_.storage,
                                 memory_config_.pointer_offset,
                                 memory_config_.data_offset);
    R_TRY(channel.begin());

    u64 observed = 0;
    Result rc = channel.read(address, &observed, sizeof(observed));
    if (R_SUCCEEDED(rc) && observed != published_donor_object_)
        rc = UnexpectedState;
    if (R_SUCCEEDED(rc))
        rc = channel.write(address, &object, sizeof(object));
    if (R_SUCCEEDED(rc)) {
        rc = channel.read(address, &observed, sizeof(observed));
        if (R_SUCCEEDED(rc) && observed != object)
            rc = UnexpectedState;
    }
    const Result restore = channel.restore();
    if (R_FAILED(restore)) return restore;
    if (R_SUCCEEDED(rc)) published_donor_object_ = object;
    return rc;
}

HenGameStatus GameArm::status() const {
    return status_;
}

void GameArm::fault(Result result) {
    const GameTraceSnapshot previous = trace_.snapshot();
    const u32 cause = gate_failure_step_
                          ? faultCause(GameTracePoint_AfterStep, gate_failure_step_)
                          : faultCause(previous.point, previous.value);
    trace_.write(GameTracePoint_Fault, result, cause);
    status_.result = result;
    status_.phase = HenGamePhase_Fault;
    state_ = State::Fault;
}

void GameArm::step() {
    // Restore a pending Loader receipt as before, but do not arm a new game
    // or install LayeredFS while the acquisition application still runs.
    if (started_ && state_ != State::Fault && bootstrap_barrier_.pending()) {
        const Result result = bootstrap_barrier_.poll(
            armGetSystemTick(), armNsToTicks(250000000));
        if (R_FAILED(result)) { fault(result); return; }
        if (!bootstrap_barrier_.pending()) {
            trace_.write(GameTracePoint_BridgeExited);
            if (state_ == State::WaitForInput)
                status_.phase = HenGamePhase_WaitingForGame;
            // Yield one existing-loop pass: LayeredFS must see the newly
            // opened barrier before an already-held R can park Loader.
            return;
        }
    }
    Result rc = 0;
    switch (state_) {
    case State::Inactive:
    case State::Fault:
        return;
    case State::OpenPackage:
        rc = openPackage();
        break;
    case State::WaitForInput:
        rc = waitForInput();
        break;
    case State::ParkGate:
        rc = parkGate();
        break;
    case State::WaitRequest:
        rc = receiveGameMount();
        break;
    case State::WaitProcess:
        rc = waitForProcess();
        break;
    case State::CapturePolicy:
        rc = capturePolicy();
        break;
    case State::WaitExit:
        rc = pollProcessExit();
        break;
    case State::RecoveringGate: {
        const Result gate_result = gate_->restore(1);
        const Result memory_result = memory_->restore();
        const Result restore_result = R_FAILED(gate_result) ? gate_result : memory_result;
        if (restore_result != last_restore_result_) {
            trace_.write(GameTracePoint_GateRecovery, restore_result,
                         gate_->diagnosticStep());
            last_restore_result_ = restore_result;
        }
        if (R_SUCCEEDED(restore_result)) {
            trace_.write(GameTracePoint_GateRestored, 0, gate_->diagnosticStep());
            if (R_FAILED(recovery_primary_result_) && recovery_target_ == State::Fault) {
                fault(recovery_primary_result_);
            } else {
                status_.result = recovery_primary_result_;
                resumeAfterRestore(recovery_target_);
            }
        }
        break;
    }
    }
    if (R_FAILED(rc)) {
        fault(rc);
    }
}

Result GameArm::openPackage() {
    if (!memory_) {
        trace_.write(GameTracePoint_WorkerEntered);
        Service* monitor = pmdmntGetServiceSession();
        serviceCreate(monitor, monitor_);
        trace_.write(GameTracePoint_MonitorReady);

        memory_.emplace(memory_config_, reader_session_, filesystem_process_);
        Result rc = memory_->begin();
        trace_.write(GameTracePoint_MemoryReady, rc);
        if (R_FAILED(rc)) {
            return rc;
        }
    }

    trace_.write(GameTracePoint_CycleEntered);
    // A launch that never made its process must not leave the next launch
    // of that game running nx-hbloader.
    if (published_homebrew_program_) R_TRY(publishHomebrewProgram(0));
    status_.phase = HenGamePhase_OpeningPackage;
    status_.result = 0;
    status_.mounts = 0;
    status_.process_id = 0;
    first_ = {};
    code_ = {};
    first_closed_ = false;
    frontend_choice_.reset();
    kaihen_package_selected_ = false;
    active_title_ = 0;
    active_storage_ = 0;
    capture_pending_ = false;
    gate_failure_step_ = 0;
    step_started_ = false;
    before_step_count_ = 0;
    current_mount_ = mount_config_;
    gate_.emplace(*memory_, gate_config_);
    mount_.emplace(*memory_, current_mount_);
    if (bootstrap_restore_pending_) {
        // Bootstrap left the original Loader wait installed and its park
        // event signalled. Keep that event until this server's receipt is
        // observed. The current application may be the SmileBASIC bridge or
        // the stock game that supplied the receipt; wait for it to exit.
        gate_->adoptPendingReceipt();
        bootstrap_restore_pending_ = false;
        allow_bridge_process_ = true;
        recovery_primary_result_ = 0;
        recovery_target_ = State::WaitProcess;
        state_ = State::RecoveringGate;
        status_.phase = HenGamePhase_RecoveringGate;
        return 0;
    }
    state_ = State::WaitForInput;
    status_.phase = bootstrap_barrier_.pending()
        ? HenGamePhase_WaitingForBridgeExit : HenGamePhase_WaitingForGame;
    return 0;
}

Result GameArm::waitForInput() {
    if (bootstrap_barrier_.pending()) return 0;
    frontend_choice_.reset();
    if (sampleOverrideButton() != InputChoice::Pressed) {
        return 0;
    }
    const unsigned buttons = frontend_choice_.take();
    const bool left_only = buttons == 1;
    const bool both_bumpers = buttons == 2;
    Iz2sBootMode mode = Iz2sBootMode::Iz2s;
    if (left_only) {
        // L alone is a DualBoot modifier. In every other mode it keeps its
        // ordinary game behavior and does not park Loader.
        mode = readBootMode(filesystem_root_);
        if (!iz2sArmsLaunch(mode, left_only)) return 0;
    }

    if (!policy_ready_) {
        // The first R launch stays stock. PM identifies the running title,
        // then its live CodeFS supplies the signed policy for later launches.
        capture_pending_ = true;
        capture_attempts_ = 0;
        capture_next_tick_ = 0;
        trace_.write(GameTracePoint_FirstLaunchCapture);
        state_ = State::WaitProcess;
        status_.phase = HenGamePhase_WaitingForProcess;
        return 0;
    }
    kaihen_package_selected_ = false;
    if (!left_only) mode = readBootMode(filesystem_root_);
    if (iz2sUseKaihenLoader(mode, left_only, both_bumpers)) {
        // Only this explicit branch reads the separately updated Kaihen
        // executable or writes its package. An invalid pin, protocol or NSO
        // falls back to the existing IZ2S package before Loader is parked.
        const Result selected = prepareKaihenPackage(filesystem_root_);
        if (R_SUCCEEDED(selected)) {
            kaihen_package_selected_ = true;
        } else {
            trace_.write(GameTracePoint_KaihenLoaderRejected, selected);
        }
    }
    state_ = State::ParkGate;
    status_.phase = HenGamePhase_Parking;
    return 0;
}

Result GameArm::parkGate() {
    status_.phase = HenGamePhase_Parking;
    Result rc = gate_->park();
    trace_.write(GameTracePoint_GateParked, rc, gate_->diagnosticStep());
    if (R_FAILED(rc)) {
        return restoreGate(rc);
    }
    status_.phase = HenGamePhase_WaitingForGame;
    state_ = State::WaitRequest;
    trace_.write(GameTracePoint_ReceiveLoop);
    return 0;
}

Result GameArm::inspectGameRequest(const u8 request[ounce::LoaderRequestSize],
                                   GameRequest& kind, u64& title, u8& storage) const {
    kind = GameRequest::Other;
    title = 0;
    storage = 0;
    ounce::CodeMountRequest decoded;
    const Result rc = ounce::decodeCodeMountRequest(request, mount_config_.root_id, decoded);
    if (R_FAILED(rc)) {
        return UnexpectedState;
    }
    // Any application from any storage: the R selection decides which launch
    // is armed, not the title.
    const ounce::CodeMountArguments& arguments = decoded.arguments;
    if (!decoded.open_code || !isApplicationProgram(arguments.program_id)) {
        return 0;
    }
    title = arguments.program_id;
    storage = arguments.storage_id;
    if (arguments.content_attributes == GameAttributes) {
        kind = GameRequest::Game;
    } else if ((title >> 56) == 0x01 &&
               arguments.content_attributes == Switch1CodeAttributes) {
        kind = GameRequest::Switch1Game;
    } else {
        kind = GameRequest::UnsupportedGame;
    }
    return 0;
}

Result GameArm::initializeInput() {
    R_TRY(hidInitialize());
    input_ready_ = true;

    // Configure the pad set; on any failure the single cleanup below runs.
    // HEN's migration role used revision 5 in the live Npad probe. The
    // libounce client sends the native HID commands and returns their Result.
    const auto configure = [&]() -> Result {
        R_TRY(hidActivateNpadWithRevision(NativeNpadRevision));
        const u32 styles = HidNpadStyleSet_NpadStandard | HidNpadStyleTag_NpadSystemExt;
        R_TRY(hidSetSupportedNpadStyleSet(styles));
        const HidNpadIdType ids[] = {
            HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3,
            HidNpadIdType_No4, HidNpadIdType_No5, HidNpadIdType_No6,
            HidNpadIdType_No7, HidNpadIdType_No8, HidNpadIdType_Handheld,
        };
        return hidSetSupportedNpadIdType(ids, sizeof(ids) / sizeof(ids[0]));
    };
    const Result rc = configure();
    if (R_FAILED(rc)) {
        hidExit();
        input_ready_ = false;
    }
    return rc;
}

GameArm::InputChoice GameArm::sampleOverrideButton() {
    constexpr HidNpadIdType ids[] = {
        HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3,
        HidNpadIdType_No4, HidNpadIdType_No5, HidNpadIdType_No6,
        HidNpadIdType_No7, HidNpadIdType_No8, HidNpadIdType_Handheld,
    };
    u64 previous[sizeof(ids) / sizeof(ids[0])] = {};
    bool baseline_valid[sizeof(ids) / sizeof(ids[0])] = {};
    for (size_t index = 0; index < sizeof(ids) / sizeof(ids[0]); index++) {
        HidNpadSystemExtState state = {};
        if (hidGetNpadStatesSystemExt(ids[index], &state, 1) == 1 &&
            (state.attributes & HidNpadAttribute_IsConnected) &&
                   state.sampling_number != 0) {
            previous[index] = state.sampling_number;
            baseline_valid[index] = true;
        }
    }
    svcSleepThread(InputSampleIntervalNs);
    bool fresh = false;
    bool incomplete = false;
    unsigned best_priority = 0;
    size_t best_index = 0;
    Iz2sLaunchButtons best_buttons = {};
    for (size_t index = 0; index < sizeof(ids) / sizeof(ids[0]); index++) {
        HidNpadSystemExtState state = {};
        if (!baseline_valid[index]) {
            const bool observed = hidGetNpadStatesSystemExt(ids[index], &state, 1) == 1;
            if (!observed || (state.attributes & HidNpadAttribute_IsConnected)) {
                incomplete = true;
            }
            continue;
        }
        if (hidGetNpadStatesSystemExt(ids[index], &state, 1) != 1 ||
            state.sampling_number <= previous[index] ||
            !(state.attributes & HidNpadAttribute_IsConnected)) {
            incomplete = true;
            continue;
        }
        fresh = true;
        const bool primary = (state.buttons & override_button_) != 0;
        const bool held_r = (state.buttons & HidNpadButton_R) != 0;
        const bool held_l = (state.buttons & HidNpadButton_L) != 0;
        const Iz2sLaunchButtons buttons = iz2sSelectButtons(
            override_button_ == HidNpadButton_R, primary, held_r, held_l);
        const unsigned priority = iz2sButtonPriority(buttons);
        if (priority > best_priority) {
            best_priority = priority;
            best_index = index;
            best_buttons = buttons;
        }
    }
    if (best_priority) {
        // One controller supplies one coherent chord. Reading all already
        // configured pads prevents a lower-priority L sample from winning
        // only because its controller has a smaller ID.
        frontend_choice_.capture(best_buttons.left_only, best_buttons.both_bumpers);
        trace_.write(GameTracePoint_InputSample, 0,
                     static_cast<u32>(best_index + 1));
        return InputChoice::Pressed;
    }
    const InputChoice choice = fresh && !incomplete ? InputChoice::Released
                                                    : InputChoice::Unknown;
    trace_.write(GameTracePoint_InputSample, 0,
                 choice == InputChoice::Released ? 0 : 0xffffffffu);
    return choice;
}

Result GameArm::receiveGameMount() {
    Result rc = 0;
    if (!step_started_) {
        bool ready = false;
        rc = gate_->pending(ready);
        if (R_FAILED(rc)) return restoreGate(rc);
        if (!ready) return 0;
        trace_.write(GameTracePoint_RequestReady, 0, status_.mounts);

        rc = mount_->snapshot(before_step_, before_step_count_);
        trace_.write(GameTracePoint_FirstSnapshotDone, rc, before_step_count_);
        if (R_FAILED(rc)) return restoreGate(rc);

        trace_.write(GameTracePoint_BeforeStep, 0, before_step_count_);
        rc = gate_->beginStep();
        if (R_FAILED(rc)) {
            gate_failure_step_ = gate_->failureStep();
            trace_.write(GameTracePoint_AfterStep, rc, gate_failure_step_);
            return restoreGate(rc);
        }
        step_started_ = true;
    }

    bool complete = false;
    rc = gate_->pollStep(request_, complete);
    if (R_FAILED(rc)) {
        gate_failure_step_ = gate_->failureStep();
        trace_.write(GameTracePoint_AfterStep, rc, gate_failure_step_);
        step_started_ = false;
        // The exchange has not begun. Once the gate is restored, Loader can
        // continue this request against its original CodeFS object.
        return restoreGate(rc, State::WaitProcess);
    }
    if (!complete) return 0;
    step_started_ = false;
    trace_.write(GameTracePoint_AfterStep, 0, gate_->diagnosticStep());

    ounce::DomainEntry after[ounce::MaxDomainEntries], added;
    u32 after_count = 0;
    rc = mount_->snapshot(after, after_count);
    trace_.write(GameTracePoint_SecondSnapshotDone, rc, after_count);
    if (R_FAILED(rc)) return restoreGate(rc);

    if (status_.mounts == 1 && !containsEntry(after, after_count, first_.address)) {
        first_closed_ = true;
    }
    GameRequest kind = GameRequest::Other;
    u64 title = 0;
    u8 storage = 0;
    rc = inspectGameRequest(request_, kind, title, storage);
    trace_.write(GameTracePoint_RequestInspected, rc, static_cast<u32>(kind));
    if (R_FAILED(rc)) {
        return restoreGate(rc);
    }
    if ((kind == GameRequest::UnsupportedGame ||
         kind == GameRequest::Switch1Game) && status_.mounts == 0) {
        // While the gate is parked, each of Loader's FS requests waits for
        // this loop, so release it. A Switch 1 game first has LayeredFS
        // serve nx-hbloader as its rtld; without LayeredFS, or for any other
        // game R cannot replace, the game starts as it would without R.
        active_title_ = title;
        active_storage_ = storage;
        // A failure leaves the game to start normally.
        if (kind == GameRequest::Switch1Game)
            publishHomebrewProgram(title, kaihen_package_selected_);
        return restoreGate(0, State::WaitProcess);
    }
    if (kind != GameRequest::Game) {
        return 0;
    }
    if (status_.mounts == 0) {
        active_title_ = title;
        active_storage_ = storage;
        current_mount_.title = title;
    } else if (title != active_title_ || storage != active_storage_) {
        return 0;
    }
    rc = mount_->added(before_step_, before_step_count_, after, after_count, added);
    if (R_FAILED(rc)) {
        return restoreGate(rc);
    }
    if (status_.mounts == 0) {
        first_ = added;
        status_.mounts = 1;
        return 0;
    }
    if (status_.mounts != 1 || !first_closed_ || added.object == first_.object) {
        return restoreGate(UnexpectedState);
    }

    code_ = added;
    status_.mounts = 2;
    // Opening a game without R never parks Loader. Once R arms a request,
    // the selection stays latched through both CodeFS mounts.
    package_.emplace(*memory_, filesystem_root_);
    rc = package_->open(kaihen_package_selected_
                            ? KaihenPackagePath : GamePackagePath, current_mount_);
    trace_.write(GameTracePoint_PackageOpened, rc);
    if (R_FAILED(rc)) {
        // No CodeFS exchange was attempted. Once Loader's original wait is
        // restored, the pending title can continue on its stock CodeFS.
        return restoreGate(rc, State::WaitProcess);
    }
    rc = publishCodeFsDonor(current_mount_.donor_object);
    if (R_FAILED(rc)) {
        // No exchange has occurred. Leave the native CodeFS path intact.
        return restoreGate(rc, State::WaitProcess);
    }
    rc = mount_->exchange(code_);
    return restoreGate(rc, R_SUCCEEDED(rc) ? State::WaitProcess : State::Fault);
}

Result GameArm::waitForProcess() {
    u64 pid = 0;
    Result rc = active_title_ ? pmdmntGetProcessId(&pid, active_title_)
                              : pmdmntGetApplicationProcessId(&pid);
    if (rc == ProcessNotFound) {
        return 0;
    }
    if (R_FAILED(rc) || !pid) {
        return R_FAILED(rc) ? rc : UnexpectedState;
    }
    if (!active_title_) {
        u64 title = 0;
        rc = pmdmntGetProgramId(&title, pid);
        if (rc == ProcessNotFound) {
            return 0;
        }
        if (R_FAILED(rc)) {
            return rc;
        }
        if (!allow_bridge_process_ && !isApplicationProgram(title)) {
            return UnexpectedState;
        }
        active_title_ = title;
    }
    status_.process_id = pid;
    // Loader has made the process: its code mounts are done.
    if (published_homebrew_program_) R_TRY(publishHomebrewProgram(0));
    if (capture_pending_) {
        state_ = State::CapturePolicy;
        return 0;
    }
    status_.phase = HenGamePhase_WaitingForExit;
    state_ = State::WaitExit;
    return 0;
}

Result GameArm::capturePolicy() {
    u64 program_id = 0;
    Result rc = pmdmntGetProgramId(&program_id, status_.process_id);
    if (rc == ProcessNotFound) {
        status_.phase = HenGamePhase_WaitingForExit;
        state_ = State::WaitExit;
        return 0;
    }
    if (R_FAILED(rc)) return rc;
    if (program_id != active_title_) return UnexpectedState;

    const u64 now = armGetSystemTick();
    if (capture_next_tick_ && now < capture_next_tick_) return 0;
    capture_next_tick_ = now + armNsToTicks(CaptureIntervalNs);
    capture_attempts_++;
    trace_.write(GameTracePoint_PolicyCaptureAttempt, 0, capture_attempts_);

    SignedPolicy policy = {};
    // The live game's CodeFS may reside on a game card, built-in user
    // storage, or SD. The first launch remains stock, so its Loader request
    // does not pass through our mount observer to supply the storage ID.
    const u8 storages[] = {
        NcmStorageId_BuiltInUser,
        NcmStorageId_SdCard,
        NcmStorageId_GameCard,
    };
    for (u8 storage : storages) {
        rc = readSignedPolicy(loader_root_, active_title_, storage, GameAttributes, &policy);
        if (R_SUCCEEDED(rc)) {
            rc = writeExeFsPackage(filesystem_root_, GameMainPath, GamePackageFile, policy);
            if (R_SUCCEEDED(rc)) {
                rc = saveSignedPolicy(filesystem_root_, GamePolicyPath, policy);
            }
            if (R_SUCCEEDED(rc)) {
                policy_ready_ = true;
                active_storage_ = storage;
                trace_.write(GameTracePoint_PolicyCaptured, 0, storage);
                break;
            }
        }
    }
    if (policy_ready_ || capture_attempts_ >= CaptureAttempts) {
        if (!policy_ready_) {
            trace_.write(GameTracePoint_PolicyCaptureFailed, rc, capture_attempts_);
        }
        status_.result = policy_ready_ ? 0 : rc;
        status_.phase = HenGamePhase_WaitingForExit;
        state_ = State::WaitExit;
    }
    return 0;
}

Result GameArm::pollProcessExit() {
    u64 program_id = 0;
    Result rc = pmdmntGetProgramId(&program_id, status_.process_id);
    if (R_SUCCEEDED(rc)) {
        return program_id == active_title_ ? 0 : UnexpectedState;
    }
    if (rc != ProcessNotFound) {
        return rc;
    }

    if (!capture_pending_) {
        ounce::DomainEntry entries[ounce::MaxDomainEntries];
        u32 count = 0;
        GameMount final_mount(*memory_, mount_config_);
        R_TRY(final_mount.snapshot(entries, count));
        if (containsEntry(entries, count, code_.address)) return 0;
    }
    if (package_) {
        package_->close();
        R_TRY(publishCodeFsDonor(0));
    }
    package_.reset();
    mount_.reset();
    gate_.reset();
    allow_bridge_process_ = false;
    status_.serial++;
    state_ = State::OpenPackage;
    return 0;
}

Result GameArm::restoreGate(Result result, State on_success) {
    if (on_success == State::WaitProcess && !active_title_) {
        // A failed park or first mount may not have yielded a title yet.
        // Let the next application continue through stock Loader, then
        // observe its exit before arming another launch.
        allow_bridge_process_ = true;
    }
    Result restore_result = gate_->restore(1);
    Result channel_result = memory_->restore();
    const Result cleanup_error = R_FAILED(restore_result) ? restore_result : channel_result;
    if (R_FAILED(cleanup_error)) {
        recovery_primary_result_ = result;
        recovery_target_ = on_success;
        last_restore_result_ = cleanup_error;
        status_.result = R_FAILED(result) ? result : cleanup_error;
        status_.phase = HenGamePhase_RecoveringGate;
        state_ = State::RecoveringGate;
        trace_.write(GameTracePoint_GateRecovery, cleanup_error,
                     gate_->diagnosticStep());
        return 0;
    }
    if (on_success != State::Fault) {
        trace_.write(GameTracePoint_GateRestored, 0, gate_->diagnosticStep());
        status_.result = result;
        resumeAfterRestore(on_success);
        return 0;
    }
    return result;
}

void GameArm::resumeAfterRestore(State target) {
    if (target == State::WaitProcess) {
        status_.phase = HenGamePhase_WaitingForProcess;
    }
    state_ = target;
}
