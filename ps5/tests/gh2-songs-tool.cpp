// gh2-songs-tool <disc image> <out> [cancel after so many songs]: a Guitar Hero II disc's songs as the console makes them.
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "gh2_songs.h"

int main(int count, char** a) {
  if (count < 3 || count > 4) return 2;
  const int stop = count == 4 ? std::atoi(a[3]) : -1;
  std::atomic<bool> cancel{false};
  const auto begin = std::chrono::steady_clock::now();
  try {
    const auto disc = launcher::DiscSource(a[1]);
    const gh2_songs::Result r = gh2_songs::Convert(*disc, a[2], [&](int done, int) { cancel = done == stop; }, cancel);
    for (const std::string& s : r.left_out) std::printf("left out: %s\n", s.c_str());
    std::printf("%d folders in %.0f s\n", r.folders, std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count());
    return r.left_out.empty() ? 0 : 1;
  } catch (const std::exception& e) {
    std::printf("stopped: %s\n", e.what());
    return 1;
  }
}
