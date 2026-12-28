#pragma once
extern "C" {
bool meta(const char *, char *);
bool receipt(const char *, char *);
unsigned previous(const char *, char *);
bool rollback(const char *, int, const char *, const char *);
bool iz_nro_header(const uint8_t *, size_t, uint64_t);
}
static const string cheese = sd + "/switch/iz2s-cheese/iz2s-cheese.nro";
struct Installed {
  string name, path, version, remote;
};
static vector<Installed> installed;
static void updates();
static void runCheese() { launch(cheese); }
static void updateInfo(Installed a) {
  char old[16] = {};
  unsigned action = previous(a.path.c_str(), old);
  show(a.name,
       "Installed   " + a.version + "     ·     Cached in Cheese   " +
           (a.remote.empty() ? "unknown" : a.remote),
       updates);
  if (action == 1)
    row("Back up this version", a.version + "   ·   Before updating", [a] {
      home();
      ensureWrite();
      enqueue(a.name,
              [a] { need(rollback(a.path.c_str(), 1, a.version.c_str(), ""), "Could not back up app"); });
    });
  if (action == 2)
    row("Restore previous NRO", old, [a, v = string(old)] {
      confirm(
          "Restore " + a.name + "?", v,
          [a, v] {
            home();
            ensureWrite();
            enqueue(a.name, [a, v] {
              need(rollback(a.path.c_str(), 2, a.version.c_str(), v.c_str()), "Could not restore app");
            });
          },
          updates);
    });
  if (exists(cheese))
    row("Open Cheese", "Refresh catalog and manage updates", runCheese);
}
static void updateList() {
  show("Updates", "Installed and cached versions   ·   Open Cheese to check for new releases");
  if (exists(cheese))
    row("Open Cheese", "Refresh and install updates", runCheese);
  else
    row("Cheese is missing", "Install Cheese to manage updates", home);
  for (auto a : installed)
    row(a.name,
        a.version + (a.remote.empty()        ? "    ·    No cached version"
                     : a.version == a.remote ? "    ·    Matches cache"
                                             : "    →    " + a.remote),
        [a] { updateInfo(a); });
}
static void updates() {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  show("Checking apps", "Reading local Cheese receipts");
  page.screen = Screen::Loading;
  auto result = std::make_shared<vector<Installed>>();
  enqueue(
      "Read Cheese catalog",
      [result] {
        for (auto p : list(sd + "/switch")) {
          progress(0);
          auto name = leaf(p);
          auto path = p + "/" + name + ".nro";
          if (!safe(path) || !exists(path))
            continue;
          char version[16] = {}, remote[24] = {};
          if (meta(path.c_str(), version) && receipt(path.c_str(), remote))
            result->push_back({name, path, version, remote});
        }
        std::stable_partition(result->begin(), result->end(),
                              [](auto &a) { return !a.remote.empty() && a.version != a.remote; });
      },
      [result] {
        installed = std::move(*result);
        if (page.title == "Checking apps")
          updateList();
      });
}
