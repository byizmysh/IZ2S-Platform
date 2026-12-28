#pragma once
// Logical coordinates match the library separator at 950px and baseline at 1014px.
// Hit areas are emitted together with the hints. No invisible footer actions.
struct HintZone {
  int left, right;
  uint64_t button;
};
static std::array<HintZone, 16> zones;
static int zoneCount;
static uint64_t footerHit(int x) {
  for (int i = 0; i < zoneCount; ++i)
    if (x >= zones[i].left && x < zones[i].right)
      return zones[i].button;
  return 0;
}
struct Footer {
  int x = 47;
  Footer() {
    zoneCount = 0;
    box(0, 633, 1280, 87, ink);
    box(46, 633, 1188, 1, 0x34415a);
  }
  void key(const char *name, const char *label, uint64_t action, const char *second = nullptr,
           uint64_t action2 = 0) {
    auto cap = [&](string s) {
      bool round = s.size() == 1 && s != "L" && s != "R";
      int width = round ? 23 : 32, radius = round ? 11 : 5;
      box(x, 665, width, 23, lime, radius);
      box(x + 1, 666, width - 2, 21, ink, radius - 1);
      text(x + width / 2, 676, s, 3, lime, width, true);
      x += width;
    };
    int left = x - 8;
    cap(name);
    if (second) {
      zones[zoneCount++] = {left, x + 2, action};
      x += 5;
      left = x - 3;
      cap(second);
    }
    x += 7;
    text(x, 664, label, 4, snow, 1234 - x);
    x += labelWidth(label, 4);
    zones[zoneCount++] = {left, x + 8, second ? action2 : action};
    x += 25;
  }
  void pages() { key("L", "Page", HidNpadButton_L, "R", HidNpadButton_R); }
  void back(const char *label = "Back") { key("B", label, HidNpadButton_B); }
  void info(const string &s, int end = 1230) {
    if (x + 32 < end)
      text(x, 665, s, 0, muted, end - x);
  }
};
static void draw() {
  drawContent();
#ifdef IZ_EMBEDDED
  if (!viewer && page.screen == Screen::Dashboard)
    return; // Library draws the shared footer.
#endif
  Footer f;
  if (!viewer && page.saves) {
    f.key("A",page.screen==Screen::SaveGrid?"Open":"Select",HidNpadButton_A);
    f.back();
    if(page.screen==Screen::SaveGrid){
      f.key("X","Profile",HidNpadButton_X);
      f.key("Y","Find",HidNpadButton_Y);
      f.key("+","Options",HidNpadButton_Plus);
    }
    if(page.rows.size()>6)f.pages();
    string count=std::to_string(page.rows.empty()?0:page.at+1)+" / "+std::to_string(page.rows.size());
    text(1232-labelWidth(count,0),664,count,0,muted,155);
  } else if (viewer) {
    f.back();
    if (photos.size() > 1)
      f.key("←", "Photo", HidNpadButton_AnyLeft, "→", HidNpadButton_AnyRight);
    f.info(std::to_string(photoIndex + 1) + " / " + std::to_string(photos.size()) + "    " +
               leaf(photos.at(photoIndex)),
           1050);
    text(1060, 665, caption, 0, muted, 170);
  } else if (page.screen == Screen::Dashboard) {
    f.key("A", "Open", HidNpadButton_A);
    f.back("All");
    f.key("L", "Switch tab", HidNpadButton_L, "R", HidNpadButton_R);
    f.info(note);
  } else if (page.screen == Screen::Files) {
    const auto &p = panes[side];
    if (!p.entries.empty())
      f.key("A", "Open", HidNpadButton_A);
    f.back(!p.filter.empty() ? "Clear" : p.path == sd ? "Back" : "Up");
    if (!p.entries.empty()) {
      f.key("X", marked.count(p.selection()) ? "Unmark" : "Mark", HidNpadButton_X);
      f.key("Y", "Actions", HidNpadButton_Y);
    }
    f.key("+", "Folder", HidNpadButton_Plus);
    f.key("←", "Pane", HidNpadButton_AnyLeft, "→", HidNpadButton_AnyRight);
    if (p.entries.size() > 8)
      f.pages();
  } else if (page.screen == Screen::Gallery) {
    if (!photos.empty())
      f.key("A", "View", HidNpadButton_A);
    f.back();
    if (photos.size() > 12)
      f.pages();
  } else {
    if (!page.rows.empty() && page.screen != Screen::Text && page.rows.at(page.at).go)
      f.key("A", "Select", HidNpadButton_A);
    if (page.back)
      f.back(page.screen == Screen::Sharing ? "Stop sharing" : "Back");
    if (page.rows.size() > 6)
      f.pages();
    f.info(note, 1070);
    if (!page.rows.empty()) {
      auto count = std::to_string(page.at + 1) + " / " + std::to_string(page.rows.size());
      text(1230 - labelWidth(count, 0), 665, count, 0, muted, 160);
    }
  }
}
