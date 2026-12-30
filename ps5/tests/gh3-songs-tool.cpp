// gh3-songs-tool <disc image> <out> [gha]: the disc's songs as the console makes them, for a comparison with gh3_songs.py's.
#include <chrono>
#include <cstdio>

#include "gh3_songs.h"

int main(int count, char** a) {
  if (count != 3 && count != 4) return 2;
  const auto disc = launcher::DiscSource(a[1]);
  const std::atomic<bool> cancel{false};
  const auto begin = std::chrono::steady_clock::now();
  const gh3_songs::Result r = gh3_songs::Convert(count == 4 ? gh3_songs::kAerosmith : gh3_songs::kGh3, *disc, a[2], gh3_songs::DecodeXma, [](int, int) {}, cancel);
  for (const std::string& s : r.left_out) std::printf("left out: %s\n", s.c_str());
  std::printf("%d folders in %.0f s\n", r.folders, std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count());
  return r.left_out.empty() ? 0 : 1;
}
