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
    const exefs = records.find(row => row.path === 'game/exefs.nsp');
    if (!exefs) throw Error('Missing game executable package');
    await add(exefs.path, 'iz2s/core/bin/' + exefs.path, {...exefs, size:exefs.bytes});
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
            bytes: await fs.readFile(path.join(platform, "tools/layeredfs/README.ru.md"))});
        // LayeredFS is part of the native core. Its optional diagnostic NRO
        // and NRO-specific license are not installed by the standard SD kit.
    }
    const applications = await buildSdApplications();
    entries.push(...applications.entries);
    entries.push({name: "iz2s/README-IZ2SCiv.txt", bytes: Buffer.from(
        "Extract the contents of this ZIP to the SD card root. Merge the iz2s folder\n" +
        "and replace matching files. Keep existing applications, game data and settings.\n" +
        "Included apps: IZ2S Cheese, IZPSX, Foldrift, and NX2 BreRUN.\n" +
        `PC panel ${profile.version}; console launcher ${provenance.launcher.version}.\n` +
        "Safely eject the SD card and insert it into the powered-off console.\n" +
        "For a first installation, use the PC panel to install the matching launch save.\n" +
        "After installing or replacing the save, fully restart the console once,\n" +
        "then open Civilization VII and select Load Game.\n" +
        "After CORE IS RUNNING, close Civ7 with HOME then X.\n" +
        "Hold R when launching a Switch 2 game to open IZ2S.\n" +
        (provenance.systemRuntime?.layeredFsIncluded ?
        "Launch ordinary Switch 1 or Switch 2 games WITHOUT R to use their mods.\n" +
        "No PC server is needed for LayeredFS after installation.\n" +
        "See README-LayeredFS.txt for mod folders and launch instructions.\n" : "") +
        "After a full console restart, repeat activation through Load Game.\n" +
        "Use the files and launch save from the same installer when updating the system.\n")});
    const contents = entries.map(({name, bytes}) => ({path: name, bytes: bytes.length, sha256: archive.sha(bytes)}));
    entries.push({name: "iz2s/iz2sciv-sd-manifest.json", bytes: Buffer.from(JSON.stringify({
        name: "IZ2SCiv core", format: "iz2sciv.sd.v1", packageVariant: "four-apps",
        panelVersion: profile.version, buildId: profile.buildId, launcherVersion: provenance.launcher.version,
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
