// problem_watch - see problem_watch.h.
#include <rex/platform.h>

#if REX_PLATFORM_PS5

#include "problem_watch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>

#include <fcntl.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <unistd.h>

#include <SDL3/SDL.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>
#include <rex/settings_registry.h>

#include "../keyboard.h"
#include "../player_data.h"
#include "../safe_file.h"
#include "../settings_menu.h"
#include "last_run.h"
#include "ps5_title.h"

extern "C" int _fstatfs(int fd, struct statfs* out);
struct SystemVersion {
  size_t size;
  char text[28];
  uint32_t number;
};
extern "C" int sceKernelGetProsperoSystemSwVersion(SystemVersion* out);

namespace ghwor::problem_watch {
namespace {

namespace fs = std::filesystem;
using problem_notes::Did;
using problem_notes::Problem;
using problem_report::Run;

constexpr int kSilent = 30;        // seconds without a frame of the game: it does not answer
constexpr int kSilentStart = 180;  // before its first frame

std::mutex g_mutex;
Run g_last;                  // with g_mutex
std::vector<Problem> g_now;  // with g_mutex
std::atomic<bool> g_fresh{false}, g_start_failed{false};
std::atomic<uint32_t> g_frames{0};
rex::hid::IInputSystem* g_input = nullptr;  // from Start on

fs::path Folder() { return player_data::Folder() / "reports"; }
/** The notes of a bad run until the player was asked: the next start would lose them. Not in `reports`: they may have the
 *  song's name, and a player may share that whole folder. */
fs::path Pending() { return player_data::Folder() / "logs" / "last-problem.txt"; }

std::string Read(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::string text(65536, '\0');
  in.read(text.data(), std::streamsize(text.size()));
  text.resize(size_t(std::max<std::streamsize>(0, in.gcount())));
  return text;
}

/** The end of the last run's log: the newest but one. */
std::string LastLog() {
  int newest = -1, before = -1;
  fs::path path;
  std::error_code ec;
  for (fs::directory_iterator it(player_data::Folder() / "logs", ec), end; !ec && it != end; it.increment(ec)) {
    int n = 0, length = 0;
    const std::string name = it->path().filename().string();
    if (std::sscanf(name.c_str(), "ghwor_%d.log%n", &n, &length) != 1 || size_t(length) != name.size()) continue;
    if (n > newest) before = newest, newest = n;
    else if (n > before) before = n;
  }
  if (before < 0) return {};
  char name[32];
  std::snprintf(name, sizeof name, "ghwor_%03d.log", before);
  std::ifstream in(player_data::Folder() / "logs" / name, std::ios::binary);
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg(), from = std::max<std::streamoff>(0, size - 262144);
  if (size <= 0) return {};
  in.seekg(from);
  std::string text(size_t(size - from), '\0');
  in.read(text.data(), std::streamsize(text.size()));
  text.resize(size_t(std::max<std::streamsize>(0, in.gcount())));
  return text;
}

void OnProblem(Problem problem) {
  {
    std::lock_guard lock(g_mutex);
    if (std::find(g_now.begin(), g_now.end(), problem) != g_now.end()) return;
    g_now.push_back(problem);
  }
  ps5::Breadcrumb(("PROBLEM " + std::to_string(int(problem))).c_str());
}

std::string DriveOf(const char* folder) {
  struct statfs mount{};
  const int fd = open(folder, O_RDONLY | O_DIRECTORY);
  const bool known = fd >= 0 && _fstatfs(fd, &mount) == 0;
  if (fd >= 0) close(fd);
  const std::string_view from(mount.f_mntfromname, strnlen(mount.f_mntfromname, sizeof mount.f_mntfromname)), path(folder);
  const auto in = [&](std::string_view name) { return path.starts_with(name) || (known && from.starts_with(name)); };
  if (in("/mnt/usb")) return "USB drive";
  if (in("/mnt/ext")) return "M.2 or extended storage";
  if (in("/data") || in("/user")) return "the PS5's own storage";
  return "";  // the title's own folder, /app0: the console does not say which drive it is on
}

/** contentVersion of the title's param.json. */
std::string Version() {
  const std::string text = Read("/app0/sce_sys/param.json");
  size_t at = text.find("\"contentVersion\"");
  if (at == std::string::npos || (at = text.find(':', at)) == std::string::npos || (at = text.find('"', at)) == std::string::npos) return {};
  return text.substr(at + 1, std::min(text.find('"', at + 1), text.size()) - at - 1);
}

[[gnu::noinline]] void TestCrash() {
  REXLOG_WARN("[problem report] a crash for a test (GHWOR_TEST_PROBLEM)");
  *reinterpret_cast<volatile int*>(uintptr_t{0x10}) = 1;
}
/** GHWOR_TEST_PROBLEM=crash|hang|abort|import:<seconds> in ps5-env.txt, after the game's first frame. For tests only. */
void Test() {
  static const std::string test = [] {
    const char* const value = std::getenv("GHWOR_TEST_PROBLEM");
    return std::string(value ? value : "");
  }();
  if (test.empty()) return;
  static const uint32_t begin = problem_notes::Second();
  static bool done = false;
  const size_t colon = test.find(':');
  if (done || colon == std::string::npos || problem_notes::Second() - begin < uint32_t(std::atoi(test.c_str() + colon + 1))) return;
  done = true;
  const std::string what = test.substr(0, colon);
  if (what == "crash") TestCrash();
  if (what == "abort") std::abort();
  if (what == "import") problem_notes::Tell(Problem::kImport);
  if (what == "hang") std::this_thread::sleep_for(std::chrono::seconds(kSilent + 90));
}

}  // namespace

void Start(rex::hid::IInputSystem& input) {
  g_input = &input;
  problem_notes::Now(Did::kStart);
  problem_notes::g_tell = OnProblem;
  ps5::Breadcrumb(("version: " + Version()).c_str());
  std::error_code ec;
  std::string notes = Read(ps5::kLastBootNotes);
  Run run = problem_report::ReadRun(notes);
  const bool bad = run.Bad();
  if (bad) {
    fs::create_directories(Folder(), ec);
  } else if (notes = Read(Pending()); !notes.empty()) {
    run = problem_report::ReadRun(notes);  // that player closed the game before the main menu
  }
  if (!run.Bad()) return;
  g_fresh = true;
  // Only when the run before this one failed: else the start works now, and the main menu can ask.
  g_start_failed = bad && !run.menu && run.end != Run::End::kClosed && run.end != Run::End::kExit;
  {
    std::lock_guard lock(g_mutex);
    g_last = std::move(run);
  }
  if (!bad) return;
  std::thread([notes = std::move(notes)] {
    if (const std::string error = safe_file::Replace(Pending(), notes, false); !error.empty()) REXLOG_WARN("[problem report] not kept: {}", error);
    std::vector<std::string> lines = problem_report::LogLines(LastLog());
    std::unique_lock lock(g_mutex);
    g_last.log = std::move(lines);
    lock.unlock();
    // Also for a game that never comes as far as the question.
    const std::string place = Save(problem_report::Make(Collect(), false));
    REXLOG_INFO("[problem report] the last run ended badly: a report is ready ({})", place);
  }).detach();
}

void Watch() {
  std::thread([] {
    uint32_t seen = 0;
    int silent = 0;
    bool hang = false;
    // Seconds counted one by one, not by the clock: in rest mode this thread stands still as the game does.
    for (;; std::this_thread::sleep_for(std::chrono::seconds(1))) {
      if (const uint32_t now = g_frames.load(std::memory_order_relaxed); now != seen) {
        if (hang) {
          ps5::Breadcrumb("HANG over");
          REXLOG_WARN("[problem report] the game answers again after {} s", silent);
        }
        seen = now, silent = 0, hang = false;
        continue;
      }
      if (++silent != (seen ? kSilent : kSilentStart)) continue;
      hang = true;
      ps5::Breadcrumb(("HANG " + std::to_string(silent)).c_str());
      ps5::WriteActivity();
      REXLOG_WARN("[problem report] the game has not drawn a frame for {} s", silent);
    }
  }).detach();
}

void OnMainFrame() {
  const uint32_t frame = g_frames.fetch_add(1, std::memory_order_relaxed);
  static bool playing = false, menu = false, first = true;  // only the main thread
  if (PlayingSong() != playing) {
    playing = !playing;
    problem_notes::Now(playing ? Did::kSong : Did::kSongEnds);
  }
  if (frame % 32 == 0) {
    if (const bool now = settings_menu::OnMenu(); now != menu) {
      menu = now;
      if (menu) problem_notes::Now(Did::kMenu);
      if (menu && first) first = false, ps5::Breadcrumb("menu");
    }
  }
  Test();
}

bool Fresh() { return g_fresh; }
bool StartFailed() { return g_start_failed; }
void Asked() {
  if (!g_fresh.exchange(false)) return;
  g_start_failed = false;
  std::thread([] {
    std::error_code ec;
    fs::rename(Pending(), player_data::Folder() / "logs" / "last-problem-asked.txt", ec);  // over the one before
  }).detach();
}
void Reported() { ps5::Breadcrumb("REPORTED"); }

problem_report::Facts Collect() {
  problem_report::Facts f;
  {
    std::lock_guard lock(g_mutex);
    f.last = g_last, f.now = g_now;
  }
  f.version = Version();
  SystemVersion version{};
  version.size = sizeof version;
  if (sceKernelGetProsperoSystemSwVersion(&version) == 0) f.firmware = version.number;
  f.outside = player_data::Current().outside;
  f.drive = DriveOf(player_data::Folder().c_str());
  const auto add = [&f](uint16_t vendor, uint16_t product) {
    if (const std::pair device{vendor, product}; vendor && std::find(f.devices.begin(), f.devices.end(), device) == f.devices.end()) f.devices.push_back(device);
  };
  for (rex::u32 user = 0; g_input && user < rex::hid::IInputSystem::kMaxUsers; ++user) {
    if (const auto info = g_input->GetPadInfo(user)) add(info->vendor, info->product);  // our own USB guitars too
  }
  int count = 0;
  if (SDL_JoystickID* const ids = SDL_GetJoysticks(&count)) {
    for (int i = 0; i < std::min(count, 8); ++i) add(SDL_GetJoystickVendorForID(ids[i]), SDL_GetJoystickProductForID(ids[i]));
    SDL_free(ids);
  }
  for (const char* name : {"ghwor.frame_rate", "ghwor.phone_page", "ghwor.skip_intro", "ghwor.deferred_deletions", "ghwor.hash_pool_grow"}) {
    if (const auto setting = rex::GetSettingsRegistry().Find(name)) f.settings.emplace_back(name + 6, (*setting)->GetText());
  }
  return f;
}

std::string Save(const problem_report::Report& report) {
  std::error_code ec;
  fs::create_directories(Folder(), ec);
  static const std::string name = [] {  // one file for each run of the game
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char text[48];
    std::snprintf(text, sizeof text, "report-%04d%02d%02d-%02d%02d%02d.txt", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                  local.tm_min, local.tm_sec);
    return std::string(text);
  }();
  if (const std::string error = safe_file::Replace(Folder() / name, problem_report::Text(report), false); !error.empty()) {
    REXLOG_WARN("[problem report] not written: {}", error);
    return {};
  }
  return (player_data::Current().outside ? Folder().string() : "PPSA99883/reports") + "/" + name;
}

std::pair<int, std::string> Handle(std::string_view method, std::string_view path) {
  if (method == "POST" && path == "/report/opened") {
    Reported(), Asked();
    return {200, "{}"};
  }
  if (method != "GET" || (path != "/report" && path != "/report/song")) return {404, "{\"error\":\"page\"}"};
  const problem_report::Facts facts = Collect();
  return {200, problem_report::Json(problem_report::Make(facts, path == "/report/song"), Fresh(), facts.last.Bad() && !facts.last.song.empty())};
}

}  // namespace ghwor::problem_watch

#endif  // REX_PLATFORM_PS5
