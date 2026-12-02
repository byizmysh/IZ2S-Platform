import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import esbuild from 'esbuild';
import policy from '../src/runtime-policy.cjs';
import {loadIz2sRuntime, RUNTIME_FILES} from './iz2s-runtime.mjs';

const runtime = loadIz2sRuntime();
const originals = new Map(Object.values(RUNTIME_FILES).map(([source, target]) =>
    [target, fs.readFileSync(new URL('../../iz2s-core/runtime/package/' + source, import.meta.url))]));
const plugin = {name: 'sd-device-fixture', setup(build) {
    build.onResolve({filter: /^\.\/(core\/runtime|kaihen\/sdcard)\.mjs$/}, args =>
        ({path: args.path, namespace: 'device'}));
    build.onLoad({filter: /.*/, namespace: 'device'}, args => ({contents:
        args.path.includes('runtime') ? 'export default {closeHandle:device.close};' : `
        export const openSdCard=()=>1;
        export const sdGetEntryType=(_c,_s,p)=>({transport:0,result:device.files.has(p)?0:1});
        export const sdOpenFile=(_c,_s,p)=>device.open(p);
        export const sdFileSize=(_c,h)=>BigInt(device.files.get(h).length);
        export const sdReadFileChunk=(_c,h,o,n)=>device.header(h,o,n);
        export const sdReadOpenedFile=(_c,h,n)=>device.full(h).bytes;
        export const sdReadFile=(_c,_s,p)=>device.full(p);`
    }));
}};
const built = await esbuild.build({entryPoints: [new URL('../src/sd-verify.mjs', import.meta.url).pathname],
    bundle: true, write: false, format: 'cjs', platform: 'node', plugins: [plugin]});
function fixture() {
    const files = new Map(originals), open = new Set(), reads = [], opened = [], context = {};
    const device = {files,
        open: p => {if (!files.has(p)) throw Error('not found'); opened.push(p); open.add(p); return p;}, close: p => open.delete(p),
        header: (p, o, n) => {reads.push({p, n, kind: 'header'}); return Array.from(files.get(p).subarray(o, o + n));},
        full: p => {reads.push({p, n: files.get(p).length, kind: 'full'}); return {bytes: Array.from(files.get(p))};}};
    const module = {exports: {}};
    vm.runInNewContext(built.outputFiles[0].text, {module, exports: module.exports, device});
    return {files, open, reads, opened, context,
        take: (name, manifest = runtime.manifest) => module.exports.takeVerifiedBootFile(context, manifest, name),
        verify: (manifest = runtime.manifest) => module.exports.verifySdRuntime(context, manifest)};
}

test('one open per file; reuse the verified bootstrap/RO snapshot once without another SD read', () => {
    const f = fixture(); f.verify();
    assert.equal(f.opened.length, Object.keys(runtime.manifest).length);
    assert.equal(new Set(f.opened).size, f.opened.length);
    const count = f.reads.length;
    assert.deepEqual(Object.keys(f.context.verifiedBootFiles), ['bootstrap', 'ro']);
    for (const name of ['bootstrap', 'ro']) {
        const p = runtime.manifest[name].path;
        f.files.set(p, Buffer.alloc(1));
        assert.deepEqual(Buffer.from(f.take(name)), originals.get(p));
        assert.throws(() => f.take(name), /Verified boot file unavailable/);
    }
    assert.equal(f.reads.length, count);
    assert.equal(f.open.size, 0);
});

test('failed verification and missing anchors publish no reusable files', () => {
    const f = fixture(); f.verify();
    f.files.delete(runtime.manifest.resources.path);
    assert.throws(() => f.verify(), /missing or inaccessible/);
    assert.equal(f.context.verifiedBootFiles, undefined);
    assert.equal(f.open.size, 0);
    for (const name of Object.keys(policy.FIXED_FILES)) {
        const manifest = structuredClone(runtime.manifest); delete manifest[name];
        assert.throws(() => fixture().verify(manifest), /Missing boot core manifest/);
    }
});

test('verified snapshot rejects another manifest identity', () => {
    const f = fixture(); f.verify();
    for (const change of [{path:'/different'}, {size:1}, {sha256:'0'.repeat(64)}]) {
        const manifest = structuredClone(runtime.manifest); Object.assign(manifest.ro, change);
        assert.throws(() => f.take('ro', manifest), /Verified boot file unavailable/);
    }
});

test('real SD files pass with stale mutable sizes; only 848 mutable header bytes are read', () => {
    const f = fixture(), old = structuredClone(runtime.manifest);
    for (const name of Object.keys(policy.HEADER_BYTES)) {old[name].size -= 4096; old[name].sha256 = '0'.repeat(64);}
    const result = f.verify(old);
    assert.equal(result.game, 'format'); assert.equal(result.core, 'sha256');
    assert.equal(f.open.size, 0);
    assert.equal(f.reads.filter(r => r.kind === 'header').reduce((sum, r) => sum + r.n, 0), 848);
    assert.deepEqual(f.reads.filter(r => r.kind === 'full').map(r => r.p),
        Object.keys(policy.FIXED_FILES).map(name => runtime.manifest[name].path));
});

for (const name of Object.keys(policy.FIXED_FILES)) {
    test(name + ': same-size corruption still fails SHA256', () => {
        const f = fixture(), p = runtime.manifest[name].path, damaged = Buffer.from(f.files.get(p));
        damaged[damaged.length - 1] ^= 1; f.files.set(p, damaged);
        assert.throws(() => f.verify(), /boot core SHA-256/); assert.equal(f.open.size, 0);
    });
    test(name + ': different size still requires a new save', () => {
        const f = fixture(), p = runtime.manifest[name].path;
        f.files.set(p, f.files.get(p).subarray(0, -1));
        assert.throws(() => f.verify(), /boot core size mismatch/); assert.equal(f.open.size, 0);
    });
}

test('239cd43d launch-save anchors reject each LayeredFS system component', () => {
    const base = {
        bootstrap: {size: 28040, sha256: 'c809d6cf1578fb2c9fa706c897847558b47c30943188cb9ccb405abce2b9e1e6'},
        ro: {size: 29164, sha256: '6664c889f26ecf204c2cc31cf9e6558869f9a358d47ad17835639e11f75a340c'},
        core: {size: 78761, sha256: 'd8163aaaf979089becfadc67713d31d63f9cf4d5ff430bc211064c99bbf7bd6c'}
    };
    for (const [name, anchor] of Object.entries(base)) {
        const f = fixture(), oldSave = structuredClone(runtime.manifest);
        oldSave[name] = {...oldSave[name], ...anchor};
        assert.throws(() => f.verify(oldSave), /boot core (size mismatch|SHA-256)/);
        assert.equal(f.open.size, 0);
    }
});

for (const name of ['game', 'launcher', 'resources']) {
    test(name + ': missing or truncated file fails before launch, closing handles', () => {
        const f = fixture(), p = runtime.manifest[name].path;
        f.files.delete(p); assert.throws(() => f.verify(), /missing or inaccessible/);
        f.files.set(p, originals.get(p).subarray(0, -1));
        assert.throws(() => f.verify(), /invalid|unsupported/); assert.equal(f.open.size, 0);
    });
}

test('NSO with disabled hashes or overlapping segments is rejected', () => {
    const original = originals.get(runtime.manifest.game.path);
    for (const patch of [h => h.writeUInt32LE(7, 12), h => h.writeUInt32LE(256, 32)]) {
        const header = Buffer.from(original.subarray(0, 256)); patch(header);
        assert.throws(() => policy.validateMutable('game', header, original.length), /hashes|bounds/);
    }
});
test('another IZA app cannot substitute for the menu', () => {
    const original = originals.get(runtime.manifest.launcher.path), header = Buffer.from(original.subarray(0, 512));
    header[24] = 120;
    assert.throws(() => policy.validateMutable('launcher', header, original.length), /menu header/);
});
test('ROMFS table overflows and overlaps are rejected', () => {
    const original = originals.get(runtime.manifest.resources.path);
    for (const patch of [h => h.writeBigUInt64LE(1n << 63n, 8), h => h.writeBigUInt64LE(h.readBigUInt64LE(8), 24)]) {
        const header = Buffer.from(original.subarray(0, 80)); patch(header);
        assert.throws(() => policy.validateMutable('resources', header, original.length), /safe range|overlapping/);
    }
});
test('unknown components and incomplete or ambiguous boot anchors are rejected', () => {
    assert.throws(() => policy.validateMutable('other', [], 100), /invalid file size/);
    const records = Object.entries(policy.FIXED_FILES).map(([name, path]) =>
        ({path, bytes: runtime.manifest[name].size, sha256: runtime.manifest[name].sha256}));
    assert.equal(policy.compatibilityContract(records).policy, runtime.bootPolicy);
    assert.deepEqual(policy.compatibilityContract(records), policy.compatibilityContract([...records].reverse()));
    assert.throws(() => policy.compatibilityContract(records.slice(1)), /Invalid boot anchor/);
    assert.throws(() => policy.compatibilityContract([...records, records[0]]), /Invalid boot anchor/);
});
