'use strict';
const fs = require('node:fs/promises');
const path = require('node:path');
const {privateIP} = require('../core/session/network-discovery.cjs');
async function read(root) {
  const json = file => fs.readFile(path.join(root,file),'utf8').then(JSON.parse).catch(()=>null);
  const [history, previous, remembered] = await Promise.all([
    json('data/state/console-addresses.json'),json('data/log/pc-link/connection.json'),json('data/state/ftp-address.json')]);
  return [...new Set([remembered?.host,...(Array.isArray(history?.observations)?history.observations:[]).map(row=>row?.address),
    previous?.consoleIp,...(Array.isArray(previous?.consoleAddresses)?previous.consoleAddresses:[])].filter(privateIP))].slice(0,3);
}
async function save(root,host) {
  if (!privateIP(host)) return;
  await require('../core/session/ledger.cjs').saveJson(path.join(root,'data/state/ftp-address.json'),{host});
}
module.exports = {read,save};
