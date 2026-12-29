'use strict';

// The official SD metadata names a release, but does not state the HEN
// protocol. Keep this read informational; boot compatibility is verified
// separately against a tested profile.
const SYSTEM_PATH = '/kaihen/system.json';
const MAX_BYTES = 16 * 1024;
const DATE_VERSION = /^[0-9]{8}(?:\.[0-9]{1,4}|[a-z])?$/;
const RELEASE_VERSION = /^(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)$/;

function parse(bytes) {
  if (!Buffer.isBuffer(bytes) || !bytes.length || bytes.length > MAX_BYTES)
    return {status: 'invalid'};
  let data;
  try { data = JSON.parse(bytes.toString('utf8')); }
  catch { return {status: 'invalid'}; }
  if (!data || typeof data !== 'object' || Array.isArray(data) ||
      typeof data.version !== 'string' || data.version.length > 32 ||
      !(DATE_VERSION.test(data.version) || RELEASE_VERSION.test(data.version)))
    return {status: 'invalid'};
  return {status: 'detected', version: data.version};
}

async function read(ftp) {
  const info = await ftp.call('stat', SYSTEM_PATH);
  if (!info) return {status: 'missing'};
  if (info.type !== 'file' || !Number.isSafeInteger(info.size) ||
      info.size <= 0 || info.size > MAX_BYTES) return {status: 'invalid'};
  const bytes = await ftp.download(SYSTEM_PATH, info.size,
    new AbortController().signal).read(0, info.size);
  if (bytes.length !== info.size) return {status: 'invalid'};
  return parse(bytes);
}

module.exports = {SYSTEM_PATH, MAX_BYTES, parse, read};
