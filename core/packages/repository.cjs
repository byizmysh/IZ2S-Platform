const fs = require('node:fs/promises'),
  path = require('node:path'),
  crypto = require('node:crypto');
const registry = require('../modules.cjs'),
  catalog = require('../services/app-catalog.cjs'),
  archive = require('../archive.cjs'),
  storeCatalog = require('./store-catalog.cjs');
async function create(root, options = {}) {
  root = path.resolve(root);
  const shell=options.shell||process.env.IZ2S_SHELL||process.env.IZ15_SHELL||'izlauncher';
  const shellDescriptor=require('../descriptors.cjs').scan(root,'shell').items.find(item=>item.id===shell);
  const compatibilityOptions={...options,shell,shellDescriptor};
  const moduleOptions={pinned:options.source!=='current'};
  const inventoryNow=()=>registry.list(root,moduleOptions);
  const folder = path.join(root, 'data/imports');
  await fs.mkdir(folder, { recursive: true });
  async function inspectFromInventory(name, inventory) {
    if (!/^[a-z0-9][a-z0-9._-]{0,95}\.(?:module\.zip|izs|izp)$/.test(name))
      throw Error('Invalid package name');
    const m = inventory.modules.find(
        (m) =>
          m.id + '.module.zip' === name ||
          m.descriptor.legacy?.packageNames?.includes(name),
      );
    if (!m)
      throw Error(
        'Unknown module; import legacy packages with the original key first',
      );
    if (!m.descriptor.switch) throw Error('Module has no Switch component');
    const declared = new Set(m.descriptor.switch.files);
    const {files, manifest} = archive.switchApp({...m, files:m.files.filter(file => declared.has(file.name))});
    if (manifest.id !== m.id) throw Error('Switch/module identity differs');
    const compatibility = require('../compatibility.cjs').moduleCompatibility(
      m.descriptor,
      compatibilityOptions,
    );
    for (const dependency of m.descriptor.dependencies || [])
      if (dependency.kind === 'module') {
        const reason=require('../compatibility.cjs').dependencyReason(dependency,inventory.modules.find(other=>other.id===dependency.id));if(!reason)continue;
        compatibility.supported = false;
        compatibility.reasons.push(reason);
      }
    const sessionFingerprint=require('../module-pins.cjs').fingerprint(root,m.id);
    const providerChanged=options.sessionProviders===true&&!!manifest.hostRuntime&&!!m.descriptor.server&&!!sessionFingerprint&&sessionFingerprint!==m.sha256;
    const icon = files.find((f) => f.name === manifest.icon);
    if (!icon || icon.bytes.length > 2 * 1024 * 1024)
      throw Error('Package icon unavailable');
    const sdPolicy=require('../console/sd-launcher/adapters.cjs').eligibility(manifest,files);
    return {
      ...m,
      file: m.id + '.module.zip',
      module: m.descriptor,
      files,
      contents: {
        upstreamSourceBytes: m.files
          .filter((f) => f.name.startsWith('vacuumtube/'))
          .reduce((n, f) => n + f.bytes.length, 0),
        moduleDependencies: (m.descriptor.dependencies || [])
          .filter((d) => d.kind === 'module')
          .map((d) => d.id),
        switchSourceBytes: files.reduce((n, f) => n + f.bytes.length, 0),
        serverSourceBytes: m.files
          .filter((f) => f.name.startsWith('server/'))
          .reduce((n, f) => n + f.bytes.length, 0),
        externalDependencies: (m.descriptor.dependencies || [])
          .filter((d) => d.kind === 'external-download')
          .map((d) => d.id),
      },
      format: manifest.format === 'izlauncher.nro-app' ? '.nro' : undefined,
      metadata: {
        id: m.id,
        name: m.descriptor.name,
        appVersion: m.descriptor.version,
        description: manifest.description,
        kind: manifest.builtin ? 'builtin' : 'gpu-app',
      },
      sd: sdPolicy,
      coreSd: require('../../dependencies/iz2s-core/sd-compat.cjs').eligibility(manifest,m.descriptor,files,
        {checkedSd:sdPolicy,sha256:m.sha256,archiveFiles:m.files}),
      session: {...require('./install-plan.cjs').sessionEligibility(manifest,{engine:options.engine}),...(providerChanged?{compatible:false,requiresFreshSession:true,reason:'Start a new launcher session to load the updated PC component for this module.'}:{}),requiresFilesystem:require('../services/app-requirements.cjs').requiresFilesystem(manifest)},
      resident: require('../../shells/izlauncher/resident/compatibility.cjs').candidate({manifest,effects:manifest.audio?.effects||{}},m.descriptor),
      residentAudio: require('../../shells/izlauncher/resident/compatibility.cjs').candidate({manifest,effects:manifest.audio?.effects||{}},m.descriptor,{finiteAudio:true}),
      ...compatibility,
      name: m.descriptor.name,
      version: m.descriptor.version,
      description: manifest.description,
      icon:
        'data:image/' +
        (icon.bytes.toString('ascii', 0, 4) === 'RIFF' ? 'webp' : 'png') +
        ';base64,' +
        icon.bytes.toString('base64'),
    };
  }
  async function inspect(name) {
    return inspectFromInventory(name, await inventoryNow());
  }
  async function list() {
    const inventory = await inventoryNow(),
      packages = [],
      errors = [...inventory.errors];
    for (const m of inventory.modules)
      if (m.descriptor.switch && storeCatalog.visible(m.descriptor))
        try {
          packages.push(await inspectFromInventory(m.id + '.module.zip', inventory));
        } catch (e) {
          errors.push({ file: m.id + '.module.zip', error: e.message });
        }
    return { packages, errors };
  }
  async function install(name, destination, {onProgress,expectedSha256} = {}) {
    const p = await inspect(name);
    if(expectedSha256!==undefined&&p.sha256!==expectedSha256)throw Error('The selected package changed on the PC; select the new version again');
    await registry.verify(root, [p.id], new Set(), moduleOptions);
    if (!p.supported) throw Error('Module unsupported on this host: ' + p.id);
    if(options.sessionProviders&&p.session?.requiresFreshSession)throw Error(p.session.reason);
    await fs.mkdir(destination, { recursive: true });
    const stage = path.join(
      destination,
      '.' + p.id + '-' + crypto.randomUUID(),
    );
    await fs.mkdir(stage);
    try {
      const entry=path.posix.basename(p.descriptor.switch.entry);
      if(entry!=='app.json'&&p.files.some(file=>file.name==='app.json'))
        throw Error('The Switch package already contains another app.json.');
      const totalBytes=p.files.reduce((n,f)=>n+f.bytes.length,0);let completedBytes=0;
      if(onProgress)await onProgress({completedBytes,totalBytes});
      for (const f of p.files) {
        const file = path.join(stage, archivePath(f.name===entry?'app.json':f.name));
        await fs.mkdir(path.dirname(file), { recursive: true });
        if(onProgress){const handle=await fs.open(file,'w');try{for(let at=0;at<f.bytes.length;at+=262144){let written=0;const part=f.bytes.subarray(at,at+262144);while(written<part.length){const result=await handle.write(part,written,part.length-written);if(!result.bytesWritten)throw Error('Module file write made no progress');written+=result.bytesWritten;}completedBytes+=part.length;await onProgress({completedBytes,totalBytes});}}finally{await handle.close();}}
        else await fs.writeFile(file, f.bytes);
      }
      const app = await catalog.readApp(stage);
      if (app.id !== p.id) throw Error('App identity differs');
      const target = path.join(destination, p.id),
        backup = target + '.old-' + crypto.randomUUID();
      let exists = false;
      try {
        await fs.rename(target, backup);
        exists = true;
      } catch (e) {
        if (e.code !== 'ENOENT') throw e;
      }
      try {
        await fs.rename(stage, target);
      } catch (e) {
        if (exists) await fs.rename(backup, target);
        throw e;
      }
      if (exists) await fs.rm(backup, { recursive: true, force: true });
      return {
        id: p.id,
        name: p.name,
        bytes: p.packageBytes,
        fingerprint: app.fingerprint,
      };
    } finally {
      await fs.rm(stage, { recursive: true, force: true });
    }
  }
  async function previewApps(cacheRoot, {filter = () => true, listing} = {}) {
    const result = listing || await list(),
      apps = [], packages = [], rejected = [...result.errors];
    let verified=new Set();
    for (const p of result.packages.filter((p) => p.supported && filter(p)).slice(0, 16)) {
      try {
        // Resolve only this identity; inspecting it through list() would walk
        // every unrelated module again for each of the sixteen preview tiles.
        const current = await registry.read(root,p.id,moduleOptions);
        if(current.sha256!==p.sha256)throw Error('The selected package changed on the PC; select the new version again');
        const nextVerified=new Set(verified);await registry.verify(root,[p.id],nextVerified,moduleOptions);verified=nextVerified;
        // Previews never execute. Read their already extracted immutable
        // version once, with the usual app validation, instead of installing
        // another full copy and validating the same app a second time.
        const entry=current.descriptor.switch.entry;
        const app = await catalog.readApp(path.join(current.folder,path.posix.dirname(entry)),
          {entry:path.posix.basename(entry)});
        if(app.id!==p.id)throw Error('App identity differs');
        apps.push(app);
        packages.push(p);
      } catch (error) {
        rejected.push({ file: p.file, error: error.message });
      }
    }
    return {
      root: cacheRoot,
      apps,
      rejected,
      packages,
    };
  }
  return { folder, inspect, list, install, previewApps };
}
const archivePath = require('../descriptors.cjs').relative;
function publicPackage(p) {
  return {
    id: p.id,
    file: p.file,
    name: p.name,
    version: p.version,
    sha256:p.sha256,
    description: p.description,
    bytes: p.packageBytes,
    expandedBytes: p.expandedBytes,
    contents: p.contents,
    kind: p.metadata.kind,
    format: p.format,
    icon: p.icon,
    module: p.module,
    supported: p.supported,
    sd: p.sd,
    coreSd: p.coreSd,
    session: p.session,
    resident: p.resident,
    residentAudio: p.residentAudio,
    unsupportedReasons: p.reasons,
  };
}
module.exports = { create, publicPackage };
