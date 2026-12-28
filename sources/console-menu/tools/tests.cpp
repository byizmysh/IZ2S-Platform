#include "main.cpp"
#include <cassert>
#include <fstream>
static bool rejects(Action f) {
  try {
    f();
    return false;
  } catch (...) {
    return true;
  }
}
int main() {
  mkdir(sd.c_str(), 0700);
  make(base);
  make(sd + "/from/nested");
  string p = sd + "/from/nested/test";
  std::ofstream(p) << "Hello";
  copyTree(sd + "/from", sd + "/to");
  assert(length(sd + "/to/nested/test") == 5);
  assert(rejects([&] { copyFile(p, p); }) && rejects([] { copyTree(sd + "/from", sd + "/from/child"); }));
  assert(!safe(sd + "/../escape"));
  assert(!valid("a/b"));
  recycle(p);
  assert(!exists(p));
  bin();
  input(0, true, false);
  input(1, true, false);
  assert(length(p) == 5);
  extract(sd + "/valid.zip");
  assert(length(sd + "/valid/test/a") == 2);
  assert(rejects([] { extract(sd + "/bad.zip"); }) && !exists(sd + "/escaped"));
  enqueue("test", [=] { copyFile(p, sd + "/copy"); });
  enqueue("cancel", [] { throw std::runtime_error("unexpected"); });
  jobs.back()->cancel = true;
  while (active())
    pump();
  assert(length(sd + "/copy") == 5 && history.front().find("Cancelled") != string::npos);
  auto http = [](string request) {
    int sockets[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, sockets));
    Socket a{sockets[0]}, b{sockets[1]};
    sendAll(a.fd, request.data(), request.size());
    shutdown(a.fd, SHUT_WR);
    int bad = 0;
    serveOne(b.fd, "123456", bad);
    char buf[4096];
    int n = recv(a.fd, buf, sizeof buf, 0);
    assert(n > 0);
    return string(buf, n);
  };
  string h = " HTTP/1.1\r\nX-IZ2S: 123456\r\nContent-Length: 3\r\n\r\n";
  assert(http("GET /list? HTTP/1.1\r\nHost: localhost\r\n\r\n").find("403") != string::npos);
  assert(http("PUT /put?Games%2Fdemo%2Fa.bin" + h + "abc").find("200 OK") != string::npos);
  assert(http("GET /file?Games%2Fdemo%2Fa.bin" + h).ends_with("abc"));
  assert(http("GET /list?Games" + h).find("demo") != string::npos);
  assert(rejects([&] { http("PUT /put?Games%2Fdemo%2Fa.bin" + h + "def"); }));
  assert(rejects([&] { http("PUT /put?Games%2F..%2Ftest" + h + "def"); }));
  assert(rejects([&] { http("PUT /put?Downloads%2Fpartial" + h + "a"); }) &&
         !exists(sd + "/Downloads/partial"));
  puts("PASS HTTP code, upload, listing, download, interrupted copy, duplicate protection");
  gallery();
  while (active())
    pump();
  assert(photos.size() == 1);
  draw();
  assert(!thumbs[0].rgba.empty());
  assert(thumbs[0].rgba.size() == size_t(px(276)) * px(143));
  Thumb bad{sd + "/missing.jpg", {}};
  thumbnail(bad);
  assert(bad.rgba.empty());
  bool touch = false;
  updateInput(0, true, 105, 202, touch);
  assert(viewer);
  updateInput(0, false, 0, 0, touch);
  updateInput(2, false, 0, 0, touch);
  assert(!viewer);
  updateInput(2, false, 0, 0, touch);
  assert(page.screen == Screen::Dashboard);
  puts("PASS gallery thumbnails, damaged image, touch and back");
  viewer = true;
  draw();
  assert(viewer);
  viewer = false;
  puts("PASS JPEG gallery");
  analyze();
  while (active())
    pump();
  assert(usage && usage->files >= 6 && usage->top.size() > 0);
  puts("PASS on-demand SD analysis");
  make(base + "/config");
  string profile = base + "/config/favorites.bin";
  std::ofstream(profile) << "v1";
  auto point = snapshot();
  std::ofstream(profile) << "another";
  restoreProfile(point);
  assert(length(profile) == 2);
  std::ofstream(point + "/iz2s/config/favorites.bin") << "bad";
  assert(rejects([=] { restoreProfile(point); }) && length(profile) == 2);
  puts("PASS backup, restore and invalid data rejection");
  auto entries =
      Dav{}.parse("<d:multistatus "
                  "xmlns:d=\"DAV:\"><d:response><d:href>/test/abc%20xyz</d:href><d:getcontentlength>30</"
                  "d:getcontentlength></d:response></d:multistatus>",
                  "/test/");
  assert(entries.size() == 1 && entries[0].name == "abc xyz" && entries[0].bytes == 30);
  puts("PASS WebDAV response");
  make(sd + "/switch");
  std::ofstream(sd + "/switch/test.nro") << "bad";
  assert(!validNro(sd + "/switch/test.nro"));
  inspect();
  while (active())
    pump();
  assert(page.title == "Applications" && page.rows.size() == 1 && page.rows[0].sub == "Invalid NRO");
  puts("PASS diagnostics");
  home();
  usage.reset();
  draw();
  assert(!page.rows.empty());
  if (auto out = getenv("IZ_PREVIEW")) {
    std::ofstream file(out, std::ios::binary);
    file.write((const char *)pixels.data(), W * H * 4);
  }
  puts("PASS files, ZIP paths, trash, navigation");
  if (const char *addr = getenv("IZ_SMB")) {
    Share a{addr, "", ""};
    auto dirs = smb(a, "", nullptr);
    assert(dirs.size() == 1 && dirs[0].dir && dirs[0].name == "test folder");
    auto names = smb(a, dirs[0].name, nullptr);
    assert(names.size() == 1 && !names[0].dir && names[0].name == "hello.txt");
    const string path = sd + "/smb-file";
    Temp file(path);
    smb(a, "test folder/hello.txt", &file);
    file.finish(path);
    std::ifstream fixture(path);
    string result;
    fixture >> result;
    assert(result == "hello");
    puts("PASS SMB guest listing and download from nested folder over loopback");
  }
  if (const char *server = getenv("IZ_DAV")) {
    Share a{server, "", ""};
    auto rows = dav(a, "", nullptr);
    assert(rows.size() == 1 && rows[0].name == "my file.txt");
    auto path = sd + "/downloaded";
    Temp t(path);
    dav(a, rows[0].name, &t);
    t.finish(path);
    assert(length(path) == 5);
    puts("PASS WebDAV loopback including GET");
  }
  if (exists("sample.nro")) {
    assert(validNro("sample.nro"));
    make(sd + "/switch/demo");
    make(base + "/iz2s-cheese");
    auto path = sd + "/switch/demo/demo.nro";
    std::ifstream inputFile("sample.nro", std::ios::binary);
    std::ofstream(path, std::ios::binary) << inputFile.rdbuf();
    std::ofstream(base + "/iz2s-cheese/installed-nro.tsv") << "demo\tnro\t" << string(64, 'f') << "\n";
    std::ofstream(base + "/iz2s-cheese/remote.tsv") << "app\tdemo\tnro\t1.0.0\tApp\n";
    updates();
    while (active())
      pump();
    assert(installed.size() == 1 && installed.front().version == "0.7.0" &&
           installed.front().remote == "1.0.0");
    assert(rollback(path.c_str(), 1, "0.7.0", ""));
    puts("PASS packaged NRO metadata, Cheese catalog and rollback copy");
  }
  make(sd + "/Documents");
  make(sd + "/Music");
  make(sd + "/Pictures");
  make(sd + "/Backups");
  make(sd + "/Downloads/Photos");
  std::ofstream(sd + "/Documents/Notes.txt") << "hello";
  std::ofstream(sd + "/Documents/Status.txt") << "world";
  files();
  goFolder(sd + "/Documents");
  assert(panes[0].entries.size() == 2);
  updateInput(1, false, 0, 0, touch);
  assert(page.screen == Screen::Text);
  input(0, false, true);
  markFile();
  panes[0].cursor = 1;
  markFile();
  assert(selection().size() == 2);
  sendAcross(false);
  input(1, true, false);
  while (active())
    pump();
  assert(length(sd + "/Downloads/Notes.txt") == 5 && length(sd + "/Downloads/Status.txt") == 5);
  sendAcross(false);
  assert(rejects([] { input(1, true, false); }));
  files();
  updateInput(16384, false, 0, 0, touch);
  assert(side == 1);
  goFolder(sd + "/Downloads/Photos");
  updateInput(4096, false, 0, 0, touch);
  iz_tools_io(true);
  sendAcross(true);
  assert(rejects([] { input(1, true, false); }));
  iz_tools_io(false);
  files();
  sendAcross(true);
  input(1, true, false);
  while (active())
    pump();
  assert(length(sd + "/Downloads/Photos/Status.txt") == 5 && !exists(sd + "/Documents/Status.txt"));
  assert(!canPlace(sd + "/Nintendo") && !canPlace(base) && canPlace(sd + "/Downloads"));
  goFolder(sd);
  side = 1;
  goFolder(sd + "/Downloads");
  side = 0;
  draw();
  if (auto out = getenv("IZ_PANES"))
    std::ofstream(out, std::ios::binary).write((const char *)pixels.data(), W * H * 4);
  puts("PASS twin panes, multiple copy, collision protection, read-only mode, text preview and move");
  if (auto out = getenv("IZ_GALLERY")) {
    photos.clear();
    for (int i = 0; i < 12; i++) {
      if (i < 6) {
        home();
        page.at = i;
      } else {
        files();
        side = i % 2;
      }
      draw();
      auto enc = tjInitCompress();
      unsigned char *jpeg = nullptr;
      unsigned long bytes = 0;
      assert(!tjCompress2(enc, (const unsigned char *)pixels.data(), W, 0, H, TJPF_RGBA, &jpeg, &bytes,
                          TJSAMP_420, 90, 0));
      string path = sd + "/Album/" + std::to_string(i) + ".jpg";
      std::ofstream(path, std::ios::binary).write((const char *)jpeg, bytes);
      photos.push_back(path);
      tjFree(jpeg);
      tjDestroy(enc);
    }
    albumList();
    for (int i = 0; i < 12; i++)
      draw();
    assert(!pendingThumbnails);
    std::ofstream(out, std::ios::binary).write((const char *)pixels.data(), W * H * 4);
    home();
  }
  fileMenu(sd + "/Tools");
  assert(page.screen == Screen::Other);
  draw();
  show("Loading gallery", "test");
  page.screen = Screen::Loading;
  enqueue("Gallery", [] { need(false, "test failure"); });
  while (active())
    pump();
  assert(page.screen == Screen::Dashboard && note.find("test failure") != string::npos);
  puts("PASS reserved folder names and failed job recovery");
  assert(tileHit(60, 146) == 0 && tileHit(1186, 402) == 5 && tileHit(1186, 614) == -1);
  assert(tileHit(440, 145) == -1 && tileHit(170, 292) == -1 && tileHit(120, 134) == -1);
  assert(tileHit(129, 449) == -1 && tileHit(1234, 405) == -1);
  home();
  assert(page.rows.size() == 6);
  for (int i = 0; i < 6; i++) {
    assert(tileHit(tileX + i % 3 * pitchX + tileW / 2, tileY + i / 3 * pitchY + tileH / 2) == i);
    page.at = i;
    updateInput(HidNpadButton_AnyDown, false, 0, 0, touch);
    assert(page.at == (i + 3) % 6);
    updateInput(HidNpadButton_AnyUp, false, 0, 0, touch);
    assert(page.at == i);
    updateInput(HidNpadButton_AnyRight, false, 0, 0, touch);
    assert(page.at == (i / 3) * 3 + (i + 1) % 3);
    updateInput(HidNpadButton_AnyLeft, false, 0, 0, touch);
    assert(page.at == i);
    assert(labelWidth(page.rows[i].name, 1) <= 268);
    assert(labelWidth(page.rows[i].sub, 0) <= 332);
    page.at = i;
    draw();
  }
  input(0, true, false);
  assert(page.title == "Maintenance");
  input(0, false, true);
  assert(page.at == 5 && page.screen == Screen::Dashboard);
  enqueue("Cancel test", [] { need(false, "Should not run"); });
  jobs.front()->pause = true;
  draw();
  assert(jobs.front()->pause);
  jobs.front()->cancel = true;
  while (active())
    pump();
  assert(note.find("Cancelled") != string::npos && !active());
  puts("PASS six tile labels, hit areas, focus and cancelled task");
  for (int i = 0; i < 4; ++i)
    assert(tabHit(railX[i], 53) == (i ? i + 1 : 0));
  assert(tabHit(200, 53) == -1 && tabHit(915, 135) == -1);
  selectTab(4);
  assert(!done);
  for (int i = 0; i < 4; i++) {
    if (i == 1)
      continue;
    selectTab(i);
    assert(nextArgs == "sdmc:/iz2s/iz2s.nro --iz-tab=" + std::to_string(i));
    done = false;
  }
  printf("PASS %dx%d native surface, touch tab targets and destinations\n", W, H);
  input(0, false, true);
  assert(done && nextApp == "sdmc:/iz2s/iz2s.nro");
  done = false;
  puts("PASS Tools hit testing and return request");
  done = false;
  auto pressHint = [&](uint64_t button) {
    draw();
    int x = -1;
    for (int i = 0; i < zoneCount; i++) {
      auto &z = zones[i];
      assert(z.left >= 0 && z.right <= 1280 && z.left < z.right);
      if (i)
        assert(z.left >= zones[i - 1].right);
      if (z.button == button)
        x = (z.left + z.right) / 2;
    }
    assert(x >= 0);
    updateInput(0, true, x, 676, touch);
    updateInput(0, true, x, 676, touch);
    updateInput(0, false, 0, 0, touch);
  };
  home();
  page.at = 0;
  pressHint(HidNpadButton_A);
  assert(page.screen == Screen::Files);
  int origin = side;
  pressHint(HidNpadButton_AnyRight);
  assert(side != origin);
  pressHint(HidNpadButton_AnyLeft);
  assert(side == origin);
  pressHint(HidNpadButton_Plus);
  assert(page.screen == Screen::Other);
  if (auto out = getenv("IZ_MORE")) {
    draw();
    std::ofstream(out, std::ios::binary).write((const char *)pixels.data(), W * H * 4);
  }
  pressHint(HidNpadButton_B);
  assert(page.screen == Screen::Files);
  show("Test", "");
  for (int i = 0; i < 8; i++)
    row("Test", "", [] {});
  pressHint(HidNpadButton_L);
  assert(page.at == 6);
  pressHint(HidNpadButton_R);
  assert(page.at == 0);
  pressHint(HidNpadButton_B);
  assert(page.screen == Screen::Dashboard);
  photos.assign(5, sd + "/Album/screen.jpg");
  albumList();
  pressHint(HidNpadButton_A);
  assert(viewer);
  pressHint(HidNpadButton_AnyLeft);
  assert(photoIndex == 4);
  pressHint(HidNpadButton_AnyRight);
  assert(photoIndex == 0);
  pressHint(HidNpadButton_B);
  assert(!viewer);
  pressHint(HidNpadButton_B);
  assert(page.screen == Screen::Dashboard);
  pressHint(HidNpadButton_L);
  assert(done && nextArgs.find("--iz-tab=3") != string::npos);
  done = false;
  puts("PASS footer touch, page wrap, paired arrows and held input");
  enqueue("Web Manager", [] {});
  sharing = jobs.front();
  shareDetails = "test";
  home();
  web();
  assert(page.screen == Screen::Sharing);
  pressHint(HidNpadButton_B);
  assert(jobs.front()->cancel);
  while (active())
    pump();
  puts("PASS reopen and stop the original sharing job");
  files();
  paneInput(0, true, 1154, 123);
  assert(page.screen == Screen::Tasks);
  input(0, false, true);
  assert(page.screen == Screen::Files);
  shares();
  assert(page.rows.front().name == "Web Manager");
  input(0, true, false);
  input(0, false, true);
  assert(page.title == "Network");
  assert(rejects([] { webPath("IZ2S/GAME-SAVES/hidden"); }));
  puts("PASS Files > Transfers and Network > Web Manager");
  assert(!mkdir("izsave:", 0700) && !mkdir("izsave:/slot", 0700));
  auto path = string("izsave:/slot/save.dat");
  auto value = [&] {
    std::ifstream f(path);
    string v;
    f >> v;
    return v;
  };
  std::ofstream(path) << "first";
  std::ofstream("izsave:/empty.bin");
  GameSave::Game game{10, 20, 30, "Lunar Peaks", "Alex", "1.0"};
  auto firstBackup = GameSave::backup(game);
  assert(GameSave::verify(game, firstBackup).size() == 3);
  auto other = game;
  other.user0++;
  assert(rejects([&] { GameSave::restore(other, firstBackup); }));
  make(other.root());
  copyTree(firstBackup, other.root() + "/other");
  assert(rejects([&] { GameSave::verify(other, other.root() + "/other"); }));
  std::ofstream(path) << "updated";
  const auto oldFile = firstBackup + "/data/slot/save.dat";
  std::ofstream(oldFile) << "bad!!";
  assert(rejects([&] { GameSave::restore(game, firstBackup); }) && value() == "updated");
  std::ofstream(oldFile) << "first";
  externalWrite = true;
  assert(rejects([&] { GameSave::backup(game); }) &&
         rejects([&] { GameSave::restore(game, firstBackup); }));
  externalWrite = false;
  assert(!symlink("/not-a-save", "izsave:/link"));
  assert(rejects([&] { GameSave::backup(game); }));
  unlink("izsave:/link");
  std::ofstream("izsave:/new-slot") << "keep";
  assert(rejects([&] { GameSave::restore(game, firstBackup); }) && value() == "updated");
  auto delta = GameSave::review(game, firstBackup);
  assert(delta.remove.size() == 1 && delta.change.size() == 1);
  std::ofstream("izsave:/new-slot") << "changed";
  assert(rejects([&] { GameSave::restore(game, firstBackup, &delta); }) && value() == "updated" &&
         exists("izsave:/new-slot"));
  delta = GameSave::review(game, firstBackup);
  GameSave::restore(game, firstBackup, &delta);
  assert(value() == "first" && !exists("izsave:/new-slot"));
  auto prior = GameSave::copies(game).front();
  auto undo = GameSave::review(game, prior);
  assert(undo.add.size() == 1);
  GameSave::restore(game, prior, &undo);
  assert(value() == "updated" && exists("izsave:/new-slot"));
  unlink("izsave:/new-slot");
  GameSave::restore(game, firstBackup);
  assert(value() == "first");
  string safety = GameSave::copies(game).front();
  assert(!safety.empty());
  GameSave::restore(game, safety);
  assert(value() == "updated");
  auto games = std::make_shared<vector<GameSave::Game>>(1, game);
  auto preview = [](const char *key) {
    if (auto out = getenv(key)) {
      draw();
      std::ofstream(out, std::ios::binary).write((const char *)pixels.data(), W * H * 4);
    }
  };
  auto key = [](uint64_t k) {
    bool finger = false;
    updateInput(k, false, 0, 0, finger);
  };
  using namespace GameSave;
  index(*games);
  library(games);
  key(1);
  preview("IZ_DETAIL");
  input(2, true, false);
  preview("IZ_ACTIONS");
  key(1);
  while (active())
    pump();
  preview("IZ_RESTORE");
  assert(page.title == "Review changes" && page.rows.front().name == "Cancel");
  key(1);
  assert(!active() && value() == "updated" && page.rows.front().name == "Restore this copy");
  key(2);
  page.at = 0;
  key(1);
  while (active())
    pump();
  assert(page.title == "Backups" && note.find("verified") != string::npos);
  writeName(firstBackup, "Before the race");
  assert(snapshotName(firstBackup) == "Before the race");
  auto zip = exportSave(game, firstBackup, false);
  auto copy = importSave(game, zip, false);
  assert(snapshotName(copy) == "Before the race");
  assert(verify(game, copy).size() == 3);
  assert(rejects([&] { importSave(other, zip, false); }));
  assert(rejects([&] { importSave(game, sd + "/bad.zip", true); }));
  assert(!exists(sd + "/escaped"));
  auto raw = exportSave(game, firstBackup, true);
  auto fromRaw = importSave(game, raw, true);
  assert(verify(game, fromRaw).size() == 3);
  std::ofstream(raw + "/.nx_save_meta.bin") << "invalid";
  assert(rejects([&] { importSave(game, raw, true); }));
  assert(!unlink((raw + "/.nx_save_meta.bin").c_str()));
  auto player = importSave(other, firstBackup, false, &game);
  assert(verify(other, player).size() == 3 && value() == "updated");
  auto mismatch = game;
  mismatch.title = 100;
  auto jksvZip = importSave(game, sd + "/JKSV-test.zip", true);
  assert(verify(game, jksvZip).size() == 3 && !exists(jksvZip + "/data/.nx_save_meta.bin"));
  assert(value() == "updated");
  assert(rejects([&] { importSave(mismatch, sd + "/JKSV-test.zip", true); }));
  puts("PASS JKSV ZIP metadata, identity check and import-only staging");
  assert(rejects([&] { importSave(mismatch, firstBackup, false, &game); }));
  puts("PASS PC ZIP roundtrip, JKSV folder exchange, invalid metadata, ZIP path traversal and separate "
       "profile import");
  vector<unsigned char> original(32 * 768, 0), packed(original.size() + 256), out(original.size());
  original[800] = 45;
  z_stream z{};
  assert(deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
  z.avail_in = original.size();
  z.next_in = original.data();
  z.avail_out = packed.size();
  z.next_out = packed.data();
  assert(deflate(&z, Z_FINISH) == Z_STREAM_END);
  auto bytes = z.total_out;
  deflateEnd(&z);
  assert(unpackLabels(packed.data(), bytes, out.data(), out.size()) && original == out);
  assert(!unpackLabels(packed.data(), bytes - 1, out.data(), out.size()));
  assert(!unpackLabels(packed.data(), bytes + 1, out.data(), out.size()));
  puts("PASS packed game names, truncated and trailing data");
  auto demo = std::make_shared<vector<Game>>();
  for (auto name : {"Alpine Run", "Coral Reef", "Drift Legends", "Lunar Peaks", "Ocean Trail",
                    "Star Circus", "Twilight Cove"}) {
    auto n = demo->size();
    Game g{0x0100000000000000ULL + (n + 1) * 4096, 0, n % 2 + 1, name, n % 2 ? "Sasha" : "Alex", "1.2.0"};
    g.copies = n % 3;
    if (!n) {
      std::ifstream f("sdmc:/Album/screen.jpg", std::ios::binary);
      g.art = std::make_shared<vector<unsigned char>>(std::istreambuf_iterator<char>(f),
                                                      std::istreambuf_iterator<char>());
    }
    demo->push_back(g);
  }
  library(demo);
  draw();
  auto actual = pixels[px(250) * W + px(100)];
  assert(abs(int(actual & 255) - 30) < 5 && abs(int((actual >> 8) & 255) - 80) < 5);
  demo->at(0).art.reset();
  preview("IZ_SAVES");
  key(HidNpadButton_AnyDown);
  assert(page.at == 2);
  key(HidNpadButton_AnyRight);
  assert(page.at == 3);
  key(HidNpadButton_R);
  assert(page.at == 6);
  key(HidNpadButton_AnyDown);
  assert(page.at == 0);
  key(HidNpadButton_X);
  assert(page.rows.size() == 3);
  input(1, true, false);
  assert(page.rows.size() == 4);
  key(HidNpadButton_Plus);
  assert(page.rows.front().name == "Pin game");
  key(2);
  bool tapGrid = false;
  updateInput(0, true, 700, 229, tapGrid);
  assert(page.title == "Backups");
  key(2);
  assert(page.at == 1);
  key(2);
  assert(page.screen == Screen::Dashboard);
  puts("PASS game grid navigation, player filter, touch, options and focus restore");
  puts("PASS save snapshots, separate profiles, CRC corruption, busy storage, links, slot mismatch, "
       "restore, safety copy, cancel and background backup");
}
