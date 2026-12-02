'use strict';
// Existing authenticated PC Link file channel, operation E (execute existing).
function payload(app, args='') {
  if (!app || app.format !== '.nro') throw Error('Select an installed NRO.');
  const installed = require('./nro-package.cjs').installedPath(app);
  const file = 'sdmc:' + installed.slice(3);
  if (!file.startsWith('sdmc:/iz2s/modules/') || !file.endsWith('.nro') ||
      file.length >= 512 || /[\x00-\x1f\x7f-\uffff\\:"]/u.test(file.slice(6)) ||
      file.slice(6).split('/').some(s => !s || s === '.' || s === '..'))
    throw Error('Invalid installed NRO path.');
  if (typeof args !== 'string' || /[^\x20-\x7e]/.test(args) || args.length > 500)
    throw Error('Arguments must be a short printable command line.');
  return Buffer.from(file + '\0' + args + '\0', 'ascii');
}
module.exports = {payload};
