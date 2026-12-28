// Use the same verified, prebuilt applications as the panel's library exports.
import fs from 'node:fs/promises';
import path from 'node:path';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
const require = createRequire(import.meta.url);
const archive = require('../../../core/archive.cjs');
const {directImage} = require('../../../dependencies/iz2s-core/sd-compat.cjs');
const storage = require('../../../core/module-storage.cjs');
const nro = require('../../../dependencies/iz2s-core/tools/nro-package.cjs');
const {relative} = require('../../../core/descriptors.cjs');
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
export const APP_IDS = Object.freeze(['iz2s-cheese', 'izpsx', 'iz-file-deck', 'nx2-brerun']);

export async function buildSdApplications(base = root) {
    const profile = JSON.parse(await fs.readFile(path.join(base, 'distribution/profile.json'), 'utf8'));
    if (profile.moduleDirectories.length === 0) {
        const bundled = await require('../../../core/packages/bundled-sd.cjs').read(base);
        if (!bundled) throw Error('Missing bundled SD applications');
        const apps = bundled.manifest.apps;
        if (JSON.stringify(apps.map(app => app.id)) !== JSON.stringify(APP_IDS))
            throw Error('Bundled SD application set differs');
        const nro = require('../../../dependencies/iz2s-core/tools/nro-package.cjs');
        const iza = require('../../../core/console/sd-launcher/package.cjs');
        const assets = require('../../../core/console/sd-launcher/assets.cjs');
        for (const app of apps) {
            const expectedPath = storage.paths(app.id).path.slice(1) + '/';
            if (app.path !== expectedPath) throw Error('Bundled SD application path differs');
            const program = bundled.files.get(app.path + (app.format === '.nro' ? 'launcher.nro' : 'launcher.iza'));
            if (!program || program.length !== app.launcher.bytes || archive.sha(program) !== app.launcher.sha256)
                throw Error('Bundled SD application SHA-256 differs');
            if (app.format === '.nro') {
                const metadata = await nro.metadata(program.length, (at, size) => program.subarray(at, at + size));
                if (!nro.switch2Program(program) || metadata.version !== app.version)
                    throw Error('Bundled NRO ABI or version differs');
                const seen = new Set(['launcher.nro']);
                for (const asset of app.assets || []) {
                    relative(asset.path);
                    if (seen.has(asset.path.toLowerCase())) throw Error('Duplicate NRO companion');
                    seen.add(asset.path.toLowerCase());
                    const data = bundled.files.get(app.path + asset.path);
                    if (!data || data.length !== asset.bytes || archive.sha(data) !== asset.sha256)
                        throw Error('Bundled NRO companion differs');
                }
            } else {
                const header = iza.decode(program);
                if (header.id !== app.id) throw Error('Bundled IZA identity differs');
                const binding = JSON.parse(bundled.files.get(app.path + 'sd-bundle.json'));
                assets.verifyBinding(header, binding.assets);
                for (const asset of binding.assets) {
                    const data = bundled.files.get(app.path + asset.path);
                    if (!data || data.length !== asset.bytes || archive.sha(data) !== asset.sha256)
                        throw Error('Bundled IZA companion differs');
                }
            }
        }
        const entries = bundled.entries.filter(file => file.name.startsWith('iz2s/licenses/applications/') ||
            apps.some(app => file.name.startsWith(app.path)));
        return {apps, entries};
    }
    const selected = new Map();
    for (const directory of profile.moduleDirectories) {
        if (!/^[A-Za-z0-9][A-Za-z0-9-]{0,63}$/.test(directory)) throw Error('Invalid bundled module directory');
        const home = path.join(base, 'modules', directory);
        const descriptor = JSON.parse(await fs.readFile(path.join(home, 'module.json'), 'utf8'));
        if (!APP_IDS.includes(descriptor.id)) continue;
        if (selected.has(descriptor.id)) throw Error('Duplicate SD application: ' + descriptor.id);
        const checked = archive.inspect(await fs.readFile(path.join(home, descriptor.id + '.module.zip')));
        if (checked.descriptor.id !== descriptor.id || checked.descriptor.version !== descriptor.version)
            throw Error('Bundled SD application identity differs: ' + descriptor.id);
        selected.set(descriptor.id, checked);
    }
    const entries = [], apps = [];
    for (const id of APP_IDS) {
        const checked = selected.get(id);
        if (!checked) throw Error('Bundled SD application is missing: ' + id);
        const prefix = storage.paths(id).path.slice(1) + '/';
        const version = checked.descriptor.version;
        for (const file of checked.files) {
            if (file.name.startsWith('licenses/') || /^(?:LICENSE|COPYING|COPYRIGHT|NOTICE|THIRD_PARTY|FONT-LICENSE)(?:[.-]|$)/i.test(file.name))
                entries.push({name:'iz2s/licenses/applications/' + id + '/' + file.name, bytes:file.bytes});
        }
        const image = directImage(checked.descriptor, checked.files);
        if (!image) {
            const app = archive.switchApp(checked);
            const program = await nro.moduleProgram(checked, app);
            if (!program) throw Error('Bundled SD application has no prebuilt launcher: ' + id);
            const metadata = await nro.metadata(program.length, (at, size) => program.subarray(at, at + size));
            // The module uses semver; preserve an upstream NACP such as "0.9" verbatim.
            if (metadata.version !== version && metadata.version + '.0' !== version)
                throw Error('NRO release version differs from the module: ' + id);
            const companions = nro.moduleCompanions(checked, app);
            entries.push({name:prefix + 'launcher.nro', bytes:program});
            for (const file of companions) entries.push({name:prefix + file.name, bytes:file.bytes});
            apps.push({id, version:metadata.version, path:prefix, format:'.nro',
                launcher:{bytes:program.length, sha256:archive.sha(program)},
                assets:companions.map(file => ({path:file.name, bytes:file.bytes.length, sha256:archive.sha(file.bytes)}))});
            continue;
        }
        const launcher = {bytes: image.bytes.length, sha256: archive.sha(image.bytes)};
        const assets = image.companions.map(({path, bytes, sha256}) => ({file:path, path, bytes, sha256}));
        entries.push({name:prefix + 'launcher.iza', bytes:image.bytes});
        for (const row of image.companions) entries.push({name:prefix + row.path, bytes:row.contents});
        entries.push({name:prefix + 'sd-bundle.json', bytes:Buffer.from(JSON.stringify({
            format:'iz2s.sd-bundle', version:1, id, launcher, assets
        }, null, 2) + '\n')});
        apps.push({id, version:checked.descriptor.version, path:prefix, launcher, assets});
    }
    return {entries, apps};
}
