#pragma once
#include <minizip/unzip.h>
#include <fcntl.h>
#include <cerrno>
#include <ctime>
#include <atomic>
#include <mutex>
#include <deque>
#include <stdexcept>
static const string sd = "sdmc:", base = sd + "/iz2s", trash = base + "/trash";
static string parent(string p) { return p.substr(0, p.rfind('/')); }
static string leaf(string p) { return p.substr(p.rfind('/') + 1); }
static string lower(string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
static bool ends(string s, string ext) {
  return s.size() >= ext.size() && lower(s.substr(s.size() - ext.size())) == ext;
}
static bool valid(const string &s) {
  return !s.empty() && s.size() <= 240 && s != "." && s != ".." && s.back() != '.' && s.back() != ' ' &&
         s.find_first_of("/\\:*?\"<>|") == string::npos &&
         std::none_of(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == 127; });
}
static bool inside(const string &p, const string &dir) { return p == dir || p.rfind(dir + "/", 0) == 0; }
static bool safe(const string &p) {
  if (p.size() > 750 || !inside(p, sd))
    return false;
  for (size_t i = 6; i < p.size();) {
    auto q = p.find('/', i);
    if (!valid(p.substr(i, q - i)))
      return false;
    struct stat st{};
    if (!lstat(p.substr(0, q).c_str(), &st) && !S_ISDIR(st.st_mode) &&
        !(q == string::npos && S_ISREG(st.st_mode)))
      return false;
    if (q == string::npos)
      break;
    i = q + 1;
  }
  return p == sd || p.back() != '/';
}
static bool folder(const string &p) {
  struct stat st{};
  return !lstat((p == sd ? sd + "/" : p).c_str(), &st) && S_ISDIR(st.st_mode);
}
static bool exists(const string &p) {
  struct stat st{};
  return !lstat(p.c_str(), &st) || errno != ENOENT;
}
static uint64_t length(const string &p) {
  struct stat st{};
  return !lstat(p.c_str(), &st) && S_ISREG(st.st_mode) ? st.st_size : 0;
}
static string sizeText(uint64_t n) {
  char out[40];
  int i = 0;
  double a = n;
  while (a >= 1024 && i < 4) {
    i++;
    a /= 1024;
  }
  const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
  snprintf(out, sizeof out, i ? "%.1f %s" : "%.0f %s", a, units[i]);
  return out;
}
static vector<string> list(const string &dir, size_t limit = 4096) {
  vector<string> out;
  if (!safe(dir))
    return out;
  auto d = opendir((dir + "/").c_str());
  if (!d)
    return out;
  while (auto *ent = readdir(d)) {
    string s = ent->d_name;
    if (valid(s) && s.rfind(".iztmp-", 0) != 0)
      out.push_back(dir + "/" + s);
    if (out.size() >= limit)
      break;
  }
  closedir(d);
  std::sort(out.begin(), out.end());
  return out;
}
static void need(bool ok, const char *why) {
  if (!ok)
    throw std::runtime_error(why);
}
static void make(const string &dir) {
  need(safe(dir), "Invalid directory");
  if (!folder(dir)) {
    need(dir != sd, "Missing SD");
    make(parent(dir));
    need(!mkdir(dir.c_str(), 0777), "Cannot create folder");
  }
}
static void renameNew(const string &src, const string &dst) {
  need(safe(src) && safe(dst) && !exists(dst) && !inside(lower(dst), lower(src)),
       "Destination exists or invalid");
  need(!rename(src.c_str(), dst.c_str()), "Move failed");
}
static string ask(const string &title, const string &value = "", bool secret = false) {
#ifdef __SWITCH__
  SwkbdConfig k{};
  if (R_FAILED(swkbdCreate(&k, 0)))
    return {};
  if (secret)
    swkbdConfigMakePresetPassword(&k);
  else
    swkbdConfigMakePresetDefault(&k);
  swkbdConfigSetHeaderText(&k, title.c_str());
  swkbdConfigSetInitialText(&k, value.c_str());
  swkbdConfigSetStringLenMax(&k, 180);
  char b[768] = {};
  auto rc = swkbdShow(&k, b, sizeof b);
  swkbdClose(&k);
  if (!rc)
    return b;
#else
  (void)title;
  (void)value;
  (void)secret;
#endif
  return {};
}
static string uniqueId() {
  static std::atomic<unsigned> n{};
  return std::to_string((unsigned long long)time(nullptr)) + "-" + std::to_string(++n);
}
struct Temp {
  string path;
  int fd = -1;
  explicit Temp(const string &dst) : path(parent(dst) + "/.iztmp-" + uniqueId()) {
    need(safe(dst) && !exists(dst), "File exists or invalid path");
    fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
    need(fd >= 0, "Cannot start writing");
  }
  void put(const void *p, size_t n) { need(write(fd, p, n) == (ssize_t)n, "SD write failed"); }
  void finish(const string &dst) {
    need(!fsync(fd), "Sync failed");
    int h = fd;
    fd = -1;
    need(!close(h), "Close failed");
    renameNew(path, dst);
    path.clear();
  }
  ~Temp() {
    if (fd >= 0)
      close(fd);
    if (!path.empty())
      unlink(path.c_str());
  }
};
using File = std::unique_ptr<FILE, int (*)(FILE *)>;
#include "jobs.hpp"
static void copyFile(const string &src, const string &dst) {
  need(safe(src) && !folder(src), "Invalid source");
  File in(fopen(src.c_str(), "rb"), fclose);
  need(!!in, "Cannot open file");
  Temp out(dst);
  vector<char> b(131072);
  uint64_t count = 0;
  while (size_t n = fread(b.data(), 1, b.size(), in.get())) {
    out.put(b.data(), n);
    count += n;
    progress(n);
  }
  need(!ferror(in.get()) && count == length(src), "Source changed");
  out.finish(dst);
}
static void copyTree(const string &src, const string &dst, int depth = 0) {
  progress(0);
  need(depth < 28 && safe(src) && safe(dst) && !inside(lower(dst), lower(src)) && !exists(dst),
       "Check path or destination");
  if (!folder(src)) {
    copyFile(src, dst);
    return;
  }
  make(dst);
  auto d = opendir((src + "/").c_str());
  need(d, "Cannot open folder");
  try {
    for (;;) {
      errno = 0;
      auto entry = readdir(d);
      if (!entry) {
        need(!errno, "Read folder failed");
        break;
      }
      string s = entry->d_name;
      if (s == "." || s == "..")
        continue;
      need(valid(s), "Unsupported filename");
      copyTree(src + "/" + s, dst + "/" + s, depth + 1);
    }
  } catch (...) {
    closedir(d);
    throw;
  }
  closedir(d);
}
static void extract(const string &path, string dst={},uint64_t limit=64ULL<<30) {
  if(dst.empty())dst=path.substr(0,path.size()-4);
  need(safe(path) && safe(dst) && !exists(dst), "Choose a new folder name");
  unzFile z = unzOpen64(path.c_str());
  need(z, "Cannot open ZIP");
  try {
    make(dst);
    vector<char> buf(65536);
    unsigned count = 0;
    uint64_t bytes = 0;
    int rc = unzGoToFirstFile(z);
    while (rc == UNZ_OK) {
      progress(0);
      unz_file_info64 f{};
      char name[768] = {};
      need(++count <= 10000 && !unzGetCurrentFileInfo64(z, &f, name, sizeof name, nullptr, 0, nullptr, 0) &&
               f.size_filename < sizeof name && strlen(name) == f.size_filename,
           "Invalid ZIP entry");
      string s = name;
      need(!s.empty() && s[0] != '/' && ((f.external_fa >> 16) & 0170000) != 0120000, "Invalid ZIP path");
      bool dir = s.back() == '/';
      if (dir)
        s.pop_back();
      string target = dst + "/" + s;
      need(safe(target) && s.size() < 600 && std::count(s.begin(), s.end(), '/') < 26, "Invalid ZIP path");
      need(!s.empty()&&s.find("//")==string::npos,"Invalid ZIP entry");
      if (dir)
        make(target);
      else {
        make(parent(target));
        Temp out(target);
        need(!unzOpenCurrentFile(z), "Unsupported ZIP entry");
        int n;
        while ((n = unzReadCurrentFile(z, buf.data(), buf.size())) > 0) {
          bytes += n;
          need(bytes <= limit, "ZIP is too large");
          out.put(buf.data(), n);
          progress(n);
        }
        int crc = unzCloseCurrentFile(z);
        need(!n && !crc, "ZIP integrity error");
        out.finish(target);
      }
      rc = unzGoToNextFile(z);
    }
    need(rc == UNZ_END_OF_LIST_OF_FILE, "Invalid ZIP directory");
  } catch (...) {
    unzClose(z);
    throw;
  }
  unzClose(z);
}
static bool mutablePath(string p) {
  p = lower(p);
  return safe(p) && p != sd && p != base && p != sd + "/switch" && p != sd + "/games" &&
         p != sd + "/hbmenu.nro" && !inside(p, base) && !inside(p, sd + "/kaihen") &&
         !inside(p, sd + "/nintendo") && !inside(p, sd + "/dualboot");
}
static void recycle(string p) {
  need(mutablePath(p), "Protected path");
  string dir = trash + "/" + uniqueId();
  need(!exists(dir), "Try again");
  make(dir);
  Temp record(dir + "/original");
  record.put(p.data(), p.size());
  record.finish(dir + "/original");
  renameNew(p, dir + "/item");
}
static void bin() {
  if (active()) {
    status("Wait for Transfers before restoring");
    return;
  }
  show("Trash", "Restore a file or folder to its original location", [] { home(); });
  for (auto dir : list(trash)) {
    File f(fopen((dir + "/original").c_str(), "rb"), fclose);
    if (!f || !exists(dir + "/item"))
      continue;
    char b[768] = {};
    string p(b, fread(b, 1, 767, f.get()));
    if (!mutablePath(p))
      continue;
    row(leaf(p), p, [dir, p] {
      confirm(
          "Restore", p,
          [dir, p] {
            need(!externalWrite, "SD in use");
            renameNew(dir + "/item", p);
            unlink((dir + "/original").c_str());
            rmdir(dir.c_str());
            bin();
          },
          bin);
    });
  }
}
struct FileItem {
  string path;
  bool dir;
  uint64_t bytes;
  time_t modified;
};
struct Pane {
  string path = sd, filter;
  vector<FileItem> entries;
  int cursor = 0, order = 0;
  int first() const { return cursor / 8 * 8; }
  string selection() const { return entries.empty() ? "" : entries.at(cursor).path; }
  void refresh(string focus = {}) {
    entries.clear();
    auto find = lower(filter);
    for (auto &p : list(path)) {
      if (!safe(p) || (!find.empty() && lower(leaf(p)).find(find) == string::npos))
        continue;
      struct stat st{};
      if (lstat(p.c_str(), &st) || (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)))
        continue;
      entries.push_back({p, bool(S_ISDIR(st.st_mode)), uint64_t(st.st_size), st.st_mtime});
    }
    std::sort(entries.begin(), entries.end(), [this](const FileItem &a, const FileItem &b) {
      if (a.dir != b.dir)
        return a.dir;
      if (order == 1 && a.bytes != b.bytes)
        return a.bytes > b.bytes;
      if (order == 2 && a.modified != b.modified)
        return a.modified > b.modified;
      return strcasecmp(a.path.c_str(), b.path.c_str()) < 0;
    });
    cursor = std::clamp(cursor, 0, std::max(0, int(entries.size()) - 1));
    for (size_t i = 0; i < entries.size(); i++)
      if (entries[i].path == focus)
        cursor = i;
  }
};
static Pane panes[2];
static int side = 0;
static std::set<string> marked;
static void files();
static void gallery();
static void openPicture(string);
static void analyze();
static void fileMenu(string);
static void folderMenu();
static void ensureWrite() {
  need(!externalWrite, "SD in use by FTP or MTP. Finish the transfer first.");
  need(!active(), "Wait for the current task or open Transfers");
}
static bool canPlace(string path) {
  path = lower(path);
  return path == sd || path == sd + "/switch" || path == sd + "/games" || mutablePath(path);
}
static void goFolder(string path, string focus = {}) {
  need(path == sd || folder(path), "Folder unavailable. Refresh the list.");
  auto &p = panes[side];
  p.path = path;
  p.cursor = 0;
  p.filter.clear();
  p.refresh(focus);
  dirty = true;
}
static void goParent() {
  auto &p = panes[side];
  if (!p.filter.empty()) {
    p.filter.clear();
    p.refresh();
  } else if (p.path == sd) {
    home();
    return;
  } else
    goFolder(parent(p.path), p.path);
  dirty = true;
}
static void files() {
  show("Files", "", goParent);
  page.screen = Screen::Files;
  static bool first = true;
  if (first) {
    if (folder(sd + "/Downloads"))
      panes[1].path = sd + "/Downloads";
    else if (folder(sd + "/switch"))
      panes[1].path = sd + "/switch";
    first = false;
  }
  for (auto &p : panes) {
    if (p.path != sd && !folder(p.path)) {
      p.path = sd;
      p.filter.clear();
      p.cursor = 0;
    }
    p.refresh(p.selection());
  }
  for (auto i = marked.begin(); i != marked.end();)
    if (!exists(*i))
      i = marked.erase(i);
    else
      ++i;
}
static void reveal(string p) {
  files();
  goFolder(parent(p), p);
}
static vector<string> selection() {
  if (marked.empty()) {
    string p = panes[side].selection();
    return p.empty() ? vector<string>{} : vector<string>{p};
  }
  return {marked.begin(), marked.end()};
}
static void markFile() {
  auto p = panes[side].selection();
  if (p.empty())
    return;
  if (!marked.erase(p)) {
    need(marked.size() < 32, "Select up to 32 items");
    marked.insert(p);
  }
  dirty = true;
}
static void sendAcross(bool move) {
  auto items = selection();
  need(!items.empty(), "Choose files first");
  auto dest = panes[1 - side].path;
  auto what = items.size() == 1 ? leaf(items.front()) : std::to_string(items.size()) + " selected items";
  confirm((move ? "Move " : "Copy ") + what + "?", dest,
          [=] {
            need(!externalWrite, "SD in use. Finish the external transfer first.");
            need(canPlace(dest), "Destination is protected");
            need(jobs.size() + items.size() <= 32, "Transfer queue is full");
            std::set<string> names;
            for (const auto &p : items) {
              need(exists(p) && safe(p) && (!move || mutablePath(p)), "Missing or protected item");
              need(!inside(lower(dest), lower(p)), "Cannot copy a folder into itself");
              need(!exists(dest + "/" + leaf(p)) && names.insert(lower(leaf(p))).second,
                   "Name exists. Choose another folder.");
            }
            marked.clear();
            files();
            for (const auto &p : items)
              enqueue((move ? "Move  " : "Copy  ") + leaf(p),
                      [=] {
                        const string target = dest + "/" + leaf(p);
                        if (move)
                          renameNew(p, target);
                        else
                          copyTree(p, target);
                      },
                      [] {
                        if (page.screen == Screen::Files && jobs.empty()) {
                          files();
                          status("Transfer complete");
                        }
                      });
          },
          files);
}
static void viewText(string p) {
  File f(fopen(p.c_str(), "rb"), fclose);
  need(bool(f), "File unavailable");
  vector<char> data(32769);
  size_t n = fread(data.data(), 1, data.size() - 1, f.get());
  need(!ferror(f.get()) && !memchr(data.data(), 0, n), "Cannot preview binary data");
  show(leaf(p), n == 32768 ? "First 32 KiB   ·   B  Back" : "Text preview   ·   B  Back", files);
  page.screen = Screen::Text;
  string line;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = data[i];
    if (c == '\r')
      continue;
    if (c == '\n' || (line.size() >= 96 && (c & 192) != 128)) {
      row(line, "", {});
      line.clear();
    }
    if (c != '\n')
      line += c == '\t' ? ' ' : char(c);
  }
  if (!line.empty())
    row(line, "", {});
}
static bool readableText(string p) {
  for (auto ext : {".txt", ".cfg", ".ini", ".json", ".log", ".md", ".xml", ".yml", ".csv", ".tsv"})
    if (ends(p, ext))
      return true;
  return false;
}
static void fileMenu(string p) {
  if (p.empty()) {
    folderMenu();
    return;
  }
  const bool dir = folder(p);
  show(leaf(p), dir ? "Folder" : sizeText(length(p)), files);
  if (!dir && readableText(p))
    row("Read text", "Preview up to 32 KiB", [p] { viewText(p); });
  if (!dir && (ends(p, ".jpg") || ends(p, ".jpeg")))
    row("View image", "Full screen", [p] { openPicture(p); });
  if (!dir && ends(p, ".zip") && canPlace(parent(p)))
    row("Extract ZIP", "Create a folder beside the archive", [p] {
      ensureWrite();
      files();
      enqueue(
          "Extract  " + leaf(p), [p] { extract(p); },
          [] {
            if (page.screen == Screen::Files)
              files();
          });
    });
  row("Copy to other side", panes[1 - side].path, [] { sendAcross(false); });
  if (mutablePath(p)) {
    row("Move to other side", panes[1 - side].path, [] { sendAcross(true); });
    row("Rename", leaf(p), [p] {
      ensureWrite();
      auto n = ask("Rename", leaf(p));
      if (n.empty() || n == leaf(p))
        return;
      need(valid(n), "Invalid name");
      auto dst = parent(p) + "/" + n;
      renameNew(p, dst);
      marked.erase(p);
      reveal(dst);
    });
    row("Move selection to trash", "Restore later from Trash", [] {
      auto items = selection();
      confirm(
          "Move to trash?", items.size() == 1 ? leaf(items.front()) : std::to_string(items.size()) + " items",
          [items] {
            ensureWrite();
            for (auto &p : items)
              need(mutablePath(p) && exists(p), "Protected or missing item");
            for (auto &p : items)
              recycle(p);
            marked.clear();
            files();
            status("Moved to Trash");
          },
          files);
    });
  }
  row("Folder options", "Find, sort, create or open Trash", folderMenu);
}
static void folderMenu() {
  show("Folder options", panes[side].path, files);
  row("New folder", "Create in this pane", [] {
    ensureWrite();
    auto dir = panes[side].path;
    need(canPlace(dir), "Protected folder");
    auto n = ask("New folder");
    if (n.empty())
      return;
    need(valid(n) && !exists(dir + "/" + n), "Invalid or existing name");
    make(dir + "/" + n);
    reveal(dir + "/" + n);
  });
  row("Find by name", "Filter this folder", [] {
    auto &p = panes[side];
    p.filter = ask("Find by name", p.filter);
    p.cursor = 0;
    files();
  });
  row("Transfers", "Pause, cancel or review jobs", tasks);
  row("Sort by", "Name, size or date", [] {
    show("Sort by", "Folders first", files);
    for (int i = 0; i < 3; i++)
      row(i == 0   ? "Name"
          : i == 1 ? "Size"
                   : "Modified",
          i ? "Largest or newest first" : "A to Z", [i] {
            panes[side].order = i;
            files();
          });
  });
  row("Go to folder", "Root, apps, downloads, screenshots", [] {
    show("Go to folder", "Open in active pane", files);
    for (auto name : {"", "/switch", "/Downloads", "/Games", "/Nintendo/Album", "/iz2s"}) {
      string p = sd + name;
      if (p == sd || folder(p))
        row(p == sd ? "SD card" : leaf(p), p, [p] {
          files();
          goFolder(p);
        });
    }
  });
  row("Clear selection", std::to_string(marked.size()) + " marked", [] {
    marked.clear();
    files();
  });
  row("Trash", "Restore removed files", bin);
  row("Storage", "Largest files and disk usage", analyze);
  row("Refresh", "Reload both folders", files);
}
static void openFile() {
  auto p = panes[side].selection();
  if (p.empty())
    folderMenu();
  else if (folder(p))
    goFolder(p);
  else if (ends(p, ".jpg") || ends(p, ".jpeg"))
    openPicture(p);
  else if (readableText(p))
    viewText(p);
  else
    fileMenu(p);
}
