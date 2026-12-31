// game-import-test - src/game_import.cpp with a converter of its own: list, convert, wait, go live, switch off and on, faults.
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>

#include "game_import.h"

namespace fs = std::filesystem;
using namespace ghwor::game_import;

namespace {
int g_bad = 0;
fs::path g_root;
bool g_index_fails = false;
std::string g_log;
void Check(bool ok, const char* what) {
  if (!ok) ++g_bad, std::printf("BAD %s\n", what);
}
std::string Read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
void Put(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
const char* kSongs = "0000000000000000/41560883/00000002";
fs::path U(const std::string& p) { return g_root / "userdata" / p; }

std::vector<game_convert::Game> Games() {
  return {{"gh5", "Guitar Hero 5", "imported-gh5", "imported-songs-gh5", 1, 0, 1, {}}, {"bh", "Band Hero", "imported-bh", "imported-songs-bh", 1, 1, 1, {}},
          {"gh3", "Guitar Hero III", "imported-gh3", "none", 0, 0, 2, "Disc 3"},
          {"gh2", "Guitar Hero II", "imported-gh2", "imported-songs-gh2", 0, 0, 2, "Disc 2"}};
}
std::string FindGame(const fs::path& p) {
  const std::string t = Read(p);
  if (t == "throw") throw std::runtime_error("bad disc");
  return t.substr(0, t.find(' ')) == "bh" ? "bh" : t.starts_with("gh5") ? "gh5" : t.starts_with("gh3") ? "gh3" : t.starts_with("gh2") ? "gh2" : "";
}
game_convert::Result Convert(const std::string& id, const fs::path& from, const fs::path&, const fs::path& out,
                             const std::function<void(int, int)>& progress, const std::atomic<bool>& cancel) {
  for (int i = 0; i < 20; ++i) {
    progress(i, 20);
    if (cancel) return {.ok = false, .error = "cancelled"};
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  const std::string text = Read(from);
  Put(out / "userdata/Mods/imported-x", "half");
  fs::remove(out / "userdata/Mods/imported-x");
  if (text.ends_with("broken")) throw std::runtime_error("the file ends too early");
  if (id == "gh2") {
    for (int i = 0; i < 10; ++i) Put(out / "songs/Disc 2" / ("song" + std::to_string(i)) / "notes.chart", text);
    Put(out / "userdata/Mods/imported-gh2/readme.txt", text);
    return {.ok = true, .songs = 10};
  }
  Put(out / "userdata/Mods" / ("imported-" + id) / "files/a", text);
  Put(out / "userdata/Mods" / ("imported-" + id) / "highways.txt", "# list\n" + (out / "userdata/Highways/H.png").string() + "\n");
  Put(out / "userdata/Highways/H.png", text);
  if (id == "gh3") {
    for (int i = 0; i < 10; ++i) Put(out / "songs/Disc 3" / ("song" + std::to_string(i)) / "notes.chart", text);
    return {.ok = true, .songs = 10};
  }
  Put(out / "userdata" / kSongs / ("imported-songs-" + id) / "s", text);
  return {.ok = true, .venues = 1, .songs = 1};
}
std::string Index(const fs::path&, const fs::path&, const fs::path&) {
  if (g_index_fails) return "nothing";  // writes nothing
  std::string all;
  for (const auto& e : fs::directory_iterator(U(kSongs))) all += e.path().filename().string() + " ";
  Put(U(kSongs) / "gxnova-dlc-index/i", all);
  return "ok";
}
int g_there = 0, g_gone = 0;
std::string g_songs_error;
std::string Songs(const std::vector<fs::path>& folders) {
  if (folders.size() > 10) return "too many";
  for (const fs::path& p : folders) ++(fs::exists(p / "notes.chart") ? g_there : g_gone);
  return g_songs_error;
}
fs::path RockBandPlace(const std::string& name) { return g_root / "songs/Downloads" / name; }
const Converter kConverter{Games, FindGame, Convert, Index, Songs,
                           [](const fs::path& p) { return p.filename().string().starts_with("RB") ? std::vector<std::string>{"Beat It"} : std::vector<std::string>{}; },
                           RockBandPlace, [](const fs::path& p, const std::string& name) { fs::create_directories(RockBandPlace(name).parent_path()); fs::rename(p, RockBandPlace(name)); }};
void Line(const std::string& s) { g_log += s + "\n"; }
std::string State() { return Handle("GET", "/imports", "").second; }
bool Wait(const std::string& text) {
  for (int i = 0; i < 400; ++i) {
    if (State().find(text) != std::string::npos) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  std::printf("never: %s\n%s\n", text.c_str(), State().c_str());
  return false;
}
int Post(const std::string& path, const std::string& body = "") { return Handle("POST", path, body).first; }
}  // namespace

int main() {
  g_root = fs::temp_directory_path() / ("game-import-test-" + std::to_string(getpid()));
  const Folders folders{g_root, g_root / "assets", g_root / "dlc", {g_root / "usb0", g_root / "usb1"}};
  Put(U("Mods/enabled.txt"), "imported-gh5\nnew-menus\n");
  Put(U("Mods/imported-gh5/files/a"), "old");
  Put(U(std::string(kSongs) + "/imported-songs-gh5/s"), "old");
  Put(U(std::string(kSongs) + "/gxnova-dlc-index/i"), "old index");
  Put(U("0000000000000000/41560883/content_packages.txt"), "# list\n/app0/dlc/A\n");
  Put(U("0000000000000000/41560883/save"), "save");
  Put(g_root / "import/bh.iso", "bh disc");
  Put(g_root / "import/g \"5\".iso", "gh5 disc");
  Put(g_root / "import/cut.iso", "bh broken");
  Put(g_root / "import/bad.iso", "throw");
  Put(g_root / "import/other.iso", "halo");

  const auto package = [](const char* magic, unsigned char title) {
    std::string p(0x600, '\0');
    p.replace(0, 4, magic, 4);
    p[0x347] = 2, p[0x360] = 0x41, p[0x361] = 0x56, p[0x362] = 0x08, p[0x363] = char(title);
    const std::string name = "Queen Pack";
    for (size_t i = 0; i < name.size(); ++i) p[0x412 + 2 * i] = name[i];
    return p;
  };
  Put(g_root / "usb1/PACK", package("LIVE", 0x83));
  Put(g_root / "usb1/HAVE", package("CON ", 0x40));
  Put(g_root / "dlc/HAVE", package("CON ", 0x40));
  Put(g_root / "usb1/HALO", package("LIVE", 0x01));
  Put(g_root / "usb1/RB_rb3con", package("CON ", 0x14));
  Put(g_root / "usb1/photo.jpg", "x");
  Put(g_root / "usb1/folder/deep.iso", "bh disc");
  Put(g_root / "usb1/STICK.ISO", "bh disc");

  ApplyAtStart(folders, kConverter, Line);
  Check(!fs::exists(U("import-replaced")) && Read(U(std::string(kSongs) + "/gxnova-dlc-index/i")) == "old index", "a start with nothing to do changes nothing");
  Start(folders, kConverter, Line);
  Check(Wait("\"name\":\"other.iso\",\"usb\":false,\"bytes\":4,\"game\":\"\""), "another game's disc has no game");
  Check(Wait("\"name\":\"bh.iso\",\"usb\":false,\"bytes\":7,\"game\":\"bh\""), "the disc's game");
  Check(Wait("\"name\":\"bad.iso\",\"usb\":false,\"bytes\":5,\"game\":\"\""), "a disc that cannot be read");
  Check(Post("/imports/start", (g_root / "import/other.iso").string()) == 409, "no import of another game");
  Check(Wait("\"name\":\"STICK.ISO\",\"usb\":true,\"bytes\":7,\"game\":\"bh\""), "a disc on a stick");
  Check(State().find("\"dlc\":\"Queen Pack\",\"have\":false") != std::string::npos && State().find("\"dlc\":\"Queen Pack\",\"have\":true") != std::string::npos, "packages, one there already");
  Check(State().find("HALO") == std::string::npos && State().find("photo") == std::string::npos && State().find("deep") == std::string::npos, "nothing else of the stick");
  Check(Post("/imports/dlc") == 200 && Wait("\"state\":\"ready\""), "the packages are copied");
  Check(Read(g_root / "dlc/PACK") == package("LIVE", 0x83) && !fs::exists(g_root / "dlc/HALO") && State().find("\"index\":true") != std::string::npos, "whole, and the next start makes the index");
  Check(Read(g_root / "songs/Downloads/RB_rb3con") == package("CON ", 0x14) && !fs::exists(g_root / "dlc/RB_rb3con") &&
            State().find("\"done\":2,\"songs\":1") != std::string::npos, "a Rock Band package goes to the songs");
  Check(Wait("\"scanning\":false") && Post("/imports/dlc") == 409, "and not twice");
  Check(Post("/imports/start", "../userdata/save") == 409, "only files of the list");

  Check(Post("/imports/start", (g_root / "import/cut.iso").string()) == 200 && Post("/imports/start", (g_root / "import/bh.iso").string()) == 409, "one at a time");
  Check(Wait("\"state\":\"failed\"") && State().find("ends too early") != std::string::npos, "a broken disc fails with its reason");
  Check(!fs::exists(U("import-work/bh")) && !fs::exists(U("Mods/imported-bh")), "and leaves nothing");

  Check(Post("/imports/start", (g_root / "import/bh.iso").string()) == 200, "start");
  SetPlaying(true);
  Check(Wait("\"state\":\"waiting\""), "it waits while a song plays");
  SetPlaying(false);
  Check(Wait("\"state\":\"ready\""), "ready");
  Check(!fs::exists(U("Mods/imported-bh")), "nothing live before the next start");
  Check(Post("/imports/delete", (g_root / "import/bh.iso").string()) == 409, "a converted image cannot be deleted before that");
  Check(Post("/imports/start", (g_root / "import/g \"5\".iso").string()) == 200, "the second game");
  Post("/imports/cancel");
  Check(Wait("\"state\":\"cancelled\"") && !fs::exists(U("import-work/gh5")), "cancelled");
  Check(Post("/imports/start", (g_root / "import/g \"5\".iso").string()) == 200 && Wait("\"state\":\"ready\""), "and again");

  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U("Mods/enabled.txt")) == "imported-gh5\nimported-bh\nnew-menus\n", "the packs' order");
  Check(Read(U("Mods/imported-bh/files/a")) == "bh disc" && Read(U("Mods/imported-gh5/files/a")) == "gh5 disc", "both live");
  Check(Read(U("Mods/imported-bh/highways.txt")) == "# list\n" + U("Highways/H.png").string() + "\n", "the highways' paths");
  Check(Read(U(std::string(kSongs) + "/gxnova-dlc-index/i")).find("imported-songs-bh") != std::string::npos, "the index has the songs");
  int old = 0;
  for (const auto& e : fs::recursive_directory_iterator(U("import-replaced"))) old += e.is_regular_file() && Read(e.path()) == "old";
  Check(old == 2, "the old files are kept");
  Check(!fs::exists(U("import-work/bh.txt")) && !fs::exists(U("import-index.txt")) && !fs::exists(U("import-work/bh")), "no work left");
  Check(Read(U("0000000000000000/41560883/save")) == "save", "the saves");

  const std::string image = (g_root / "import/bh.iso").string(), stick = (g_root / "usb1/STICK.ISO").string();
  Post("/imports/scan");
  Check(Wait("\"scanning\":false") && Wait("\"name\":\"bh.iso\",\"usb\":false,\"bytes\":7,\"game\":\"bh\",\"dlc\":\"\",\"have\":true"), "the image's import is in place");
  Check(Post("/imports/delete", stick) == 409 && Post("/imports/delete", U("0000000000000000/41560883/save").string()) == 409 &&
            Post("/imports/delete", (g_root / "usb1/HAVE").string()) == 409 && fs::exists(stick), "no other file can be deleted");
  Put(image, "bh disc 2");
  Check(Post("/imports/delete", image) == 409 && fs::exists(image), "nor another image under its name");
  Put(image, "bh disc");
  Check(Post("/imports/delete", image) == 200 && !fs::exists(image) && State().find("bh.iso") == std::string::npos, "the image is deleted");
  Check(fs::exists(U("Mods/imported-bh/files/a")), "the import stays");

  Check(Post("/imports/switch/bh", "off") == 200 && State().find("\"on\":true,\"asked\":false") != std::string::npos, "off, asked for");
  Post("/imports/switch/bh", "on");
  Check(State().find("\"asked\":false") == std::string::npos, "taken back");
  Post("/imports/switch/bh", "off");
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U("Mods/enabled.txt")) == "imported-gh5\nnew-menus\n" && fs::exists(U("import-off/imported-songs-bh/s")) &&
            Read(U(std::string(kSongs) + "/gxnova-dlc-index/i")).find("bh") == std::string::npos, "off");
  Post("/imports/switch/bh", "on");
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U("Mods/enabled.txt")) == "imported-gh5\nimported-bh\nnew-menus\n" && fs::exists(U(std::string(kSongs) + "/imported-songs-bh/s")), "on again");

  g_index_fails = true;
  const std::string index = Read(U(std::string(kSongs) + "/gxnova-dlc-index/i"));
  Post("/imports/switch/bh", "off");
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U(std::string(kSongs) + "/gxnova-dlc-index/i")) == index, "a failed index leaves the old one");
  g_index_fails = false;
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U(std::string(kSongs) + "/gxnova-dlc-index/i")).find("bh") == std::string::npos && !fs::exists(U("import-index.txt")), "the next start makes it");

  Put(U("import-work/bh.txt"), "tried 2 x\n");
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U("import-work/bh.txt")).starts_with("failed"), "no endless tries");
  // A game with song folders: they are in the library before the restart, its characters after it.
  const fs::path disc = g_root / "songs/Disc 3";
  Put(g_root / "import/three.iso", "gh3 disc");
  Put(disc / "song3/notes.chart", "the player's");
  Post("/imports/scan"), Check(Wait("\"game\":\"gh3\""), "gh3 found");
  const std::string three = (g_root / "import/three.iso").string();
  g_songs_error = "no library";
  Check(Post("/imports/start", three) == 200 && Wait("the songs: no library"), "a library error is told");
  g_songs_error = "", g_there = g_gone = 0;
  Check(Post("/imports/start", three) == 200 && Wait("\"state\":\"ready\""), "gh3 converted");
  Check(g_there == 10 && g_gone == 0, "ten folders to the library");
  Check(Read(disc / "song0/notes.chart") == "gh3 disc" && Read(disc / "song3/notes.chart") == "the player's", "song folders in place, an old one kept");
  Check(!fs::exists(U("import-work/gh3/songs")), "no song folders left in the work folder");
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U("Mods/enabled.txt")).find("imported-gh3") != std::string::npos, "gh3 characters on");
  Check(Post("/imports/switch/gh3", "off") == 200, "gh3 off asked");
  ApplyAtStart(folders, kConverter, Line);
  Check(g_gone == 10 && !fs::exists(disc / "song0") && fs::exists(U("import-off/songs/Disc 3/song0/notes.chart")), "gh3 songs off");
  Check(Post("/imports/switch/gh3", "on") == 200, "gh3 on asked");
  ApplyAtStart(folders, kConverter, Line);
  Check(g_there == 20 && fs::exists(disc / "song0/notes.chart"), "gh3 songs on again");
  // Guitar Hero II: song folders only, and a pack without files.
  const fs::path disc2 = g_root / "songs/Disc 2";
  const std::string two = (g_root / "import/two.iso").string();
  Put(two, "gh2 broken");
  Post("/imports/scan"), Check(Wait("\"game\":\"gh2\""), "gh2 found");
  Check(Post("/imports/start", two) == 200 && Wait("\"state\":\"failed\""), "a damaged gh2 image fails");
  Check(!fs::exists(disc2) && !fs::exists(U("import-work/gh2")) && !fs::exists(U("import-work/gh2.txt")), "and leaves nothing");
  Put(two, "gh2 disc");
  Check(Post("/imports/start", two) == 200 && Post("/imports/cancel") == 200 && Wait("\"state\":\"cancelled\""), "gh2 cancelled");
  Check(!fs::exists(disc2) && !fs::exists(U("import-work/gh2")), "and leaves nothing either");
  g_there = g_gone = 0;
  Check(Post("/imports/start", two) == 200 && Wait("\"state\":\"ready\"") && g_there == 10, "gh2 converted");
  const std::string content = Read(U(std::string(kSongs) + "/imported-songs-gh5/s"));
  ApplyAtStart(folders, kConverter, Line);
  Check(Read(U("Mods/enabled.txt")).find("imported-gh2") != std::string::npos && fs::exists(U("Mods/imported-gh2/readme.txt")), "gh2 on");
  Check(!content.empty() && Read(U(std::string(kSongs) + "/imported-songs-gh5/s")) == content, "the other games' songs stay");
  Check(Post("/imports/switch/gh2", "off") == 200, "gh2 off asked");
  ApplyAtStart(folders, kConverter, Line);
  Check(g_gone == 10 && !fs::exists(disc2 / "song0") && fs::exists(disc / "song0/notes.chart"), "gh2 songs off, gh3's stay");
  fs::remove_all(g_root);
  std::printf(g_bad ? "FAILED\n%s" : "every check passed\n", g_log.c_str());
  return g_bad != 0;
}
