#pragma once
#include "icons.h"
// Rendering and touch both use the launcher's 1280 x 720 logical coordinates.
constexpr int tileX = 46, tileY = 135, tileW = 384, tileH = 148, tileGap = 18;
constexpr int pitchX = tileW + tileGap, pitchY = tileH + tileGap;
static int tileHit(int x, int y) {
  x -= tileX;
  y -= tileY;
  if (x < 0 || y < 0 || x >= 3 * pitchX || y >= 2 * pitchY || x % pitchX >= tileW || y % pitchY >= tileH)
    return -1;
  return y / pitchY * 3 + x / pitchX;
}
static unsigned tint(unsigned c, unsigned d, int amount) {
  unsigned rgb = 0;
  for (int bit = 0; bit < 24; bit += 8)
    rgb |= ((((c >> bit) & 255) * (256 - amount) + ((d >> bit) & 255) * amount) >> 8) << bit;
  return rgb;
}
static int labelWidth(const string &s, int face = 3) {
  int w = 0;
  for (unsigned char c : s)
    if (c >= 32 && c < 127)
      w += glyphs[face * (std::size(glyphs) / 5) + c - 32].step;
  return int(ceil(w / density));
}
// Same tab centers as the main library after touch coordinate conversion.
constexpr int railX[] = {410, 569, 729, 888};
constexpr int railWidth[] = {76, 76, 76, 76};
static int tabHit(int x, int y) {
  if (y < 25 || y >= 82)
    return -1;
  for (int i = 0; i < 4; i++)
    if (abs(x - railX[i]) < railWidth[i])
      return i == 0 ? 0 : i + 1;
  return -1;
}
static void dashboard() {
  const unsigned colors[] = {lime, 0xffaa93, sky, 0xc1aaff, 0x81ebcb, 0xffcc81};
  const unsigned iconIndex[] = {0, 3, 6, 4, 7, 8};
  std::fill(pixels.begin(), pixels.end(), 0);
  const auto share = sharing.lock();
  const bool running = share && !share->ended && !share->cancel;
  for (int i = 0; i < 6; i++) {
    const auto &r = page.rows.at(i);
    bool focus = i == page.at;
    int x = tileX + i % 3 * pitchX, y = tileY + i / 3 * pitchY;
    auto color = focus ? lime : colors[i];
    unsigned bg = tint(0x15233b, color, focus ? 24 : 6);
    box(x, y, tileW, tileH, focus ? lime : tint(bg, color, 48), 20);
    int b = focus ? 2 : 1;
    box(x + b, y + b, tileW - 2 * b, tileH - 2 * b, bg, 20 - b);
    box(x + 20, y + 20, 52, 52, focus ? lime : tint(bg, color, 32), 15);
    auto col = rgba(focus ? ink : color);
    for (int v = 0; v < iconEdge; v++)
      for (int u = 0; u < iconEdge; u++) {
        auto &pixel = pixels[(px(y + 26) + v) * W + px(x + 26) + u];
        int k = icons[(iconIndex[i] * iconEdge + v) * iconEdge + u];
        unsigned val = 0xff000000;
        for (int bit = 0; bit < 24; bit += 8)
          val |= ((((col >> bit) & 255) * k + ((pixel >> bit) & 255) * (255 - k)) / 255) << bit;
        pixel = val;
      }

    text(x + 88, y + 32, r.name, 1, focus ? lime : snow, 268);
    auto detail = r.sub;
    if (i == 0 && active() && !running)
      detail = std::to_string(jobs.size()) + (jobs.front()->pause ? " paused" : " in queue") + "   ·   " +
               sizeText(jobs.front()->bytes);
    else if (i == 4 && running)
      detail = "Sharing files   ·   Open to manage";
    else if (i == 0 && externalWrite)
      detail = "Read only during transfers";
    text(x + 22, y + 99, detail, 0, focus ? snow : 0xb9cae0, tileW - 44);
  }
  constexpr int barWidth = 1280 - 2 * tileX;
  box(tileX, 501, barWidth, 1, 0x344766);
  text(tileX, 530, "SD card", 1, snow);
  if (cardTotal) {
    text(192, 534, sizeText(cardFree) + " free of " + sizeText(cardTotal), 0, muted);
    box(tileX, 584, barWidth, 9, 0x2a3a54, 4);
    int fill = std::clamp(int(barWidth * (1. - double(cardFree) / cardTotal)), 0, barWidth);
    if (fill)
      box(tileX, 584, fill, 9, fill > barWidth * 9 / 10 ? 0xffad78 : sky, std::min(4, fill / 2));
  } else
    text(192, 534, "Space information unavailable", 0, muted);
  if (!note.empty())
    text(604, 534, note, 0, lime, 1280 - tileX - 604);
}
