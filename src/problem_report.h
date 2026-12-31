// problem_report - what a player can send to the project after a crash or another problem: made from the notes of the run
// before (boot-last.txt, src/ps5/ps5_title.cpp), its log, and a few facts of the console. Every part is made from a list of
// known fields and numbers. Nothing of the notes or the log is copied as text, except a song's name, which the player adds.
// It has no console code, so ps5/tests/problem-report-test.cpp runs it on a computer. The game sends nothing by itself.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "problem_notes.h"

namespace ghwor::problem_report {

using problem_notes::Did;
using problem_notes::Problem;

/** How a run ended, and what it did before. */
struct Run {
  enum class End : uint8_t { kUnknown, kClosed, kExit, kCrash, kHang, kFailed };  // kClosed: from outside, no fault can be told
  End end = End::kUnknown;
  int signal = 0, code = 0, status = 0;
  uint64_t address = 0, at = 0;          // the address that was asked for. `at`: in the program, from its load address
  bool inside = false;                   // `at` is the program's own code
  std::vector<uint64_t> stack;           // from the load address: return addresses, and old ones among them
  uint64_t check = 0;                    // where one function is: tells whether a symbol file is the right one
  uint32_t seconds = 0, silent = 0;      // how long it ran, how long it did not answer
  std::vector<std::pair<Did, uint32_t>> did;  // and how many seconds before the end
  std::vector<Problem> problems;         // not reported yet
  std::string song;                      // the player's: only with Options::song
  bool menu = false;                     // it reached the main menu
  std::string version;                   // its contentVersion: the player may have updated since
  std::vector<std::string> log;          // from LogLines

  /** The player is asked about it. */
  bool Bad() const { return end == End::kCrash || end == End::kHang || end == End::kFailed || !problems.empty(); }
};
Run ReadRun(std::string_view notes);

/** The lines of a log that a report may have, made new from a list of known beginnings and their numbers. */
std::vector<std::string> LogLines(std::string_view log);

struct Facts {
  std::string version;                    // contentVersion, 02.005.156
  uint32_t firmware = 0;                  // 0x13420000 is 13.42
  std::string drive;                      // of the player's data: fixed words, or empty when the console does not say
  bool outside = false;                   // the data are in a folder of their own
  std::vector<std::pair<uint16_t, uint16_t>> devices;  // USB vendor and product
  std::vector<std::pair<const char*, std::string>> settings;  // numbers and switches only
  std::vector<Problem> now;               // in this run
  Run last;
};

struct Report {
  std::string title, what, version, console, controller;
  std::vector<std::string> log;  // the most useful line first
};
Report Make(const Facts& facts, bool with_song);

/** As the player sees it, and as the file has it. */
std::string Text(const Report& report);
/** The project's page for a new issue, filled in. The log's last lines are left out when it would be longer than `most`. */
std::string Url(const Report& report, size_t most);
std::string Json(const Report& report, bool fresh, bool has_song);

}  // namespace ghwor::problem_report
