#pragma once
#include <zlib.h>
#include <map>
#include <fstream>
static const string saves = base + "/backups";
static bool profilePath(const string &p) {
  if (!safe(p))
    return false;
  if (p == base + "/iz2s-cheese/settings.txt")
    return true;
  if (inside(p, base + "/config") && p != base + "/config")
    return !ends(p, ".nro") && !ends(p, ".part");
  for (auto dir : {sd + "/nx2-brerun", sd + "/switch/nx2-brerun", base + "/modules/nx2-brerun"})
    for (auto name : {"/menu.cfg", "/library.cfg"})
      if (p == dir + name)
        return true;
  return false;
}
static uint32_t checksum(string p) {
  File f(fopen(p.c_str(), "rb"), fclose);
  need(!!f, "Cannot verify backup");
  uint32_t sum = 0;
  vector<unsigned char> b(65536);
  while (size_t n = fread(b.data(), 1, b.size(), f.get())) {
    progress(0);
    sum = crc32(sum, b.data(), n);
  }
  need(!ferror(f.get()), "Read failed");
  return sum;
}
static string snapshot() {
  string name = saves + "/" + uniqueId();
  make(saves);
  need(!exists(name), "Try again");
  make(name);
  string log;
  auto add = [&](string p) {
    if (!profilePath(p))
      return;
    auto dst = name + p.substr(5);
    make(parent(dst));
    copyFile(p, dst);
    uint32_t crc = checksum(dst);
    need(crc == checksum(p), "Backup mismatch");
    log += std::to_string(crc) + "\t" + p.substr(6) + "\n";
  };
  if (exists(base + "/iz2s-cheese/settings.txt"))
    add(base + "/iz2s-cheese/settings.txt");
  if (folder(base + "/config"))
    walk(base + "/config", [&](const string &p, uint64_t) { add(p); });
  for (auto d : {sd + "/nx2-brerun", sd + "/switch/nx2-brerun", base + "/modules/nx2-brerun"})
    for (auto n : {"/menu.cfg", "/library.cfg"})
      if (exists(d + n))
        add(d + n);
  need(!log.empty(), "No settings to back up");
  Temp doneFile(name + "/manifest.tsv");
  doneFile.put(log.data(), log.size());
  doneFile.finish(name + "/manifest.tsv");
  return name;
}
static void restoreProfile(string name) {
  need(safe(name) && parent(name) == saves && length(name + "/manifest.tsv") <= 1024 * 1024,
       "Invalid backup");
  std::ifstream f(name + "/manifest.tsv");
  string line;
  std::map<string, string> entries;
  while (std::getline(f, line)) {
    auto pos = line.find('\t');
    need(pos != string::npos && pos <= 10, "Invalid record");
    string p = sd + "/" + line.substr(pos + 1), source = name + p.substr(5);
    need(profilePath(p) && safe(source) && !folder(p) && !entries.count(p) &&
             line.substr(0, pos) == std::to_string(checksum(source)),
         "Invalid backup data");
    entries[p] = source;
  }
  need(f.eof() && !entries.empty(), "Missing manifest");
  string txn = saves + "/" + uniqueId();
  need(!exists(txn), "Try again");
  make(txn);
  // Prepare every replacement before changing any live file.
  for (auto &[p, source] : entries) {
    string temp = txn + "/new" + p.substr(5);
    make(parent(temp));
    copyFile(source, temp);
    need(checksum(temp) == checksum(source), "Backup mismatch");
    make(parent(p));
    make(parent(txn + "/old" + p.substr(5)));
  }
  progress(0);
  vector<string> moved, installedNow;
  try {
    for (auto &[p, source] : entries) {
      if (exists(p)) {
        renameNew(p, txn + "/old" + p.substr(5));
        moved.push_back(p);
      }
      renameNew(txn + "/new" + p.substr(5), p);
      installedNow.push_back(p);
    }
  } catch (...) {
    for (auto &p : installedNow)
      rename(p.c_str(), (txn + "/new" + p.substr(5)).c_str());
    for (auto &p : moved)
      rename((txn + "/old" + p.substr(5)).c_str(), p.c_str());
    throw;
  }
}
static void backups() {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  show("Backups", "IZ2S settings, favorites, collections and BreRun preferences");
  row("Create backup", "Copy settings and verify contents", [] {
    home();
    ensureWrite();
    enqueue("Backup", [] { snapshot(); });
  });
  auto dirs = list(saves);
  for (auto i = dirs.rbegin(); i != dirs.rend(); ++i) {
    auto name = *i;
    struct stat st{};
    if (stat((name + "/manifest.tsv").c_str(), &st))
      continue;
    char date[64] = {};
    std::tm t{};
    localtime_r(&st.st_mtime, &t);
    strftime(date, sizeof date, "%Y-%m-%d   ·   %H:%M:%S", &t);
    row(date, "Restore settings", [name] {
      confirm(
          "Restore settings?", "Current files will be kept under backups",
          [name] {
            home();
            ensureWrite();
            enqueue("Restore settings", [name] { restoreProfile(name); });
          },
          backups);
    });
  }
}
