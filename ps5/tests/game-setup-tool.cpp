// game-setup-tool <import folder> <drive folder> <out> <menus.patch> <mods> [stop after n MB]: the first start's installation, without a screen.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "game_setup.h"

int main(int count, char** a) {
  using namespace ghwor::game_setup;
  if (count < 6) return 2;
  const uint64_t limit = count > 6 ? uint64_t(std::atoll(a[6])) << 20 : ~uint64_t(0);
  const Places places{a[3], a[1], a[4], a[5], {a[2], "/no/such/drive"}};
  std::printf("needed %d\n", Needed(places));
  Start(places, [](const std::string& s) { std::printf("%s\n", s.c_str()); });
  for (int i = 0; i < 200; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const Status s = Get();
    bool looking = s.images.empty();
    for (const Image& m : s.images) looking |= m.kind == Kind::kLooking;
    if (!looking) break;
  }
  for (const Image& m : Get().images) std::printf("%s usb %d kind %d\n", m.path.filename().c_str(), m.usb, int(m.kind));
  if (Get().state != Status::State::kInstalling && Get().state != Status::State::kDone && !Install()) return std::printf("no good image\n"), Stop(), 3;
  std::printf("a second install: %d\n", Install());
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const Status s = Get();
    if (s.state != Status::State::kInstalling || (!s.menus && s.done > limit)) {
      std::printf("state %d, %llu of %llu, %d s %s\n", int(s.state), (unsigned long long)s.done, (unsigned long long)s.total, s.seconds, s.error.c_str());
      break;
    }
  }
  Stop();
  std::printf("needed %d\n", Needed(places));
}
