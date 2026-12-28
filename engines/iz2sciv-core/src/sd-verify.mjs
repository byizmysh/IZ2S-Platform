import runtime from './core/runtime.mjs';
import {openSdCard, sdOpenFile, sdFileSize, sdReadFileChunk, sdReadOpenedFile}
    from './kaihen/sdcard.mjs';
import {sha256} from './kaihen/sha256.mjs';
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
            } else if (Object.prototype.hasOwnProperty.call(policy.FIXED_FILES, name)) {
                if (size !== BigInt(item.size))
                    throw Error('boot core size mismatch; install its matching launch save');
                const bytes = sdReadOpenedFile(context, handle, Number(size));
                if (sha256(bytes) !== item.sha256)
                    throw Error('differs from the boot core SHA-256; install its matching launch save');
                status[name] = 'sha256';
                // RO is consumed by JS later in this same run. Core is read by
                // the native bootstrap, so do not retain it.
                if (name === 'ro')
                    verified[name] = {path, sha256: item.sha256, bytes};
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
    } else if (file.path !== item.path || file.sha256 !== item.sha256 ||
        file.bytes.length !== item.size) {
        throw Error('Verified boot file unavailable: ' + name);
    }
    delete context.verifiedBootFiles[name];
    return file.bytes;
}
