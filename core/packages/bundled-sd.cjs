"use strict";
const fs = require('node:fs/promises');
const path = require('node:path');
const assert = require('node:assert/strict');
const archive = require('../archive.cjs');
const { relative } = require('../descriptors.cjs');
const FILENAME = 'iz2sciv-core-sd.zip';
const MAX_ARCHIVE = 256 * 1024 * 1024;
const MAX_EXPANDED = 512 * 1024 * 1024;
const MAX_FILE = 128 * 1024 * 1024;
const MANIFEST = 'iz2s-setup-manifest.json';
const MODE_FILE = 'iz2s/config/menu-mode.txt';
const ORIGINAL_MENU = 'iz2s/backup/hbmenu.nro';

function object(value, label) {
  assert(value && typeof value === 'object' && !Array.isArray(value), 'Invalid ' + label);
  return value;
}
function label(value, name) {
  assert(typeof value === 'string' && value.length > 0 && value.length <= 256 &&
    !/[\x00-\x1f\x7f]/.test(value), 'Invalid ' + name);
  return value;
}
function identity(row, name) {
  object(row, name);
  assert(Number.isSafeInteger(row.bytes) && row.bytes >= 0 && row.bytes <= MAX_ARCHIVE &&
    typeof row.sha256 === 'string' && /^[a-f0-9]{64}$/.test(row.sha256),
  'Invalid file identity: ' + name);
  return { bytes: row.bytes, sha256: row.sha256 };
}
function records(value, name) {
  object(value, name);
  const entries = Object.entries(value), seen = new Set();
  assert(entries.length > 0 && entries.length <= 4096, 'Invalid inventory: ' + name);
  for (const [filename, row] of entries) {
    relative(filename);
    assert(filename.length <= 1024 && !seen.has(filename.toLowerCase()), 'Duplicate inventory path');
    seen.add(filename.toLowerCase());
    identity(row, filename);
  }
  return entries;
}

// Bound expansion before archive.decode inflates any member. The shared decoder
// subsequently checks full ZIP structure, safe paths, duplicates, links and CRCs.
function boundArchive(bytes) {
  assert(Buffer.isBuffer(bytes) && bytes.length >= 22 && bytes.length <= MAX_ARCHIVE,
    'Invalid SD archive size');
  let end = -1;
  for (let i = bytes.length - 22; i >= Math.max(0, bytes.length - 65557); i--) {
    if (bytes.readUInt32LE(i) === 0x06054b50 && i + 22 + bytes.readUInt16LE(i + 20) === bytes.length) {
      end = i;
      break;
    }
  }
  assert(end >= 0, 'Invalid SD ZIP end record');
  const count = bytes.readUInt16LE(end + 10);
  let at = bytes.readUInt32LE(end + 16), total = 0;
  assert(count > 0 && count <= 4096 && at + bytes.readUInt32LE(end + 12) === end,
    'Invalid SD ZIP directory');
  for (let i = 0; i < count; i++) {
    assert(at + 46 <= end && bytes.readUInt32LE(at) === 0x02014b50, 'Invalid SD ZIP entry');
    const size = bytes.readUInt32LE(at + 24);
    total += size;
    assert(size <= MAX_FILE && total <= MAX_EXPANDED, 'Expanded SD package too large');
    at += 46 + bytes.readUInt16LE(at + 28) + bytes.readUInt16LE(at + 30) + bytes.readUInt16LE(at + 32);
  }
  assert.equal(at, end, 'Invalid SD ZIP directory length');
}

function nroMetadata(bytes, name) {
  assert(bytes && bytes.length >= 0x20 && bytes.toString('ascii', 0x10, 0x14) === 'NRO0',
    'Invalid NRO: ' + name);
  const asset = bytes.readUInt32LE(0x18);
  assert(asset >= 0x20 && asset + 0x28 <= bytes.length &&
    bytes.toString('ascii', asset, asset + 4) === 'ASET', 'Missing NRO metadata: ' + name);
  const offset = bytes.readBigUInt64LE(asset + 0x18), size = bytes.readBigUInt64LE(asset + 0x20);
  assert(size >= 0x3070n && BigInt(asset) + offset + size <= BigInt(bytes.length),
    'Invalid NRO metadata bounds: ' + name);
  const start = asset + Number(offset);
  const string = (at, length) => bytes.subarray(at, at + length).toString('utf8').split('\0')[0];
  return [string(start, 0x200), string(start + 0x3060, 0x10)];
}

// SD releases carry their own complete inventory and receipt. These checks are
// integrity/schema checks; authenticity comes from the release's SHA256SUMS.
// In particular, nothing here pins an SD release to the desktop release's files.
async function validate(_root, bytes, { signal } = {}) {
  signal?.throwIfAborted();
  boundArchive(bytes);
  const entries = archive.decode(bytes), files = new Map(entries.map(file => [file.name, file.bytes]));
  const json = (name) => {
    const data = files.get(name);
    assert(data && data.length <= 1024 * 1024, 'Missing or oversized SD metadata: ' + name);
    return object(JSON.parse(data.toString('utf8')), name);
  };
  const manifest = json(MANIFEST);
  const menuOnly = manifest.format === 'iz2s.menu-sd.v1';
  assert(menuOnly || manifest.format === 'iz2s.stock-sd.v1', 'Unsupported SD package format');
  assert(['dual', 'iz2s', 'kaihen'].includes(manifest.mode), 'Unsupported SD startup mode');
  const inventory = records(manifest.files, 'SD inventory');
  assert.equal(inventory.length + 1, files.size, 'Incomplete SD inventory');
  assert(!Object.hasOwn(manifest.files, MANIFEST), 'Manifest cannot inventory itself');
  const verify = (name, row) => {
    relative(name);
    identity(row, name);
    const content = files.get(name);
    assert(content && content.length === row.bytes, 'Missing SD member or incorrect size: ' + name);
    assert.equal(archive.sha(content), row.sha256, 'SD member SHA-256 differs: ' + name);
  };
  for (const [name, row] of inventory) {
    signal?.throwIfAborted();
    assert(!['iz2s/core/', 'iz2s/modules/', 'dualboot/', 'switch/iz2s/'].some(prefix => name.startsWith(prefix)),
      'Legacy IZ2S layout in SD package');
    verify(name, row);
  }
  const receipt = json('iz2s/addon/install.json');
  assert.equal(receipt.format, 'iz2s.addon-install.v1', 'Unsupported SD receipt format');
  label(receipt.version, 'add-on version');
  if (manifest.version !== undefined) assert.equal(manifest.version, receipt.version, 'Add-on version differs');
  if (manifest.launcherVersion !== undefined)
    assert.equal(manifest.launcherVersion, label(receipt.launcherVersion, 'launcher version'), 'Launcher version differs');
  assert.equal(receipt.selectedMenu, manifest.mode, 'SD startup mode differs');
  assert.equal(receipt.modeFile, MODE_FILE, 'Unsupported startup mode path');
  assert.equal(files.get(MODE_FILE)?.toString('utf8'), manifest.mode + '\n', 'SD startup mode file differs');
  verify('hbmenu.nro', receipt.entry);
  const payload = records(receipt.payload, 'SD payload');
  for (const required of ['hbmenu.nro', 'iz2s/iz2s.nro', 'switch/iz2s-startup/iz2s-startup.nro'])
    assert(Object.hasOwn(receipt.payload, required), 'Missing required SD payload: ' + required);
  for (const [name, row] of payload) {
    verify(name, row);
    if (name.endsWith('.nro')) nroMetadata(files.get(name), name);
  }

  const upstream = object(receipt.upstream, 'upstream reference');
  assert.equal(upstream.format, 'iz2s.upstream-files.v1', 'Unsupported upstream reference format');
  label(upstream.version, 'KaiHEN version');
  const upstreamFiles = records(upstream.files, 'upstream inventory');
  identity(upstream.archive, 'upstream archive');
  relative(upstream.archive.name);
  assert(!upstream.archive.name.includes('/') && upstream.archive.name.endsWith('.zip'), 'Invalid upstream archive name');
  assert.equal(receipt.originalMenu?.path, ORIGINAL_MENU, 'Unsupported original menu path');
  assert.deepEqual(identity(receipt.originalMenu, ORIGINAL_MENU), identity(upstream.files['hbmenu.nro'], 'upstream menu'),
    'Original menu reference differs');
  verify(ORIGINAL_MENU, receipt.originalMenu);
  nroMetadata(files.get(ORIGINAL_MENU), ORIGINAL_MENU);

  if (menuOnly) {
    assert.equal(manifest.requiresKaiHEN, upstream.version, 'KaiHEN requirement differs');
    assert(![...files.keys()].some(name => name.startsWith('kaihen/')), 'Menu-only package contains KaiHEN system files');
  } else {
    assert.equal(manifest.systemFilesUnmodified, true, 'Modified KaiHEN system files');
    assert.equal(manifest.kaihenVersion, upstream.version, 'KaiHEN version differs');
    assert.deepEqual(manifest.upstreamArchive, upstream.archive, 'Upstream archive reference differs');
    for (const [name, row] of upstreamFiles) if (name !== 'hbmenu.nro') verify(name, row);
    for (const name of files.keys()) if (name.startsWith('kaihen/'))
      assert(Object.hasOwn(upstream.files, name), 'Unlisted KaiHEN system file: ' + name);
    const system = json('kaihen/system.json');
    assert.equal(system.version, upstream.version, 'KaiHEN system version differs');
    assert(Array.isArray(system.components), 'Missing KaiHEN components');
    const systemFiles = new Set();
    for (const component of system.components) {
      assert(Array.isArray(component.files), 'Missing KaiHEN component files');
      for (const row of component.files) {
        relative(row.path);
        assert(row.path.startsWith('kaihen/') && !systemFiles.has(row.path.toLowerCase()), 'Invalid KaiHEN component path');
        systemFiles.add(row.path.toLowerCase());
        verify(row.path, { bytes: row.size, sha256: row.sha256 });
      }
    }
  }

  const apps = object(manifest.bundledApplications, 'bundled applications'), appEntries = new Set();
  for (const [id, app] of Object.entries(apps)) {
    assert(/^[a-z0-9][a-z0-9-]{0,47}$/.test(id), 'Invalid bundled application ID');
    object(app, 'bundled application');
    label(app.name, 'application name');
    label(app.version, 'application version');
    relative(app.entry);
    assert(app.entry.startsWith('switch/' + id + '/') && app.entry.endsWith('.nro') &&
      !appEntries.has(app.entry.toLowerCase()), 'Invalid bundled application entry');
    appEntries.add(app.entry.toLowerCase());
    assert.deepEqual(nroMetadata(files.get(app.entry), app.entry), [app.name, app.version], 'Bundled application metadata differs');
  }
  if (manifest.applications !== undefined) {
    object(manifest.applications, 'NRO metadata inventory');
    for (const [name, metadata] of Object.entries(manifest.applications)) {
      relative(name);
      assert(name.endsWith('.nro') && Array.isArray(metadata) && metadata.length === 2, 'Invalid NRO metadata entry');
      assert.deepEqual(nroMetadata(files.get(name), name), metadata, 'NRO metadata differs: ' + name);
    }
  }
  return { entries, files, manifest };
}

async function read(root,{signal}={}){
 const inventory=JSON.parse(await fs.readFile(path.join(root,'distribution/files.json'),'utf8'));
 const external=JSON.parse(await fs.readFile(path.join(root,'distribution/external-files.json'),'utf8'));
 const row=inventory.files?.[FILENAME]||external[FILENAME];if(!row)return null;
 assert(Number.isSafeInteger(row.bytes)&&row.bytes>0&&row.bytes<=256*1024*1024&&/^[a-f0-9]{64}$/.test(row.sha256),'Invalid bundled SD inventory');
 const bytes=await fs.readFile(path.join(root,FILENAME),{signal}).catch(error=>{if(error.code==='ENOENT')return null;throw error;});
 if(!bytes)return null;
 assert.equal(bytes.length,row.bytes,'Bundled SD size differs');
 assert.equal(archive.sha(bytes),row.sha256,'Bundled SD SHA-256 differs');
 return {filename:FILENAME,bytes,sha256:row.sha256,...await validate(root,bytes,{signal})};
}
module.exports={read,validate};
