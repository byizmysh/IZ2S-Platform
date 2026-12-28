#pragma once
#include <sys/statvfs.h>
struct Usage {
  uint64_t groups[6]{}, files = 0, used = 0, freebytes = 0;
  vector<std::pair<uint64_t, string>> top;
};
static std::shared_ptr<Usage> usage;
static void analyze();
static void largest() {
  show("Largest files", "Select an item to reveal its folder", analyze);
  for (auto &[n, p] : usage->top)
    row(leaf(p), sizeText(n) + "    " + parent(p), [p = p] {
      if (active())
        return;
      reveal(p);
    });
}
static void analyze() {
  if (active()) {
    status("Finish tasks in Files > Transfers");
    return;
  }
  if (usage) {
    show("Storage",
         sizeText(usage->freebytes) + " free    ·    " + std::to_string(usage->files) + " files scanned");
    row("Largest files", "Top 30   ·   Open containing folder", largest);
    const char *labels[] = {"Games", "Apps", "Gallery", "Downloads", "IZ2S", "Other"};
    for (unsigned i = 0; i < 6; i++)
      row(labels[i],
          sizeText(usage->groups[i]) + "    ·    " +
              std::to_string(int(100. * usage->groups[i] / std::max<uint64_t>(1, usage->used))) + "%",
          largest);
    row("Refresh", "Rescan the card", [] {
      usage.reset();
      analyze();
    });
    return;
  }
  show("Scanning SD", "B to continue in Tools   ·   Cancel in Files > Transfers");
  page.screen = Screen::Loading;
  auto next = std::make_shared<Usage>();
  enqueue(
      "Storage",
      [next] {
        struct statvfs info{};
        if (!statvfs("sdmc:/", &info))
          next->freebytes = uint64_t(info.f_bavail) * info.f_frsize;
        walk(sd, [&](const string &p, uint64_t n) {
          auto first = lower(p.substr(6, p.find('/', 6) - 6));
          unsigned cat =
              first == "games"                                                                         ? 0
              : first == "switch"                                                                      ? 1
              : inside(lower(p), "sdmc:/nintendo/album") || first == "album" || first == "screenshots" ? 2
              : first == "downloads"                                                                   ? 3
              : first == "iz2s"                                                                        ? 4
                                                                                                       : 5;
          next->groups[cat] += n;
          next->used += n;
          next->files++;
          if (next->top.size() < 30 || n > next->top.back().first) {
            next->top.emplace_back(n, p);
            std::sort(next->top.rbegin(), next->top.rend());
            if (next->top.size() > 30)
              next->top.pop_back();
          }
        });
      },
      [next] {
        usage = next;
        if (page.title == "Scanning SD")
          analyze();
      });
}
