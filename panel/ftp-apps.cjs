'use strict';
// App/file management uses only the FTP session opened by the user.
const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const path = require('node:path');
const os = require('node:os');
const nro = require('../dependencies/iz2s-core/tools/nro-package.cjs');
const MAX_PACKAGE = 256 * 1024 * 1024;
const idPattern = /^[a-z0-9][a-z0-9-]{0,46}$/;
const safeName = name => typeof name === 'string' && !/[\\/:\x00-\x1f\x7f]/.test(name) && !['.', '..'].includes(name);

function create({files = require('../dependencies/iz2s-core/tools/pc-link-files.cjs'),
  publish = require('./ftp-text-files.cjs').publishTextFiles,
  prepare = require('../dependencies/iz2s-core/tools/prepare-sd-app.cjs').prepare} = {}) {
  let cache = null;
  async function snapshot() {
    const status = await files.ftpStatus();
    const cached = status.online && cache?.sessionId === status.sessionId ? cache : null;
    return {...status, files: !!status.online, apps: cached?.apps || [],
      inventoryLoaded: !!cached, inventoryError: cached?.error || ''};
  }
  async function scan(ftp, status) {
    const apps = [], errors = [];
    async function list(folder) {
      try {
        const info = await ftp.call('stat', folder);
        if (!info) return [];
        assert.equal(info.type, 'dir', 'An application directory is occupied by a file.');
        return await ftp.call('list', folder);
      } catch (error) {errors.push(folder + ': ' + error.message); return [];}
    }
    function add(folder, row, id, label) {
      const target = folder + '/' + row.name, format = path.posix.extname(row.name).toLowerCase();
      if (row.type !== 'file' || !safeName(row.name) || !['.nro', '.iza'].includes(format)) return;
      apps.push({id: id || nro.rowId('/sd' + target),
        name: label || row.name.replace(/\.(nro|iza)$/i, ''), format, bytes: row.size,
        displayPath: 'SD:' + target, source: 'sd', versionVerified: false});
    }
    // One directory level only. Never walk game folders or scan on a timer.
    for (const root of ['/switch', '/iz2s/modules']) {
      const rows = await list(root);
      for (const row of rows.filter(row => row.type === 'file')) if (root === '/switch' && /\.nro$/i.test(row.name)) add(root, row);
      const directories = rows.filter(row => row.type === 'dir' && safeName(row.name));
      if (directories.length > 512) errors.push(root + ': too many app folders; only the first 512 were checked.');
      for (const dir of directories.slice(0,512)) {
        const folder = root + '/' + dir.name;
        for (const row of await list(folder)) {
          if (root === '/iz2s/modules' && (!idPattern.test(dir.name) || !/^launcher\.(nro|iza)$/i.test(row.name))) continue;
          if (root === '/switch' && !/\.nro$/i.test(row.name)) continue;
          const primary = row.name.toLowerCase() === 'launcher.iza' || row.name.toLowerCase() === dir.name.toLowerCase()+'.nro';
          add(folder, row, primary && idPattern.test(dir.name) ? dir.name : null, dir.name);
        }
      }
    }
    cache = {sessionId: status.sessionId, apps, error: errors.join('\n')};
    return {...status, files: true, apps, inventoryLoaded: true, inventoryError: cache.error};
  }
  async function refresh() {return files.withDirectFtp((ftp, status) => scan(ftp, status));}
  async function readUpload(req, maxBytes) {
    const size = Number(req.headers['content-length']);
    assert(Number.isSafeInteger(size) && size > 0 && size <= maxBytes, 'Choose an application file up to 256 MiB (NRO up to 128 MiB).');
    const chunks = []; let received = 0;
    for await (const chunk of req) {
      received += chunk.length;
      assert(received <= size, 'Upload exceeded its declared size.');
      chunks.push(chunk);
    }
    assert.equal(received, size, 'Incomplete application upload.');
    return Buffer.concat(chunks, size);
  }
  async function install(req, fileName) {
    return files.withDirectFtp(async (ftp, status) => {
      const isNro = typeof fileName === 'string' && /\.nro$/i.test(fileName);
      const bytes = await readUpload(req, isNro ? nro.MAX_NRO : MAX_PACKAGE);
      let scratch;
      try {
        let changes, id, format;
        if (isNro) {
          id = nro.idFor(fileName); format = '.nro';
          await nro.metadata(bytes.length, (at, length) => bytes.subarray(at, at + length));
          changes = [{file:'/switch/' + id + '/' + id + '.nro', bytes}];
        } else {
          scratch = await fs.mkdtemp(path.join(os.tmpdir(), 'iz2s-ftp-app-'));
          const input = path.join(scratch, 'application.iza');
          await fs.writeFile(input, bytes, {mode:0o600});
          const prepared = await prepare(input, scratch);
          id = prepared.id; format = prepared.format === '.nro' ? '.nro' : '.iza';
          assert(idPattern.test(id), 'Invalid application ID.');
          changes = [];
          async function collect(folder, prefix = '') {
            for (const row of await fs.readdir(folder, {withFileTypes:true})) {
              assert(safeName(row.name) && !row.isSymbolicLink(), 'Unsafe application companion path.');
              const relative = prefix + row.name;
              if (row.isDirectory()) await collect(path.join(folder,row.name), relative + '/');
              else {
                assert(row.isFile(), 'Invalid application companion.');
                const target = format === '.nro' ? '/switch/' + id + '/' + (relative === 'launcher.nro' ? id + '.nro' : relative)
                  : '/iz2s/modules/' + id + '/' + relative;
                changes.push({file:target, bytes:await fs.readFile(path.join(folder,row.name))});
              }
            }
          }
          await collect(prepared.folder);
        }
        assert(changes.length && changes.reduce((sum,row) => sum + row.bytes.length,0) <= MAX_PACKAGE, 'Prepared application exceeds 256 MiB.');
        // Create parents before probing files. Missing parents are not FTP file entries.
        for (const folder of new Set(changes.map(row => path.posix.dirname(row.file)))) await ftp.call('mkdir',folder,'parents');
        const personal = /(?:\/(?:saves?|roms?|games|config|settings)\/|\.(?:cfg|ini|sav|key|keys)$)/i;
        const selected = [];
        for (const row of changes) if (!personal.test(row.file) || !await ftp.call('stat',row.file)) selected.push(row);
        // Publish the entry point last; keep all old files until the complete set is verified.
        selected.sort((a,b) => Number(/\.(nro|iza)$/.test(a.file)) - Number(/\.(nro|iza)$/.test(b.file)));
        const result = await publish(ftp, selected, {maxBytes:MAX_PACKAGE, allowEmpty:true});
        cache = null;
        const displayPath = 'SD:' + (format === '.nro' ? '/switch/'+id+'/'+id+'.nro' : '/iz2s/modules/'+id+'/launcher.iza');
        let inventoryWarning;
        try {await scan(ftp,status);} catch(error) {inventoryWarning = error.message;}
        return {id,format,displayPath,reused:!result.changed,readbackVerified:true,
          ...(result.cleanupWarning ? {cleanupWarning:result.cleanupWarning} : {}),
          ...(inventoryWarning ? {inventoryWarning} : {})};
      } finally {if (scratch) await fs.rm(scratch,{recursive:true,force:true});}
    });
  }
  async function remove(id, format) {
    return files.withDirectFtp(async (ftp,status) => {
      assert(cache?.sessionId === status.sessionId, 'Refresh SD apps before removing an application.');
      const app = cache.apps.find(row => row.id === id && row.format === format);
      assert(app, 'Select an installed application.');
      const target = app.displayPath.slice(3);
      assert(/^\/(?:switch\/|iz2s\/modules\/)/.test(target), 'Invalid application location.');
      const current = await ftp.call('stat',target);
      assert(current?.type === 'file' && current.size === app.bytes, 'The application changed. Refresh SD apps and retry.');
      await ftp.call('delete',target);
      cache.apps = cache.apps.filter(row => row !== app);
      return {removed:id,dataPreserved:true};
    });
  }
  return {snapshot,refresh,install,remove};
}
const service = create();
module.exports = {...service,create};
