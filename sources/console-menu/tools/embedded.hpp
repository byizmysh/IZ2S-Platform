#pragma once
// The main launcher owns the display, input and lifetime of the queue.
// No SD reads, decoding or worker startup until the Tools tab is opened.
static bool toolsVisible, finger;
static uint64_t heldKeys, pendingShoulder;
extern "C" unsigned iz_tools_layer() { return viewer ? 3 : page.screen == Screen::Dashboard ? 1 : 2; }
extern "C" void iz_tools_suppress(uint64_t keys, bool touch) {
  heldKeys = keys;
  finger = touch;
  pendingShoulder = 0;
}
static constexpr size_t rgbBytes = 1920u * 1080u * 4u;
static void releaseSurface() {
  toolsVisible = false;
  vector<uint32_t>().swap(pixels);
  vector<uint8_t>().swap(alpha);
}
extern "C" bool iz_tools_open(uint64_t buttons, bool touch) {
  try {
    if (toolsVisible)
      return false;
    File f(fopen("sdmc:/iz2s/tools/tools.ui", "rb"), fclose);
    if (!f)
      return false;
    alpha.resize(IZ_ALPHA_BYTES);
    need(fread(alpha.data(), 1, alpha.size(), f.get()) == alpha.size() && fgetc(f.get()) == EOF &&
             !ferror(f.get()) && crc32(0, alpha.data(), alpha.size()) == IZ_ALPHA_CRC,
         "Invalid UI pack");
    pixels.resize(size_t(W) * H);
    destination = -1;
    done = false;
    viewer = false;
    nextApp.clear();
    iz_tools_suppress(buttons, touch);
    auto last = note;
    home();
    note = last;
    toolsVisible = true;
    return true;
  } catch (...) {
    releaseSurface();
    return false;
  }
}
extern "C" void iz_tools_close() {
  // Tab shortcuts bypass the Web Manager back button. Stop that server
  // as well, otherwise its poll loop blocks every subsequent launch.
  if (auto server = sharing.lock()) server->cancel = true;
  pendingShoulder = 0;
  destination = -1;
  done = false;
  nextApp.clear();
  nextArgs.clear();
  releaseSurface();
}
extern "C" bool iz_tools_busy() { return active(); }
extern "C" void iz_tools_shutdown() {
  shutdownTasks();
  iz_tools_close();
  page = {};
  sharing.reset();
  shareDetails.clear();
}
extern "C" bool iz_tools_poll() {
  if (!active())
    return false;
  try {
    pump();
  } catch (const std::exception &e) {
    home();
    status(e.what());
  }
  return !active();
}
// Only publish changed content. The launcher composites this layer over its live scene.
static void packSurface(uint8_t *dst) {
  static_assert(H == 1080 || H == 2160);
  if constexpr (H == 1080) {
    std::memcpy(dst, pixels.data(), rgbBytes);
    return;
  }
  for (unsigned y = 0; y < 1080; y++)
    for (unsigned x = 0; x < 1920; x++) {
      constexpr int step = H / 1080;
      auto p = &pixels[(y * W + x) * step];
      uint32_t col = *p;
      if constexpr (step == 2) {
        auto average = [p](int shift) {
          unsigned sum = 2;
          for (int i : {0, 1, W, W + 1})
            sum += (p[i] >> shift) & 255;
          return sum / 4;
        };
        col = average(0) | (average(8) << 8) | (average(16) << 16) | (average(24) << 24);
      }
      *dst++ = uint8_t(col);
      *dst++ = uint8_t(col >> 8);
      *dst++ = uint8_t(col >> 16);
      *dst++ = uint8_t(col >> 24);
    }
}
// -2 idle, -1 new image, 0..3 library destination, 4 Cheese, 5 error.
extern "C" int iz_tools_frame(uint64_t keys, bool tap, int x, int y, uint8_t *rgb, size_t capacity) {
  if (!toolsVisible || !rgb || capacity < rgbBytes)
    return 5;
  try {
    uint64_t pressed = keys & ~heldKeys;
    const bool dashboard = iz_tools_layer() == 1;
    constexpr uint64_t shoulders = 64u | 128u;
    // Match library shoulder-on-release and consume combinations (including L+R3).
    if (dashboard) {
      if ((keys & ~shoulders) || (keys & shoulders) == shoulders || tap)
        pendingShoulder = 0;
      else if (pressed & shoulders)
        pendingShoulder = pressed & shoulders;
      pressed = (pressed & ~shoulders) | (pendingShoulder & ~keys);
      pendingShoulder &= keys;
    } else
      pendingShoulder = 0;
    heldKeys = keys;
    if (!viewer) {
      bool hit = tap && !finger;
      if (hit && y < 94) {
        finger = true;
        int tab = tabHit(x, y);
        if (tab >= 0 && tab < 4)
          return tab;
        if (tab == 4) {
          home();
          return -2;
        }
        if (y >= 22 && y <= 85) {
          if (x >= 254 && x <= 305)
            return 7;
          if (x >= 991 && x <= 1043)
            return 6;
          if (x >= 1050 && x <= 1100)
            return 8;
        }
      }
      if (pressed & 2048u)
        return 6;
      if (pressed & 256u)
        return 7;
      if (dashboard && hit && y >= 633) {
        finger = true;
        if (x >= 36 && x < 139) {
          pressed = HidNpadButton_A;
        } else if (x >= 139 && x < 233)
          return 0;
        else if (x >= 233 && x < 373)
          return 8;
        else if (x >= 379 && x < 494)
          return 6;
        else if (x >= 836 && x < 974)
          return 7;
        else
          return -2;
      }
    }
    updateInput(pressed, tap, x, y, finger);
    if (destination >= 0) {
      int result=destination;
      destination=-1;
      return result;
    }
    if (done)
      return nextApp == cheese ? 4 : 5;
    if (!dirty)
      return -2;
    draw();
    packSurface(rgb);
    dirty = page.screen == Screen::Gallery && !viewer && pendingThumbnails;
    return -1;
  } catch (...) {
    return 5;
  }
}
