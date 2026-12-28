#!/usr/bin/env node
'use strict';
// Noninteractive panel entry point. Upstream run.js remains available unchanged.
const fs = require('node:fs/promises'), path = require('node:path');
const {spawn} = require('node:child_process');
const {createHash} = require('node:crypto');
async function prepare(folder) {
  // Use the packaged image without rebuilding it during installation.
  const directory = path.resolve(folder, '../dist/persist');
  const bootstrap = path.join(directory, 'persist-bootstrap.js');
  const template = path.join(directory, 'save-template.bin');
  const [bootstrapBytes, templateBytes, stageBytes, manifestBytes] = await Promise.all([
    fs.readFile(bootstrap), fs.readFile(template), fs.readFile(path.join(directory, 'standalone.js')),
    fs.readFile(path.join(directory, 'install-image.json'))
  ]);
  const manifest = JSON.parse(manifestBytes);
  const stage = stageBytes.toString('ascii');
  const bootstrapText = bootstrapBytes.toString('ascii');
  const start = bootstrapText.indexOf('"stage":`');
  const end = start < 0 ? -1 : bootstrapText.indexOf('`,"bytes":', start + 9);
  const embedded = end < 0 ? '' : bootstrapText.slice(start + 9, end).replace(/\\([`\\])/g, '$1');
  if (createHash('sha256').update(templateBytes).digest('hex') !==
      '32fa8a0d6dd0a480d8e541e63ea44c4619bc6f7be4282cfc3cb6a4f6d305dfae' ||
      !/^[\x00-\x7f]*$/.test(stage) || stageBytes.length !== manifest.bytes ||
      !/^[a-z0-9][a-z0-9.-]{0,63}$/.test(manifest.bootRevision || '') ||
      !stage.startsWith('/*civswitchfs profile=' + manifest.profile + ' boot=' + manifest.bootRevision + '*/') ||
      embedded !== stage) throw Error('Load Game image files are inconsistent');
  return {
    script: path.resolve(folder, '../tools/persist-install.mjs'),
    bootstrap,
    template
  };
}
async function inject({root, phy, hostMac = '', chatDelay = 10, handshakeScale = 1}) {
  const p = require('./integration.cjs').paths(root);
  require('./integration.cjs').validateKeys(await fs.readFile(p.keys, 'utf8'));
  if (!/^phy\d+$/.test(phy) || hostMac && !/^(?:[a-f0-9]{2}:){5}[a-f0-9]{2}$/i.test(hostMac)) throw Error('Invalid LDN radio or host');
  if (!Number.isInteger(chatDelay) || chatDelay < 10 || chatDelay > 5000 || !Number.isFinite(handshakeScale) || handshakeScale < 1 || handshakeScale > 10) throw Error('Invalid LDN timing');
  const {lines} = await require('./original-loader.cjs').build();
  console.log('CIV7_LDN_PAYLOAD_LINES=' + lines.length);
  const args = [path.join(p.folder, 'bash/network-panel.sh'), '--phy', phy, p.helper,
    p.helper, '-u', path.join(p.folder, 'ldn/main.py'), '--keys', p.keys, '--phy', phy,
    '--ifname', 'iz2s-civ7-ldn', '--chat-delay', String(chatDelay), '--handshake-scale', String(handshakeScale)];
  if (hostMac) args.push('--host', hostMac);
  await new Promise((resolve, reject) => {
    const child = spawn('bash', args, {cwd: p.folder, stdio: ['pipe', 'inherit', 'inherit']});
    const interrupt = () => child.kill('SIGTERM');
    process.on('SIGINT', interrupt); process.on('SIGTERM', interrupt);
    const cleanup = () => {process.off('SIGINT', interrupt); process.off('SIGTERM', interrupt);};
    child.on('error', error => {cleanup(); reject(error);});
    child.on('close', (code, signal) => {cleanup(); code === 0 ? resolve() : reject(Error('LDN delivery stopped: ' + (signal || code)));});
    child.stdin.on('error', error => {if (error.code !== 'EPIPE') console.error('LDN input pipe failed');});
    child.stdin.end(lines.join('\n') + '\n');
  });
  console.log('CIV7_LDN_DELIVERY_COMPLETE');
}
if (require.main === module) {
  const [phy, hostMac, delay, scale] = process.argv.slice(2);
  inject({root: path.resolve(__dirname, '../../..'), phy, hostMac, chatDelay: Number(delay), handshakeScale: Number(scale)})
    .catch(error => {console.error(error.message); process.exitCode = 1;});
}
module.exports = {inject, prepare};
