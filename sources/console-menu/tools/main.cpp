#ifdef __SWITCH__
#include <switch.h>
#endif
#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <functional>
#include <vector>
#include <string>
#include <set>
#include <memory>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "glyphs.h"
#include <minizip/zip.h>
using std::string;
using std::vector;
using Action = std::function<void()>;
// Use logical coordinates for the controller and touch layout only.
// All masks, text and surfaces are produced at the target resolution.
constexpr int H = IZ_TOOLS_HEIGHT, W = H * 16 / 9;
static_assert(H == 1080 || H == 2160);
constexpr int px(int a) { return (a * H + 360) / 720; }
constexpr float density = H / 720.f;
constexpr unsigned lime = 0xcaff58, snow = 0xf3f6ff, muted = 0xa6b7d0, ink = 0x0e182c, sky = 0x79dafa;
#ifdef IZ_EMBEDDED
static vector<uint32_t> pixels;
static int destination = -1;
static vector<uint8_t> alpha;
#else
static vector<uint32_t> pixels(W *H);
#endif
static uint32_t rgba(unsigned c) { return 0xff000000 | ((c & 255) << 16) | (c & 65280) | (c >> 16); }
static void box(int x, int y, int w, int h, unsigned c, int r = 0) {
  x = px(x);
  y = px(y);
  w = px(w);
  h = px(h);
  r = px(r);
  for (int j = std::max(0, y); j < std::min(H, y + h); ++j) {
    int dy = std::max(0, r - std::min(j - y, y + h - j - 1)), dx = 0;
    if (dy)
      dx = r;
    int a = std::max(0, x + dx), b = std::min(W, x + w - dx);
    if (b > a)
      std::fill_n(pixels.begin() + j * W + a, b - a, rgba(c));
    if (dy && r) {
      float ydist = dy - .5f;
      for (int q = 0; q < r; q++) {
        float xdist = r - q - .5f;
        float amount = std::clamp(r + .5f - std::sqrt(xdist * xdist + ydist * ydist), 0.f, 1.f);
        if (amount == 0)
          continue;
        for (int xx : {x + q, x + w - 1 - q})
          if (xx >= 0 && xx < W) {
            auto &d = pixels[j * W + xx];
            unsigned val = 0xff000000;
            for (int k = 0; k < 24; k += 8)
              val |= unsigned(((rgba(c) >> k) & 255) * amount + ((d >> k) & 255) * (1 - amount)) << k;
            d = val;
          }
      }
    }
  }
}
static void text(int x, int y, const string &s, int face, unsigned c, int width = 1160,
                 bool centeredKey = false) {
  x = px(x);
  y = px(y);
  int end = std::min(x + px(width), W);
  auto col = rgba(c);
  for (size_t i = 0; i < s.size();) {
    unsigned ch = (unsigned char)s[i++];
    if (ch >= 192) {
      unsigned n = ch < 224 ? 1 : ch < 240 ? 2 : 3;
      ch &= 127 >> (n + 1);
      while (n-- && i < s.size() && (s[i] & 192) == 128)
        ch = (ch << 6) | (s[i++] & 63);
    }
    const Glyph *g = &glyphs[0];
    for (const auto &v : glyphs)
      if (v.face == face && v.id == (int)ch) {
        g = &v;
        break;
      }
    if (g->id != (int)ch || g->face != face)
      g = &glyphs[face * (std::size(glyphs) / 5) + 31];
    if (centeredKey) {
      x -= g->cx;
      y -= g->cy;
    }
    if (x + g->step > end)
      break;
    for (int j = 0; j < g->h && y + j < H; j++)
      for (int k = 0; k < g->w && x + k < end; k++) {
        int a = alpha[g->at + j * g->w + k];
        if (!a || y + j < 0 || x + k < 0)
          continue;
        auto &d = pixels[(y + j) * W + x + k];
        unsigned val = 0xff000000;
        for (int b = 0; b < 24; b += 8)
          val |= ((((col >> b) & 255) * a + ((d >> b) & 255) * (255 - a)) / 255) << b;
        d = val;
      }
    x += g->step;
  }
}
struct Row {
  string name, sub;
  Action go;
};
namespace GameSave {struct View;}
enum class Screen { SaveGrid, SaveList, Other, Dashboard, Gallery, Text, Files, Tasks, Loading, Sharing };
struct Page {
  string title, detail;
  vector<Row> rows;
  int at = 0;
  Action back;
  Screen screen = Screen::Other;
  std::shared_ptr<GameSave::View> saves{};
};
static Page page;
static string note, nextApp, nextArgs;
static bool done, dirty = true;
static std::atomic<bool> externalWrite{false};
extern "C" void iz_tools_io(bool busy) {
  if (externalWrite != busy)
    dirty = true;
  externalWrite = busy;
}
static void home();
static void show(string title, string detail, Action back = home) {
  page = {title, detail, {}, 0, back};
  note.clear();
  dirty = true;
}
static void row(string name, string sub, Action a) { page.rows.push_back({name, sub, a}); }
static void status(string s) {
  note = s;
  dirty = true;
}
static void confirm(string title, string detail, Action accept, Action back) {
  show(title, detail, back);
  row("Cancel", "Keep everything as it is", back);
  row("Confirm", detail, accept);
}
static bool active();
static bool launch(string path) {
  if (externalWrite) {
    status("Finish FTP transfers or stop USB before opening the app");
    return false;
  }
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return false;
  }
#ifdef __SWITCH__
  if (!envHasNextLoad() || access(path.c_str(), R_OK)) {
    status("Application unavailable");
    return false;
  }
#endif
  nextApp = path;
  nextArgs = path;
  done = true;
  return true;
}
static void selectTab(int tab) {
  if (tab < 0 || tab > 3 || tab == 1)
    return;
#ifdef IZ_EMBEDDED
  destination = tab;
#else
  if (launch("sdmc:/iz2s/iz2s.nro"))
    nextArgs += " --iz-tab=" + std::to_string(tab);
#endif
}
static void leave() { selectTab(0); }
#include "files.hpp"
#include "web.hpp"
#include "album.hpp"
#include "space.hpp"
#include "updates.hpp"
#include "backup.hpp"
#include "shares.hpp"
#include "health.hpp"
static void gameSaves();
static void maintenance() {
  show("Maintenance", "Updates, settings backups and diagnostics");
  row("Updates", "Check versions and open Cheese", updates);
  row("Settings backups", "IZ2S and BreRun preferences", backups);
  row("Diagnostics", "Check applications and repair index", diagnostics);
}
static int lastTool;
static uint64_t cardFree, cardTotal;
static void home() {
  clearGrid();
  cardFree = cardTotal = 0;
  struct statvfs v{};
  if (!statvfs("sdmc:/", &v)) {
    cardFree = v.f_bavail * uint64_t(v.f_frsize);
    cardTotal = v.f_blocks * uint64_t(v.f_frsize);
  }
  show("Tools", "", leave);
  page.screen = Screen::Dashboard;
  page.at = lastTool;
  row("Files", "Manage files side by side", files);
  row("Gallery", "Browse screenshots", gallery);
  row("Game Saves", "Back up and restore game saves", gameSaves);
  row("Storage", "Find large files on SD", analyze);
  row("Network", "Browser, SMB and WebDAV", shares);
  row("Maintenance", "Updates, backups and checks", maintenance);
}
#include "dashboard.hpp"
static int first() { return page.at / 6 * 6; }
static void drawPanes();
#ifndef __SWITCH__
// Logical Switch input bits for the host-side controller tests.
enum : uint64_t {
  HidNpadButton_A = 1,
  HidNpadButton_B = 2,
  HidNpadButton_X = 4,
  HidNpadButton_Y = 8,
  HidNpadButton_L = 64,
  HidNpadButton_R = 128,
  HidNpadButton_Plus = 1024,
  HidNpadButton_AnyLeft = 4096,
  HidNpadButton_AnyUp = 8192,
  HidNpadButton_AnyRight = 16384,
  HidNpadButton_AnyDown = 32768
};
#endif
static void input(int,bool,bool);
static string displayPath(string);
#include "game-saves.hpp"
static void drawContent() {
  if(page.saves){GameSave::drawView(*page.saves);return;}
  if (viewer) {
    try {
      renderPhoto();
      return;
    } catch (const std::exception &e) {
      viewer = false;
      status(e.what());
    }
  }
  if (page.screen == Screen::Files) {
    drawPanes();
    return;
  }
  if (page.screen == Screen::Gallery) {
    drawGallery();
    return;
  }
  if (page.screen == Screen::Dashboard) {
    dashboard();
    return;
  }
  std::fill(pixels.begin(), pixels.end(), 0);
  text(58, 102, page.title, 2, snow, 1150);
  text(58, 154, page.detail, 0, sky);
  for (int i = first(); i < std::min(first() + 6, int(page.rows.size())); i++) {
    int y = 199 + 70 * (i - first());
    bool selected = i == page.at;
    box(58, y, 1164, 62, selected ? lime : 0x1a2943, 14);
    if (page.screen == Screen::Text) {
      text(81, y + 18, page.rows[i].name, 0, selected ? ink : snow, 1115);
      continue;
    }
    text(81, y + 16, page.rows[i].name, 1, selected ? ink : snow, 500);
    text(606, y + 19, page.rows[i].sub, 0, selected ? ink : muted, 547);
    text(1178, y + 17, "→", 1, selected ? ink : muted);
  }
  if (page.rows.empty() && page.screen == Screen::Loading && active()) {
    const auto &task = jobs.front();
    text(62, 248, task->pause ? "Paused" : "Working…", 1, snow);
    auto count = task->bytes.load();
    text(62, 293, count ? sizeText(count) + " processed" : "Please wait", 0, muted);
  } else if (page.rows.empty() && page.title != "Game Saves")
    text(62, 248, "No entries", 1, muted);
}
#include "footer.hpp"
static void input(int dx, bool open, bool back) {
  int n = page.rows.size();
  if (back) {
    auto action = page.back;
    if (action)
      action();
    return;
  }
  if (!n)
    return;
  if (std::abs(dx) == 6 && page.screen != Screen::Dashboard) {
    if (n > 6) {
      int count = (n + 5) / 6;
      int target = (page.at / 6 + count + (dx > 0 ? 1 : -1)) % count;
      page.at = std::min(n - 1, target * 6 + page.at % 6);
    }
  } else if (dx)
    page.at = ((page.at + dx) % n + n) % n;
  if (open) {
    if (page.screen == Screen::Dashboard)
      lastTool = page.at;
    auto action = page.rows[page.at].go;
    if (action)
      action();
  }
  dirty = true;
}
static string displayPath(string p) {
  if (p.rfind("sdmc:", 0) == 0)
    p = "SD:" + p.substr(5);
  if (p == "SD:")
    p += "/";
  if (p.size() > 44) {
    auto i = p.size() - 39;
    while (i < p.size() && ((p[i] & 192) == 128))
      ++i;
    p = "…" + p.substr(i);
  }
  return p;
}
static void drawPanes() {
  std::fill(pixels.begin(), pixels.end(), 0);
  text(48, 103, "Files", 2, snow);
  text(168, 118,
       externalWrite ? "Transfer   ·   Read only"
       : active()    ? "Transfers   ·   " + std::to_string(jobs.size())
                     : std::to_string(marked.size()) + " marked",
       0, sky, 298);
  const char *actions[] = {"Copy", "Move", "New folder", "Find", "More", "Transfers"};
  for (int i = 0; i < 6; i++) {
    int x = 470 + i * 128;
    box(x, 107, 118, 40, 0x223552, 12);
    text(x + 59 - labelWidth(actions[i]) / 2, 117, actions[i], 3, i < 2 ? lime : snow);
  }
  for (int i = 0; i < 2; i++) {
    auto &p = panes[i];
    int x = 48 + i * 604;
    bool here = i == side;
    box(x, 161, 580, 422, here ? 0x77985a : 0x2a3b56, 19);
    box(x + 2, 163, 576, 418, 0x14213a, 17);
    text(x + 20, 171, p.filter.empty() ? displayPath(p.path) : "Find   " + p.filter, 0, here ? lime : sky,
         454);
    auto count =
        std::to_string(p.entries.empty() ? 0 : p.cursor + 1) + " / " + std::to_string(p.entries.size());
    text(x + 560 - labelWidth(count), 173, count, 3, muted);
    box(x + 16, 207, 548, 1, 0x334765);
    for (int j = 0; j < 8 && p.first() + j < (int)p.entries.size(); j++) {
      int n = p.first() + j, y = 213 + 45 * j;
      const auto &item = p.entries[n];
      bool selected = p.cursor == n, checked = marked.count(item.path);
      if (selected)
        box(x + 10, y, 560, 43, here ? lime : 0x243751, 10);
      unsigned fg = selected && here ? ink : snow, ic = selected && here ? ink : item.dir ? 0xffce86 : sky;
      if (checked)
        text(x + 24, y + 7, "✓", 1, ic);
      else if (item.dir) {
        box(x + 23, y + 13, 10, 6, ic, 2);
        box(x + 23, y + 16, 21, 14, ic, 3);
      } else {
        box(x + 25, y + 12, 15, 19, ic, 3);
        box(x + 28, y + 18, 9, 2, selected && here ? lime : ink);
      }
      auto label = item.dir ? string("→") : sizeText(item.bytes);
      int len = labelWidth(label);
      text(x + 58, y + 10, leaf(item.path), 0, fg, 482 - len);
      text(x + 552 - len, y + 11, label, 3, selected && here ? ink : muted);
    }
    if (p.entries.empty())
      text(x + 22, 235, p.filter.empty() ? "Empty folder" : "No matches", 0, muted);
  }
  text(49, 601, note.empty() ? displayPath(panes[side].selection()) : note, 0, note.empty() ? muted : lime,
       1184);
}
static void paneInput(uint64_t k, bool hit, int x, int y) {
  dirty = true;
  note.clear();
  bool left = k & HidNpadButton_AnyLeft, right = k & HidNpadButton_AnyRight;
  if (hit && y >= 107 && y < 147 && x >= 470 && x < 1228 && (x - 470) % 128 < 118) {
    int action = (x - 470) / 128;
    if (action == 5)
      return tasks();
    if (action < 2)
      sendAcross(action);
    else {
      folderMenu();
      if (action < 4)
        input(action - 2, true, false);
    }
    return;
  }
  if (hit && y >= 161 && y < 583 && x >= 48 && x < 1232 && (x - 48) % 604 < 580) {
    int target = (x - 48) / 604;
    auto &p = panes[target];
    int item = p.first() + (y - 213) / 45;
    bool open = side == target && item == p.cursor;
    side = target;
    if (y >= 213 && y < 573 && item < int(p.entries.size())) {
      p.cursor = item;
      if ((x - 48) % 604 < 55)
        markFile();
      else if (open)
        openFile();
    } else if (y < 207)
      folderMenu();
    return;
  }
  if (left || right) {
    side = 1 - side;
    return;
  }
  auto &p = panes[side];
  int step = k & HidNpadButton_AnyDown ? 1
             : k & HidNpadButton_AnyUp ? -1
             : k & HidNpadButton_R     ? 8
             : k & HidNpadButton_L     ? -8
                                       : 0;
  p.cursor = std::clamp(p.cursor + step, 0, std::max(0, int(p.entries.size()) - 1));
  if (k & HidNpadButton_B)
    goParent();
  else if (k & HidNpadButton_X)
    markFile();
  else if (k & HidNpadButton_Y)
    fileMenu(p.selection());
  else if (k & HidNpadButton_Plus)
    folderMenu();
  else if (k & HidNpadButton_A)
    openFile();
}
static void updateInput(uint64_t k, bool tap, int x, int y, bool &contact) {
  if (tap && !contact && y >= 633) {
    k |= footerHit(x);
    contact = true;
  }
  if(!viewer && page.saves){
    bool hit=tap&&!contact;contact=tap;
    if(k||hit)try{GameSave::control(page.saves,k,hit,x,y);}catch(const std::exception&e){status(e.what());}
    return;
  }
  if (!viewer && (page.screen == Screen::Files || page.screen == Screen::Gallery)) {
    bool hit = tap && !contact;
    contact = tap;
    if (!k && !hit)
      return;
    try {
      if (page.screen == Screen::Files) {
        paneInput(k, hit, x, y);
        return;
      }
      if (k & HidNpadButton_B) {
        home();
        return;
      }
      if (photos.empty())
        return;
      int delta = k & HidNpadButton_AnyDown    ? 4
                  : k & HidNpadButton_AnyUp    ? -4
                  : k & HidNpadButton_AnyLeft  ? -1
                  : k & HidNpadButton_AnyRight ? 1
                  : k & HidNpadButton_L        ? -12
                  : k & HidNpadButton_R        ? 12
                                               : 0;
      photoIndex = std::clamp(int(photoIndex) + delta, 0, int(photos.size()) - 1);
      if (k & HidNpadButton_A)
        viewer = true;
      if (hit && x >= 59 && y >= 163 && x < 1220 && y < 623 && (x - 59) % 295 < 276 &&
          (y - 163) % 155 < 143) {
        auto i = photoIndex / 12 * 12 + (x - 59) / 295 + (y - 163) / 155 * 4;
        if (i < photos.size()) {
          photoIndex = i;
          viewer = true;
        }
      }
      dirty = true;
      note.clear();
    } catch (const std::exception &e) {
      status(e.what());
    }
    return;
  }
  int delta = k & HidNpadButton_AnyDown ? 1
              : k & HidNpadButton_AnyUp ? -1
              : k & HidNpadButton_R     ? 6
              : k & HidNpadButton_L     ? -6
                                        : 0;
  if (page.screen == Screen::Dashboard) {
    if (k & HidNpadButton_L)
      return selectTab(3);
    if (k & HidNpadButton_R)
      return selectTab(0);
    int col = page.at % 3;
    delta = k & HidNpadButton_AnyDown    ? 3
            : k & HidNpadButton_AnyUp    ? -3
            : k & HidNpadButton_AnyLeft  ? (col ? -1 : 2)
            : k & HidNpadButton_AnyRight ? (col == 2 ? -2 : 1)
                                         : 0;
  }
  bool open = k & HidNpadButton_A, back = k & HidNpadButton_B;
  if (tap && !contact) {
    if (page.screen == Screen::Dashboard) {
      int tab = tabHit(x, y);
      if (tab >= 0 && tab < 4) {
        contact = true;
        return selectTab(tab);
      }
      int tile = tileHit(x, y);
      if (tile >= 0) {
        page.at = tile;
        open = true;
      }
    } else if (y >= 199 && y < 619 && x > 58 && x < 1222 && (y - 199) % 70 < 62) {
      int i = first() + (y - 199) / 70;
      if (i < (int)page.rows.size()) {
        page.at = i;
        open = true;
      }
    }
  }
  contact = tap;
  try {
    if (viewer) {
      int d = (k & HidNpadButton_AnyRight) ? 1 : (k & HidNpadButton_AnyLeft) ? -1 : delta;
      if (back || open) {
        viewer = false;
        note.clear();
        dirty = true;
      } else if (d) {
        const auto n = int(photos.size());
        if (n)
          photoIndex = (int(photoIndex) + d % n + n) % n;
        dirty = true;
      }
    } else if (k & HidNpadButton_Plus)
      leave();
    else if (delta || open || back)
      input(delta, open, back);
  } catch (const std::exception &e) {
    status(e.what());
  }
}
#ifdef IZ_EMBEDDED
#include "embedded.hpp"
#elif defined(__SWITCH__)
int main() {
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);
  hidInitializeTouchScreen();
  Framebuffer fb{};
  if (R_FAILED(framebufferCreate(&fb, nwindowGetDefault(), W, H, PIXEL_FORMAT_RGBA_8888, 2)))
    return 1;
  if (R_FAILED(framebufferMakeLinear(&fb))) {
    framebufferClose(&fb);
    return 1;
  }
  home();
  bool contact = false;
  while (!done && appletMainLoop()) {
    try {
      pump();
    } catch (const std::exception &e) {
      status(e.what());
    }
    padUpdate(&pad);
    auto k = padGetButtonsDown(&pad);
    HidTouchScreenState touch{};
    bool tap = hidGetTouchScreenStates(&touch, 1) && touch.count;
    updateInput(k, tap, touch.touches[0].x, touch.touches[0].y, contact);
    if (dirty && !done) {
      draw();
      u32 pitch = 0;
      auto p = (uint8_t *)framebufferBegin(&fb, &pitch);
      if (!p)
        break;
      if (pitch < W * 4) {
        framebufferEnd(&fb);
        break;
      }
      for (int j = 0; j < H; j++)
        memcpy(p + j * pitch, &pixels[j * W], W * 4);
      framebufferEnd(&fb);
      dirty = page.screen == Screen::Gallery && !viewer && pendingThumbnails;
    }
    svcSleepThread(16000000);
  }
  shutdownTasks();
  framebufferClose(&fb);
  if (done && !nextApp.empty())
    return envSetNextLoad(nextApp.c_str(), nextArgs.c_str());
  return 0;
}
#endif
