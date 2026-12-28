// The existing IZ2SCiv installer starts byte-preserved stock KaiHEN.
import fs from "node:fs";
import path from "node:path";
import {fileURLToPath} from "node:url";
import {createHash} from "node:crypto";
import policy from "../src/runtime-policy.cjs";

const runtime = path.resolve(path.dirname(fileURLToPath(import.meta.url)),
    "../../../dependencies/iz2s-core/runtime");
const loadGameRuntime = path.resolve(path.dirname(fileURLToPath(import.meta.url)),
    "../load-game-runtime");
export const CORE_PACKAGE_PATH = "@Sdcard:/kaihen/bin/hen/exefs.nsp";
export const RUNTIME_FILES = {
    bootstrap: ["bootstrap.bin", "/kaihen/bin/bootstrap.bin"],
    ro: ["ro/main", "/kaihen/bin/ro/main"],
    core: ["core/main", "/kaihen/bin/hen/main"],
    game: ["game/main", "/kaihen/bin/game/main"]
};

export function loadIz2sRuntime(root = loadGameRuntime) {
    const records = JSON.parse(fs.readFileSync(path.join(root, "package-manifest.json")));
    function read(relative) {
        const record = records.find(item => item.path === relative);
        const bytes = fs.readFileSync(path.join(root, "package", relative));
        const sha256 = createHash("sha256").update(bytes).digest("hex");
        if (!record || record.bytes !== bytes.length || record.sha256 !== sha256)
            throw Error("IZ2S runtime integrity check failed: " + relative);
        return {bytes, sha256};
    }
    const manifest = {};
    for (const [name, [source, target]] of Object.entries(RUNTIME_FILES)) {
        const file = read(source);
        if (policy.HEADER_BYTES[name])
            policy.validateMutable(name, file.bytes.subarray(0, policy.HEADER_BYTES[name]), file.bytes.length);
        manifest[name] = {path: target, size: file.bytes.length, sha256: file.sha256};
    }
    const bootstrap = read("bootstrap.bin");
    policy.validateBootstrap(bootstrap.bytes);
    if (!bootstrap.bytes.includes(Buffer.from("/kaihen/")) ||
        bootstrap.bytes.includes(Buffer.from("/iz2s/")))
        throw Error("Expected the unchanged official KaiHEN bootstrap");
    return {manifest, packagePath: CORE_PACKAGE_PATH, bootPolicy: policy.BOOT_POLICY};
}

export const iz2sRuntimePlugin = {
    name: "iz2s-runtime",
    setup(build) {
        build.onResolve({filter: /^iz2s:runtime-data$/}, () =>
            ({path: "runtime", namespace: "iz2s-runtime"}));
        build.onLoad({filter: /.*/, namespace: "iz2s-runtime"}, () => ({
            contents: "export default " + JSON.stringify(loadIz2sRuntime(loadGameRuntime)) + ";",
            loader: "js"
        }));
    }
};
