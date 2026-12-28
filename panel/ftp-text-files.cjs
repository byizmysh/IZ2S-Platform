'use strict';
const assert = require('node:assert/strict');
const path = require('node:path').posix;
const {randomUUID, createHash} = require('node:crypto');
const sha = bytes => createHash('sha256').update(bytes).digest('hex');

async function identity(ftp, file) {
  const entry = await ftp.call('stat', file);
  if (!entry) return null;
  assert.equal(entry.type, 'file', 'A directory occupies the console configuration path');
  return {size: entry.size, sha256: await ftp.call('digest', file)};
}
function matches(actual, expected) {
  return actual === null ? expected === null
    : expected !== null && actual.size === expected.size && actual.sha256 === expected.sha256;
}

async function restoreFile(ftp, row) {
  let current = await identity(ftp, row.file);
  if (matches(current, row.original)) return;
  if (current !== null) {
    assert(row.publishStarted && matches(current, row.updated),
      'The console configuration changed externally. Its recovery files were preserved.');
    await ftp.call('delete', row.file);
  }
  if (row.original !== null) await ftp.call('rename', row.backup, row.file);
  assert(matches(await identity(ftp, row.file), row.original), 'Console configuration rollback verification failed');
}

async function publishTextFiles(ftp, changes, {maxBytes = 128, allowEmpty = false} = {}) {
  const paths = new Set();
  for (const {file, bytes} of changes) {
    assert(typeof file === 'string' && file.startsWith('/') && file !== '/' &&
      path.normalize(file) === file && !/[\\:\x00-\x1f]/.test(file) && !paths.has(file),
    'Invalid or duplicate console configuration path');
    assert(Buffer.isBuffer(bytes) && bytes.length >= (allowEmpty ? 0 : 1) && bytes.length <= maxBytes,
      'Invalid console configuration file');
    paths.add(file);
  }
  const records = [];
  const directories = new Set();
  try {
    // Prepare the whole set before replacing any installed configuration.
    for (const {file, bytes} of changes) {
      const directory = path.dirname(file);
      const original = await identity(ftp, file);
      const updated = {size: bytes.length, sha256: sha(bytes)};
      if (matches(original, updated)) continue;
      if (!directories.has(directory)) {
        await ftp.call('mkdir', directory, 'parents');
        directories.add(directory);
      }
      const row = {file, original, updated,
        stage: path.join(directory, '.iz2s-browser-' + randomUUID().replaceAll('-', '')),
        backup: path.join(directory, '.iz2s-browser-' + randomUUID().replaceAll('-', '')),
        mutationStarted: false, publishStarted: false};
      records.push(row);
      const transfer = new AbortController();
      try {
        const pipe = ftp.upload(row.stage, bytes.length, transfer.signal);
        await pipe.write(bytes);
        await pipe.finish();
      } catch (error) {
        transfer.abort(error);
        throw error;
      }
      await ftp.call('verify-stage', row.stage, String(bytes.length), updated.sha256);
    }
    for (const row of records) {
      assert(matches(await identity(ftp, row.file), row.original),
        'The console configuration changed during upload. Retry after refreshing the console.');
      // A server can complete a rename even if its reply is lost. Rollback reads
      // the actual file state instead of relying on the command acknowledgement.
      row.mutationStarted = true;
      if (row.original !== null) await ftp.call('rename', row.file, row.backup);
      row.publishStarted = true;
      await ftp.call('publish', row.file, row.stage);
      assert(matches(await identity(ftp, row.file), row.updated),
        'Console configuration readback SHA256 differs');
    }
  } catch (error) {
    const rollback = [];
    for (const row of [...records].reverse()) {
      try {
        if (row.mutationStarted) await restoreFile(ftp, row);
        await ftp.call('discard-stage', row.stage);
        await ftp.call('discard-stage', row.backup);
      } catch (cause) { rollback.push(cause); }
    }
    if (rollback.length) throw new AggregateError([error, ...rollback],
      'Console configuration changed incompletely and rollback failed. Recovery files were preserved.');
    throw error;
  }
  const cleanup = [];
  for (const row of records) {
    if (row.original === null) continue;
    try { await ftp.call('discard-stage', row.backup); }
    catch (error) { cleanup.push(error.message); }
  }
  return {changed: records.length > 0, ...(cleanup.length ? {cleanupWarning: cleanup.join('; ')} : {})};
}

module.exports = {publishTextFiles};
