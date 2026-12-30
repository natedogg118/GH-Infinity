// Where the player's data are (src/player_data.h, docs/PS5-player-data.md). Each case has a title's folder and drives of its own.
#include "player_data.h"

#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

#include "safe_file.h"

namespace fs = std::filesystem;
using namespace ghwor::player_data;

namespace {

int g_failed = 0, g_checks = 0;
std::string g_case;
fs::path g_all;

void Check(bool ok, const std::string& what) {
  ++g_checks;
  if (!ok) ++g_failed, std::printf("FAILED %s: %s\n", g_case.c_str(), what.c_str());
}
void Put(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
std::string Get(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
std::string Line(const fs::path& p, const std::string& key) {
  const std::string text = "\n" + Get(p);
  const size_t at = text.find("\n" + key + "=");
  return at == std::string::npos ? "" : text.substr(at + key.size() + 2, text.find('\n', at + 1) - at - key.size() - 2);
}

struct World {
  fs::path root, title, usb0, usb1, data;
  std::set<fs::path> gone;  // not connected
  bool own_known = true;
  std::string wish, id = "PPSA99883";
  int ids = 0;

  explicit World(const std::string& name) {
    g_case = name;
    static int number = 0;
    root = g_all / std::to_string(++number);
    usb0 = root / "mnt/usb0", usb1 = root / "mnt/usb1", data = root / "data";
    title = usb0 / "homebrew/PPSA99883";
    for (const fs::path& p : {title, usb1, data}) fs::create_directories(p);
    Put(title / "eboot.bin"), Put(title / "boot.txt", "notes\n"), Put(title / "phone/index.html"), Put(title / "ps5-env.txt", "#\n");
  }
  fs::path Usual(const fs::path& drive) const { return drive / "ghwor-infinity" / id; }
  Choice Start() {
    Console c;
    c.title = title, c.title_id = id, c.wish = wish, c.drives = {usb0, usb1, data};
    c.own_drive = [this] { return own_known ? usb0 : fs::path(); };
    c.connected = [this](const fs::path& d) { return !gone.count(d); };
    c.new_id = [this] { return "id" + std::to_string(++ids) + root.filename().string(); };
    return Choose(c);
  }
  /** Every file and folder with its content: what a start changed. */
  std::map<std::string, std::string> Snapshot() const {
    std::map<std::string, std::string> out;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
      out[e.path().string()] = e.is_directory() ? "folder" : Get(e.path()) + "@" + std::to_string((long long)(e.last_write_time().time_since_epoch().count()));
    }
    return out;
  }
  /** An update: the title's folder is replaced by a new one. */
  void Update() {
    fs::remove_all(title);
    Put(title / "eboot.bin", "new"), Put(title / "boot.txt", "notes\n");
  }
};

void In(const Choice& c, const fs::path& folder) {
  Check(c.stopped.empty(), "stopped: " + c.stopped);
  Check(c.folder == folder, "is in " + c.folder.string() + ", not in " + folder.string());
}
void Stops(World& w, const std::string& why) {
  const auto before = w.Snapshot();
  const Choice c = w.Start();
  Check(!c.stopped.empty(), "does not stop, is in " + c.folder.string());
  Check(c.stopped.find(why) != std::string::npos, "says \"" + c.stopped + "\", not \"" + why + "\"");
  Check(c.folder == w.title / "stopped", "its log is in " + c.folder.string());
  Check(w.Snapshot() == before, "a start that stops changed a file");
}

// Rule a: data in the title's folder stay there, and nothing at all is written.
void Existing() {
  for (const char* file : {"userdata/0000000000000000/41560883/00000001/save", "songs/a/notes.chart", "songs-removed/a", "dlc/pack", "assets/default.xex",
                           "assets/data/part.part", "ghwor_options.toml", "ghwor.toml"}) {
    World w(std::string("existing ") + file);
    Put(w.title / file);
    for (int i = 0; i < 2; ++i) {
      const auto before = w.Snapshot();
      const Choice c = w.Start();
      In(c, w.title);
      Check(!c.outside, "is outside");
      Check(w.Snapshot() == before, "a file changed");
    }
  }
  {
    World w("existing, and a player's folder outside");
    Put(w.title / "userdata/save"), Put(w.Usual(w.usb0) / kNote, "id=1\n");
    const auto before = w.Snapshot();
    const Choice c = w.Start();
    In(c, w.title);
    bool told = false;
    for (const std::string& line : c.log) told |= line.starts_with("not used: ");
    Check(told, "does not tell of the other folder");
    Check(w.Snapshot() == before, "a file changed");
  }
  {
    World w("existing, no title number, drive not known");
    Put(w.title / "userdata/save");
    w.id = "", w.own_known = false;
    In(w.Start(), w.title);
  }
  if (geteuid() != 0) {
    World w("existing, cannot be listed");
    Put(w.title / "userdata/save");
    fs::permissions(w.title / "userdata", fs::perms::none);
    In(w.Start(), w.title);
    fs::permissions(w.title / "userdata", fs::perms::owner_all);
  }
  {
    World w("existing, in a title's folder that cannot be written");
    Put(w.title / "userdata/save");
    fs::permissions(w.title, fs::perms::owner_read | fs::perms::owner_exec);
    In(w.Start(), w.title);
    fs::permissions(w.title, fs::perms::owner_all);
  }
}

// Rule b: a new installation.
void New() {
  {
    World w("new");
    Put(w.title / "import/disc.iso");      // not data: the first start has it
    fs::create_directories(w.title / "songs");
    const Choice c = w.Start();
    In(c, w.Usual(w.usb0));
    Check(c.outside, "is not outside");
    Check(Line(c.folder / kNote, "at") == c.folder.string() && !Line(c.folder / kNote, "id").empty(), "marker " + Get(c.folder / kNote));
    Check(Line(w.title / kNote, "place") == c.folder.string(), "record " + Get(w.title / kNote));
    Check(Line(w.title / kNote, "id") == Line(c.folder / kNote, "id"), "two numbers");
    Check(!fs::exists(c.folder / "write-test"), "the write test is still there");
    Check(std::distance(fs::directory_iterator(c.folder), {}) == 1, "more than the marker was made");
    const auto before = w.Snapshot();
    In(w.Start(), c.folder);
    Check([&] { auto after = w.Snapshot(); return after == before; }(), "the second start changed a file");
    // The purpose: an update replaces the title's folder.
    Put(c.folder / "userdata/save", "mine");
    w.Update();
    In(w.Start(), c.folder);
    Check(Get(c.folder / "userdata/save") == "mine", "the save changed");
    Check(Line(w.title / kNote, "place") == c.folder.string(), "no record after the update");
    w.Update(), w.own_known = false;
    In(w.Start(), c.folder);
  }
  {
    World w("new, another title beside it");
    Put(w.Usual(w.usb0) / kNote, "id=1\n");
    w.id = "PPSA99884";
    In(w.Start(), w.usb0 / "ghwor-infinity/PPSA99884");
    Check(Get(w.usb0 / "ghwor-infinity/PPSA99883" / kNote) == "id=1\n", "the other title's marker changed");
  }
  {
    World w("new, drive not known");
    w.own_known = false;
    In(w.Start(), w.title);
    w.own_known = true;
    In(w.Start(), w.title);  // the choice stays
  }
  {
    World w("new, the drive cannot be written");
    fs::permissions(w.usb0, fs::perms::owner_read | fs::perms::owner_exec);
    In(w.Start(), w.title);
    fs::permissions(w.usb0, fs::perms::owner_all);
    In(w.Start(), w.title);
    Check(!fs::exists(w.usb0 / kShared), "a folder outside");
  }
  {
    World w("new, neither can be written");
    fs::permissions(w.usb0, fs::perms::owner_read | fs::perms::owner_exec), fs::permissions(w.title, fs::perms::owner_read | fs::perms::owner_exec);
    In(w.Start(), w.title);
    fs::permissions(w.usb0, fs::perms::owner_all), fs::permissions(w.title, fs::perms::owner_all);
  }
  {
    World w("new, no title number");
    w.id = "";
    Stops(w, "number cannot be read");
  }
}

// Rule c: GHWOR_PLAYER_DATA.
void Wished() {
  {
    World w("wish, new");
    w.wish = " " + (w.usb1 / "my data/").string() + " ";
    const fs::path mine = w.usb1 / "my data";
    In(w.Start(), mine);
    Check(Line(w.Usual(w.usb0) / kNote, "place") == mine.string(), "the usual folder does not name it");
    const auto before = w.Snapshot();
    In(w.Start(), mine);
    Check(w.Snapshot() == before, "the second start changed a file");
    w.wish = "";
    In(w.Start(), mine);  // stable without the line
    w.Update();
    In(w.Start(), mine);  // and after an update that took the line away
    w.Update();
    fs::rename(mine, w.root / "taken away"), w.gone = {w.usb1};
    Stops(w, "not connected");
  }
  {
    World w("wish wins over data in the title's folder");
    Put(w.title / "userdata/save", "old"), Put(w.usb1 / "copy/userdata/save"), Put(w.usb1 / "copy" / kNote, "# copied by hand\n");
    w.wish = (w.usb1 / "copy").string();
    In(w.Start(), w.usb1 / "copy");
    Check(!Line(w.usb1 / "copy" / kNote, "id").empty() && Line(w.usb1 / "copy" / kNote, "at").empty(), "marker " + Get(w.usb1 / "copy" / kNote));
    Check(Get(w.title / "userdata/save") == "old", "the old save changed");
    w.wish = "";
    In(w.Start(), w.usb1 / "copy");
    // The way back in the document.
    fs::remove(w.title / kNote), fs::remove(w.title / (std::string(kNote) + ".bak"));
    In(w.Start(), w.title);
  }
  {
    World w("wish, the title's folder");
    w.wish = w.title.string() + "/";
    In(w.Start(), w.title);
    Check(!fs::exists(w.usb0 / kShared), "a folder outside");
  }
  {
    World w("wish, the title's folder, data outside");
    const Choice c = w.Start();
    Put(c.folder / "userdata/save");
    w.wish = w.title.string();
    Stops(w, "your saves are in");
    Put(w.title / "userdata/save");
    In(w.Start(), w.title);
    w.wish = "";
    In(w.Start(), w.title);
  }
  {
    World w("wish, empty, data in the title's folder");
    Put(w.title / "userdata/save");
    w.wish = (w.usb1 / "empty").string();
    Stops(w, "still in the title's folder");
    Put(w.usb1 / "empty/userdata/half");
    Stops(w, "no file player-data.txt");
  }
  {
    World w("wish, empty, data elsewhere");
    w.Start();
    w.wish = (w.usb1 / "empty").string();
    Stops(w, "which is empty");
  }
  {
    World w("wish, not possible");
    for (const std::string& bad : {std::string("relative/folder"), std::string("/"), (w.title / "userdata").string(), w.usb1.string(),
                                   (w.usb1 / "a/../b").string()}) {
      w.wish = bad;
      Stops(w, "must be the full path");
    }
  }
  {
    World w("wish, cannot be written");
    fs::permissions(w.usb1, fs::perms::owner_read | fs::perms::owner_exec);
    w.wish = (w.usb1 / "a").string();
    Stops(w, "cannot be used");
    fs::permissions(w.usb1, fs::perms::owner_all);
  }
  {
    World w("wish, no drive");
    w.gone = {w.usb1}, w.wish = (w.usb1 / "a").string();
    Stops(w, "not connected");
  }
  {
    World w("wish, the usual folder has other data");
    Put(w.Usual(w.usb0) / kNote, "id=7\nat=" + w.Usual(w.usb0).string() + "\n");
    w.wish = (w.usb1 / "a").string();
    In(w.Start(), w.usb1 / "a");
    Check(Line(w.Usual(w.usb0) / kNote, "id") == "7", "its marker changed");
  }
}

// Rule d: never a second, empty place.
void Stable() {
  {
    World w("the drive is gone");
    const Choice c = w.Start();
    Put(c.folder / "userdata/save");
    fs::rename(w.usb0 / kShared, w.root / "away");
    Stops(w, "the folder or its file player-data.txt is not there");
    w.gone = {w.usb0};
    Stops(w, "not connected");
    fs::rename(w.root / "away", w.usb0 / kShared);
    In(w.Start(), c.folder);
  }
  {
    World w("the drive has another number");
    const Choice c = w.Start();
    Put(c.folder / "userdata/save");
    fs::rename(w.usb0 / kShared, w.usb1 / kShared);
    In(w.Start(), w.Usual(w.usb1));
    Check(Line(w.title / kNote, "place") == w.Usual(w.usb1).string(), "the record is the old one");
    // Another drive with a folder of its own at the first place.
    fs::remove(w.title / (std::string(kNote) + ".bak"));
    Put(w.title / kNote, "id=" + Line(w.Usual(w.usb1) / kNote, "id") + "\nplace=" + w.Usual(w.usb0).string() + "\n");
    Put(w.Usual(w.usb0) / kNote, "id=other\n");
    In(w.Start(), w.Usual(w.usb1));
  }
  {
    World w("another drive");
    const Choice c = w.Start();
    Put(c.folder / kNote, "id=other\n");
    Stops(w, "another number");
  }
  {
    World w("read-only later");
    const Choice c = w.Start();
    Put(c.folder / "userdata/save");
    fs::permissions(c.folder, fs::perms::owner_read | fs::perms::owner_exec);
    Stops(w, "cannot write there");
    fs::permissions(c.folder, fs::perms::owner_all);
    In(w.Start(), c.folder);
  }
  {
    World w("half made: folders only");
    fs::create_directories(w.Usual(w.usb0) / "write-test");
    Put(w.Usual(w.usb0) / "write-test/a.txt.new"), Put(w.Usual(w.usb0) / "player-data.txt.new", "# Gui");
    In(w.Start(), w.Usual(w.usb0));
    Check(!fs::exists(w.Usual(w.usb0) / "player-data.txt.new") && !fs::exists(w.Usual(w.usb0) / "write-test"), "leftovers");
  }
  {
    World w("half made: data without a marker");
    Put(w.Usual(w.usb0) / "userdata/save");
    Stops(w, "no file player-data.txt");
    w.own_known = false;
    Stops(w, "no file player-data.txt");
  }
  {
    World w("the power went while the marker was changed");
    const Choice c = w.Start();
    fs::rename(c.folder / kNote, c.folder / "player-data.txt.bak");
    In(w.Start(), c.folder);
  }
  {
    World w("made, but no record yet");
    const Choice c = w.Start();
    fs::remove(w.title / kNote);
    In(w.Start(), c.folder);
  }
  {
    World w("two drives, no record");
    Put(w.Usual(w.usb1) / kNote, "id=1\n"), Put(w.Usual(w.data) / kNote, "id=2\n");
    Stops(w, "Two folders have saves");
    Put(w.Usual(w.usb0) / kNote, "id=3\n");
    In(w.Start(), w.Usual(w.usb0));  // the title's own drive
  }
  {
    World w("the title moved to another drive");
    Put(w.Usual(w.usb1) / kNote, "id=1\n");
    In(w.Start(), w.Usual(w.usb1));
  }
  if (geteuid() != 0) {
    World w("a record that cannot be read");
    w.Start();
    fs::permissions(w.title / kNote, fs::perms::none);
    Stops(w, "cannot be read");
    fs::permissions(w.title / kNote, fs::perms::owner_all);
  }
  {
    World w("data in both, a record outside");
    const Choice c = w.Start();
    Put(w.title / "userdata/save");
    In(w.Start(), c.folder);
  }
}

void Drives() {
  World w("which drive");
  const std::vector<fs::path> drives = {w.usb0, w.usb1, w.data};
  const std::string token = "player data: this start is 123";
  Check(FindOwnDrive(drives, w.id, "", token).empty(), "found without the token");
  Put(w.usb1 / "homebrew/PPSA99883/boot.txt", "a\n" + token + "\n");
  Check(FindOwnDrive(drives, w.id, "", token) == w.usb1, "by the title's number");  // usb0 has the same title, without the token
  Check(FindOwnDrive(drives, w.id, w.title, token) == w.usb1, "the system names the wrong one");
  Check(FindOwnDrive(drives, w.id, "", "").empty(), "an empty token");
  fs::rename(w.usb1 / "homebrew/PPSA99883", w.data / "somewhere");
  Check(FindOwnDrive(drives, w.id, "", token).empty(), "found in a folder that is not looked at");
  Check(FindOwnDrive(drives, w.id, w.data / "somewhere", token) == w.data, "by what the system says");
  Check(FindOwnDrive(drives, w.id, "/system_ex/app/PPSA99883", token).empty(), "a step between");
  fs::create_directories(w.usb0 / "games"), fs::rename(w.data / "somewhere", w.usb0 / "games/PPSA99883");
  Check(FindOwnDrive(drives, w.id, "/system_ex/app/PPSA99883", token) == w.usb0, "a step between, a known folder");

  Check(TitleId("{\"a\": 1, \"titleId\" : \"PPSA99883\", \"b\": 2}") == "PPSA99883", "the title's number");
  for (const char* bad : {"", "{}", "\"titleId\"", "\"titleId\": 5", "\"titleId\": \"PPSA9988\"", "\"titleId\": \"../../../a\"", "\"titleId\": \"PPSA99883",
                          "\"titleId\": \"PPSA998831\""}) {
    Check(TitleId(bad).empty(), std::string("a title's number in ") + bad);
  }
}

void Paths() {
  World w("the lists' paths");
  const fs::path f = w.Usual(w.usb0), user = f / "userdata", game = user / "0000000000000000/41560883";
  const std::string t = w.title.string(), n = f.string();
  const auto library = [](const std::string& at) {
    return "\xEF\xBB\xBF[song]\r\nid=ch_1\r\ntitle=A " "x/app0/songs/ b\r\nfolder=" + at + "/songs/A | b\r\nstem=song|" + at + "/songs/A | b/song.ogg\r\nfile=data\\songs\\ch_1|charts\\ch_1.pak.z|12\r\n"
           "bank=1|" + at + "/songs/B/1.fsb|99|x\r\npackage=/mnt/usb5/rb\r\n";
  };
  Put(user / "clonehero/library.txt", library(t));
  Put(user / "clonehero/ids.txt", "hash\tch_1\n");
  Put(game / "content_packages.txt", "# of " + t + "/dlc turned on\r\n" + t + "/dlc/A\r\n/mnt/usb3/dlc/B\r\n");
  Put(user / "Mods/imported-gh5/highways.txt", "# list\n" + t + "/userdata/Highways/a.png\n");
  Put(user / "import-done.txt", "123 " + t + "/import/x.iso\n");
  Put(f / kNote, "id=5\n");
  Check(FollowMove(f, w.title).size() == 4, "files changed");
  Check(Get(user / "clonehero/library.txt") == library(n), "library.txt: " + Get(user / "clonehero/library.txt"));
  Check(Get(user / "clonehero/library.txt.bak") == library(t), "the previous library.txt is not kept");
  Check(Get(game / "content_packages.txt") == "# of " + n + "/dlc turned on\r\n" + n + "/dlc/A\r\n/mnt/usb3/dlc/B\r\n", "content_packages.txt");
  Check(Get(user / "Mods/imported-gh5/highways.txt") == "# list\n" + n + "/userdata/Highways/a.png\n", "highways.txt");
  Check(Get(user / "import-done.txt") == "123 " + n + "/import/x.iso\n", "import-done.txt");
  Check(Get(user / "import-index.txt") == "0\n", "the song index is not asked for");
  Check(Line(f / kNote, "at") == n && Line(f / kNote, "id") == "5", "marker " + Get(f / kNote));
  auto before = w.Snapshot();
  Check(FollowMove(f, w.title).empty() && w.Snapshot() == before, "done twice");

  // On another drive, and into a folder below the old one.
  fs::path now = f;
  for (const fs::path& to : {w.usb1 / "ghwor-infinity/PPSA99883", w.usb1 / "ghwor-infinity/PPSA99883-b", w.usb1 / "ghwor-infinity/PPSA99883-b/deep"}) {
    fs::rename(now, w.root / "carried"), fs::create_directories(to.parent_path()), fs::rename(w.root / "carried", to);
    now = to;
    Check(!FollowMove(to, w.title).empty(), "not changed");
    Check(Get(to / "userdata/clonehero/library.txt") == library(to.string()), "library.txt in " + to.string());
    // Stopped before the marker: again, and nothing doubles.
    Put(to / kNote, "id=5\nat=" + to.parent_path().string() + "\n");
    FollowMove(to, w.title);
    Check(Get(to / "userdata/clonehero/library.txt") == library(to.string()), "changed twice in " + to.string());
  }

  World r("a list that cannot be changed");
  const fs::path g = r.Usual(r.usb0);
  Put(g / "userdata/clonehero/library.txt", library(r.title.string())), Put(g / kNote, "id=5\n");
  ghwor::safe_file::calls.sync = [](std::FILE*) {  // only the first file
    static int calls = 0;
    return calls++ ? 0 : (errno = ENOSPC, -1);
  };
  FollowMove(g, r.title);
  ghwor::safe_file::calls = {};
  Check(Get(g / "userdata/clonehero/library.txt") == library(r.title.string()), "half a list");
  Check(Get(g / kNote) == "id=5\n", "the marker says it is done");
  FollowMove(g, r.title);
  Check(Get(g / "userdata/clonehero/library.txt") == library(g.string()), "not done at the next start");
}

}  // namespace

int main() {
  char folder[] = "/tmp/player-data-test-XXXXXX";
  g_all = fs::canonical(mkdtemp(folder));
  Existing(), New(), Wished(), Stable(), Drives(), Paths();
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  fs::remove_all(g_all);  // only this test's own folder
  return g_failed ? 1 : 0;
}
