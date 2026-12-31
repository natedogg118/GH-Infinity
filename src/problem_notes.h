// problem_notes - what the game was doing and what went wrong, for a problem report (src/problem_report.h, docs/PS5.md). Only
// numbers of the two lists below are kept: no text of the player's can get into a report this way. A crash handler reads it.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace ghwor::problem_notes {

// The numbers are in files and reports: a new one goes at the end (kDidNames, kProblemNames in problem_report.cpp).
enum class Did : uint8_t { kNothing, kStart, kMenu, kSongLoads, kSong, kSongEnds, kSettings, kControls, kImports, kGuitar, kImportRuns, kPackages, kRestart, kReport, kCount };
enum class Problem : uint8_t { kNone, kImport, kPackages, kSongFiles, kSongAudio, kSongLost, kSongEnded, kGameStopped, kNewSongs, kCount };

inline constexpr size_t kKept = 8;
inline std::array<std::atomic<uint32_t>, kKept> g_did{};  // the kind << 24 | the second
inline std::atomic<uint32_t> g_did_count{0};
inline std::atomic<void (*)(Problem)> g_tell{nullptr};  // src/ps5/problem_watch.cpp

/** Seconds since the first call. Safe in a signal handler. */
inline uint32_t Second() {
  static std::atomic<int64_t> first{0};
  const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1;
  int64_t begin = 0;
  first.compare_exchange_strong(begin, now);
  return uint32_t(begin ? now - begin : 0) & 0xFFFFFF;
}
inline void Now(Did did) {
  const uint32_t at = g_did_count.load(std::memory_order_relaxed);
  g_did[at % kKept].store(uint32_t(did) << 24 | Second(), std::memory_order_relaxed);
  g_did_count.store(at + 1, std::memory_order_release);
}
/** Something failed that the player should be able to report. Any thread. */
inline void Tell(Problem problem) {
  if (const auto tell = g_tell.load(std::memory_order_acquire)) tell(problem);
}

// The song playing, for the player's own file. In a report only when the player adds it.
inline char g_song[160] = {};
inline void SetSong(std::string_view title, std::string_view artist) {
  char text[sizeof g_song] = {};
  size_t n = 0;
  const auto add = [&](std::string_view s) {
    for (const char c : s) {
      if (n + 1 < sizeof text) text[n++] = uint8_t(c) < 0x20 ? ' ' : c;
    }
  };
  add(title);
  if (!artist.empty()) add(" - "), add(artist);
  std::memcpy(g_song, text, sizeof text);  // the last byte is always 0
}

}  // namespace ghwor::problem_notes
