import runtime from './core/runtime.mjs';
import {openSdCard, sdOpenFile, sdFileSize, sdReadFileChunk, sdReadOpenedFile}
    from './kaihen/sdcard.mjs';
import {sha256} from './kaihen/sha256.mjs';
import policy from './runtime-policy.cjs';

export function verifySdRuntime(context, manifest) {
    // No bytes survive a failed verification or a second attempt.
    delete context.verifiedBootFiles;
    for (const name of Object.keys(policy.FIXED_FILES)) {
        if (!manifest[name]) throw Error('Missing boot core manifest entry: ' + name);
    }
    const sd = openSdCard(context), status = {}, verified = {};
    for (const [name, item] of Object.entries(manifest)) {
        let handle;
        try { handle = sdOpenFile(context, sd, item.path, 1); }
        catch (error) {
            throw Error(item.path + ' is missing or inaccessible; copy the IZ2S SD package: ' + error.message);
        }
        try {
            const size = sdFileSize(context, handle);
            if (Object.prototype.hasOwnProperty.call(policy.FIXED_FILES, name)) {
                if (size !== BigInt(item.size))
                    throw Error('boot core size mismatch; install its matching launch save');
                const bytes = sdReadOpenedFile(context, handle, Number(size));
                if (sha256(bytes) !== item.sha256)
                    throw Error('differs from the boot core SHA-256; install its matching launch save');
                status[name] = 'sha256';
                // These two files are consumed by JS later in this same run.
                // Core is read by the native bootstrap, so do not retain it.
                if (name === 'bootstrap' || name === 'ro')
                    verified[name] = {path: item.path, sha256: item.sha256, bytes};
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
            runtime.closeHandle(handle);
        }
    }
    context.verifiedBootFiles = verified;
    return status;
}

// Single-use snapshot, scoped to this boot. Never fall back to unverified SD.
export function takeVerifiedBootFile(context, manifest, name) {
    const item = manifest[name], file = context.verifiedBootFiles?.[name];
    if (!item || !file || file.path !== item.path || file.sha256 !== item.sha256 ||
        file.bytes.length !== item.size)
        throw Error('Verified boot file unavailable: ' + name);
    delete context.verifiedBootFiles[name];
    return file.bytes;
}
