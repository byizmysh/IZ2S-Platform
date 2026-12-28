#define IZ_EMBEDDED
#include "main.cpp"
#include <cassert>
int main() {
  mkdir("sdmc:", 0700);
  make(base + "/tools");
  assert(!iz_tools_open(0, false));
  std::ofstream(base + "/tools/tools.ui") << "invalid";
  assert(!iz_tools_open(0, false) && pixels.empty());
  unlink((base + "/tools/tools.ui").c_str());
  assert(rename("tools.ui", (base + "/tools/tools.ui").c_str()) == 0);
  vector<uint8_t> frame(rgbBytes + 4, 0xbb);
  auto render = [&](uint64_t k = 0, bool touch = false, int x = 0, int y = 0) {
    iz_tools_poll(); // The shared launcher loop polls before routing input.
    return iz_tools_frame(k, touch, x, y, frame.data(), rgbBytes);
  };
  assert(iz_tools_open(0, false));
  assert(render() == -1 && render() == -2 && frame[rgbBytes] == 0xbb);
  for (unsigned i = 0; i < 1920 * 1080; i += 997) {
    unsigned sx = (i % 1920) * (W / 1920), sy = (i / 1920) * (H / 1080);
    constexpr unsigned step = W / 1920;
    for (int j = 0; j < 4; j++) {
      unsigned sum = 0;
      for (unsigned y = sy; y < sy + step; y++)
        for (unsigned x = sx; x < sx + step; x++)
          sum += (pixels[y * W + x] >> (j * 8)) & 255;
      assert(frame[i * 4 + j] == (sum + step * step / 2) / (step * step));
    }
  }
  std::atomic<bool> started = false, finish = false;
  enqueue("background", [&] {
    started = true;
    while (!finish) {
      progress(1);
      std::this_thread::yield();
    }
  });
  render();
  for (int i = 0; i < 2000 && !started; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  assert(started);
  assert(iz_tools_busy());
  assert(render(HidNpadButton_L) < 0);
  assert(render() == 3);
  iz_tools_close();
  assert(iz_tools_busy() && pixels.empty() && alpha.empty());
  assert(iz_tools_open(HidNpadButton_R, false));
  assert(render(HidNpadButton_R) == -1);
  // An active queue refreshes the progress field every 300 ms.
  // Wait for that deadline instead of assuming a fast host render.
  std::this_thread::sleep_for(std::chrono::milliseconds(320));
  assert(render() == -1 && iz_tools_busy() && frame[rgbBytes] == 0xbb);
  assert(render(0, true, railX[1], 55) == 2);
  iz_tools_close();
  finish = true;
  while (iz_tools_busy())
    iz_tools_poll();
  assert(history.front().find("Done") != string::npos);
  for (int i = 0; i < 3; i++) {
    assert(iz_tools_open(0, false));
    assert(render(0, true, railX[i], 55) == (i ? i + 1 : 0));
    iz_tools_close();
  }
  assert(iz_tools_open(0, false));
  assert(render() == -1 && iz_tools_layer() == 1);
  render(64);
  render(64 | 32);
  assert(render() < 0);
  render(0, true, 440, 145);
  render();
  assert(iz_tools_layer() == 1);
  assert(render(0, true, 80, 675) == -1 && iz_tools_layer() == 2);
  render();
  assert(render(2) == -1 && iz_tools_layer() == 1);
  render();
  assert(render(0, true, 1105, 380) == -1 && page.title == "Maintenance");
  render();
  assert(render(2) == -1 && page.at == 5);
  render();
  assert(render(1) == -1 && iz_tools_layer() == 2);
  render();
  assert(render(0, true, railX[2], 55) == 3);
  iz_tools_close();
  assert(iz_tools_open(0, false));
  iz_tools_io(true);
  assert(!launch(cheese) && !done);
  iz_tools_io(false);
  assert(launch(cheese) && render() == 4);
  iz_tools_close();
  assert(!done && nextApp.empty() && nextArgs.empty());
  assert(iz_tools_open(0, false));
  enqueue("Web Manager", [] {
    while (true)
      progress(0);
  });
  sharing = jobs.front();
  showSharing();
  render();
  assert(render(0, true, railX[1], 55) == 2);
  iz_tools_close();
  assert(jobs.front()->cancel);
  for (int i = 0; iz_tools_busy() && i < 2000; ++i) {
    iz_tools_poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  assert(!iz_tools_busy() && sharing.expired());
  assert(iz_tools_open(0, false) && launch(cheese) && render() == 4);
  iz_tools_close();
  assert(iz_tools_open(0, false));
  puts("PASS Tools tab exit stops sharing and frees NRO launch, active transfers block Cheese");
  enqueue("stop", [] {
    while (true)
      progress(1);
  });
  render();
  iz_tools_shutdown();
  assert(!iz_tools_busy());
  printf("PASS %dx%d -> 1920x1080 pixel samples and progress refresh\n", W, H);
  puts("PASS embedded tab: bounded RGBA, no idle redraw, lazy load, missing/corrupt UI, active job across "
       "tabs, cancellation and join");
}
