'use strict';
// Ordinary mounted-card file installation. This adapter does not invoke any
// acquisition, save installer, HEN patching, FTP or game-launch routing code.
const fs = require('node:fs/promises');
const path = require('node:path');
const {spawn} = require('node:child_process');

const commands = new Set(['status', 'verify', 'install', 'repair', 'restore', 'recover']);
const writes = new Set(['install', 'repair', 'restore', 'recover']);
function options(command, body, base) {
  if (!commands.has(command)) throw Error('Unknown menu action');
  if (!body || typeof body !== 'object' || Array.isArray(body)) throw Error('Invalid menu request');
  const file = (value, label) => {
    if (typeof value !== 'string' || value.length > 4096 || /[\x00-\x1f]/.test(value) || !path.isAbsolute(value))
      throw Error('Choose an absolute ' + label + ' path');
    return value;
  };
  const args = [path.join(base, 'src/addon.py'), command, '--package', base,
    '--sd-root', file(body.sdRoot, 'SD card folder')];
  if (body.upstreamArchive) args.push('--upstream-archive', file(body.upstreamArchive, 'KaiHEN ZIP'));
  if (body.mode !== undefined && body.mode !== 'dual') throw Error('Only DualBoot is available.');
  if (body.mode === 'dual' && command === 'install') args.push('--mode', 'dual');
  return args;
}
function create({root, python = 'python3', run = spawn}) {
  const base = path.join(root, 'addons/kaihen-menu');
  let active = null;
  async function information() {
    const [manifest, upstream] = await Promise.all([
      fs.readFile(path.join(base, 'payload.json'), 'utf8').then(JSON.parse),
      fs.readFile(path.join(base, 'upstream-lock.json'), 'utf8').then(JSON.parse),
    ]);
    return {format: manifest.format, version: manifest.version, defaultMode: 'dual',
      availableModes: ['dual'], upstreamVersion: upstream.version,
      consoleVerified: false, busy: !!active,
      releaseUrl: 'https://github.com/SeanHeuc/kaihen/releases/latest'};
  }
  async function mounts() {
    let text;
    try { text = await fs.readFile('/proc/mounts', 'utf8'); } catch { return []; }
    const targets = [...new Set(text.split('\n').map(line => line.split(' ')[1])
      .filter(Boolean).map(s => s.replace(/\\([0-7]{3})/g, (_, n) => String.fromCharCode(parseInt(n, 8)))))]
      .filter(s => /^\/(?:media|run\/media|mnt)\//.test(s));
    const result = [];
    // Called only on an explicit refresh; no repeated polling of mounted cards.
    for (const target of targets) {
      const st = await fs.lstat(path.join(target, 'kaihen/system.json')).catch(() => null);
      if (st?.isFile() && !st.isSymbolicLink()) result.push(target);
    }
    return result;
  }
  async function execute(command, body, {preview = false} = {}) {
    const args = options(command, body, base);
    if (preview && writes.has(command)) throw Error('Preview cannot write to an SD card');
    if (active) throw Error('Wait for the current SD card operation to finish');
    const job = new Promise((resolve, reject) => {
      const child = run(python, args, {cwd: root, shell: false,
        env: {...process.env, PYTHONDONTWRITEBYTECODE: '1'}, stdio: ['ignore', 'pipe', 'pipe']});
      let output = '', errors = '', overflow = false;
      child.stdout.on('data', data => {
        if (output.length + data.length > 1024 * 1024) overflow = true;
        else output += data.toString('utf8');
      });
      child.stderr.on('data', data => { if (errors.length < 8192) errors += data.toString('utf8'); });
      // Do not kill an in-progress transaction on an HTTP disconnect or timeout.
      child.once('error', reject);
      child.once('close', code => {
        if (code !== 0) return reject(Error(errors.trim() || 'The SD card operation failed'));
        if (overflow) return reject(Error('Unexpectedly large menu operation response'));
        try { resolve(JSON.parse(output)); } catch { reject(Error('Invalid menu operation response')); }
      });
    });
    active = job;
    try { return await job; } finally { if (active === job) active = null; }
  }
  return {information, mounts, execute, get busy() {return !!active;},
    idle: () => active ? active.catch(() => {}) : Promise.resolve()};
}
module.exports = {create, options};
