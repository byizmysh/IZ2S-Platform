#pragma once
static const string exchange = sd + "/SaveTransfer";
static const string jksv = sd + "/JKSV";
static string readText(const string &p) {
  if (!safe(p) || length(p) > 512)
    return {};
  std::ifstream in(p);
  string value;
  std::getline(in, value);
  return displayName(value);
}
static string fileLabel(string name) {
  for (auto &c : name)
    if ((unsigned char)c < 32 || strchr("/\\:\"*?<>|", c))
      c = ' ';
  if (name.size() > 86) {
    size_t n = 86;
    while (n && ((unsigned char)name[n] & 192) == 128)
      --n;
    name.resize(n);
  }
  while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
    name.pop_back();
  return valid(name) && name.front() != '.' ? name : "Save";
}
static string dateText(time_t stamp, bool compact = false) {
  std::tm t{};
  char result[40]{};
  localtime_r(&stamp, &t);
  strftime(result, sizeof result, compact ? "%Y-%m-%d_%H-%M-%S" : "%d %b %Y   %H:%M:%S", &t);
  return result;
}
static string titleFolder(const Game &g) {
  return jksv + "/" + fileLabel(g.english.empty() ? g.label() : g.english);
}
static string snapshotName(const string &dir) {
  string label = readText(dir + "/name.txt");
  if (!label.empty())
    return label;
  return ends(dir, "-auto") ? "Before restore" : ends(dir, "-in") ? "Imported save" : "Manual backup";
}
static void writeName(const string &dir, string name) {
  ensureWrite();
  need(!name.empty() && name.size() <= 180 && displayName(name) == name, "Choose a shorter name");
  string p = dir + "/name.txt", old = p + ".old";
  need(safe(p) && safe(old), "Invalid name path");
  if (exists(p)) {
    if (exists(old))
      need(unlink(old.c_str()) == 0, "Cannot update label");
    renameNew(p, old);
  }
  try {
    writeLine(p, name);
  } catch (...) {
    if (exists(old))
      rename(old.c_str(), p.c_str());
    throw;
  }
  unlink(old.c_str());
}
// Only clean unpublished directories created by this operation.
struct Stage {
  string path;
  explicit Stage(const string &root) {
    make(root);
    path = root + "/.iztmp-" + uniqueId();
    need(safe(path) && !mkdir(path.c_str(), 0700), "Cannot stage save");
  }
  static void discard(const string &p, int depth = 0) {
    if (depth > 30 || !safe(p))
      return;
    if (!folder(p)) {
      unlink(p.c_str());
      return;
    }
    for (auto &name : entries(p, ""))
      discard(p + "/" + name, depth + 1);
    rmdir(p.c_str());
  }
  ~Stage() {
    try {
      if (!path.empty())
        discard(path);
    } catch (...) {
    }
  }
  void publish(const string &dest) {
    progress(0);
    need(!externalWrite, "Storage in use");
    renameNew(path, dest);
    path.clear();
  }
};
static string exportSave(const Game &g, const string &dir, bool raw) {
  need(!externalWrite, "Finish FTP or MTP first");
  auto tree = verify(g, dir);
  string root = raw ? titleFolder(g) : exchange;
  string prefix = fileLabel(g.user.empty() ? g.account() : g.user) + " - " + dateText(time(nullptr), true);
  prefix += " - " + fileLabel(snapshotName(dir));
  Stage stage(root);
  if (raw) {
    copyTree(dir + "/data", stage.path + "/backup");
    Tree check;
    scan(stage.path + "/backup", check);
    need(manifest(g, check) == manifest(g, tree), "Export verification failed");
    auto dst = root + "/" + prefix;
    progress(0);
    renameNew(stage.path + "/backup", dst);
    return dst;
  }
  string dst = root + "/" + fileLabel(g.label()) + " - " + g.key().substr(0, 16) + " - " +
               fileLabel(prefix) + ".zip";
  string tmp = stage.path + "/export.zip";
  zipFile archive = zipOpen64(tmp.c_str(), APPEND_STATUS_CREATE);
  need(archive, "Cannot create ZIP");
  try {
    vector<char> buffer(65536);
    auto append = [&](const string &key, bool isDir, uint64_t bytes, uint32_t crc) {
      progress(0);
      need(zipOpenNewFileInZip64(archive, key.c_str(), nullptr, nullptr, 0, nullptr, 0, nullptr, 0, 0,
                                 bytes >= 0xffffffffULL) == ZIP_OK,
           "ZIP entry failed");
      if (!isDir) {
        File f(fopen((dir + "/" + key).c_str(), "rb"), fclose);
        need(bool(f), "Missing backup file");
        uint64_t total = 0;
        uint32_t hash = 0;
        while (auto n = fread(buffer.data(), 1, buffer.size(), f.get())) {
          need(zipWriteInFileInZip(archive, buffer.data(), n) == ZIP_OK, "ZIP write failed");
          hash = crc32(hash, (const Bytef *)buffer.data(), n);
          total += n;
          progress(n);
        }
        need(!ferror(f.get()) && total == bytes && hash == crc, "Source changed");
      }
      need(!zipCloseFileInZip(archive), "Cannot finish ZIP entry");
    };
    for (auto name : {"manifest.tsv", "name.txt"}) {
      auto p = dir + "/" + name;
      if (safe(p) && exists(p))
        append(name, false, length(p), checksum(p));
    }
    for (auto &e : tree)
      append("data" + e.path + (e.dir ? "/" : ""), e.dir, e.size, e.crc);
    int rc = zipClose(archive, nullptr);
    archive = nullptr;
    need(!rc, "Cannot finish ZIP");
  } catch (...) {
    if (archive)
      zipClose(archive, nullptr);
    throw;
  }
  progress(0);
  renameNew(tmp, dst);
  return dst;
}
static void validateJksv(const Game &g, const string &meta) {
  need(safe(meta), "Invalid metadata path");
  if (!exists(meta))
    return;
  unsigned char b[41]{};
  File f(fopen(meta.c_str(), "rb"), fclose);
  need(f && fread(b, 1, sizeof b, f.get()) == sizeof b && !memcmp(b, "JKSV", 4),
       "Unreadable JKSV metadata");
  uint64_t id = 0;
  memcpy(&id, b + 5, 8);
  need(id == g.title && b[37] == 1 && b[38] == 0 && !b[39] && !b[40], "Not a user backup for this game");
}
static string importSave(const Game &g, string source, bool raw, const Game *from = nullptr) {
  need(!externalWrite && safe(source) && exists(source), "Backup unavailable");
  need(!from || (!raw && from->title == g.title), "Different game");
  const Game &owner = from ? *from : g;
  auto root = g.root();
  Stage stage(root);
  string dest = root + "/" + uniqueId() + "-in", tmp = stage.path;
  string label = leaf(source);
  if (!folder(source)) {
    need(ends(source, ".zip"), "Choose a ZIP or folder");
    struct statvfs v{};
    need(!statvfs((sd + "/").c_str(), &v), "Cannot check SD space");
    uint64_t free = uint64_t(v.f_bavail) * v.f_frsize;
    need(free > 8 * 1024 * 1024, "Not enough free space");
    extract(source, tmp + "/unpacked", std::min<uint64_t>(free - 8 * 1024 * 1024, 32ULL << 30));
    source = tmp + "/unpacked";
  }
  string data = tmp + "/data";
  if (raw) {
    validateJksv(g, source + "/.nx_save_meta.bin");
    need(!exists(source + "/manifest.tsv"), "Use Import from PC for IZ2S copies");
    make(data);
    for (auto &s : entries(source, "")) {
      if (s == ".nx_save_meta.bin")
        continue;
      need(s != "__MACOSX" && s != ".DS_Store", "Remove desktop metadata first");
      copyTree(source + "/" + s, data + "/" + s);
    }
    // JKSV folders can be missing title metadata. Require the same game file layout.
    Tree original, incoming;
    scan(data, incoming);
    if (!exists(source + "/.nx_save_meta.bin")) {
      {
        Mount read(g, false);
        scan(device, original);
      }
      need(original.size() == incoming.size(), "JKSV file layout differs from this save");
      for (size_t i = 0; i < original.size(); i++)
        need(original[i].dir == incoming[i].dir && original[i].path == incoming[i].path,
             "JKSV file layout differs from this save");
    }
    writeLine(tmp + "/manifest.tsv", manifest(g, incoming));
  } else {
    auto inventory = verifyContents(owner, source);
    if (source == tmp + "/unpacked")
      renameNew(source + "/data", data);
    else
      copyTree(source + "/data", data);
    writeLine(tmp + "/manifest.tsv", manifest(g, inventory));
    auto name = readText(source + "/name.txt");
    if (!name.empty())
      label = name;
    if (from)
      label = "From " + from->account() + " - " + snapshotName(source);
  }
  if (folder(tmp + "/unpacked")) {
    Stage::discard(tmp + "/unpacked");
    need(!exists(tmp + "/unpacked"), "Cannot finish import");
  }
  writeLine(tmp + "/name.txt", fileLabel(label));
  verify(g, tmp);
  stage.publish(dest);
  return dest;
}
