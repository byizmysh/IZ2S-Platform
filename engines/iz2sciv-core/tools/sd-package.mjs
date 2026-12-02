// Offline SD kit: no console, FTP, keys or previous launcher installation needed.
import fs from "node:fs/promises";
import path from "node:path";
import {fileURLToPath} from "node:url";
import {createRequire} from "node:module";
import {randomUUID} from "node:crypto";
import {loadIz2sRuntime, RUNTIME_FILES} from "./iz2s-runtime.mjs";
import {buildSdApplications} from "./sd-apps.mjs";
import policy from "../src/runtime-policy.cjs";
const require = createRequire(import.meta.url);
const archive = require("../../../core/archive.cjs");
const engine = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const platform = path.resolve(engine, "../..");
const runtime = path.resolve(engine, "../iz2s-core/runtime");
export const FILENAME = "iz2sciv-core-sd.zip";

export async function buildSdPackage() {
    const distribution = JSON.parse(await fs.readFile(path.join(platform, 'distribution/profile.json'), 'utf8'));
    if (distribution.moduleDirectories.length === 0) {
        const bundled = await require('../../../core/packages/bundled-sd.cjs').read(platform);
        if (!bundled) throw Error('Missing bundled SD package');
        return {filename: FILENAME, bytes: bundled.bytes, sha256: bundled.sha256};
    }
    const {manifest} = loadIz2sRuntime();
    const provenance = JSON.parse(await fs.readFile(path.join(runtime, "provenance.json"), "utf8"));
    const profile = JSON.parse(await fs.readFile(path.join(platform, "distribution/profile.json"), "utf8"));
    const entries = [];
    async function add(source, target, expected) {
        const bytes = await fs.readFile(path.join(runtime, "package", source));
        if (bytes.length !== expected.size || archive.sha(bytes) !== expected.sha256)
            throw Error("IZ2S runtime integrity check failed: " + source);
        entries.push({name: target, bytes});
    }
    for (const [name, [source, target]] of Object.entries(RUNTIME_FILES))
        await add(source, target.slice(1), manifest[name]);
    const records = JSON.parse(await fs.readFile(path.join(runtime, "package-manifest.json"), "utf8"));
    if (new Set(records.map(record => record.path)).size !== records.length)
        throw Error('Duplicate IZ2S package manifest path');
    // NRO dependencies are separate SD files, loaded only when a program asks
    // for them. Bind both the declared set and each file to the package hashes.
    const libraries = records.filter(row => row.path.startsWith("iz2s/lib/"));
    const declaredLibraries = provenance.launcher.sharedLibraries || [];
    if (JSON.stringify(libraries.map(row => row.path).sort()) !==
        JSON.stringify([...declaredLibraries].sort()))
        throw Error("NRO shared libraries do not match runtime provenance");
    for (const record of libraries) {
        if (!/^iz2s\/lib\/lib[a-zA-Z0-9+.-]+\.so\.[0-9]+$/.test(record.path))
            throw Error("Invalid NRO shared library path");
        await add(record.path, record.path, {...record, size: record.bytes});
    }
    // Both frontends use one resident HEN. Kaihen's files are downloaded
    // separately from the official release by an explicit PC panel action.
    if (records.some(row => row.path.startsWith('official-kaihen/') ||
        row.path === 'programs/hbmenu-kaihen-20261201.1.nro'))
        throw Error('Official Kaihen files must not be bundled with IZ2S');
    const officialRelease = JSON.parse(await fs.readFile(
        path.join(runtime, 'official-kaihen-release.json'), 'utf8'));
    if (officialRelease.format !== 'iz2s.official-kaihen-release.v1' ||
        officialRelease.tag !== '20261201.1' ||
        officialRelease.assetSha256 !==
            '352ab7668b3bea2aa096718bc9aef687880dcddac31ca634b1229c5d6559d1be' ||
        officialRelease.files.length !== 55 ||
        new Set(officialRelease.files.map(file => file.path)).size !== 55)
        throw Error('Official Kaihen release record differs');
    const kaihenMenu = officialRelease.files.find(file => file.path === 'sdcard/hbmenu.nro');
    const kaihenLoader = officialRelease.files.find(file => file.path === 'sdcard/kaihen/bin/game/main');
    if (!kaihenMenu || kaihenMenu.bytes !== 11852414 ||
        kaihenMenu.sha256 !== 'bf6268b580dae72cbe21c5a6d9920db5cc1a5e644010b855e86fbf85ed795896' ||
        !kaihenLoader || kaihenLoader.bytes !== 71915 ||
        kaihenLoader.sha256 !== 'b988d45167ac52e1fa777fe71fcde1a21c92d29512f0540c1f7402a3462e161e')
        throw Error('Official Kaihen frontend contract differs');
    // Optional first-run acceleration. Runtime GPU/driver/shader/SHA checks
    // still decide whether the console can use this immutable seed.
    const menuSeed = records.find(row => row.path === 'iz2s/cache/menu-vulkan-seed.bin');
    if (menuSeed) await add(menuSeed.path, menuSeed.path, {...menuSeed, size: menuSeed.bytes});
    const exefs = records.find(row => row.path === 'game/exefs.nsp');
    if (!exefs) throw Error('Missing game executable package');
    await add(exefs.path, 'iz2s/core/bin/' + exefs.path, {...exefs, size:exefs.bytes});
    // Optional attach is copied with the package, never read during Load Game.
    const attach = records.find(row => row.path === 'attach/subsdk');
    if (!attach) throw Error('Missing optional attach component');
    await add(attach.path, 'iz2s/core/bin/' + attach.path, {...attach, size: attach.bytes});
    // The native menu is embedded in game/main.
    for (const record of records.filter(row => row.path.startsWith("licenses/")))
        await add(record.path, "iz2s/" + record.path, {...record, size: record.bytes});
    if (provenance.launcher.splitRuntime) {
        const expected = provenance.launcher.splitRuntime;
        const record = records.find(row => row.path === "iz2s/modules/split-runtime.izdata");
        if (!record || expected.path !== record.path || expected.bytes !== record.bytes ||
            expected.sha256 !== record.sha256)
            throw Error("IZ2S split runtime does not match its package manifest");
        await add(record.path, record.path, {...record, size: record.bytes});
    }
    if (provenance.launcher.splitUiFont === "DejaVu Sans Bold")
        entries.push({name: "iz2s/licenses/DejaVu-Split-UI.txt",
            bytes: await fs.readFile(path.resolve(engine, "../../language/fonts/LICENSE.txt"))});
    const diagnostics = [];
    if (provenance.systemRuntime?.layeredFsIncluded) {
        await require("../../../sources/layeredfs-stage3/verify.cjs").verify(platform);
        entries.push({name: "iz2s/README-LayeredFS.txt",
            bytes: await fs.readFile(path.join(platform, "tools/layeredfs/README.md"))});
        // LayeredFS is part of the native core. Its optional diagnostic NRO
        // and NRO-specific license are not installed by the standard SD kit.
    }
    const applications = await buildSdApplications();
    entries.push(...applications.entries);
    entries.push({name: "iz2s/README-IZ2SCiv.txt", bytes: Buffer.from(
        "Extract the contents of this ZIP to the SD card root. Merge the iz2s folder\n" +
        "and replace matching files. Keep existing applications, game data and settings.\n" +
        "Included apps: IZ2S Cheese, IZPSX, Foldrift, and NX2 BreRUN.\n" +
        "IZ2S-only is selected initially. For DualBoot, select it in the panel and download the configured SD ZIP.\n" +
        `PC panel ${profile.version}; console launcher ${provenance.launcher.version}.\n` +
        "Safely eject the SD card and insert it into the powered-off console.\n" +
        "For a first installation, use the PC panel to install the matching launch save.\n" +
        "After installing or replacing the save, fully restart the console once,\n" +
        "then open Civilization VII and select Load Game.\n" +
        "After CORE IS RUNNING, close Civ7 with HOME then X.\n" +
        "In Dual mode, R + A opens IZ2S; L + A opens the Kaihen menu.\n" +
        "Use the panel to select IZ2S-only, Dual or Kaihen-menu mode.\n" +
        (provenance.systemRuntime?.layeredFsIncluded ?
        "Launch ordinary Switch 1 or Switch 2 games WITHOUT R or L to use their mods.\n" +
        "No PC server is needed for LayeredFS after installation.\n" +
        "See README-LayeredFS.txt for mod folders and launch instructions.\n" : "") +
        "After a full console restart, repeat activation through Load Game.\n" +
        "Use the files and launch save from the same installer when updating the system.\n")});
    // Archive defaults stay separate from the user's live boot preferences.
    // Updating the SD package must never reset a mode chosen in the panel.
    const kaihenLoaderSha = 'b988d45167ac52e1fa777fe71fcde1a21c92d29512f0540c1f7402a3462e161e';
    entries.push({name: 'dualboot/defaults/boot-mode.txt', bytes: Buffer.from('iz2s\n', 'ascii')});
    entries.push({name: 'dualboot/defaults/kaihen-loader.sha256',
        bytes: Buffer.from(kaihenLoaderSha + '\n', 'ascii')});
    entries.push({name: 'dualboot/defaults/kaihen-loader-compat.txt',
        bytes: Buffer.from('protocol=14 sha256=' + kaihenLoaderSha + '\n', 'ascii')});
    const dualbootFiles = new Set(['dualboot/defaults/boot-mode.txt',
        'dualboot/defaults/kaihen-loader.sha256', 'dualboot/defaults/kaihen-loader-compat.txt']);
    if (entries.some(entry => !entry.name.startsWith('iz2s/') && !dualbootFiles.has(entry.name)))
        throw Error('Unexpected non-IZ2S SD root member');
    const contents = entries.map(({name, bytes}) => ({path: name, bytes: bytes.length, sha256: archive.sha(bytes)}));
    if (provenance.systemRuntime?.protocolVersion !== 14)
        throw Error('IZ2S 0.5 package requires the rebuilt HEN protocol 14');
    entries.push({name: "iz2s/iz2sciv-sd-manifest.json", bytes: Buffer.from(JSON.stringify({
        name: "IZ2SCiv core", format: "iz2sciv.sd.v1", packageVariant: "four-apps",
        panelVersion: profile.version, buildId: profile.buildId, launcherVersion: provenance.launcher.version,
        protocolVersion: 14,
        officialKaihen: {tag: '20261201.1',
            releaseSha256: '352ab7668b3bea2aa096718bc9aef687880dcddac31ca634b1229c5d6559d1be'},
        officialKaihenIncluded: false,
        frontends: {kaihen: {path: '/hbmenu.nro', bytes: kaihenMenu.bytes,
            sha256: kaihenMenu.sha256, requiresProtocol: 14,
            loader: {path: '/kaihen/bin/game/main', bytes: 71915,
                sha256: 'b988d45167ac52e1fa777fe71fcde1a21c92d29512f0540c1f7402a3462e161e'}}},
        bootModeConfig: {path: '/dualboot/boot-mode.txt',
            modes: ['iz2s', 'dual', 'kaihen-frontend'],
            loaderPinPath: '/dualboot/kaihen-loader.sha256',
            loaderCompatPath: '/dualboot/kaihen-loader-compat.txt',
            defaultsPath: '/dualboot/defaults/boot-mode.txt',
            defaultsLoaderPinPath: '/dualboot/defaults/kaihen-loader.sha256',
            defaultsLoaderCompatPath: '/dualboot/defaults/kaihen-loader-compat.txt'},
        bootCompatibility: policy.compatibilityContract(records),
        revision: provenance.launcher.revision, menuId: provenance.launcher.packagedMenuId,
        systemRuntime: provenance.systemRuntime,
        apps: applications.apps, diagnostics, files: contents
    }, null, 2) + "\n")});
    const bytes = archive.encode(entries);
    return {filename: FILENAME, bytes, sha256: archive.sha(bytes)};
}

export async function getSdPackage() {
    const inventory = JSON.parse(await fs.readFile(path.join(platform, "distribution/files.json"), "utf8"));
    const record = inventory.files[FILENAME];
    if (!record) return buildSdPackage();
    const bytes = await fs.readFile(path.join(platform, FILENAME));
    const sha256 = archive.sha(bytes);
    if (bytes.length !== record.bytes || sha256 !== record.sha256)
        throw Error("Bundled SD archive integrity check failed: " + FILENAME);
    return {filename: FILENAME, bytes, sha256};
}

export async function writeSdPackage() {
    const result = await buildSdPackage();
    const output = path.join(engine, "dist", result.filename);
    await fs.mkdir(path.dirname(output), {recursive: true});
    const temporary = output + "." + randomUUID();
    try { await fs.writeFile(temporary, result.bytes, {flag: "wx"}); await fs.rename(temporary, output); }
    finally { await fs.rm(temporary, {force: true}); }
    return {...result, path: output};
}
if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    writeSdPackage().then(result => console.log(result.path + "\nSHA-256: " + result.sha256))
        .catch(error => { console.error(error.message); process.exitCode = 1; });
}
