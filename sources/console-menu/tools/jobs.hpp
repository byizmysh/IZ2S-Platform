#pragma once
#include <thread>
struct Task {
  string title;
  Action run, complete;
  string result;
  std::atomic<uint64_t> bytes{0};
  std::atomic<bool> cancel{false}, pause{false}, ended{false};
};
static std::deque<std::shared_ptr<Task>> jobs;
static std::deque<string> history;
static Task *current;
static bool working;
#ifdef __SWITCH__
static Thread worker;
#else
static std::thread worker;
#endif
static void progress(size_t n) {
  Task *task=current;
  if (!task) return;
  task->bytes += n;
  while (task->pause && !task->cancel) {
#ifdef __SWITCH__
    svcSleepThread(30000000);
#else
    std::this_thread::yield();
#endif
  }
  need(!task->cancel, "Cancelled");
}
static void perform(void *ptr) {
  auto task = (Task *)ptr;
  try {
    progress(0);
    task->run();
    task->result = "Done";
  } catch (const std::exception &e) {
    task->result = e.what();
  } catch (...) {
    task->result = "Task failed";
  }
  task->ended = true;
}
static bool active() { return !jobs.empty(); }
static void files();
static void tasks();
static void finishNotice(const string &message, bool failed) {
  if (page.screen == Screen::Tasks)
    tasks();
  else if (failed && (page.screen == Screen::Loading || page.screen == Screen::Sharing))
    home();
  status(message);
}
static void pump() {
  if (!active())
    return;
  auto j = jobs.front();
  if (!working) {
    current = j.get();
#ifdef __SWITCH__
    auto rc = threadCreate(&worker, perform, current, nullptr, 512 * 1024, 0x30, -2);
    if (R_SUCCEEDED(rc)) {
      rc = threadStart(&worker);
      if (R_FAILED(rc))
        threadClose(&worker);
    }
    if (R_FAILED(rc)) {
      current = nullptr;
      jobs.pop_front();
      finishNotice("Worker unavailable", true);
      return;
    }
#else
    worker = std::thread(perform, current);
#endif
    working = true;
  }
  if (j->ended) {
#ifdef __SWITCH__
    threadWaitForExit(&worker);
    threadClose(&worker);
#else
    worker.join();
#endif
    working = false;
    current = nullptr;
    history.push_front(j->title + "   ·   " + j->result);
    if (history.size() > 24)
      history.pop_back();
    jobs.pop_front();
    finishNotice(history.front(), j->result != "Done");
    if (j->result == "Done" && j->complete)
      j->complete();
    return;
  }
  static auto then = std::chrono::steady_clock::now();
  auto now = std::chrono::steady_clock::now();
  if (now - then > std::chrono::milliseconds(300)) {
    then = now;
    if (page.screen == Screen::Tasks) {
      int i = page.at;
      tasks();
      page.at = std::min(i, int(page.rows.size()) - 1);
    }
    dirty = true;
  }
}
static void shutdownTasks() {
  for (auto j : jobs)
    j->cancel = true;
  while (working)
    pump();
  jobs.clear();
}
static void enqueue(string name, Action run, Action complete = {}) {
  need(jobs.size() < 32, "Queue full");
  auto j = std::make_shared<Task>();
  j->title = name;
  j->run = run;
  j->complete = complete;
  jobs.push_back(j);
  status("Files > Transfers   ·   Pause or cancel");
}
static void tasks() {
  show("Transfers", "Background jobs and recent activity", files);
  page.screen = Screen::Tasks;
  if (active()) {
    auto j = jobs.front();
    row(j->pause ? "Resume" : "Pause", j->title + "    " + sizeText(j->bytes), [] {
      auto x = jobs.front();
      x->pause = !x->pause;
      tasks();
    });
    for (auto item : jobs)
      row(item->title, item->cancel ? "Stopping" : "Cancel task", [item] {
        item->cancel = true;
        tasks();
      });
  }
  for (auto s : history)
    row(s, "This session", [] {});
}
