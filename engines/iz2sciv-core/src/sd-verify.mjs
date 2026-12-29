import runtime from './core/runtime.mjs';
import {openSdCard, sdOpenFile, sdFileSize, sdReadFileChunk, sdReadOpenedFile}
    from './kaihen/sdcard.mjs';
import policy from './runtime-policy.cjs';

function openRuntimeFile(context, sd, name, item) {
    const candidates = name === 'bootstrap'
        ? [item.path, ...policy.BOOTSTRAP_PATHS.filter(path => path !== item.path)]
        : [item.path];
    let lastError;
    for (const path of candidates) {
        try {
            return {handle: sdOpenFile(context, sd, path, 1), path};
        } catch (error) {
            lastError = error;
        }
    }
    throw Error(item.path + ' is missing or inaccessible; copy the IZ2S SD package: ' +
        (lastError && lastError.message ? lastError.message : 'not found'));
}

export function verifySdRuntime(context, manifest) {
    // No bytes survive a failed verification or a second attempt.
    delete context.verifiedBootFiles;
    for (const name of Object.keys(policy.FIXED_FILES)) {
        if (!manifest[name]) throw Error('Missing boot core manifest entry: ' + name);
    }
    const sd = openSdCard(context), status = {}, verified = {};
    for (const [name, item] of Object.entries(manifest)) {
        let handle;
        try {
            const opened = openRuntimeFile(context, sd, name, item);
            handle = opened.handle;
            const path = opened.path;
            const size = sdFileSize(context, handle);
            if (name === 'bootstrap') {
                // The bootstrap is raw NRO text. Do not pin its exact size or
                // hash: accept compatible kaiHEN rebuilds that fit the loader
                // segment and still target the /kaihen environment.
                if (size < 128n || size > BigInt(policy.BOOTSTRAP_MAX_BYTES))
                    throw Error('unsupported bootstrap size: ' + size);
                const bytes = sdReadOpenedFile(context, handle, Number(size));
                policy.validateBootstrap(bytes);
                status[name] = 'format';
                verified[name] = {path, sha256: item.sha256, bytes};
            } else if (name === 'ro' || name === 'core') {
                // Official KaiHEN rebuilds can change the RO/HEN NSO sizes
                // and hashes while keeping the boot ABI. Validate the NSO
                // structure and use the exact bytes present on SD.
                const length = policy.HEADER_BYTES[name];
                if (!length || size < BigInt(length) || size > BigInt(policy.LIMITS[name]))
                    throw Error('invalid file size');
                if (name === 'ro') {
                    const bytes = sdReadOpenedFile(context, handle, Number(size));
                    policy.validateMutable(name, bytes.slice(0, length), size);
                    status[name] = 'format';
                    verified[name] = {path, bytes};
                } else {
                    const header = sdReadFileChunk(context, handle, 0, length);
                    policy.validateMutable(name, header, size);
                    status[name] = 'format';
                }
            } else {
                const length = policy.HEADER_BYTES[name];
                if (!length || size < BigInt(length) || size > BigInt(policy.LIMITS[name]))
                    throw Error('invalid file size');
                const header = sdReadFileChunk(context, handle, 0, length);
                policy.validateMutable(name, header, size);
                status[name] = 'format';
            }
        } catch (error) {
            throw Error(item.path + ': ' + error.message);
        } finally {
            if (handle) runtime.closeHandle(handle);
        }
    }
    context.verifiedBootFiles = verified;
    return status;
}

// Single-use snapshot, scoped to this boot. Never fall back to unverified SD.
export function takeVerifiedBootFile(context, manifest, name) {
    const item = manifest[name], file = context.verifiedBootFiles?.[name];
    if (!item || !file || !file.bytes)
        throw Error('Verified boot file unavailable: ' + name);
    if (name === 'bootstrap') {
        if (!policy.BOOTSTRAP_PATHS.includes(file.path))
            throw Error('Verified boot file unavailable: ' + name);
        policy.validateBootstrap(file.bytes);
    } else if (name === 'ro') {
        const length = policy.HEADER_BYTES.ro;
        if (!length || file.path !== item.path || file.bytes.length < length)
            throw Error('Verified boot file unavailable: ' + name);
        policy.validateMutable(name, file.bytes.slice(0, length), file.bytes.length);
    } else if (file.path !== item.path || file.sha256 !== item.sha256 ||
        file.bytes.length !== item.size) {
        throw Error('Verified boot file unavailable: ' + name);
    }
    delete context.verifiedBootFiles[name];
    return file.bytes;
}
