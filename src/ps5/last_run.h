#pragma once
// How the run before this one ended. Each run writes its start-up steps, a crash and its own exit to /app0/boot.txt. The
// next start used to overwrite that; now it keeps it as boot-last.txt and copies it to the new log if the exit is missing.
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

namespace ghwor::ps5 {

inline constexpr const char *kBootNotes = "/app0/boot.txt";
inline constexpr const char *kLastBootNotes = "/app0/boot-last.txt";
inline constexpr std::string_view kExitNote = "exit: ";

// Before the first note of a run. Safe before main; no file yet is no trouble.
inline void KeepLastRun(const char *notes = kBootNotes, const char *last = kLastBootNotes) {
  if (access(notes, F_OK) != 0)
    return;
  if (std::rename(notes, last) != 0) {
    (void)unlink(last);   // a file system that does not rename over a file
    (void)std::rename(notes, last);
  }
}

struct LastRun {
  enum class End { kUnknown, kExit, kCrash, kNothing };
  End end = End::kUnknown;   // kUnknown: there are no notes
  std::vector<std::string> lines;   // from the crash on, or the last few
};

inline LastRun ReadLastRun(const char *last = kLastBootNotes) {
  LastRun run;
  FILE *file = std::fopen(last, "r");
  if (!file)
    return run;
  std::vector<std::string> all;
  char line[600];
  while (all.size() < 400 && std::fgets(line, sizeof(line), file)) {
    std::string_view text(line);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
      text.remove_suffix(1);
    all.emplace_back(text);
  }
  std::fclose(file);
  if (all.empty())
    return run;
  run.end = LastRun::End::kNothing;
  size_t from = all.size() > 3 ? all.size() - 3 : 0;
  for (size_t i = 0; i < all.size(); ++i) {
    if (all[i].starts_with("CRASH ") || all[i].starts_with("TERMINATE: ")) {
      run.end = LastRun::End::kCrash;   // also if the title then left by its exit
      from = i;
      break;
    }
    if (all[i].starts_with(kExitNote))
      run.end = LastRun::End::kExit;
  }
  run.lines.assign(all.begin() + static_cast<std::ptrdiff_t>(from), all.end());
  return run;
}

} // namespace ghwor::ps5
