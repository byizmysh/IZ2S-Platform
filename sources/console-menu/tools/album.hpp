#pragma once
#include <turbojpeg.h>
static vector<string> photos;
static size_t photoIndex;
static bool viewer;
static string caption;
static void walk(const string &dir, const std::function<void(const string &, uint64_t)> &visit,
                 int depth = 0) {
  progress(0);
  need(depth < 30 && safe(dir), "Invalid path or excessive depth");
  auto d = opendir((dir + "/").c_str());
  need(d, "Unreadable directory");
  try {
    for (;;) {
      errno = 0;
      auto e = readdir(d);
      if (!e) {
        need(!errno, "Directory read failed");
        break;
      }
      if (!valid(e->d_name))
        continue;
      string p = dir + "/" + e->d_name;
      struct stat s{};
      if (lstat(p.c_str(), &s))
        continue;
      if (S_ISDIR(s.st_mode))
        walk(p, visit, depth + 1);
      else if (S_ISREG(s.st_mode)) {
        progress(0);
        visit(p, s.st_size);
      }
    }
  } catch (...) {
    closedir(d);
    throw;
  }
  closedir(d);
}
static vector<uint32_t> decodeJpeg(const string &path, int &w, int &h, int tw, int th) {
  size_t n = length(path);
  need(n > 0 && n <= 24 * 1024 * 1024, "Invalid image size");
  vector<unsigned char> src(n);
  File f(fopen(path.c_str(), "rb"), fclose);
  need(f && fread(src.data(), 1, n, f.get()) == n, "Read error");
  int sub = 0, sp = 0;
  w = h = 0;
  std::unique_ptr<void, decltype(&tjDestroy)> dec(tjInitDecompress(), tjDestroy);
  need(dec && !tjDecompressHeader3(dec.get(), src.data(), n, &w, &h, &sub, &sp) && w > 0 && h > 0 &&
           w <= 8192 && h <= 8192,
       "Invalid JPEG");
  caption = std::to_string(w) + " x " + std::to_string(h);
  int div = 1;
  while (div < 8 && (w / div >= tw * 2 || h / div >= th * 2))
    div *= 2;
  w = (w + div - 1) / div;
  h = (h + div - 1) / div;
  need(w * h <= 12000000, "Image too large");
  vector<uint32_t> rgb(size_t(w) * h);
  need(!tjDecompress2(dec.get(), src.data(), n, (unsigned char *)rgb.data(), w, 0, h, TJPF_RGBA, 0),
       "Decode failed");
  return rgb;
}
static void renderPhoto() {
  auto path = photos.at(photoIndex);
  int w, h;
  auto rgb = decodeJpeg(path, w, h, W, H);
  double scale = std::min(double(W) / w, double(px(633)) / h);
  int a = w * scale, b = h * scale;
  box(0, 0, 1280, 720, 0x050b14);
  for (int y = 0; y < b; y++)
    for (int x = 0; x < a; x++)
      pixels[((px(633) - b) / 2 + y) * W + (W - a) / 2 + x] = rgb[(y * h / b) * w + x * w / a];
}
static void openPicture(string p) {
  photos.clear();
  photoIndex = 0;
  for (auto &e : panes[side].entries)
    if (!e.dir && (ends(e.path, ".jpg") || ends(e.path, ".jpeg"))) {
      if (e.path == p)
        photoIndex = photos.size();
      photos.push_back(e.path);
    }
  need(!photos.empty(), "No image selected");
  viewer = dirty = true;
}
struct Thumb {
  string path;
  vector<uint32_t> rgba;
};
static std::array<Thumb, 12> thumbs;
static bool pendingThumbnails;
static void clearGrid() {
  for (auto &t : thumbs)
    t = {};
  pendingThumbnails = false;
}
static void albumList() {
  clearGrid();
  show("Gallery", "", [] {
    clearGrid();
    photos.clear();
    home();
  });
  page.screen = Screen::Gallery;
  photoIndex = 0;
}
static void thumbnail(Thumb &t) {
  try {
    int w, h;
    auto rgb = decodeJpeg(t.path, w, h, px(276), px(143));
    const int width = px(276), height = px(143);
    double scale = std::min(double(width) / w, double(height) / h);
    int dx = std::max(1, int(w * scale)), dy = std::max(1, int(h * scale));
    t.rgba.assign(width * height, rgba(0x0b1322));
    for (int y = 0; y < dy; y++)
      for (int x = 0; x < dx; x++)
        t.rgba[((height - dy) / 2 + y) * width + (width - dx) / 2 + x] = rgb[(y * h / dy) * w + x * w / dx];
  } catch (const std::exception &) {
    t.rgba.clear();
  }
}
static void drawGallery() {
  std::fill(pixels.begin(), pixels.end(), 0);
  text(56, 102, "Gallery", 2, snow);
  text(231, 118, std::to_string(photos.empty() ? 0 : photoIndex + 1) + " / " + std::to_string(photos.size()),
       0, sky);
  if (photos.empty()) {
    text(58, 208, "No JPEG screenshots on this SD card", 1, muted);
    return;
  }
  size_t start = photoIndex / 12 * 12;
  pendingThumbnails = false;
  // At most one JPEG per frame. Decode the selection first.
  auto &picked = thumbs[photoIndex % 12];
  bool loaded = false;
  if (picked.path != photos[photoIndex]) {
    picked.path = photos[photoIndex];
    thumbnail(picked);
    loaded = true;
  }
  for (size_t j = 0; j < 12 && start + j < photos.size(); ++j) {
    auto &thumb = thumbs[j];
    auto &path = photos[start + j];
    int x = 59 + int(j % 4) * 295, y = 163 + int(j / 4) * 155;
    bool on = start + j == photoIndex;
    box(x - 5, y - 5, 286, 153, on ? lime : 0x263754, 6);
    box(x, y, 276, 143, 0x18263f);
    if (thumb.path != path && !loaded) {
      thumb.path = path;
      thumbnail(thumb);
      loaded = true;
    }
    if (thumb.path != path) {
      pendingThumbnails = true;
      continue;
    }
    if (thumb.rgba.empty()) {
      text(x + 50, y + 59, "Image unavailable", 0, muted);
      continue;
    }
    for (int line = 0; line < px(143); line++)
      std::copy_n(thumb.rgba.data() + line * px(276), px(276), pixels.data() + (px(y) + line) * W + px(x));
  }
  text(465, 118, note.empty() ? leaf(photos[photoIndex]) : note, 0, note.empty() ? muted : lime, 754);
}
static void gallery() {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  auto next = std::make_shared<vector<string>>();
  show("Loading gallery", "B to continue in Tools");
  page.screen = Screen::Loading;
  enqueue(
      "Gallery",
      [next] {
        for (auto root : {sd + "/Nintendo/Album", sd + "/Album", sd + "/Screenshots"})
          if (folder(root))
            walk(root, [next](const string &p, uint64_t) {
              if (next->size() < 10000 && (ends(p, ".jpg") || ends(p, ".jpeg")))
                next->push_back(p);
            });
        std::sort(next->rbegin(), next->rend());
      },
      [next] {
        if (page.screen == Screen::Loading && page.title == "Loading gallery") {
          photos = std::move(*next);
          albumList();
        }
      });
}
