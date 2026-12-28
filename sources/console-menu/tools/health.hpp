#pragma once
static bool validNro(const string &p) {
  std::array<uint8_t, 4096> b{};
  File f(fopen(p.c_str(), "rb"), fclose);
  return f && iz_nro_header(b.data(), fread(b.data(), 1, b.size(), f.get()), length(p));
}
static void diagnostics();
static void reportNro(string p) {
  show(leaf(p), p, diagnostics);
  if (ends(p, ".nro.iztrash") && validNro(p)) {
    string orig = p.substr(0, p.size() - 8);
    if (!exists(orig) && lower(orig).find("kaihen") == string::npos &&
        lower(orig).find("iz2s-startup") == string::npos)
      row("Restore archived application", "Restore the original file name", [p, orig] {
        confirm(
            "Restore application?", orig,
            [p, orig] {
              ensureWrite();
              need(validNro(p), "Invalid header");
              renameNew(p, orig);
              diagnostics();
            },
            diagnostics);
      });
  } else if (!validNro(p)) {
    row("Invalid NRO header", "Replace the file from its original source", diagnostics);
    if (exists(cheese) && p != cheese)
      row("Open Cheese", "Check the app catalog", runCheese);
  } else {
    char ver[16] = {}, remote[24] = {};
    meta(p.c_str(), ver);
    receipt(p.c_str(), remote);
    row("Header valid", sizeText(length(p)) + "   ·   " + ver, diagnostics);
    if (*ver)
      row("Versions and recovery", "View available NRO snapshots",
          [=] { updateInfo({leaf(p), p, ver, remote}); });
  }
  row("Show folder", parent(p), [p] { reveal(p); });
}
static void inspect() {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  show("Checking files", "Scanning SD:/switch for unreadable or archived applications");
  page.screen = Screen::Loading;
  auto found = std::make_shared<vector<std::pair<string, string>>>();
  enqueue(
      "App diagnostics",
      [found] {
        walk(sd + "/switch", [&](const string &p, uint64_t) {
          if (!ends(p, ".nro") && !ends(p, ".nro.iztrash"))
            return;
          if (found->size() < 4096)
            found->emplace_back(!validNro(p)          ? "1   Invalid NRO"
                                : ends(p, ".iztrash") ? "2   Archived"
                                                      : "3   Header valid",
                                p);
        });
        std::sort(found->begin(), found->end());
      },
      [found] {
        if (page.title != "Checking files")
          return;
        show("Applications", "NRO structure and size only   ·   No applications started", diagnostics);
        for (const auto &[kind, p] : *found)
          row(leaf(p), kind.substr(4), [path = p] { reportNro(path); });
      });
}
static void diagnostics() {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  show("Diagnostics", "Check installed files or review the latest connection attempt");
  row("Check applications", "Find invalid and archived NRO files", inspect);
  row("Rebuild library", "Refresh names and versions at next launch", [] {
    confirm(
        "Rebuild library?", "Keep a copy of the previous index",
        [] {
          ensureWrite();
          string p = base + "/cache/catalog-v1.bin";
          if (exists(p))
            renameNew(p, p + "." + uniqueId() + ".old");
          diagnostics();
          status("Index will rebuild when IZ2S opens");
        },
        diagnostics);
  });
  row("Connection history", "Last recorded status for FTP and MTP", [] {
    show("Connection history", "Recorded values are not a live connection test", diagnostics);
    for (auto s : {"/ftp-status.txt", "/mtp-status.txt"}) {
      std::ifstream file(base + s);
      string value;
      if (!std::getline(file, value)) {
        row(s, "No record yet", diagnostics);
        continue;
      }
      auto cut = value.find(" result=");
      row(s, value.substr(0, cut), diagnostics);
      if (cut != string::npos)
        row("Result", value.substr(cut + 1), diagnostics);
    }
  });
  row("Launcher files", "Check required files on SD", [] {
    show("Launcher files", "Presence and file size only", diagnostics);
    for (auto file : {"/iz2s.nro", "/tools/tools.ui", "/assets/app.iza", "/assets/app.romfs"}) {
      auto size = length(base + file);
      row(file, size ? sizeText(size) : "Missing or empty", diagnostics);
    }
  });
}
