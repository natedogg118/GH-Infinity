// game_import - see game_import.h.
#include "game_import.h"

#ifndef _WIN32
#include <pthread.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <system_error>

#ifdef __PROSPERO__
#include "guest_qb.h"
#endif
#include "problem_notes.h"
#include "safe_file.h"

namespace ghwor::game_import {

namespace fs = std::filesystem;

namespace {

// userdata/import-work/<game>/        what the converter writes: a userdata of its own
//                      /<game>.txt    "ready <summary>", written when it is whole, then "<bytes> <path>" of the image;
//                                     "tried <n> <summary>" while it goes live
// userdata/import-switch.txt          "<game> on" or "<game> off", asked for on the page, for the next start
// userdata/import-done.txt            "<bytes> <path>" of each image whose import is in place: the page may delete it
// userdata/import-index.txt           how often the songs' index was begun; gone when it is made
// userdata/import-off/<songs folder>  the songs of a game that is off
// userdata/import-replaced/<n> ...    what an import or a new index replaced
constexpr const char* kContent = "0000000000000000/41560883/00000002";  // content_packages.txt is beside it
constexpr const char* kIndex = "gxnova-dlc-index";
constexpr size_t kProbe = size_t(64) << 20;
constexpr int kTries = 2;

struct File {
  fs::path path;
  int drive = -1;  // of Folders.drives, -1 for the import folder
  uint64_t bytes = 0;
  std::string game;     // a disc's: "" none, "?" not looked at yet
  std::string package;  // a DLC package's name, "" for anything else
  bool rock_band = false;  // the package is Rock Band's
  bool have = false;    // the package is among the game's already; the disc's import is in place
};
struct Job {
  std::string game, file, state, error;  // state: "", "converting", "waiting", "ready", "failed", "cancelled"
  int done = 0, total = 0, songs = 0;  // songs: how many of the `done` packages are Rock Band's
  std::chrono::steady_clock::time_point begin;
};

std::mutex g_mutex;
std::condition_variable g_changed;
Folders g_folders;
Converter g_converter{};
Log g_log = nullptr;
std::vector<File> g_files;
Job g_job;
bool g_scan = false, g_start = false, g_playing = false, g_running = false;
std::atomic<bool> g_cancel{false};

fs::path User() { return g_folders.root / "userdata"; }
fs::path Work(const std::string& game) { return User() / "import-work" / game; }
fs::path Note(const std::string& game) { return User() / "import-work" / (game + ".txt"); }
fs::path SwitchFile() { return User() / "import-switch.txt"; }

fs::path IndexFile() { return User() / "import-index.txt"; }

fs::path DoneFile() { return User() / "import-done.txt"; }

void Say(const std::string& text) {
  if (g_log) g_log("[import] " + text);
}

std::string Text(const fs::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}
fs::path Path(std::string_view s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string Json(std::string_view s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\', out += c;
    else if (static_cast<unsigned char>(c) < 0x20) out += ' ';
    else out += c;
  }
  return out + "\"";
}

const game_convert::Game* Find(const std::vector<game_convert::Game>& games, std::string_view id) {
  const auto it = std::find_if(games.begin(), games.end(), [&](const auto& g) { return g.id == id; });
  return it == games.end() ? nullptr : &*it;
}

std::vector<std::string> Lines(const fs::path& file) {
  std::vector<std::string> out;
  std::istringstream in(safe_file::Read(file).value_or(""));
  for (std::string line; std::getline(in, line);) {
    while (!line.empty() && line.back() == '\r') line.pop_back();
    out.push_back(line);
  }
  return out;
}
std::string Joined(const std::vector<std::string>& lines) {
  std::string out;
  for (const std::string& line : lines) out += line + "\n";
  return out;
}

struct Failure {
  std::string text;
};
void Write(const fs::path& file, const std::string& text) {
  if (const std::string e = safe_file::Replace(file, text, true); !e.empty()) throw Failure{Text(file.filename()) + ": " + e};
}
void Move(const fs::path& from, const fs::path& to) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  fs::rename(from, to, ec);
  if (ec) throw Failure{Text(from.filename()) + " cannot be moved: " + ec.message()};
}
bool Is(const fs::path& p) {
  std::error_code ec;
  return fs::exists(p, ec);
}

/** A new folder in import-replaced, made when something moves there. */
fs::path Replaced(const std::string& what) {
  for (int i = 1;; ++i) {
    char number[8];
    std::snprintf(number, sizeof number, "%03d ", i);
    bool taken = false;
    std::error_code ec;
    for (fs::directory_iterator it(User() / "import-replaced", ec), end; !ec && it != end; it.increment(ec)) {
      taken |= Text(it->path().filename()).starts_with(number);
    }
    if (!taken) return User() / "import-replaced" / (number + what);
  }
}

/** `from` takes the place of `to`, whose old content moves to `old`. Done again after a stop in the middle, it goes on. */
void Swap(const fs::path& from, const fs::path& to, const fs::path& old) {
  if (!Is(from)) return;
  if (Is(to)) Move(to, old);
  Move(from, to);
}

void SetPack(const std::string& pack, bool on) {
  const fs::path file = User() / "Mods" / "enabled.txt";
  std::vector<std::string> lines = Lines(file);
  const auto it = std::find(lines.begin(), lines.end(), pack);
  if ((it != lines.end()) == on) return;
  if (on) {
    // Before the game's own menus, which come last: a later pack's file wins.
    const auto own = std::find_if(lines.begin(), lines.end(), [](const std::string& l) { return !l.starts_with("imported-"); });
    lines.insert(own, pack);
  } else {
    lines.erase(it);
  }
  Write(file, Joined(lines));
}

void GoLive(const game_convert::Game& game) {
  const fs::path from = Work(game.id) / "userdata", old = Replaced(game.id);
  // The pack's list of its highway pictures has the paths that they had when they were made.
  const fs::path list = from / "Mods" / Path(game.pack) / "highways.txt";
  if (Is(list)) {
    std::vector<std::string> lines = Lines(list);
    for (std::string& line : lines) {
      if (!line.empty() && line[0] != '#') line = Text(User() / "Highways" / Path(line).filename());
    }
    Write(list, Joined(lines));
    std::error_code ec;
    fs::remove(safe_file::Previous(list), ec);
  }
  std::error_code ec;
  std::vector<fs::path> pictures;
  for (fs::directory_iterator it(from / "Highways", ec), end; !ec && it != end; it.increment(ec)) pictures.push_back(it->path());
  for (const fs::path& p : pictures) Swap(p, User() / "Highways" / p.filename(), old / "Highways" / p.filename());
  Swap(from / kContent / Path(game.songs), User() / kContent / Path(game.songs), old / Path(game.songs));
  // Off until now: its songs were kept apart.
  if (const fs::path off = User() / "import-off" / Path(game.songs); Is(off)) Move(off, old / "off" / Path(game.songs));
  Swap(from / "Mods" / Path(game.pack), User() / "Mods" / Path(game.pack), old / Path(game.pack));
  SetPack(game.pack, true);
}

std::vector<fs::path> FoldersIn(const fs::path& folder) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) out.push_back(it->path());
  std::sort(out.begin(), out.end());
  return out;
}

void Switch(const game_convert::Game& game, bool on) {
  const fs::path live = User() / kContent / Path(game.songs), off = User() / "import-off" / Path(game.songs);
  if (on && Is(off) && !Is(live)) Move(off, live);
  if (!on && Is(live)) Move(live, Is(off) ? Replaced(game.id) / Path(game.songs) : off);
  SetPack(game.pack, on);
  if (game.song_folders.empty()) return;
  const fs::path songs = g_folders.root / "songs" / Path(game.song_folders), kept = User() / "import-off/songs" / Path(game.song_folders);
  std::vector<fs::path> changed;
  for (const fs::path& p : FoldersIn(on ? kept : songs)) {
    const fs::path name = p.filename();
    if (Is((on ? songs : kept) / name)) continue;
    Move(p, (on ? songs : kept) / name);
    changed.push_back(songs / name);
  }
  if (changed.empty()) return;
  if (const std::string error = g_converter.songs(changed); !error.empty()) throw Failure{"the songs: " + error};
}

/** The songs' index, made again. The old one comes back when the new one has no packages although the old one had some:
 *  the drive did not answer. */
void Index() {
  const fs::path folder = User() / kContent / kIndex, list = (User() / kContent).parent_path() / "content_packages.txt";
  const auto packages = [&] {
    const std::vector<std::string> lines = Lines(list);
    return std::count_if(lines.begin(), lines.end(), [](const std::string& l) { return !l.empty() && l[0] != '#'; });
  };
  const fs::path old = Replaced("song index");
  const auto before = packages();
  std::error_code ec;
  fs::create_directories(old, ec);
  if (Is(list)) fs::copy_file(list, old / list.filename(), ec);
  if (ec) throw Failure{"the song index cannot be kept: " + ec.message()};
  if (Is(folder)) Move(folder, old / kIndex);
  std::string error;
  try {
    Say("song index: " + g_converter.index(g_folders.root, g_folders.packages, g_folders.assets));
  } catch (const std::exception& e) {
    error = e.what();
  }
  if (error.empty() && before && !packages()) error = "no packages found";
  if (error.empty() && Is(old / kIndex) && !Is(folder)) error = "no index written";
  if (error.empty()) return;
  if (Is(folder)) Move(folder, old / "failed");
  if (Is(old / kIndex)) Move(old / kIndex, folder);
  if (Is(old / list.filename())) fs::copy_file(old / list.filename(), list, fs::copy_options::overwrite_existing, ec);
  throw Failure{"the song index stays as it was: " + error};
}

/** Before a change that needs a new index: a start that ends too early leaves the work to the next one. */
void NeedIndex() {
  if (!Is(IndexFile())) Write(IndexFile(), "0\n");
}
void IndexIfNeeded() {
  const std::optional<std::string> note = safe_file::Read(IndexFile());
  if (!note) return;
  const int tried = std::atoi(note->c_str());
  std::error_code ec;
  if (tried < kTries) {
    Write(IndexFile(), std::to_string(tried + 1) + "\n");
    Index();
  } else {
    Say("the song index could not be made");
  }
  fs::remove(safe_file::Previous(IndexFile()), ec);
  fs::remove(IndexFile(), ec);
}

/** The name of the Xbox 360 package in this file when the game reads it as DLC: downloadable content of Warriors of Rock,
 *  Guitar Hero 5, World Tour or Band Hero. Whether its songs show is the index's matter. */
std::string PackageName(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::string head(0x511, '\0');
  if (!in.read(head.data(), std::streamsize(head.size()))) return {};
  if (const std::string magic = head.substr(0, 4); magic != "LIVE" && magic != "PIRS" && magic != "CON ") return {};
  const auto u32 = [&](size_t at) {
    uint32_t v = 0;
    for (size_t i = 0; i < 4; ++i) v = v << 8 | uint8_t(head[at + i]);
    return v;
  };
  if (u32(0x344) != 2) return {};
  const uint32_t title = u32(0x360);
  if (title != 0x41560883 && title != 0x41560840 && title != 0x4156081A && title != 0x4156085C) return {};
  std::string name;
  for (size_t at = 0x411; at + 1 < head.size(); at += 2) {  // UTF-16, the high byte first
    const unsigned c = unsigned(uint8_t(head[at])) << 8 | uint8_t(head[at + 1]);
    if (!c) break;
    name += c >= 0x20 && c < 0x7F ? char(c) : '?';
  }
  return name.empty() ? "DLC" : name;
}

bool HavePackage(const fs::path& path, uint64_t bytes) {
  std::error_code ec;
  return fs::file_size(g_folders.packages / path.filename(), ec) == bytes && !ec;
}

/** The name of the Rock Band package in this file: its song's title, or how many it has. "" for any other file. */
std::string RockBandName(const fs::path& path) {
  if (!g_converter.rock_band) return {};
  char magic[4] = {};
  if (std::ifstream in(path, std::ios::binary); !in.read(magic, 4)) return {};
  if (const std::string_view m(magic, 4); m != "LIVE" && m != "PIRS" && m != "CON ") return {};
  const std::vector<std::string> songs = g_converter.rock_band(path);
  return songs.empty() ? "" : songs.size() == 1 ? songs[0] : std::to_string(songs.size()) + " Rock Band songs";
}

bool HaveRockBand(const fs::path& path, uint64_t bytes) {
  std::error_code ec;
  return fs::file_size(g_converter.rock_band_place(Text(path.filename())), ec) == bytes && !ec;
}

/** A disc image as import-done.txt names it: another image under the same name does not count as imported. */
std::string Mark(const fs::path& path, uint64_t bytes) { return std::to_string(bytes) + " " + Text(path); }

void ScanFolder() {
  std::vector<File> found, before;
  {
    std::lock_guard lock(g_mutex);
    before = g_files;
  }
  std::error_code ec;
  const std::vector<std::string> in_place = Lines(DoneFile());
  fs::create_directories(g_folders.root / "import", ec);
  for (int drive = -1; drive < int(g_folders.drives.size()); ++drive) {
    std::error_code gone;  // no such drive
    for (fs::directory_iterator it(drive < 0 ? g_folders.root / "import" : g_folders.drives[size_t(drive)], gone), end;
         !gone && it != end; it.increment(gone)) {
      std::error_code no;
      std::string name = Text(it->path().filename());
      if (name.starts_with('.') || !it->is_regular_file(no) || no) continue;
      std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      File f{.path = it->path(), .drive = drive, .bytes = uint64_t(it->file_size(no))};
      if (name.ends_with(".iso")) f.game = "?", f.have = std::find(in_place.begin(), in_place.end(), Mark(f.path, f.bytes)) != in_place.end();
      else if (f.package = PackageName(f.path); !f.package.empty()) f.have = HavePackage(f.path, f.bytes);
      else if (f.package = RockBandName(f.path); !f.package.empty()) f.rock_band = true, f.have = HaveRockBand(f.path, f.bytes);
      else continue;
      found.push_back(std::move(f));
    }
  }
  std::sort(found.begin(), found.end(), [](const File& a, const File& b) { return a.path.filename() < b.path.filename(); });
  for (File& f : found) {  // the same file as before: not read again
    for (const File& b : before) {
      if (b.path == f.path && b.bytes == f.bytes && !b.game.empty()) f.game = b.game;
    }
  }
  {
    std::lock_guard lock(g_mutex);
    g_files = found;
  }
  for (size_t i = 0; i < found.size(); ++i) {
    if (found[i].game != "?") continue;
    std::string game;
    try {
      game = g_converter.find(found[i].path);
    } catch (const std::exception& e) {
      Say(Text(found[i].path) + ": " + e.what());
    }
    Say(Text(found[i].path) + ": " + (game.empty() ? "no Guitar Hero disc that can be imported" : game));
    std::lock_guard lock(g_mutex);
    g_files[i].game = game;
  }
}

/** The song that plays is the game's own demo: Party Play with no player in it, which the main menu starts by itself. */
bool Demo() {
#ifdef __PROSPERO__
  static const uint32_t mode = guest_qb::QbKey("game_mode"), freeplay = guest_qb::QbKey("freeplay"),
                        state = guest_qb::QbKey("attract_sound_state"), attract = guest_qb::QbKey("attract");
  const uint8_t* base = guest_qb::GuestBase();
  const auto is = [&](uint32_t name, uint32_t value) {
    const uint32_t node = base ? guest_qb::GlobalNode(base, name) : 0;
    return node && guest_qb::L32(base, node + 12) == value;
  };
  return is(mode, freeplay) && is(state, attract);
#else
  return false;
#endif
}

/** Waits while a song plays, but not for the demo. False when the import was cancelled. */
bool Go(int done, int total) {
  std::unique_lock lock(g_mutex);
  g_job.done = done, g_job.total = total;
  while (g_playing && !Demo() && !g_cancel.load()) {
    g_job.state = "waiting";
    g_changed.wait_for(lock, std::chrono::seconds(1));
  }
  g_job.state = "converting";
  return !g_cancel.load();
}

/** Every new package into the game's folder of packages (the next start makes the index with them), a Rock Band one into
 *  the player's own songs. */
void CopyPackages() {
  std::vector<File> files;
  uint64_t bytes = 0, done = 0;
  {
    std::lock_guard lock(g_mutex);
    std::set<fs::path> names;
    for (const File& f : g_files) {
      if (!f.package.empty() && !f.have && names.insert(f.path.filename()).second) files.push_back(f), bytes += f.bytes;
    }
  }
  int copied = 0, songs = 0;
  std::string error;
  std::error_code ec;
  const fs::path part = User() / "import-work" / "package.part";
  fs::create_directories(part.parent_path(), ec);
  fs::create_directories(g_folders.packages, ec);
  std::vector<char> block(size_t(4) << 20);
  try {
    for (const File& f : files) {
      const std::string name = Text(f.path.filename());
      const fs::path to = f.rock_band ? g_converter.rock_band_place(name) : g_folders.packages / f.path.filename();
      if (Is(to)) throw Failure{Text(f.path.filename()) + " is there already with another size"};
      std::ifstream in(f.path, std::ios::binary);
      std::ofstream out(part, std::ios::binary | std::ios::trunc);
      uint64_t left = f.bytes;
      while (left && in && out && Go(int(done >> 20), int(bytes >> 20) + 1)) {
        const auto n = std::streamsize(std::min<uint64_t>(left, block.size()));
        if (!in.read(block.data(), n)) break;
        out.write(block.data(), n);
        left -= uint64_t(n), done += uint64_t(n);
      }
      out.close();
      if (g_cancel.load()) break;
      if (left || !out || fs::file_size(part, ec) != f.bytes || ec) throw Failure{Text(f.path.filename()) + " could not be copied"};
      if (f.rock_band) {
        g_converter.rock_band_add(part, name);
        ++songs;
      } else {
        if (copied == songs) NeedIndex();
        Move(part, to);
      }
      ++copied;
    }
  } catch (const Failure& e) {
    error = e.text;
  }
  fs::remove(part, ec);
  if (!error.empty()) problem_notes::Tell(problem_notes::Problem::kPackages);
  Say(std::to_string(copied) + " of " + std::to_string(files.size()) + " packages copied" + (error.empty() ? "" : ": " + error));
  std::lock_guard lock(g_mutex);
  g_job.state = !error.empty() ? "failed" : g_cancel.load() ? "cancelled" : "ready";
  g_job.error = error;
  g_job.done = copied;
  g_job.songs = songs;
  g_scan = true;  // which ones the game has
}

/** The song folders of a finished import into the title's songs, and into the library. The game can have them at once, so
 *  they do not wait for a start; a folder that is there already stays. No cancelling from here on. */
void AddSongFolders(const game_convert::Game& game) {
  const fs::path songs = g_folders.root / "songs" / Path(game.song_folders);
  std::vector<fs::path> added;
  std::error_code ec;
  for (const fs::path& p : FoldersIn(Work(game.id) / "songs" / Path(game.song_folders))) {
    const fs::path to = songs / p.filename();
    if (Is(to / "notes.chart")) fs::remove_all(p, ec);
    else Move(p, to);
    added.push_back(to);
  }
  fs::remove_all(Work(game.id) / "songs", ec);
  constexpr size_t kAtOnce = 8;  // between them a song that began to play is waited for
  for (size_t i = 0; i < added.size(); i += kAtOnce) {
    Go(int(900 + 100 * i / added.size()), 1000);
    const std::vector<fs::path> some(added.begin() + ptrdiff_t(i), added.begin() + ptrdiff_t(std::min(i + kAtOnce, added.size())));
    if (const std::string error = g_converter.songs(some); !error.empty()) throw Failure{"the songs: " + error};
  }
}

void ConvertOne() {
  problem_notes::Now(problem_notes::Did::kImportRuns);
  Job job;
  {
    std::lock_guard lock(g_mutex);
    job = g_job;
  }
  if (job.game == "dlc") return CopyPackages();
  const auto progress = [](int done, int total) { Go(done, total); };
  game_convert::Result r;
  std::error_code ec;
  try {
    // What an import that was stopped left behind: the converter's own files, made again now.
    fs::remove(Note(job.game), ec);
    fs::remove(safe_file::Previous(Note(job.game)), ec);
    fs::remove_all(Work(job.game), ec);
    fs::create_directories(Work(job.game));
    Say(job.game + " from " + job.file + ": started");
    r = g_converter.convert(job.game, Path(job.file), g_folders.assets / "data/pak/archive",
                            Work(job.game), progress, g_cancel);
    if (r.ok) {
      // The console does not say how full a drive is, and the converter does not look at each write: a full drive is
      // still full now, and then this file cannot be written.
      const fs::path probe = Work(job.game) / "probe";
      if (const std::string e = safe_file::Replace(probe, std::string(kProbe, 'x'), false); !e.empty()) {
        throw Failure{"the drive is full or does not answer (" + e + ")"};
      }
      fs::remove(probe, ec);
      const std::vector<game_convert::Game> games = g_converter.games();
      if (const game_convert::Game* const game = Find(games, job.game); game && !game->song_folders.empty()) AddSongFolders(*game);
      const std::string what = std::to_string(r.characters) + " characters, " + std::to_string(r.instruments) + " instrument parts, " +
                               std::to_string(r.venues) + " stages, " + std::to_string(r.highways) + " highways, " +
                               std::to_string(r.songs) + " songs";
      Write(Note(job.game), "ready " + what + "\n" + Mark(Path(job.file), fs::file_size(Path(job.file), ec)) + "\n");
    }
  } catch (const Failure& e) {
    r = {.ok = false, .error = e.text};
  } catch (const std::exception& e) {
    r = {.ok = false, .error = e.what()};
  }
  if (!r.ok) fs::remove_all(Work(job.game), ec);
  if (!r.ok && !g_cancel.load()) problem_notes::Tell(problem_notes::Problem::kImport);
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - job.begin).count();
  std::lock_guard lock(g_mutex);
  g_job.state = r.ok ? "ready" : g_cancel.load() ? "cancelled" : "failed";
  g_job.error = r.ok || g_cancel.load() ? "" : r.error.empty() ? "the converter gave no reason" : r.error;
  Say(job.game + ": " + g_job.state + " after " + std::to_string(seconds) + " s, " + std::to_string(r.songs) + " songs, " +
      std::to_string(r.left_out) + " left out" + (g_job.error.empty() ? "" : ": " + g_job.error));
}

[[maybe_unused]] void* Worker(void*) {
  for (;;) {
    bool scan = false, start = false;
    {
      std::unique_lock lock(g_mutex);
      g_changed.wait(lock, [] { return g_scan || g_start; });
      while (g_playing && !Demo()) g_changed.wait_for(lock, std::chrono::seconds(1));
      start = g_start;
      scan = !start && g_scan;
      if (scan) g_scan = false;
    }
    try {
      if (scan) ScanFolder();
      if (start) ConvertOne();
    } catch (const std::exception& e) {  // the drive
      Say(e.what());
    }
    if (start) {
      std::lock_guard lock(g_mutex);
      g_start = false;
      if (g_job.state == "converting" || g_job.state == "waiting") g_job.state = "failed", g_job.error = "the drive did not answer";
    }
  }
  return nullptr;
}

std::map<std::string, bool> Switches() {
  std::map<std::string, bool> out;
  for (const std::string& line : Lines(SwitchFile())) {
    if (const size_t space = line.find(' '); space != std::string::npos) out[line.substr(0, space)] = line.substr(space + 1) == "on";
  }
  return out;
}

std::string State() {
  static const std::vector<game_convert::Game> games = g_converter.games();
  const std::vector<std::string> packs = Lines(User() / "Mods" / "enabled.txt");
  const std::map<std::string, bool> switches = Switches();
  std::string out = "{\"games\":[";
  bool first = true;
  for (const game_convert::Game& g : games) {
    const std::string note = safe_file::Read(Note(g.id)).value_or("");
    const auto asked = switches.find(g.id);
    out += std::string(first ? "" : ",") + "{\"id\":" + Json(g.id) + ",\"name\":" + Json(g.name) +
           ",\"have\":" + (Is(User() / "Mods" / Path(g.pack)) ? "true" : "false") +
           ",\"on\":" + (std::find(packs.begin(), packs.end(), g.pack) != packs.end() ? "true" : "false") +
           ",\"asked\":" + (asked == switches.end() ? "null" : asked->second ? "true" : "false") +
           ",\"ready\":" + Json(note.starts_with("ready ") ? note.substr(6, note.find('\n') - 6) : "") +
           ",\"failed\":" + (note.starts_with("failed") ? "true" : "false") +
           ",\"venues\":" + std::to_string(g.venues) + ",\"highways\":" + std::to_string(g.highways) +
           ",\"songs\":" + std::to_string(g.song_count) + "}";
    first = false;
  }
  const bool index = Is(IndexFile());
  std::lock_guard lock(g_mutex);
  out += std::string("],\"index\":") + (index ? "true" : "false") + ",\"files\":[";
  first = true;
  for (const File& f : g_files) {
    out += std::string(first ? "" : ",") + "{\"path\":" + Json(Text(f.path)) + ",\"name\":" + Json(Text(f.path.filename())) +
           ",\"usb\":" + (f.drive < 0 ? "false" : "true") + ",\"bytes\":" + std::to_string(f.bytes) + ",\"game\":" + Json(f.game) +
           ",\"dlc\":" + Json(f.package) + ",\"have\":" + (f.have ? "true" : "false") + "}";
    first = false;
  }
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g_job.begin).count();
  return out + "],\"scanning\":" + (g_scan ? "true" : "false") + ",\"playing\":" + (g_playing && !Demo() ? "true" : "false") +
         ",\"job\":{\"game\":" + Json(g_job.game) + ",\"file\":" + Json(g_job.file) + ",\"state\":" + Json(g_job.state) +
         ",\"done\":" + std::to_string(g_job.done) + ",\"songs\":" + std::to_string(g_job.songs) + ",\"total\":" + std::to_string(g_job.total) +
         ",\"seconds\":" + std::to_string(g_start ? seconds : 0) + ",\"error\":" + Json(g_job.error) + "}}";
}

}  // namespace

void ApplyAtStart(const Folders& folders, const Converter& converter, Log log) {
  g_folders = folders, g_converter = converter, g_log = log;
  try {
    std::vector<game_convert::Game> games;
    std::error_code ec;
    const std::map<std::string, bool> switches = Switches();
    std::vector<std::string> notes, images;
    for (fs::directory_iterator it(User() / "import-work", ec), end; !ec && it != end; it.increment(ec)) {
      const std::string name = Text(it->path().filename());
      if (name.ends_with(".txt")) notes.push_back(name.substr(0, name.size() - 4));
    }
    if (notes.empty() && switches.empty()) return IndexIfNeeded();
    games = converter.games();
    for (const std::string& id : notes) {
      const game_convert::Game* const game = Find(games, id);
      const std::string note = safe_file::Read(Note(id)).value_or("");
      // Counted before the work: a start that ends in the middle does not try for ever.
      int tried = 0;
      std::string what;
      if (note.starts_with("ready ")) what = note.substr(6);
      else if (std::sscanf(note.c_str(), "tried %d", &tried) == 1 && note.size() > 8) what = note.substr(8);
      if (!game || what.empty()) continue;
      if (tried >= kTries) {
        Write(Note(id), "failed " + what);
        Say(id + ": not put in place after " + std::to_string(tried) + " starts");
        continue;
      }
      Write(Note(id), "tried " + std::to_string(tried + 1) + " " + what);
      NeedIndex();
      GoLive(*game);
      Say(id + " is in place: " + what.substr(0, what.find('\n')));
      if (const size_t line = what.find('\n'); line != std::string::npos && line + 1 < what.size()) {
        images.push_back(what.substr(line + 1, what.find('\n', line + 1) - line - 1));
      }
      fs::remove_all(Work(id), ec);  // the empty folders
      fs::remove(safe_file::Previous(Note(id)), ec);
      fs::remove(Note(id), ec);
    }
    if (!switches.empty()) {
      fs::remove(safe_file::Previous(SwitchFile()), ec);
      fs::remove(SwitchFile(), ec);
    }
    for (const auto& [id, on] : switches) {
      const game_convert::Game* const game = Find(games, id);
      if (!game || !Is(User() / "Mods" / Path(game->pack))) continue;
      NeedIndex();
      Switch(*game, on);
      Say(id + (on ? " is on" : " is off"));
    }
    IndexIfNeeded();
    if (!images.empty()) {  // only now is an import a success
      std::vector<std::string> all = Lines(DoneFile());
      for (std::string& image : images) {
        if (std::find(all.begin(), all.end(), image) == all.end()) all.push_back(std::move(image));
      }
      Write(DoneFile(), Joined(all));
    }
  } catch (const Failure& e) {  // the game starts all the same, and the next start goes on
    Say(e.text);
  } catch (const std::exception& e) {
    Say(e.what());
  }
}

void Start(const Folders& folders, const Converter& converter, Log log) {
  std::lock_guard lock(g_mutex);
  if (g_running) return;
  g_folders = folders, g_converter = converter, g_log = log;
  g_scan = true;
#ifdef _WIN32
  g_running = false;  // the launcher imports there
#else
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, size_t(8) << 20);  // the converter was written for a program's main thread
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_t thread;
  g_running = pthread_create(&thread, &attr, Worker, nullptr) == 0;
  pthread_attr_destroy(&attr);
#endif
  if (!g_running) Say("no thread: no imports");
}

void SetPlaying(bool playing) {
  std::lock_guard lock(g_mutex);
  g_playing = playing;
  g_changed.notify_all();
}

std::pair<int, std::string> Handle(std::string_view method, std::string_view path, const std::string& body) {
  const auto no = [](const char* why) { return std::pair<int, std::string>{409, "{\"error\":" + Json(why) + "}"}; };
  if (!g_running) return {503, "{\"error\":\"off\"}"};
  if (method == "GET" && path == "/imports") return {200, State()};
  if (method != "POST") return {404, "{}"};
  if (path == "/imports/scan") {
    std::lock_guard lock(g_mutex);
    g_scan = true;
    g_changed.notify_all();
  } else if (path == "/imports/start") {
    std::lock_guard lock(g_mutex);
    if (g_start) return no("busy");
    const auto file = std::find_if(g_files.begin(), g_files.end(), [&](const File& f) { return Text(f.path) == body; });
    if (file == g_files.end() || file->game.empty() || file->game == "?") return no("file");
    g_job = {.game = file->game, .file = Text(file->path), .state = "converting", .begin = std::chrono::steady_clock::now()};
    g_cancel = false;
    g_start = true;
    g_changed.notify_all();
  } else if (path == "/imports/dlc") {
    std::lock_guard lock(g_mutex);
    if (g_start) return no("busy");
    if (std::none_of(g_files.begin(), g_files.end(), [](const File& f) { return !f.package.empty() && !f.have; })) return no("file");
    g_job = {.game = "dlc", .state = "converting", .begin = std::chrono::steady_clock::now()};
    g_cancel = false;
    g_start = true;
    g_changed.notify_all();
  } else if (path == "/imports/delete") {
    std::lock_guard lock(g_mutex);
    if (g_start) return no("busy");
    const auto file = std::find_if(g_files.begin(), g_files.end(), [&](const File& f) { return Text(f.path) == body; });
    std::error_code ec;
    // Only an image from the list, its import in place, and still the same file.
    if (file == g_files.end() || file->game.empty() || !file->have || fs::file_size(file->path, ec) != file->bytes || ec) return no("file");
    const std::string mark = Mark(file->path, file->bytes);
    if (!fs::remove(file->path, ec) || ec) return no("drive");
    Say(Text(file->path) + " deleted, as asked for on the page");
    g_files.erase(file);
    std::vector<std::string> all = Lines(DoneFile());
    std::erase(all, mark);
    try {
      Write(DoneFile(), Joined(all));
    } catch (const Failure& e) {
      Say(e.text);
    }
  } else if (path == "/imports/cancel") {
    g_cancel = true;
    g_changed.notify_all();
  } else if (path.starts_with("/imports/switch/") || path.starts_with("/imports/discard/")) {
    const std::string id(path.substr(path.rfind('/') + 1));
    const std::vector<game_convert::Game> games = g_converter.games();
    const game_convert::Game* const game = Find(games, id);
    if (!game) return {404, "{}"};
    if (path.starts_with("/imports/discard/")) {  // a finished import that is not wanted after all
      std::lock_guard lock(g_mutex);
      if (g_start && g_job.game == id) return no("busy");
      std::error_code ec;
      fs::remove(safe_file::Previous(Note(id)), ec);
      fs::remove(Note(id), ec);
      fs::remove_all(Work(id), ec);
      if (g_job.game == id) g_job = {};
    } else {
      if (body != "on" && body != "off") return {400, "{}"};
      if (!Is(User() / "Mods" / Path(game->pack))) return no("game");
      const std::vector<std::string> packs = Lines(User() / "Mods" / "enabled.txt");
      const bool now = std::find(packs.begin(), packs.end(), game->pack) != packs.end();
      std::map<std::string, bool> all = Switches();
      if (now == (body == "on")) all.erase(id);
      else all[id] = body == "on";
      std::string text;
      for (const auto& [name, on] : all) text += name + (on ? " on\n" : " off\n");
      try {
        Write(SwitchFile(), text);
      } catch (const Failure& e) {
        return {500, "{\"error\":" + Json(e.text) + "}"};
      }
    }
  } else {
    return {404, "{}"};
  }
  return {200, State()};
}

}  // namespace ghwor::game_import
