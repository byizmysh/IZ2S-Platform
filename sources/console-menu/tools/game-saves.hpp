#pragma once
// Account saves only. Never create a title save, switch users, or touch shared/system data.
namespace GameSave {
#include "save-titles.hpp"
struct Game {
  uint64_t title, user0, user1;
  string name, user, version;
  string english{};
  Art art{};
  uint64_t allocated = 0;
  unsigned copies = 0;
  bool pinned = false;
  string key() const {
    char id[52];
    snprintf(id, sizeof id, "%016llX/%016llX%016llX", (unsigned long long)title, (unsigned long long)user0,
             (unsigned long long)user1);
    return id;
  }
  string root() const { return base + "/game-saves/" + key(); }
  string label() const { return name.empty() ? key().substr(0, 16) : name; }
  string account() const {
    return (user.empty() ? "User" : user) + "   ·   " + key().substr(29, 4) + key().substr(45, 4);
  }
};
#ifdef __SWITCH__
static void check(Result rc, const char *what) {
  if (R_FAILED(rc)) {
    char msg[112];
    snprintf(msg, sizeof msg, "%s   ·   0x%08X", what, (unsigned)rc);
    throw std::runtime_error(msg);
  }
}
struct Reader {
  FsSaveDataInfoReader reader{};
  Reader() { check(fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User), "Cannot list user saves"); }
  ~Reader() { fsSaveDataInfoReaderClose(&reader); }
};
struct Names {
  bool acc = R_SUCCEEDED(accountInitialize(AccountServiceType_Application));
  bool ns = R_SUCCEEDED(nsInitialize());
  ~Names() {
    if (ns)
      nsExit();
    if (acc)
      accountExit();
  }
};
static void discover(vector<Game> &games) {
  Reader reader;
  Names names;
  auto data = std::make_unique<NsApplicationControlData>();
  std::map<uint64_t, Title> titles;
  size_t budget = 12 * 1024 * 1024;
  for (;;) {
    FsSaveDataInfo batch[12]{};
    s64 count = 0;
    check(fsSaveDataInfoReaderRead(&reader.reader, batch, 12, &count), "Cannot read user saves");
    if (!count)
      break;
    need(count > 0 && count <= 12, "Invalid save list");
    for (int i = 0; i < count; i++) {
      progress(0);
      auto &s = batch[i];
      if (s.save_data_type != FsSaveDataType_Account || s.save_data_space_id != FsSaveDataSpaceId_User ||
          s.save_data_index || s.save_data_rank != FsSaveDataRank_Primary || !accountUidIsValid(&s.uid) ||
          !s.application_id)
        continue;
      Game g{s.application_id, s.uid.uid[0], s.uid.uid[1], {}, {}, {}};
      if (names.acc) {
        AccountProfile profile{};
        if (R_SUCCEEDED(accountGetProfile(&profile, s.uid))) {
          AccountProfileBase info{};
          auto rc = accountProfileGet(&profile, nullptr, &info);
          accountProfileClose(&profile);
          if (R_SUCCEEDED(rc))
            g.user.assign(info.nickname, strnlen(info.nickname, sizeof info.nickname));
        }
      }
      auto [it, fresh] = titles.try_emplace(g.title);
      if (fresh && names.ns)
        it->second = lookup(g.title, *data, budget);
      auto &title = it->second;
      g.name = title.name;
      g.english = title.english;
      g.version = title.version;
      g.art = title.art;
      g.user = displayName(g.user);
      g.allocated = s.size;
      games.push_back(std::move(g));
      need(games.size() <= 4096, "Too many saves");
    }
  }
  std::sort(games.begin(), games.end(), [](const Game &a, const Game &b) {
    return a.label() == b.label() ? a.key() < b.key() : a.label() < b.label();
  });
}
struct Mount {
  Mount(const Game &g, bool write) {
    AccountUid user{{g.user0, g.user1}};
    check(write ? fsdevMountSaveData("izsave", g.title, user)
                : fsdevMountSaveDataReadOnly("izsave", g.title, user),
          write ? "Cannot open save for restore" : "Cannot read this save");
  }
  ~Mount() { fsdevUnmountDevice("izsave"); }
  void commit() { check(fsdevCommitDevice("izsave"), "Save commit failed"); }
};
#else
// Tests run in an isolated directory with an emulated account mount.
static void discover(vector<Game> &) {}
struct Mount {
  Mount(const Game &, bool) {}
  void commit() {}
};
#endif
static const string device = "izsave:";
struct Item {
  string path;
  bool dir;
  uint64_t size;
  uint32_t crc;
};
using Tree = vector<Item>;
static vector<string> entries(const string &root, const string &relative) {
  std::unique_ptr<DIR, int (*)(DIR *)> d(opendir((root + relative + "/").c_str()), closedir);
  need(bool(d), "Cannot open save folder");
  vector<string> out;
  while (true) {
    errno = 0;
    auto *e = readdir(d.get());
    if (!e) {
      need(!errno, "Cannot read save folder");
      break;
    }
    string s = e->d_name;
    if (s == "." || s == "..")
      continue;
    need(valid(s) && out.size() < 8192, "Unsupported save entry");
    out.push_back(s);
  }
  std::sort(out.begin(), out.end());
  return out;
}
static void scan(const string &root, Tree &out, const string &relative = "", int depth = 0) {
  need(depth < 24, "Save folder too deep");
  for (const auto &name : entries(root, relative)) {
    progress(0);
    auto rel = relative + "/" + name;
    need(out.size() < 8192 && rel.size() < 540, "Save too large");
    struct stat st{};
    need(!lstat((root + rel).c_str(), &st) && (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) &&
             st.st_size >= 0,
         "Cannot inspect save entry");
    const bool dir = S_ISDIR(st.st_mode);
    out.push_back({rel, dir, dir ? 0 : uint64_t(st.st_size), dir ? 0 : checksum(root + rel)});
    if (dir)
      scan(root, out, rel, depth + 1);
  }
}
static string manifest(const Game &g, const Tree &tree) {
  string s = "IZ2S-SAVE-1\t" + g.key() + "\n";
  bool files = false;
  for (const auto &e : tree) {
    files |= !e.dir;
    s += (e.dir ? "D\t" : "F\t") + std::to_string(e.size) + "\t" + std::to_string(e.crc) + "\t" + e.path +
         "\n";
  }
  need(files, "No save files found");
  return s;
}
static Tree verifyContents(const Game &g, const string &dir) {
  need(safe(dir + "/data") && folder(dir + "/data") && safe(dir + "/manifest.tsv"), "Invalid snapshot");
  Tree tree;
  scan(dir + "/data", tree);
  string expected = manifest(g, tree);
  File in(fopen((dir + "/manifest.tsv").c_str(), "rb"), fclose);
  string actual(expected.size(), ' ');
  need(in && fread(actual.data(), 1, actual.size(), in.get()) == actual.size() && fgetc(in.get()) == EOF &&
           !ferror(in.get()) && actual == expected,
       "Backup damaged or belongs to another user or game");
  return tree;
}
static Tree verify(const Game &g, const string &dir) {
  need(parent(dir) == g.root(), "Wrong backup folder");
  return verifyContents(g, dir);
}
static void writeLine(const string &path, const string &value) {
  Temp t(path);
  t.put(value.data(), value.size());
  t.finish(path);
}
static string backup(const Game &g, bool automatic = false, const string &label = {}) {
  need(!externalWrite, "Finish FTP or MTP first");
  Mount read(g, false);
  Tree tree;
  scan(device, tree);
  auto log = manifest(g, tree);
  auto root = g.root(), id = uniqueId(), tmp = root + "/.iztmp-" + id,
       dst = root + "/" + id + (automatic ? "-auto" : "");
  make(root);
  need(safe(tmp) && !exists(dst) && !mkdir(tmp.c_str(), 0700), "Cannot create backup");
  try {
    make(tmp + "/data");
    vector<char> b(65536);
    for (auto &e : tree) {
      progress(0);
      auto p = tmp + "/data" + e.path;
      if (e.dir) {
        need(safe(p) && !mkdir(p.c_str(), 0700), "Cannot copy folder");
        continue;
      }
      File in(fopen((device + e.path).c_str(), "rb"), fclose);
      need(bool(in), "Cannot open save file");
      Temp out(p);
      while (auto n = fread(b.data(), 1, b.size(), in.get())) {
        out.put(b.data(), n);
        progress(n);
      }
      need(!ferror(in.get()), "Save read failed");
      out.finish(p);
    }
    Temp out(tmp + "/manifest.tsv");
    out.put(log.data(), log.size());
    out.finish(tmp + "/manifest.tsv");
    if (!label.empty())
      writeLine(tmp + "/name.txt", label);
    verify(g, tmp);
    progress(0);
    renameNew(tmp, dst);
    return dst;
  } catch (...) {
    unlink((tmp + "/name.txt").c_str());
    unlink((tmp + "/manifest.tsv").c_str());
    for (auto it = tree.rbegin(); it != tree.rend(); ++it) {
      auto p = tmp + "/data" + it->path;
      if (it->dir)
        rmdir(p.c_str());
      else
        unlink(p.c_str());
    }
    rmdir((tmp + "/data").c_str());
    rmdir(tmp.c_str());
    throw;
  }
}
struct Plan {
  string before, after;
  vector<string> remove, add, change;
  std::set<string> untouched;
  bool empty() const { return remove.empty() && add.empty() && change.empty(); }
};
static Plan compare(const Game &g, const Tree &current, const Tree &src) {
  Plan p;
  p.before = manifest(g, current);
  p.after = manifest(g, src);
  std::map<string, const Item *> existing;
  for (auto &item : current)
    existing[item.path] = &item;
  for (auto &item : src) {
    auto it = existing.find(item.path);
    if (it == existing.end()) {
      p.add.push_back(item.path);
      continue;
    }
    auto &was = *it->second;
    need(item.dir == was.dir, "Folder and file names conflict");
    if (item.size == was.size && item.crc == was.crc)
      p.untouched.insert(item.path);
    else
      p.change.push_back(item.path);
    existing.erase(it);
  }
  for (auto it = current.rbegin(); it != current.rend(); ++it)
    if (existing.count(it->path))
      p.remove.push_back(it->path);
  return p;
}
static Plan review(const Game &g, const string &dir) {
  auto src = verify(g, dir);
  Tree current;
  Mount read(g, false);
  scan(device, current);
  return compare(g, current, src);
}
static void restore(const Game &g, const string &dir, const Plan *approved = nullptr) {
  need(!externalWrite, "Finish FTP or MTP first");
  const auto src = verify(g, dir);
  if (approved)
    need(approved->after == manifest(g, src), "Backup changed. Review it again.");
  const string safety = backup(g, true);
  Mount write(g, true);
  Tree current;
  scan(device, current);
  auto plan = compare(g, current, src);
  need(plan.before == manifest(g, verify(g, safety)), "Save changed during backup");
  if (approved)
    need(approved->before == plan.before, "Progress changed. Review again.");
  else
    need(plan.remove.empty() && plan.add.empty(), "Different save layout. Review changes first.");
  if (plan.empty())
    return;
  progress(0);
  need(!externalWrite, "Storage in use");
  // Only touch paths enumerated on the live mount, children before their parents.
  const std::set<string> removed(plan.remove.begin(), plan.remove.end());
  for (auto it = current.rbegin(); it != current.rend(); ++it) {
    if (!removed.count(it->path))
      continue;
    auto path = device + it->path;
    need((it->dir ? rmdir(path.c_str()) : unlink(path.c_str())) == 0, "Cannot replace earlier save layout");
  }
  vector<char> b(65536);
  for (const auto &e : src) {
    progress(0);
    if (plan.untouched.count(e.path))
      continue;
    if (e.dir) {
      need(!mkdir((device + e.path).c_str(), 0700), "Cannot create save folder");
      continue;
    }
    File in(fopen((dir + "/data" + e.path).c_str(), "rb"), fclose);
    need(bool(in), "Backup missing");
    File out(fopen((device + e.path).c_str(), "wb"), fclose);
    need(bool(out), "Cannot write save file");
    while (auto n = fread(b.data(), 1, b.size(), in.get())) {
      need(fwrite(b.data(), 1, n, out.get()) == n, "Save write failed");
      progress(n);
    }
    need(!ferror(in.get()) && fclose(out.release()) == 0, "Save file close failed");
  }
  Tree check;
  scan(device, check);
  need(manifest(g, check) == manifest(g, src), "Save verification failed");
  progress(0);
  need(!externalWrite, "Storage in use");
  write.commit();
}
#include "save-transfer.hpp"

#include "save-browser.hpp"
} // namespace GameSave
static void gameSaves() {
  if (active()) {
    status("Open Files > Transfers to finish the current job");
    return;
  }
  auto games = std::make_shared<vector<GameSave::Game>>();
  show("Game Saves", "Reading user saves   ·   B to return to Tools");
  page.screen = Screen::Loading;
  enqueue(
      "Read game saves",
      [games] {
        GameSave::discover(*games);
        GameSave::index(*games);
      },
      [games] {
        if (page.screen == Screen::Loading && page.title == "Game Saves")
          GameSave::library(games);
      });
}
