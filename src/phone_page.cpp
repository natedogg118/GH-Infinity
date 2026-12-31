#include "song_start_trace.h"
#include "phone_page.h"

#include "player_records.h"

#include "clonehero_scores.h"
#include "clonehero_songs.h"
#include "game_import.h"
#include "guest_qb.h"
#include "performance_panel.h"
#include "phone_server.h"
#include "problem_notes.h"
#include "save_backups.h"
#include "song_import.h"
#include "song_manager.h"
#include "web_settings.h"
#include "settings.h"
#include "song_search.h"
#include "timing_report.h"
#ifdef __PROSPERO__
#include "player_data.h"
#include "ps5/guitar/guitar_driver.h"
#include "ps5/pad_state.h"
#include "ps5/problem_watch.h"
#endif
#include "venues.h"

#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <vector>

namespace ghwor::phone_page {
namespace {

std::atomic<bool> g_song_plays{false};
bool g_on = false;  // set before the guest starts
std::string g_address, g_pin;

// The PIN of the last run, so that a phone stays signed in, or a new one. Deleting the file changes the PIN.
std::string LoadPin() {
  const std::filesystem::path path = ghwor::SettingValue<std::filesystem::path>("app.user_root", {}) / "phone-pin.txt";
  std::string pin;
  if (std::ifstream in(path); in && in >> pin && pin.size() == 6 && pin.find_first_not_of("0123456789") == std::string::npos) {
    return pin;
  }
  std::random_device random;
  char text[8];
  std::snprintf(text, sizeof(text), "%06u", std::uniform_int_distribution<unsigned>(0, 999999)(random));
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream(path, std::ios::trunc) << text << '\n';
  return text;
}

#ifdef __PROSPERO__
std::filesystem::path SongsFolder() { return player_data::Folder() / "songs"; }
std::filesystem::path LibraryFolder() {
  return ghwor::SettingValue<std::filesystem::path>("app.user_root", {}) / "clonehero";
}
#endif

// The song playing and those after it in $current_playlist (the game takes a song out of it when the song ends).
void TellStarted(const uint8_t* base) {
  using namespace guest_qb;
  const uint32_t current = GlobalNode(base, QbKey("ghwor_phone_current")), list = GlobalNode(base, QbKey("current_playlist"));
  const uint32_t song = current ? L32(base, current + 12) : 0;
  std::vector<uint32_t> next;
  if (list && base[list + 2] == kTypeArray) {
    const std::vector<uint32_t> songs = ArrayWords(base, L32(base, list + 12));
    const auto at = std::find(songs.begin(), songs.end(), song);
    if (at != songs.end()) next.assign(at + 1, songs.end());
  }
  const uint32_t level = GlobalNode(base, QbKey("current_level"));
  const uint32_t venue = level ? L32(base, level + 12) : 0;
  const std::string name = wor_venues::NameOf(venue);
  REXLOG_INFO("[phone page] song {:08X} plays, {} after it, stage {:08X} {}", song, next.size(), venue,
              name.empty() ? "(an imported one)" : name);
  timing_report::Begin(song);
  phone::Server::SongStarted(song, std::move(next));
}

void LogTrouble() {
  if (const std::string trouble = phone::Server::TakeTrouble(); !trouble.empty()) REXLOG_WARN("[phone page] {}", trouble);
}

}  // namespace

void BackUpSaves() {
#ifdef __PROSPERO__
  const auto begin = std::chrono::steady_clock::now();
  save_backups::Outcome out;
  try {
    out = save_backups::AtStart(ghwor::SettingValue<std::filesystem::path>("app.user_root", {}),
                                std::clamp(ghwor::GetSettings().save_backups.Get(), 0, 100), save_backups::Now());
  } catch (const std::exception& e) {  // the drive: the game starts all the same
    out = {save_backups::Outcome::Did::kFailed, e.what()};
  }
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
  if (out.did == save_backups::Outcome::Did::kFailed) REXLOG_WARN("[saves] {} ({} ms)", out.text, ms);
  else REXLOG_INFO("[saves] {} ({} ms)", out.text, ms);
#endif
}

namespace {

#ifdef __PROSPERO__
constexpr game_import::Converter kConverter{game_convert::Games, game_convert::Find, game_convert::Convert, game_convert::MakeIndex,
    [](const std::vector<std::filesystem::path>& folders) { return song_manager::Change(SongsFolder(), LibraryFolder(), folders); },
    song_import::PackageSongs, [](const std::string& name) { return song_manager::PackagePlace(SongsFolder(), name); }, song_manager::Received};
game_import::Folders ImportFolders() { 
  std::vector<std::filesystem::path> drives;
  for (int i = 0; i < 8; ++i) drives.push_back("/mnt/usb" + std::to_string(i));
  const std::filesystem::path& root = player_data::Folder();
  return {root, root / "assets", root / "dlc", std::move(drives)};
}
#endif

}  // namespace

void ApplyImports() {
#ifdef __PROSPERO__
  const auto begin = std::chrono::steady_clock::now();
  game_import::ApplyAtStart(ImportFolders(), kConverter, [](const std::string& line) { REXLOG_INFO("{}", line); });
  REXLOG_INFO("[import] {} ms at the start",
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count());
#endif
}

void BeforeLibrary() {
#ifdef __PROSPERO__
  if (!ghwor::GetSettings().phone_page.Get()) return;
  if (const int moved = song_manager::ApplyRemovals(SongsFolder(), LibraryFolder())) {
    REXLOG_INFO("[songs] {} songs moved to songs-removed, as asked for on the phone", moved);
  }
#endif
}

void Start() {
#ifdef __PROSPERO__
  // Before the page and also without it: the TV has an import screen of its own (src/ps5/import_screen.cpp).
  song_manager::Start(SongsFolder(), LibraryFolder(), [](const std::string& line) { REXLOG_INFO("{}", line); },
                      [] { return clonehero_songs::Prepare() >= 0; });
  game_import::Start(ImportFolders(), kConverter, [](const std::string& line) { REXLOG_INFO("{}", line); });
#endif
  if (!ghwor::GetSettings().phone_page.Get()) return;
  const int port = ghwor::GetSettings().phone_page_port.Get();
  if (port < 1024 || port > 65535) {
    REXLOG_WARN("[phone page] ghwor.phone_page_port {} is not between 1024 and 65535: no page", port);
    return;
  }
#ifdef __PROSPERO__
  const std::filesystem::path folder = "/app0/phone";
#else
  const std::filesystem::path folder = "phone";
#endif
  if (!phone::Server::LoadFiles(folder)) {
    REXLOG_WARN("[phone page] no index.html in {}: no page", folder.string());
    return;
  }
  g_pin = LoadPin();
#ifdef __PROSPERO__
  // For tests without the page: a disc image named in ps5-env.txt is imported as soon as it is found.
  if (const char* const image = std::getenv("GHWOR_TEST_IMPORT")) {
    std::thread([path = std::string(image)] {
      int status = 409;
      for (int i = 0; i < 60 && status == 409; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        status = game_import::Handle("POST", "/imports/start", path).first;
      }
      REXLOG_INFO("[import] test import of {}: {}", path, status);
    }).detach();
  }
  // And the new packages of the import folder, as the page's Add button does, this many seconds after the start.
  if (const char* const seconds = std::getenv("GHWOR_TEST_ADD")) {
    std::thread([wait = std::atoi(seconds)] {
      std::this_thread::sleep_for(std::chrono::seconds(wait));
      REXLOG_INFO("[import] test add of the new packages: {}", game_import::Handle("POST", "/imports/dlc", "").first);
    }).detach();
  }
  // GHWOR_TEST_PAD=<seconds>: writes what the phone's button test gets, after a change of the green note there and back.
  if (const char* const seconds = std::getenv("GHWOR_TEST_PAD")) {
    std::thread([wait = std::atoi(seconds)] {
      std::this_thread::sleep_for(std::chrono::seconds(wait));
      for (const char* button : {"rb", "lt"}) {
        REXLOG_INFO("[pad test] green on {}: {}", button, web_settings::Handle("POST", "/setting/ghwor.pad_green", button).first);
        std::this_thread::sleep_for(std::chrono::seconds(1));
      }
      std::string last;
      for (int i = 0; i < 1500; ++i) {
        if (std::string now = ghwor::ps5::PadJson(); now != last) REXLOG_INFO("[pad test] {}", last = std::move(now));
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
      }
    }).detach();
  }
  phone::Server::SetUploads(song_manager::UploadFolder(), song_manager::Received);
#endif
  timing_report::Start(ghwor::SettingValue<std::filesystem::path>("app.user_root", {}) / "timing.txt",
                       [](const std::string& line) { REXLOG_INFO("{}", line); });
  phone::Server::SetManager([](std::string_view method, std::string_view path, const std::string& body) {
    if (path == "/settings" || path.starts_with("/setting/")) return web_settings::Handle(method, path, body);
    if (path == "/saves" || path.starts_with("/saves/")) {
      try {
        return save_backups::Handle(ghwor::SettingValue<std::filesystem::path>("app.user_root", {}), method, path);
      } catch (const std::exception& e) {
        REXLOG_WARN("[saves] {}", e.what());
        return std::pair<int, std::string>{500, "{\"error\":\"drive\"}"};
      }
    }
    if (path == "/imports" || path.starts_with("/imports/")) return game_import::Handle(method, path, body);
    if (method == "POST" && path == "/restart") {  // with the page's changes, never in a song
      if (g_song_plays) return std::pair<int, std::string>{409, "{\"error\":\"song\"}"};
      problem_notes::Now(problem_notes::Did::kRestart);
      REXLOG_INFO("[phone page] the game starts again, as asked for on the phone");
      performance_panel::Restart();
      return std::pair<int, std::string>{200, "{}"};
    }
#if REX_PLATFORM_PS5
    if (path == "/report" || path.starts_with("/report/")) return problem_watch::Handle(method, path);
#endif
    if (method == "GET" && path == "/records") return std::pair<int, std::string>{200, player_records::Json()};
#ifdef __PROSPERO__
    if (method == "GET" && path == "/guitar") return std::pair<int, std::string>{200, ghwor::ps5::GuitarJson()};
    if (method == "GET" && path == "/pad") return std::pair<int, std::string>{200, ghwor::ps5::PadJson()};
    if (method == "POST" && path == "/pad/reset") {
      ghwor::ps5::ForgetPads();
      return std::pair<int, std::string>{200, "{}"};
    }
#endif
    if (method == "GET" && path == "/timing") return std::pair<int, std::string>{200, timing_report::Json()};
    song_manager::Reply r = song_manager::Handle(method, path, body);
    return std::pair<int, std::string>{r.status, std::move(r.json)};
  });
  phone::Server::SetFrameRate(ghwor::GetSettings().frame_rate.Get());
  std::string error;
  if (!phone::Server::Start(uint16_t(port), g_pin, error)) {
    REXLOG_WARN("[phone page] port {} cannot be opened ({}): no page", port, error);
    return;
  }
  const std::string ip = phone::LocalAddress();
  g_address = (ip.empty() ? std::string("port ") : ip + ":") + std::to_string(port);
  g_on = true;
  REXLOG_INFO("[phone page] open at {} (the PIN is on the TV, in the song list)", g_address);
}

std::string Address() { return g_on ? g_address : ""; }
std::string Pin() { return g_on ? g_pin : ""; }

void Playing(const std::string& title, const std::string& artist) {
  g_song_plays = !title.empty();
  problem_notes::SetSong(title, artist);
  song_manager::SetPlaying(!title.empty());  // the imports wait, with or without the page
  game_import::SetPlaying(!title.empty());
  if (!g_on) return;
  phone::Server::SetPlaying(title, artist);
  LogTrouble();
}

// The songs converted since the start, put into the game's memory (the game's thread). True when there were any.
std::vector<phone::Song> g_added;
bool AddNewSongs(uint8_t* base) {
  std::vector<std::string> ids;
  for (clonehero_songs::Added& a : clonehero_songs::AddPrepared(base)) {
    phone::Song& s = g_added.emplace_back();
    s.id = a.key;
    s.title = std::move(a.title);
    s.artist = std::move(a.artist);
    s.album = std::move(a.album);
    s.genre = std::move(a.genre);
    s.source = std::move(a.source);
    s.numbers = a.numbers;
    ids.push_back(std::move(a.id));
  }
  if (!ids.empty()) song_manager::Added(ids);
  return !ids.empty();
}

// $ghwor_new_song, as the song list is made: each new song in turn, for its tags, then none, and those that have them are
// in the list. A song without tags stays out of it: its end would crash the game.
uint32_t NextNewSong(uint8_t* base) {
  static std::vector<uint32_t> songs;
  static size_t at = 0;
  if (at == 0) {
    AddNewSongs(base);
    songs = clonehero_songs::NotListed();
  }
  if (at < songs.size()) return songs[at++];
  at = 0;
  std::erase_if(songs, [&](uint32_t key) { return clonehero_scores::NeedsTag(base, key); });
  if (!songs.empty()) clonehero_songs::ListNew(base, songs);
  return 0;
}

bool OnResolve(uint8_t* base, uint32_t component) {
  using namespace guest_qb;
  static const uint32_t first = QbKey("ghwor_phone_song"), next = QbKey("ghwor_phone_next"), none = QbKey("none"),
                        limit_key = QbKey("g_max_playlist_size");
  const uint8_t type = base[component + 2];  // as song_search::OnResolve
  if (type != kTypeName && type != 26) return false;
  const uint32_t name = L32(base, component + 8);
  static const uint32_t queue = QbKey("ghwor_phone_queue"), started = QbKey("ghwor_phone_started"),
                        fresh = QbKey("ghwor_phone_fresh"), draws = QbKey("ghwor_random_draws"),
                        each_song = QbKey("ghwor_stage_each_song"), all_stages = QbKey("ghwor_all_stages");
  static uint32_t asked = 0;  // the song given last
  static const std::array<uint32_t, 6> steps = {QbKey("ghwor_start_1"), QbKey("ghwor_start_2"), QbKey("ghwor_start_3"),
                                                QbKey("ghwor_start_4"), QbKey("ghwor_start_5"), QbKey("ghwor_start_6")};
  if (const auto step = std::find(steps.begin(), steps.end(), name); step != steps.end()) {
    static constexpr const char* kDone[] = {"its chart is loaded", "the drum kit is asked for", "the audio is ready",
                                            "its end is known", "the stage is ready, the song's load begins",
                                            "the music may load"};
    REXLOG_INFO("[song start] {}", kDone[step - steps.begin()]);
    song_start_trace::OnStep(int(step - steps.begin()) + 1);
    base[component + 2] = kTypeInteger;
    S32(base, component + 8, 0);
    return true;
  }
  if (name == queue || name == started || name == fresh || name == draws || name == each_song ||
      name == all_stages) {
    int32_t value = 0;
    if (name == all_stages) {
      value = ghwor::GetSettings().all_stages.Get() ? 1 : 0;
    } else if (name == each_song) {
      value = ghwor::GetSettings().stage_each_song.Get() ? 1 : 0;
    } else if (name == draws) {
      std::random_device random;  // with the clock, should the device give the same numbers at each start
      const auto now = std::chrono::system_clock::now().time_since_epoch();
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
      value = 1 + int32_t((random() ^ uint32_t(ms)) % 97);
      REXLOG_INFO("[stage] a random stage is picked, after {} draws", value);
    } else if (name == fresh) {
      value = asked && clonehero_scores::NeedsTag(base, asked) ? 1 : 0;
    } else if (g_on && name == queue) {
      value = phone::Server::TakeQueue() ? 1 : 0;
      if (value) REXLOG_INFO("[phone page] the queue changed on the phone goes into the playlist");
    } else if (g_on) {
      TellStarted(base);
    }
    base[component + 2] = kTypeInteger;
    S32(base, component + 8, uint32_t(value));
    return true;
  }
  static const uint32_t new_song = QbKey("ghwor_new_song");
  if (name == new_song) {
    const uint32_t key = NextNewSong(base);
    base[component + 2] = kTypeName;
    S32(base, component + 8, key ? key : none);
    return true;
  }
  if (name != first && name != next) return false;
  uint32_t song = 0;
  if (g_on && name == next) {
    song = phone::Server::NextAsked();
  } else if (g_on) {
    // The game's own thread: its song list can be read here.
    // Again each time that the list opens: a song played has new stars.
    static std::chrono::steady_clock::time_point last{};
    const auto now = std::chrono::steady_clock::now();
    const bool opened = now - last > std::chrono::seconds(2);
    last = now;
    // The songs converted since the start: not in the open list of the game, so they are added to the phone's.
    static std::vector<phone::Song> listed;
    static size_t told = 0;
    AddNewSongs(base);
    const bool more = g_added.size() != told;
    told = g_added.size();
    const auto tell = [] {
      std::vector<phone::Song> all = listed;
      std::unordered_set<uint32_t> have;
      for (const phone::Song& s : listed) have.insert(s.id);
      for (const phone::Song& s : g_added) {
        if (!have.contains(s.id)) all.push_back(s);
      }
      phone::Server::SetSongs(std::move(all));
    };
    std::vector<phone::Song> songs;
    const bool changed = song_search::SongsIfChanged(base, opened, songs);
    if (!changed && more) tell();
    if (changed) {
      const auto with = [&](auto has) { return std::count_if(songs.begin(), songs.end(), has); };
      REXLOG_INFO("[phone page] {} songs: {} with a source, {} a genre, {} a year, {} a length, {} played, {} stars, {} a guitar rating",
                  songs.size(), with([](const phone::Song& s) { return !s.source.empty(); }),
                  with([](const phone::Song& s) { return !s.genre.empty(); }), with([](const phone::Song& s) { return s.numbers[0] > 0; }),
                  with([](const phone::Song& s) { return s.numbers[1] > 0; }),
                  with([](const phone::Song& s) { return s.numbers[2] > 0; }), with([](const phone::Song& s) { return s.numbers[3] > 0; }),
                  with([](const phone::Song& s) { return s.numbers[4] > 0; }));
      listed = std::move(songs);
      tell();
    }
    const uint32_t limit = GlobalNode(base, limit_key);
    song = phone::Server::PollList(limit && base[limit + 2] == kTypeInteger ? L32(base, limit + 12) : 1);
    LogTrouble();
  }
  asked = song;
  if (song) REXLOG_INFO("[phone page] song {:08X} asked for", song);
  base[component + 2] = kTypeName;
  S32(base, component + 8, song ? song : none);
  return true;
}

void LogStage() {
  using namespace guest_qb;
  rex::kernel::TitleRuntime* runtime = REX_RUNTIME();
  const uint8_t* base = runtime ? runtime->GetMembase().GetBase() : nullptr;
  if (!base) return;
  // Not the song: $current_song is not set yet here. "[song start]" and "[phone page]" name it.
  const uint32_t level = GlobalNode(base, QbKey("current_level"));
  const uint32_t venue = level ? L32(base, level + 12) : 0;
  const std::string name = wor_venues::NameOf(venue);
  REXLOG_INFO("[stage] stage {:08X} {}", venue, name.empty() ? "(an imported one)" : name);
}

}  // namespace ghwor::phone_page
