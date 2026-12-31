// problem_report - see problem_report.h.
#include "problem_report.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>

namespace ghwor::problem_report {
namespace {

constexpr const char* kNewIssue = "https://github.com/natedogg118/GH-Infinity/issues/new?template=report.yml";

constexpr const char* kDidNames[] = {"", "game started", "main menu", "song loading", "song playing", "song ended", "settings", "controller screens",
                                     "import screen", "guitar check", "import running", "adding packages", "restart", "report screen"};
constexpr const char* kProblemNames[] = {"", "an import failed", "song packages could not be added", "a song's files did not load",
                                         "a song's audio did not load", "a song's file was lost while loading",
                                         "the game ended while a song was loading", "the original game stopped with an error",
                                         "new songs could not be converted"};
static_assert(std::size(kDidNames) == size_t(Did::kCount) && std::size(kProblemNames) == size_t(Problem::kCount));

int Digit(char c, int base) {
  const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
  return d < base ? d : -1;
}
bool Letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
/** The number that `text` begins with, taken off it. */
std::optional<uint64_t> Take(std::string_view& text, int base) {
  if (base == 16 && text.starts_with("0x")) text.remove_prefix(2);
  uint64_t value = 0;
  size_t n = 0;
  for (; n < text.size() && n < (base == 16 ? 16 : 10) && Digit(text[n], base) >= 0; ++n) value = value * uint64_t(base) + uint64_t(Digit(text[n], base));
  if (!n) return std::nullopt;
  text.remove_prefix(n);
  return value;
}
uint64_t Number(std::string_view line, std::string_view name, int base) {
  const size_t at = line.find(name);
  if (at == std::string_view::npos) return 0;
  line.remove_prefix(at + name.size());
  return Take(line, base).value_or(0);
}
std::string Hex(uint64_t n) {
  char text[20];
  std::snprintf(text, sizeof text, "%llx", static_cast<unsigned long long>(n));
  return text;
}
std::string Hex4(uint16_t n) {
  char text[8];
  std::snprintf(text, sizeof text, "%04x", unsigned(n));
  return text;
}
template <typename F>
void EachLine(std::string_view text, F f) {
  while (!text.empty()) {
    const size_t end = std::min(text.find('\n'), text.size());
    std::string_view line = text.substr(0, end);
    if (line.ends_with('\r')) line.remove_suffix(1);
    f(line);
    text.remove_prefix(std::min(end + 1, text.size()));
  }
}

// What a line of the log may begin with. # a number, ^ one in hex digits, @ a C++ type's or an enum's name. What follows is left out.
constexpr const char* kLogLines[] = {
    "Graphics device lost",
    "uncaught @",
    "std::terminate with no active exception",
    "[ghwor] Title exited: @",
    "[script pools] pool ^ ran out (# items of # bytes",
    "[script pools] hash table ^ out of nodes",
    "[deletions] # deleted since the start, # waiting; the small pools: # items in use, # MB",
    "[frames] the song so far: # frames at # Hz, # took two vertical blanks and # three or more",
    "[frames] the song: # frames at # Hz, # took two vertical blanks and # three or more",
    "[log file] the drive took # ms",
    "[import] # ms at the start",
    "[chart guard] note # is no longer kept",
    "pthread_create with a stack of # KiB failed (#)",
};

/** `line` made new from `form`; empty when it does not fit. */
std::string Fit(std::string_view line, std::string_view form) {
  std::string out;
  for (const char c : form) {
    if (c == '#') {
      const auto n = Take(line, 10);
      if (!n) return {};
      out += std::to_string(*n);
      if (line.size() > 1 && line[0] == '.' && Digit(line[1], 10) >= 0) {
        line.remove_prefix(1), out += '.';
        for (int i = 0; !line.empty() && Digit(line[0], 10) >= 0; line.remove_prefix(1)) {
          if (i++ < 3) out += line[0];
        }
      }
    } else if (c == '^') {
      const auto n = Take(line, 16);
      if (!n) return {};
      out += Hex(*n);
    } else if (c == '@') {
      size_t n = 0;
      while (n < line.size() && n < 60 && (Letter(line[n]) || Digit(line[n], 10) >= 0 || line[n] == '_' || line[n] == ':')) ++n;
      std::string_view name = line.substr(0, n);
      while (name.ends_with(':')) name.remove_suffix(1);
      if (name.empty()) return {};
      out += name;
      line.remove_prefix(n);
    } else {
      if (line.empty() || line[0] != c) return {};
      out += c;
      line.remove_prefix(1);
    }
  }
  return out;
}

std::string SignalName(int n) {
  switch (n) {  // FreeBSD's numbers, the console's
    case 4: return "SIGILL";
    case 5: return "SIGTRAP";
    case 6: return "SIGABRT";
    case 8: return "SIGFPE";
    case 10: return "SIGBUS";
    case 11: return "SIGSEGV";
    case 12: return "SIGSYS";
    default: return "signal " + std::to_string(n);
  }
}
/** Digits, dots, "x" and the two words of a switch: no setting can bring in a text of the player's. */
bool Plain(std::string_view s) {
  return s == "true" || s == "false" || (!s.empty() && s.size() <= 12 && s.find_first_not_of("0123456789.x") == std::string_view::npos);
}

std::string Encoded(std::string_view s) {
  std::string out;
  for (const char c : s) {
    if (Digit(c, 10) >= 0 || Letter(c) || std::string_view("-._~:/,()").find(c) != std::string_view::npos) out += c;
    else if (c == ' ') out += '+';
    else {
      char hex[4];
      std::snprintf(hex, sizeof hex, "%%%02X", unsigned(uint8_t(c)));
      out += hex;
    }
  }
  return out;
}
std::string Quoted(std::string_view s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\', out += c;
    else if (uint8_t(c) < 0x20) out += c == '\n' ? "\\n" : " ";
    else out += c;
  }
  return out + '"';
}

}  // namespace

bool IsVersion(std::string_view text) {
  return !text.empty() && text.size() <= 16 && text.find_first_not_of("0123456789.") == std::string_view::npos;
}

Run ReadRun(std::string_view notes) {
  Run run;
  if (notes.empty()) return run;
  run.end = Run::End::kClosed;
  uint64_t base = 0;
  bool over = false;  // it left by its own exit: what a thread did after that is no fault for the player
  EachLine(notes, [&](std::string_view line) {
    if (over) return;
    if (line.starts_with("CRASH ")) {
      if (run.end == Run::End::kCrash) return;  // another thread's, or the same again
      run.end = Run::End::kCrash;
      run.signal = int(Number(line, "signal=", 10) & 0xFF), run.code = int(Number(line, "code=", 10) & 0xFFFFFF);
      run.address = Number(line, " addr=", 16);
      const uint64_t rip = Number(line, " rip=", 16), anchor = Number(line, "(Breadcrumb)=", 16), end = Number(line, " end=", 16);
      base = Number(line, " base=", 16);
      if (anchor > base) run.check = anchor - base;
      run.inside = base && rip >= base && rip < end;
      if (run.inside) run.at = rip - base;
      if (base && run.address >= base && run.address < end) run.address -= base;
    } else if (run.end == Run::End::kCrash && line.starts_with("  stack[")) {
      const uint64_t value = Number(line, "]=", 16);
      if (base && value > base && run.stack.size() < 24) run.stack.push_back(value - base);
    } else if (line.starts_with("did: ")) {
      line.remove_prefix(5);
      const auto what = Take(line, 10);
      if (!what || *what == 0 || *what >= uint64_t(Did::kCount) || !line.starts_with(' ')) return;
      line.remove_prefix(1);
      if (const auto at = Take(line, 10); at && run.did.size() < 32) run.did.emplace_back(Did(*what), uint32_t(*at));
    } else if (line.starts_with("ran: ")) {
      run.seconds = uint32_t(Number(line, "ran: ", 10));
    } else if (line.starts_with("song: ")) {
      run.song = line.substr(6, 160);
    } else if (line.starts_with("version: ")) {
      if (IsVersion(line.substr(9))) run.version = line.substr(9);
    } else if (line == "menu") {
      run.menu = true;
    } else if (line.starts_with("HANG over")) {
      if (run.end == Run::End::kHang) run.end = Run::End::kClosed, run.did.clear(), run.song.clear();
    } else if (line.starts_with("HANG ")) {
      if (run.end == Run::End::kClosed) run.end = Run::End::kHang, run.silent = uint32_t(Number(line, "HANG ", 10));
    } else if (line.starts_with("PROBLEM ")) {
      const uint64_t n = Number(line, "PROBLEM ", 10);
      if (n && n < uint64_t(Problem::kCount) && std::find(run.problems.begin(), run.problems.end(), Problem(n)) == run.problems.end()) {
        run.problems.push_back(Problem(n));
      }
    } else if (line == "REPORTED") {
      run.problems.clear();
    } else if (line.starts_with("exit: status ") && run.end != Run::End::kCrash) {
      run.status = int(Number(line, "exit: status ", 10) & 0xFFFF);
      run.end = run.status ? Run::End::kFailed : Run::End::kExit;
      over = true;
    }
  });
  if (run.did.size() > problem_notes::kKept) run.did.erase(run.did.begin(), run.did.end() - ptrdiff_t(problem_notes::kKept));
  for (auto& [what, at] : run.did) at = run.seconds > at ? run.seconds - at : 0;
  return run;
}

std::vector<std::string> LogLines(std::string_view log) {
  struct Seen {
    std::string text;
    int times = 0, second = 0, order = 0;
  };
  Seen seen[std::size(kLogLines)];
  int last = 0, order = 0;
  EachLine(log, [&](std::string_view line) {
    // "2026-12-30 07:11:30.678 I core       t101687 the text"
    if (line.size() < 40 || line[4] != '-' || line[13] != ':' || line[19] != '.') return;
    std::string_view clock = line.substr(11);
    const auto h = Take(clock, 10);
    clock = line.substr(14);
    const auto m = Take(clock, 10);
    clock = line.substr(17);
    const auto s = Take(clock, 10);
    if (!h || !m || !s) return;
    last = int(*h % 24 * 3600 + *m % 60 * 60 + *s % 60);
    const size_t thread = line.find(" t", 26);
    if (thread == std::string_view::npos || thread > 60) return;
    line.remove_prefix(thread + 2);
    if (!Take(line, 10) || !line.starts_with(' ')) return;
    line.remove_prefix(1);
    for (size_t i = 0; i < std::size(kLogLines); ++i) {
      std::string text = Fit(line, kLogLines[i]);
      if (text.empty()) continue;
      seen[i] = {std::move(text), seen[i].times + 1, last, ++order};
      return;
    }
  });
  std::vector<Seen> found;
  for (Seen& s : seen) {
    if (s.times) found.push_back(std::move(s));
  }
  std::sort(found.begin(), found.end(), [](const Seen& a, const Seen& b) { return a.order > b.order; });  // the newest first
  std::vector<std::string> out;
  for (const Seen& s : found) {
    const int ago = (last - s.second + 86400) % 86400;
    out.push_back(std::to_string(ago) + " s before: " + s.text + (s.times > 1 ? " (" + std::to_string(s.times) + " times)" : ""));
  }
  return out;
}

Report Make(const Facts& f, bool with_song) {
  using End = Run::End;
  Report r;
  const Run& run = f.last;
  const bool updated = run.Bad() && !run.version.empty() && run.version != f.version;  // the addresses are the old build's
  const bool version = updated || IsVersion(f.version);
  r.version = updated ? run.version : version ? f.version : "unknown";
  const size_t dot = r.version.rfind('.');
  const std::string build = version && dot != std::string::npos ? " (build " + std::to_string(std::atoi(r.version.c_str() + dot + 1)) + ")" : "";

  std::vector<Problem> problems = run.problems;
  for (const Problem p : f.now) {
    if (p != Problem::kNone && p < Problem::kCount && std::find(problems.begin(), problems.end(), p) == problems.end()) problems.push_back(p);
  }
  const auto during = [&](Did what) { return !run.did.empty() && run.did.back().first == what; };
  const std::string when = during(Did::kSong) ? " during a song" : during(Did::kSongLoads) ? " while a song was loading"
                           : during(Did::kMenu) ? " in the main menu" : run.menu ? "" : " before the main menu";
  if (run.end == End::kCrash) {
    // The same crash has the same title: what stopped it, and where.
    r.title = "Crash " + SignalName(run.signal);
    if (run.inside) r.title += " at " + Hex(run.at);
    else for (size_t i = 0; i < std::min<size_t>(2, run.stack.size()); ++i) r.title += (i ? " " : " from ") + Hex(run.stack[i]);
    r.what = "The game crashed" + when + ".";
  } else if (run.end == End::kHang) {
    r.title = "Hang" + when;
    r.what = "The game stopped answering" + when + ".";
  } else if (run.end == End::kFailed) {
    r.title = "The game closed with error " + std::to_string(run.status);
    r.what = "The game closed by itself" + when + ".";
  }
  for (const Problem p : problems) {
    std::string name = kProblemNames[size_t(p)];
    if (r.title.empty()) r.title = name, r.title[0] = char(r.title[0] - 32);
    name[0] = char(name[0] - 32);
    r.what += (r.what.empty() ? "" : " ") + name + ".";
  }
  r.title = (r.title.empty() ? "Problem" : r.title) + build;

  const uint32_t major = (f.firmware >> 28) * 10 + (f.firmware >> 24 & 15), minor = (f.firmware >> 20 & 15) * 10 + (f.firmware >> 16 & 15);
  char firmware[24] = "firmware unknown";
  if (f.firmware && major < 100 && minor < 100) std::snprintf(firmware, sizeof firmware, "firmware %u.%02u", unsigned(major), unsigned(minor));
  r.console = std::string(firmware) + ", model: ";
  for (const auto& [vendor, product] : f.devices) r.controller += (r.controller.empty() ? "USB " : ", ") + Hex4(vendor) + ":" + Hex4(product);
  if (r.controller.empty()) r.controller = "none connected";

  const auto line = [&](std::string text) { r.log.push_back(std::move(text)); };
  if (run.end == End::kCrash) {
    line("crash: signal " + std::to_string(run.signal) + ", code " + std::to_string(run.code) + ", address " + Hex(run.address) + ", at " +
         (run.inside ? Hex(run.at) : "outside") + ", check " + Hex(run.check));
    std::string stack;
    for (size_t i = 0; i < std::min<size_t>(run.stack.size(), 16); ++i) {
      stack += (stack.empty() ? "stack: " : " ") + Hex(run.stack[i]);
      if (i % 4 == 3) line(std::exchange(stack, {}));  // short lines: a QR code takes as many as fit
    }
    if (!stack.empty()) line(stack);
  } else if (run.end == End::kHang) {
    line("hang: no answer for " + std::to_string(run.silent) + " s");
  } else if (run.end == End::kFailed) {
    line("end: status " + std::to_string(run.status));
  }
  if (run.Bad() && !run.did.empty()) {
    std::string did = "before: ";
    for (auto it = run.did.rbegin(); it != run.did.rend(); ++it) {
      did += (it == run.did.rbegin() ? "" : ", ") + std::string(kDidNames[size_t(it->first)]) + " " + std::to_string(it->second) + " s";
    }
    line(did);
    line("ran for " + std::to_string(run.seconds) + " s");
  }
  for (const Problem p : problems) line(std::string("problem: ") + kProblemNames[size_t(p)]);
  if (with_song && run.Bad() && !run.song.empty()) line("song: " + run.song);
  if (updated && IsVersion(f.version)) line("updated since: " + f.version);
  line(std::string("installed: ") + (f.drive.empty() ? "" : f.drive + ", ") + (f.outside ? "own data folder" : "data in the game's folder"));
  std::string settings;
  for (const auto& [name, value] : f.settings) {
    if (Plain(value)) settings += (settings.empty() ? "settings: " : ", ") + std::string(name) + " " + value;
  }
  if (!settings.empty()) line(settings);
  if (run.Bad()) {
    for (const std::string& l : run.log) line(l);
  }
  return r;
}

std::string Text(const Report& r) {
  std::string out = r.title + "\n\nWhat happened: " + (r.what.empty() ? "(you write this)" : r.what) + "\nVersion: " + r.version + "\nConsole: " + r.console +
                    (r.console.ends_with(": ") ? "(you write this)" : "") + "\nController or guitar: " + r.controller + "\n\n";
  for (const std::string& l : r.log) out += l + "\n";
  return out;
}

std::string Url(const Report& r, size_t most) {
  std::string out = kNewIssue;
  const auto field = [&](const char* name, const std::string& value) {
    if (!value.empty()) out += std::string("&") + name + "=" + Encoded(value);
  };
  field("title", r.title), field("what", r.what), field("version", r.version), field("console", r.console), field("controller", r.controller);
  std::string log;
  for (const std::string& l : r.log) {
    const std::string more = (log.empty() ? "&log=" : "%0A") + Encoded(l);
    if (out.size() + log.size() + more.size() > most) break;
    log += more;
  }
  return out + log;
}

std::string Json(const Report& r, bool fresh, bool has_song) {
  std::string out = "{\"title\":" + Quoted(r.title) + ",\"what\":" + Quoted(r.what) + ",\"version\":" + Quoted(r.version) + ",\"console\":" + Quoted(r.console) +
                    ",\"controller\":" + Quoted(r.controller) + ",\"fresh\":" + (fresh ? "true" : "false") + ",\"song\":" + (has_song ? "true" : "false") +
                    ",\"address\":" + Quoted(kNewIssue) + ",\"log\":[";
  for (size_t i = 0; i < r.log.size(); ++i) out += (i ? "," : "") + Quoted(r.log[i]);
  return out + "]}";
}

}  // namespace ghwor::problem_report
