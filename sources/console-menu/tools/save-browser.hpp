#pragma once
using Catalog = std::shared_ptr<vector<Game>>;
struct Browse {
  Catalog games;
  int profile = -1, focus = 0;
  string find;
  bool recent = false;
};
using Browser = std::shared_ptr<Browse>;
struct View {
  Browser browser;
  int game = -1;
  vector<int> visible;
  Action profile, find, options;
};
static vector<string> copies(const Game &g, bool archived = false) {
  vector<string> out;
  for (auto &dir : list(g.root() + (archived ? "/archive" : "")))
    if (safe(dir + "/manifest.tsv") && length(dir + "/manifest.tsv"))
      out.push_back(dir);
  auto stamp = [](const string &p) {
    string id = leaf(p);
    char *end = nullptr;
    auto epoch = strtoull(id.c_str(), &end, 10);
    auto serial = *end == '-' ? strtoull(end + 1, nullptr, 10) : 0ULL;
    return std::make_pair(epoch, serial);
  };
  std::sort(out.begin(), out.end(), [&](const auto &a, const auto &b) { return stamp(a) > stamp(b); });
  return out;
}
static void index(vector<Game> &games) {
  for (auto &g : games) {
    progress(0);
    g.copies = copies(g).size();
    g.pinned = exists(g.root() + "/pinned");
    auto name = readText(g.root() + "/title.txt");
    if (!name.empty())
      g.name = name;
  }
}
static bool same(const Game &a, const Game &b) { return a.user0 == b.user0 && a.user1 == b.user1; }
static void grid(Browser b);
static void details(Browser b, int i, int focus = 0);
static void actions(Browser b, int i, string path, int focus);
static void showList(Browser b, int i, string title, string detail, Action back) {
  show(title, detail, back);
  page.screen = Screen::SaveList;
  page.saves = std::make_shared<View>();
  page.saves->browser = b;
  page.saves->game = i;
}
static void job(string task, string description, Action run, Action finished) {
  ensureWrite();
  show(task, description, home);
  page.screen = Screen::Loading;
  enqueue(task, run, [=] {
    if (page.screen == Screen::Loading && page.title == task) {
      finished();
      if (note.empty())
        status(task + "   ·   Done");
    }
  });
}
static void profiles(Browser b) {
  show("Choose a profile", "Show only this player's game saves", [=] { grid(b); });
  row("All profiles", "Show every player", [=] {
    b->profile = -1;
    b->find.clear();
    grid(b);
  });
  std::set<string> ids;
  for (int i = 0; i < (int)b->games->size(); i++) {
    auto &g = b->games->at(i);
    if (!ids.insert(g.key().substr(17)).second)
      continue;
    int count =
        std::count_if(b->games->begin(), b->games->end(), [&](const Game &t) { return same(t, g); });
    row(g.account(), std::to_string(count) + (count == 1 ? " game" : " games"), [=] {
      b->profile = i;
      b->find.clear();
      grid(b);
    });
  }
}
static void options(Browser b, vector<int> visible) {
  Action back = [=] { grid(b); };
  show("Game Saves", "Manage the games shown in this view", back);
  if (!visible.empty()) {
    int i = b->focus;
    auto g = b->games->at(i);
    row(g.pinned ? "Unpin game" : "Pin game", g.label(), [=] {
      ensureWrite();
      auto p = g.root() + "/pinned";
      if (g.pinned)
        need(!unlink(p.c_str()), "Cannot unpin");
      else {
        make(g.root());
        writeLine(p, "1");
      }
      b->games->at(i).pinned = !g.pinned;
      grid(b);
    });
    row("Edit game name", g.label(), [=] {
      ensureWrite();
      auto label = ask("Game name", g.label());
      if (label.empty())
        return;
      need(displayName(label) == label && label.size() <= 180, "Choose a shorter name");
      make(g.root());
      auto p = g.root() + "/title.txt";
      auto temp = g.root() + "/title-" + uniqueId();
      writeLine(temp, label);
      if (rename(temp.c_str(), p.c_str())) {
        unlink(temp.c_str());
        throw std::runtime_error("Cannot change title");
      }
      b->games->at(i).name = label;
      b->find.clear();
      grid(b);
    });
    string what = std::to_string(visible.size()) + " visible saves";
    row("Back up all shown", what, [=] {
      confirm(
          "Back up " + what + "?", "Keep existing copies and add one for each save",
          [=] {
            auto total = std::make_shared<int>(0);
            job(
                "Batch backup", what,
                [=] {
                  for (int n : visible) {
                    progress(0);
                    try {
                      backup(b->games->at(n));
                      ++*total;
                    } catch (const std::exception &) {
                      progress(0);
                      if (visible.size() == 1)
                        throw;
                    }
                  }
                  index(*b->games);
                },
                [=] {
                  grid(b);
                  status("Backed up " + std::to_string(*total) + " of " + std::to_string(visible.size()) +
                         " saves");
                });
          },
          back);
    });
  }
  row(b->recent ? "Sort by game name" : "Show unsaved games first", "Pinned games stay at the top", [=] {
    b->recent = !b->recent;
    grid(b);
  });
  row("Transfer to a computer", "USB or FTP   ·   SD:/SaveTransfer", [=] {
    show("Transfer saves", "L3 > Connection   ·   Use USB (MTP) or FTP after copying", back);
    row("1   Choose a game", "Open a backup > Copy to PC", [=] { grid(b); });
    row("2   Copy the ZIP to your PC", "SD:/SaveTransfer", [=] {
      ensureWrite();
      make(exchange);
      files();
      goFolder(exchange);
    });
    row("3   Bring a ZIP back", "Put it in the same folder", [=] { grid(b); });
    row("4   Choose the game and player", "Import > From PC, then Restore", [=] { grid(b); });
  });
  row("Refresh games", "Read installed titles and profiles again", gameSaves);
}
static void grid(Browser b) {
  show("Game Saves", "", home);
  page.screen = Screen::SaveGrid;
  page.saves = std::make_shared<View>();
  auto &v = *page.saves;
  v.browser = b;
  auto &games = *b->games;
  for (int i = 0; i < (int)games.size(); i++) {
    auto &g = games[i];
    if (b->profile >= 0 && !same(g, games[b->profile]))
      continue;
    if (!b->find.empty() &&
        lower(g.label() + " " + g.english + " " + g.user + " " + g.key()).find(lower(b->find)) ==
            string::npos)
      continue;
    v.visible.push_back(i);
  }
  std::stable_sort(v.visible.begin(), v.visible.end(), [&](int a, int c) {
    auto &l = games[a];
    auto &r = games[c];
    if (l.pinned != r.pinned)
      return l.pinned;
    if (b->recent && (!l.copies != !r.copies))
      return !l.copies;
    return lower(l.label()) < lower(r.label());
  });
  for (int n : v.visible) {
    if (n == b->focus)
      page.at = page.rows.size();
    row(games[n].label(), games[n].account(), [=] {
      b->focus = n;
      details(b, n);
    });
  }
  if (!v.visible.empty())
    b->focus = v.visible[page.at];
  v.profile = [=] { profiles(b); };
  v.find = [=] {
    if (b->find.empty())
      b->find = ask("Find a game or player");
    else
      b->find.clear();
    grid(b);
  };
  v.options = [b, visible = v.visible] { options(b, visible); };
}
static void library(const Catalog &games, int focus = 0) {
  auto b = std::make_shared<Browse>();
  b->games = games;
  b->focus = focus;
  grid(b);
}
static void importList(Browser b, int i, bool raw, string browsing = {}) {
  auto g = b->games->at(i);
  string root = raw ? jksv : exchange;
  if (browsing.empty())
    browsing = root;
  Action back = [=] { details(b, i, 1); };
  if (browsing != root)
    back = [=] { importList(b, i, raw, root); };
  showList(b, i, raw ? "Import from JKSV" : "Import from PC", displayPath(browsing), back);
  if (!folder(browsing)) {
    row("Create transfer folder", displayPath(browsing), [=] {
      ensureWrite();
      make(browsing);
      importList(b, i, raw, browsing);
    });
    return;
  }
  auto paths = list(browsing);
  if (raw && browsing == root) {
    auto best = [&](const string &p) {
      return lower(p) == lower(titleFolder(g)) || lower(leaf(p)) == lower(g.key().substr(0, 16)) ||
             lower(leaf(p)) == lower(fileLabel(g.label()));
    };
    std::stable_partition(paths.begin(), paths.end(), best);
    for (auto &p : paths)
      if (folder(p))
        row(leaf(p), best(p) ? "Matching game folder" : "Browse backups",
            [=] { importList(b, i, true, p); });
  } else {
    string id = g.key().substr(0, 16);
    std::stable_partition(paths.begin(), paths.end(),
                          [&](auto &p) { return leaf(p).find(id) != string::npos; });
    for (auto &p : paths) {
      bool dir = folder(p);
      if ((!dir && !ends(p, ".zip")) || (dir && !raw && !exists(p + "/manifest.tsv")))
        continue;
      row(leaf(p), dir ? "Folder" : "ZIP   ·   " + sizeText(length(p)), [=] {
        showList(b, i, "Import a copy?", leaf(p), [=] { importList(b, i, raw, browsing); });
        row("Cancel", "Keep current progress", back);
        row("Import to SD only", "The game save will not change", [=] {
          job(
              "Import backup", g.label(), [=] { importSave(g, p, raw); },
              [=] {
                details(b, i, 2);
                status("Imported to SD. Select the copy to restore.");
              });
        });
      });
    }
  }
  if (page.rows.empty())
    row("No copies found", raw ? "Add a JKSV folder or ZIP" : "Place ZIP in SD:/SaveTransfer", back);
}
static void archiveList(Browser b, int i) {
  auto g = b->games->at(i);
  showList(b, i, "Archived backups", "Choose a backup to return it to the list", [=] { details(b, i); });
  for (auto &p : copies(g, true))
    row(snapshotName(p), "Return to backups", [=] {
      ensureWrite();
      renameNew(p, g.root() + "/" + leaf(p));
      details(b, i);
      status("Backup returned");
    });
}
static void details(Browser b, int i, int focus) {
  auto &orig = b->games->at(i);
  auto dirs = copies(orig);
  orig.copies = dirs.size();
  auto g = orig;
  showList(b, i, "Backups",
           g.copies ? std::to_string(g.copies) + " on SD   ·   Newest first"
                    : "No backups yet   ·   Start with Back up now",
           [=] { grid(b); });
  row("Back up now", "Console → SD   ·   Keep earlier copies", [=] {
    job(
        "Back up save", g.label() + "   ·   " + g.account(), [=] { backup(g); },
        [=] {
          details(b, i, 2);
          status("Saved and verified on SD");
        });
  });
  row("Import a backup", "From PC or JKSV   ·   No overwrite", [=] {
    showList(b, i, "Import a backup", "Copy to IZ2S first. Restore separately.", [=] { details(b, i, 1); });
    row("From PC", "ZIP or folder   ·   SD:/SaveTransfer", [=] { importList(b, i, false); });
    row("From JKSV", "Folder or ZIP   ·   SD:/JKSV", [=] { importList(b, i, true); });
    row("Archived copies", "Bring a hidden backup back", [=] { archiveList(b, i); });
  });
  for (auto &dir : dirs) {
    struct stat st{};
    stat((dir + "/manifest.tsv").c_str(), &st);
    int pos = page.rows.size();
    row(snapshotName(dir), dateText(st.st_mtime), [=] { actions(b, i, dir, pos); });
  }
  page.at = std::clamp(focus, 0, int(page.rows.size()) - 1);
}
static void actions(Browser b, int i, string path, int focus) {
  auto g = b->games->at(i);
  auto name = snapshotName(path);
  Action back = [=] { details(b, i, focus); };
  Action here = [=] { actions(b, i, path, focus); };
  struct stat st{};
  stat((path + "/manifest.tsv").c_str(), &st);
  string date = dateText(st.st_mtime);
  showList(b, i, name, date + "   ·   On the SD card", back);
  row("Restore this copy", "Review changes before writing", [=] {
    auto plan = std::make_shared<Plan>();
    job(
        "Compare saves", g.label(), [=] { *plan = review(g, path); },
        [=] {
          if (plan->empty()) {
            here();
            status("Already identical. Nothing was changed.");
            return;
          }
          string summary = std::to_string(plan->change.size()) + " changed   ·   " +
                           std::to_string(plan->add.size()) + " added   ·   " +
                           std::to_string(plan->remove.size()) + " removed";
          showList(b, i, "Review changes", summary, here);
          row("Cancel", "Keep current progress", here);
          row("Continue to restore", "Save current progress first", [=] {
            showList(b, i, "Replace current progress?", name + "   ·   " + date, here);
            row("Cancel", "Keep current progress", here);
            row("Restore to " + (g.user.empty() ? g.account() : g.user), summary, [=] {
              job(
                  "Restore save", g.label() + "   ·   " + g.account(),
                  [=] { restore(g, path, plan.get()); },
                  [=] {
                    details(b, i);
                    status("Restored. Previous save kept as Before restore.");
                  });
            });
          });
          auto change = [&](string kind, const vector<string> &paths) {
            for (auto &p : paths)
              row(kind, p, [=] {
                showList(b, i, kind, "Review only. Nothing has been written.", here);
                for (size_t j = 0; j < p.size(); j += 32)
                  row(p.substr(j, 32), "", here);
              });
          };
          change("Remove from console", plan->remove);
          change("Replace", plan->change);
          change("Add", plan->add);
          status("Review the file list. The original will be backed up first.");
        });
  });
  row("Copy to PC", "Export a ZIP for FTP or USB", [=] {
    auto dst = std::make_shared<string>();
    job(
        "Export ZIP", g.label(), [=] { *dst = exportSave(g, path, false); },
        [=] {
          showList(b, i, "ZIP ready", "SD:/SaveTransfer", here);
          row("Open folder", leaf(*dst), [=] { reveal(*dst); });
          row("Connect to PC", "Open settings for USB or FTP", [] {
#ifdef IZ_EMBEDDED
            destination = 8;
#else
            status("L3 > Connection > USB or FTP");
#endif
          });
          row("Bring it back", "Return the ZIP, then choose Import", back);
        });
  });
  row("Rename backup", "Give this save a memorable name", [=] {
    string n = ask("Name this backup", name);
    if (!n.empty()) {
      writeName(path, n);
      here();
    }
  });
  row("Verify files", "Check data and player identity", [=] {
    auto result = std::make_shared<string>();
    job(
        "Verify backup", name,
        [=] {
          uint64_t bytes = 0;
          int count = 0;
          for (auto &e : verify(g, path))
            if (!e.dir) {
              bytes += e.size;
              count++;
            }
          *result = std::to_string(count) + " files   ·   " + sizeText(bytes) + "   ·   Verified";
        },
        [=] {
          here();
          status(*result);
        });
  });
  row("Copy to JKSV", "Export a folder to SD:/JKSV", [=] {
    auto dst = std::make_shared<string>();
    job(
        "Export to JKSV", name, [=] { *dst = exportSave(g, path, true); },
        [=] {
          showList(b, i, "Folder ready", displayPath(parent(*dst)), here);
          row("Open folder", leaf(*dst), [=] { reveal(*dst); });
        });
  });
  row("More options", "Files, other players and archive", [=] {
    showList(b, i, name, "Backup options", here);
    row("Show files", "Browse this backup on SD", [=] { reveal(path + "/data"); });
    for (int j = 0; j < (int)b->games->size(); j++) {
      auto target = b->games->at(j);
      if (target.title != g.title || same(g, target))
        continue;
      row("Copy to " + target.account(), "Create a backup for this player", [=] {
        showList(b, j, "Copy to another player?", "Some games bind progress to the original player", here);
        row("Cancel", "Keep everything as it is", here);
        row("Copy on SD only", "Restore separately for this player", [=] {
          job(
              "Copy backup", target.account(), [=] { importSave(target, path, false, &g); },
              [=] {
                b->profile = j;
                b->focus = j;
                b->find.clear();
                details(b, j, 2);
              });
        });
      });
    }
    row("Archive backup", "Hide from list   ·   Keep on SD", [=] {
      ensureWrite();
      make(g.root() + "/archive");
      renameNew(path, g.root() + "/archive/" + leaf(path));
      details(b, i);
      status("Archived. Import > Archived copies to undo.");
    });
  });
}
#include "save-view.hpp"
