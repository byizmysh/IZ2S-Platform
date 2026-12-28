'use strict';
// Bind imported system sources and all packaged system components.
const fs = require('node:fs/promises'), path = require('node:path');
const crypto = require('node:crypto'), assert = require('node:assert/strict');
async function verify(root = path.resolve(__dirname, '../..')) {
  const record = JSON.parse(await fs.readFile(path.join(root, 'dependencies/iz2s-core/runtime/system-build.json')));
  assert.equal(record.format, 'iz2s.system-build.v1');
  assert.equal(record.upstreamCommit, '605b6ba6066fb38fa6f451a872113ab4632a59fc');
  const expected = ['bootstrap.bin', 'core/main', 'ro/main', 'attach/subsdk'].map(n => 'dependencies/iz2s-core/runtime/package/' + n);
  assert.deepEqual(Object.keys(record.outputs).sort(), expected.sort());
  assert(Object.keys(record.inputs).length >= 229, 'Missing system sources');
  for (const group of ['inputs', 'outputs', 'preservedPackage']) {
    assert(record[group] && Object.keys(record[group]).length, 'Missing ' + group);
    for (const [name, identity] of Object.entries(record[group])) {
      assert(!path.isAbsolute(name) && !/[\\:\x00-\x1f]/.test(name) &&
        !name.split('/').some(p => !p || p === '.' || p === '..'), 'Invalid build path');
      const data = await fs.readFile(path.join(root, name));
      assert.equal(data.length, identity.bytes, name + ' size');
      assert.equal(crypto.createHash('sha256').update(data).digest('hex'), identity.sha256, 'Rebuild system: ' + name);
    }
  }
  const revision = JSON.parse(await fs.readFile(path.join(root, 'engines/iz2sciv-core/boot-revision.json')));
  assert.equal(revision.revision, record.bootRevision);
  return {verified: true, systemLayeredFsIncluded: true, consoleVerified: record.consoleVerified};
}
module.exports = {verify};
if (require.main === module) verify().then(r => console.log(JSON.stringify(r)))
  .catch(e => {console.error(e.stack); process.exitCode = 1;});
