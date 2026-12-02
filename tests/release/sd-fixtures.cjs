'use strict';
// Test module exports using the actual SD bytes, without restoring PC modules.
const path = require('node:path');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '../..');
let bundle;
async function moduleFor(id) {
  bundle ??= require('../../core/packages/bundled-sd.cjs').read(root);
  const {manifest, files: members} = await bundle;
  const app = manifest.apps.find(row => row.id === id);
  assert(app, 'Application absent from SD bundle: ' + id);
  const isNro = app.format === '.nro';
  const manifestName = 'switch/app.json';
  const names = [isNro ? 'launcher.nro' : 'launcher.iza',
    ...(!isNro ? ['sd-bundle.json'] : []), ...(app.assets || []).map(row => row.path)];
  const entry = isNro
    ? {id, format: 'izlauncher.nro-app', abi: 1, target: 'switch2',
      program: 'launcher.nro', companions: app.assets}
    : {id};
  const files = names.map(name => ({name: 'switch/' + name, bytes: members.get(app.path + name)}));
  for (const file of files) assert(Buffer.isBuffer(file.bytes), file.name);
  files.push({name: manifestName, bytes: Buffer.from(JSON.stringify(entry))});
  return {descriptor: {id, version: app.version, switch: {
    entry: manifestName, files: files.map(file => file.name),
    ...(!isNro ? {sdImage: 'switch/launcher.iza'} : {})
  }}, files};
}
module.exports = {moduleFor};
