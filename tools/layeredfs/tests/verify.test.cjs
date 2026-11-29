'use strict';
const test = require('node:test'), assert = require('node:assert/strict');
const fs = require('node:fs/promises'), os = require('node:os'), path = require('node:path');
const {verify} = require('../verify.cjs');
test('optional probe binds executable and API sources; stale output is rejected', async () => {
  const root = await fs.mkdtemp(path.join(os.tmpdir(), 'iz2s-layeredfs-'));
  try {
    for (const name of ['probe', 'probe-build.json', 'bin'])
      await fs.cp(path.resolve(__dirname, '..', name), path.join(root, name), {recursive: true});
    assert.equal((await verify(root)).verified, true);
    const nro = path.join(root, 'bin/layeredfs-status.nro');
    const original = await fs.readFile(nro), changed = Buffer.from(original); changed[128] ^= 1;
    await fs.writeFile(nro, changed);
    await assert.rejects(verify(root), /SHA256/);
    await fs.writeFile(nro, original);
    await fs.appendFile(path.join(root, 'probe/include/kaihen/protocol.h'), '\n');
    await assert.rejects(verify(root), /size/);
  } finally {await fs.rm(root, {recursive: true, force: true});}
});
