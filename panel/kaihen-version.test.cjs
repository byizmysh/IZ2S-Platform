'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const version = require('./kaihen-version.cjs');

function ftp(content) {
  const bytes = content === null ? null : Buffer.from(content);
  const calls = [];
  return {calls,
    async call(operation, path) {
      calls.push([operation, path]);
      return bytes ? {type: 'file', size: bytes.length} : null;
    },
    download(path, size) {
      calls.push(['download', path, size]);
      return {read: async (start, length) => {
        assert.equal(start, 0); assert.equal(length, size); return bytes;
      }};
    },
  };
}

test('reads the installed release only when explicitly called', async () => {
  const client = ftp('{"version":"20261201.1","components":[]}');
  assert.deepEqual(client.calls, []);
  assert.deepEqual(await version.read(client), {status: 'detected', version: '20261201.1'});
  assert.deepEqual(client.calls.map(row => row[0]), ['stat', 'download']);
});

test('missing and malformed metadata never claim compatibility', async () => {
  assert.deepEqual(await version.read(ftp(null)), {status: 'missing'});
  for (const raw of ['{', '{"version":"<script>"}', '{"version":"20261201.1/../"}',
    '{"version":14}', '[]', '{}'])
    assert.deepEqual(version.parse(Buffer.from(raw)), {status: 'invalid'});
  assert.deepEqual(version.parse(Buffer.alloc(version.MAX_BYTES + 1)), {status: 'invalid'});
});

test('rejects an oversized system file before downloading it', async () => {
  const client = {calls: [], async call(operation) {
    this.calls.push(operation); return {type: 'file', size: version.MAX_BYTES + 1};
  }, download() { throw Error('oversized file must not be downloaded'); }};
  assert.deepEqual(await version.read(client), {status: 'invalid'});
  assert.deepEqual(client.calls, ['stat']);
});
