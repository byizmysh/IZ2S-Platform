'use strict';
// Package-time binding only; no console, network, or startup I/O.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const root = path.resolve(__dirname, '../../..');
const sha = bytes => crypto.createHash('sha256').update(bytes).digest();
function verify(base = root) {
  const runtime = path.join(base, 'engines/iz2s-core/runtime/package/iz2s');
  const seedPath = path.join(runtime, 'cache/menu-vulkan-seed.bin');
  const manifest = JSON.parse(fs.readFileSync(path.join(runtime, '../../package-manifest.json')));
  const declared = manifest.find(row => row.path === 'iz2s/cache/menu-vulkan-seed.bin');
  // A shader-only candidate may intentionally ship without a matching seed.
  // Missing a declared seed is still a broken package, never a silent fallback.
  if (!fs.existsSync(seedPath)) {
    assert(!declared, 'Packaged seed is missing');
    return {present: false};
  }
  assert(declared, 'Undeclared seed in package');
  const menu = require(path.join(base, 'core/console/sd-launcher/package.cjs'))
    .decode(fs.readFileSync(path.join(runtime, 'izlauncher.iza')));
  const seed = fs.readFileSync(seedPath);
  assert.equal(seed.length, declared.bytes, 'Seed manifest size');
  assert.equal(sha(seed).toString('hex'), declared.sha256, 'Seed manifest SHA256');
  assert(seed.length >= 136 && seed.length <= 104 + 16 * 1024 * 1024);
  assert.equal(seed.subarray(0, 8).toString(), 'IZVK0003');
  assert.equal(seed.readUInt32LE(100), seed.length - 104);
  assert.deepEqual(seed.subarray(56, 88), sha(seed.subarray(104)), 'Seed payload SHA256');
  const key = sha(Buffer.concat(['vertex','fragment','compute','computeBegin','computeAfter','pad']
    .map(name => menu.sections[name].length ? sha(menu.sections[name]) : Buffer.alloc(32))));
  assert.deepEqual(seed.subarray(8, 40), key, 'Seed shaders differ from packaged menu');
  assert.equal(seed.readUInt32LE(104), 32);
  assert.equal(seed.readUInt32LE(108), 1);
  assert.equal(seed.readUInt32LE(112), seed.readUInt32LE(88));
  assert.equal(seed.readUInt32LE(116), seed.readUInt32LE(92));
  assert.deepEqual(seed.subarray(120, 136), seed.subarray(40, 56));
  return {present: true, bytes: seed.length, sha256: sha(seed).toString('hex'), shaderKey: key.toString('hex'),
    uuid: seed.subarray(40, 56).toString('hex'), vendor: seed.readUInt32LE(88),
    device: seed.readUInt32LE(92), driver: seed.readUInt32LE(96)};
}
if (require.main === module) console.log(JSON.stringify(verify()));
module.exports = {verify};
