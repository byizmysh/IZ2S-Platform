'use strict';
// Release 0.5.0 loader with presentation applied after input verification.
const fs = require('node:fs/promises'), path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {applyConsoleTheme} = require('../tools/console-theme.cjs');
const HASHES = {
  'payloads/core.js': '0bf0f313876f57fdecce5515cd4247083f6fe4e7cf633d112077a1157de608bd',
  'compress.js': '3e215e42c8708ba0c32b8b7512a8532c10a9dd57fa70c2044c4c7a74e538100d'
};
function adapt(original) {
  return applyConsoleTheme(original, {phase: 'INITIAL BOOT'});
}
async function build() {
  for (const [file, hash] of Object.entries(HASHES)) {
    const bytes = await fs.readFile(path.join(__dirname, file));
    assert.equal(createHash('sha256').update(bytes).digest('hex'), hash,
      'Original IZ2S 0.5.0 input changed: ' + file);
  }
  const source = adapt(await fs.readFile(path.join(__dirname, 'payloads/core.js'), 'utf8'));
  const lines = await require('./compress.js')(source);
  for (const line of lines) assert(line.length + 1 <= 1000);
  return {source, lines};
}
module.exports = {adapt, build, HASHES};
