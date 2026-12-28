#pragma once
struct Cover {
  std::weak_ptr<vector<unsigned char>> key;
  vector<uint32_t> rgb;
  int w = 0, h = 0;
};
static void cover(const Game &g, int slot, int x, int y, int edge, int number) {
  static std::array<Cover, 6> cache;
  auto &t = cache.at(slot);
  if (!g.art || t.key.lock() != g.art) {
    t = {};
    t.key = g.art;
    if (g.art && !g.art->empty()) {
      std::unique_ptr<void, decltype(&tjDestroy)> dec(tjInitDecompress(), tjDestroy);
      int sub = 0, space = 0;
      auto ptr = g.art->data();
      auto n = g.art->size();
      if (dec && !tjDecompressHeader3(dec.get(), ptr, n, &t.w, &t.h, &sub, &space) && t.w > 0 && t.h > 0 &&
          t.w <= 2048 && t.h <= 2048) {
        while (t.w > 512 || t.h > 512) {
          t.w = (t.w + 1) / 2;
          t.h = (t.h + 1) / 2;
        }
        t.rgb.resize(t.w * t.h);
        if (tjDecompress2(dec.get(), ptr, n, (unsigned char *)t.rgb.data(), t.w, 0, t.h, TJPF_RGBA, 0))
          t.rgb.clear();
      }
    }
  }
  if (t.rgb.empty()) {
    const unsigned palette[] = {0x215686, 0x5c4689, 0x24655e, 0x964b50, 0x385c98, 0x664569};
    box(x, y, edge, edge, palette[(g.title >> 12) % 6], 15);
    string id;
    bool begin = true;
    for (unsigned char c : g.label()) {
      if (begin && c < 128 && isalpha(c) && id.size() < 2)
        id += char(toupper(c));
      begin = c == ' ';
    }
    if (id.empty())
      id = std::to_string(number + 1);
    text(x + (edge - labelWidth(id, 2)) / 2 - 1, y + edge / 2 - 24, id, 2, snow, edge);
    return;
  }
  int size = px(edge), r = px(12), crop = std::min(t.w, t.h);
  for (int v = 0; v < size; v++)
    for (int u = 0; u < size; u++) {
      int a = std::max(0, r - std::min(u, size - 1 - u)), b = std::max(0, r - std::min(v, size - 1 - v));
      if (a * a + b * b > r * r)
        continue;
      int sx = (t.w - crop) / 2 + u * crop / size, sy = (t.h - crop) / 2 + v * crop / size;
      pixels[(px(y) + v) * W + px(x) + u] = t.rgb[sy * t.w + sx] | 0xff000000;
    }
}
static string fit(string s, int face, int maxWidth) {
  int w = 0;
  for (size_t i = 0; i < s.size();) {
    size_t start = i;
    unsigned ch = (unsigned char)s[i++];
    if (ch >= 192) {
      unsigned n = ch < 224 ? 1 : ch < 240 ? 2 : 3;
      ch &= 127 >> (n + 1);
      while (n-- && i < s.size() && (s[i] & 192) == 128)
        ch = (ch << 6) | (s[i++] & 63);
    }
    int step = px(16);
    for (auto &a : glyphs)
      if (a.face == face && a.id == (int)ch) {
        step = a.step;
        break;
      }
    if (w + step > px(maxWidth - 24))
      return s.substr(0, start) + "…";
    w += step;
  }
  return s;
}
static void drawView(const View &v) {
  std::fill(pixels.begin(), pixels.end(), 0);
  auto &games = *v.browser->games;
  const int n = page.rows.size(), top = first();
  const bool gridScreen = page.screen == Screen::SaveGrid;
  if (gridScreen) {
    text(46, 100, "Game Saves", 2, snow);
    string profile = v.browser->profile < 0 ? "All profiles" : games.at(v.browser->profile).account();
    box(871, 101, 363, 44, 0x192b46, 20);
    text(889, 110, fit(profile, 4, 326), 4, sky, 326);
    string hint = v.browser->find.empty() ? "Select a game to back up, transfer or restore progress"
                                          : "Search: " + v.browser->find + "   ·   Y to clear";
    text(47, 154, fit(hint, 0, 1160), 0, muted);
    if (!n)
      text(46, 251, games.empty() ? "No accessible user saves" : "No matches   ·   Y to clear search", 1,
           snow);
  } else {
    auto &g = games.at(v.game);
    box(46, 108, 382, 469, 0x14233b, 21);
    cover(g, 0, 141, 133, 192, v.game);
    text(67, 344, fit(g.label(), 1, 345), 1, snow, 345);
    text(67, 389, fit(g.account(), 0, 345), 0, sky, 345);
    box(67, 432, 338, 1, 0x374b66);
    text(67, 450, g.version.empty() ? "Game ID" : "Version   " + g.version, 0, muted, 337);
    text(67, 483, g.key().substr(0, 16), 3, muted, 337);
    text(67, 526, std::to_string(g.copies) + (g.copies == 1 ? " backup" : " backups") + " on SD", 4, lime);
    text(454, 104, fit(page.title, 2, 782), 2, snow, 782);
    text(456, 156, fit(page.detail, 0, 775), 0, sky, 775);
    if (!n)
      text(456, 252, "No backups here yet", 1, muted);
  }
  for (int i = top; i < std::min(top + 6, n); i++) {
    int j = i - top;
    bool focus = page.at == i;
    const auto &r = page.rows[i];
    int x = gridScreen ? 46 + j % 2 * 602 : 454, y = gridScreen ? 197 + j / 2 * 130 : 198 + j * 64;
    int width = gridScreen ? 586 : 780, height = gridScreen ? 118 : 58;
    int b = focus ? 2 : 1;
    box(x, y, width, height, focus ? lime : 0x334964, 16);
    box(x + b, y + b, width - 2 * b, height - 2 * b, focus ? 0x233b3e : 0x16253e, 16 - b);
    if (gridScreen) {
      int idx = v.visible.at(i);
      auto &g = games.at(idx);
      cover(g, j, x + 12, y + 12, 94, idx);
      text(x + 122, y + 12, fit(r.name, 1, 443), 1, focus ? lime : snow, 443);
      text(x + 122, y + 49, fit(r.sub, 0, 438), 0, muted, 438);
      string detail =
          g.copies ? std::to_string(g.copies) + (g.copies == 1 ? " backup" : " backups") : "No backup yet";
      if (!g.version.empty())
        detail += "   ·   v" + g.version;
      if (g.pinned)
        detail += "   ·   Pinned";
      text(x + 122, y + 83, fit(detail, 3, 445), 3, g.copies ? 0x7ae3ca : 0xffc088, 445);
    } else {
      text(x + 16, y + 15, fit(r.name, 4, 311), 4, focus ? lime : snow, 311);
      text(x + 335, y + 16, fit(r.sub, 0, 397), 0, muted, 397);
      text(x + 741, y + 15, "→", 1, focus ? lime : muted, 32);
    }
  }
  string msg = note;
  if (msg.empty() && n)
    msg = page.rows[page.at].name + "   ·   " + page.rows[page.at].sub;
  text(47, 595, fit(msg, 0, 1188), 0, note.empty() ? muted : lime, 1188);
}
static void control(std::shared_ptr<View> v, uint64_t k, bool hit, int x, int y) {
  const bool tiles = page.screen == Screen::SaveGrid;
  if (k & HidNpadButton_B)
    return input(0, false, true);
  if (tiles) {
    if ((k & HidNpadButton_X) || (hit && x >= 871 && x < 1234 && y >= 101 && y < 145))
      return v->profile();
    if (k & HidNpadButton_Y)
      return v->find();
    if (k & HidNpadButton_Plus)
      return v->options();
  }
  int n = page.rows.size();
  if (!n)
    return;
  if (hit) {
    int index = -1;
    if (tiles && x >= 46 && x < 1234 && y >= 197 && y < 587 && (x - 46) % 602 < 586 &&
        (y - 197) % 130 < 118)
      index = first() + 2 * ((y - 197) / 130) + (x - 46) / 602;
    if (!tiles && x >= 454 && x < 1234 && y >= 198 && y < 582 && (y - 198) % 64 < 58)
      index = first() + (y - 198) / 64;
    if (index < 0 || index >= n)
      return;
    page.at = index;
    k = HidNpadButton_A;
  }
  if (k & HidNpadButton_A)
    return input(0, true, false);
  if (k & (HidNpadButton_L | HidNpadButton_R))
    input(k & HidNpadButton_L ? -6 : 6, false, false);
  else if (tiles && (k & (HidNpadButton_AnyLeft | HidNpadButton_AnyRight))) {
    if ((page.at ^ 1) < n)
      page.at ^= 1;
  } else if (k & (HidNpadButton_AnyUp | HidNpadButton_AnyDown)) {
    bool down = k & HidNpadButton_AnyDown;
    int col = tiles ? page.at % 2 : 0, step = tiles ? 2 : 1;
    int next = page.at + (down ? step : -step);
    if (next >= n)
      next = col;
    if (next < 0)
      next = (n - 1 - col) / step * step + col;
    page.at = next;
  } else
    return;
  if (tiles)
    v->browser->focus = v->visible.at(page.at);
  note.clear();
  dirty = true;
}
