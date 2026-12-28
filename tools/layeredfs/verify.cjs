'use strict';
// Bind the optional status executable to its own sources, without changing
// the boot/runtime manifests. System components have their own stage-3 verifier.
const fs = require('node:fs/promises');
const path = require('node:path');
const crypto = require('node:crypto');
const assert = require('node:assert/strict');
async function verify(root = __dirname) {
  const record = JSON.parse(await fs.readFile(path.join(root, 'probe-build.json')));
  assert.equal(record.format, 'iz2s.layeredfs.probe-build.v1');
  assert.equal(record.upstreamCommit, '455b5ac3810d0eae2316472a84b724f68d19a90b');
  assert.equal(record.consoleVerified, false);
  async function check(name, expected) {
    assert(!path.isAbsolute(name) && !/[\\:\x00-\x1f]/.test(name) &&
      !name.split('/').some(part => !part || part === '.' || part === '..'));
    const bytes = await fs.readFile(path.join(root, name));
    assert.equal(bytes.length, expected.bytes, name + ' size');
    assert.equal(crypto.createHash('sha256').update(bytes).digest('hex'), expected.sha256, name + ' SHA256');
    return bytes;
  }
  assert(Object.keys(record.sourceFiles).length >= 6);
  for (const [name, identity] of Object.entries(record.sourceFiles)) await check('probe/' + name, identity);
  const nro = await check('bin/layeredfs-status.nro', record.output);
  assert.equal(nro.subarray(16, 20).toString(), 'NRO0');
  assert.equal(nro.subarray(nro.readUInt32LE(24), nro.readUInt32LE(24) + 4).toString(), 'ASET');
  const metadata = await require('../../dependencies/iz2s-core/tools/nro-package.cjs')
    .metadata(nro.length, (at, size) => nro.subarray(at, at + size));
  assert.equal(metadata.version, '0.1.1');
  return {verified: true, bytes: nro.length, consoleVerified: false, probeInstallsSystem: false};
}
module.exports = {verify};
if (require.main === module) verify().then(result => console.log(JSON.stringify(result)))
  .catch(error => {console.error(error.stack); process.exitCode = 1;});
