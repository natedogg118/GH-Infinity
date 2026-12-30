// player_data - see player_data.h.
#include "player_data.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <optional>
#include <set>
#include <system_error>

#include "safe_file.h"

namespace ghwor::player_data {

namespace fs = std::filesystem;

namespace {

std::string Text(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return {s.begin(), s.end()};
}
fs::path Path(std::string_view s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string_view Trim(std::string_view s) {
  const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!s.empty() && space(s.front())) s.remove_prefix(1);
  while (!s.empty() && space(s.back())) s.remove_suffix(1);
  return s;
}

/** Without "." and without a separator at the end, so that two spellings of a folder are equal. */
fs::path Clean(const fs::path& p) {
  fs::path out = p.lexically_normal();
  if (!out.has_filename() && out != out.root_path()) out = out.parent_path();
  return out;
}
/** What is left of `p` below `folder`; nothing when it is not in it. */
std::optional<fs::path> Below(const fs::path& p, const fs::path& folder) {
  const auto [a, b] = std::mismatch(folder.begin(), folder.end(), p.begin(), p.end());
  if (a != folder.end()) return std::nullopt;
  fs::path rest;
  for (auto it = b; it != p.end(); ++it) rest /= *it;
  return rest;
}

struct Note {
  enum class Is { kAbsent, kHere, kDenied, kBroken } is = Is::kAbsent;  // kDenied: a title may not look there
  std::string id;
  fs::path place;  // the record: the folder chosen. A marker: the data are not here but there
  fs::path at;     // a marker: where the folder was at the last start
  bool here() const { return is == Is::kHere; }
};

Note::Is Failed(int error) {
  if (error == ENOENT || error == ENOTDIR) return Note::Is::kAbsent;
  return error == EPERM || error == EACCES ? Note::Is::kDenied : Note::Is::kBroken;
}

Note Read(const fs::path& folder) {
  Note note;
  std::string text;
  const fs::path file = folder / kNote;
  // The previous one when the power went between safe_file's two renames.
  for (const fs::path& from : {file, safe_file::Previous(file)}) {
    errno = 0;
    std::FILE* const in = std::fopen(from.c_str(), "rb");
    if (!in) {
      note.is = Failed(errno);
      if (note.is == Note::Is::kAbsent) continue;
      return note;
    }
    char block[1024];
    for (size_t n; (n = std::fread(block, 1, sizeof block, in)) > 0 && text.size() < 65536;) text.append(block, n);
    note.is = std::ferror(in) ? Note::Is::kBroken : Note::Is::kHere;
    std::fclose(in);
    break;
  }
  for (std::string_view rest = text; !rest.empty();) {
    const size_t end = std::min(rest.find('\n'), rest.size());
    const std::string_view line = Trim(rest.substr(0, end));
    rest.remove_prefix(std::min(end + 1, rest.size()));
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string_view::npos) continue;
    const std::string_view key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
    if (key == "id") note.id = value;
    if (key == "place") note.place = Clean(Path(value));
    if (key == "at") note.at = Clean(Path(value));
  }
  return note;
}

std::string WriteMarker(const fs::path& folder, const std::string& id, const fs::path& at) {
  return safe_file::Replace(folder / kNote, "# GH: Infinity. The player's saves, songs and imports are in this folder.\n"
                            "# Do not delete this file: without it the game does not use the folder.\nid=" + id + "\nat=" + Text(at) + "\n", true);
}
std::string WritePointer(const fs::path& folder, const std::string& id, const fs::path& place) {
  return safe_file::Replace(folder / kNote, "# GH: Infinity. The player's data are in the folder below, chosen in ps5-env.txt.\n"
                            "id=" + id + "\nplace=" + Text(place) + "\n", true);
}
std::string WriteRecord(const fs::path& title, const std::string& id, const fs::path& place) {
  return safe_file::Replace(title / kNote, "# GH: Infinity. The folder with the player's saves, songs and imports.\n"
                            "id=" + id + "\nplace=" + Text(place) + "\n", true);
}

enum class Data { kNo, kYes, kUnknown };

Data DataIn(const fs::path& folder) {
  Data out = Data::kNo;
  for (const char* name : {"userdata", "assets", "songs", "songs-removed", "dlc"}) {
    std::error_code ec;
    fs::directory_iterator it(folder / name, ec);
    for (const fs::directory_iterator end; !ec && it != end; it.increment(ec)) {
      if (!Text(it->path().filename()).starts_with('.')) return Data::kYes;
    }
    if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory) out = Data::kUnknown;
  }
  for (const char* name : {"ghwor_options.toml", "ghwor.toml"}) {
    std::error_code ec;
    const bool there = fs::exists(folder / name, ec);
    if (there) return Data::kYes;
    if (ec) out = Data::kUnknown;
  }
  return out;
}

/** Everything the game does with its files, tried once. Empty when all of it works. */
std::string TryWriting(const fs::path& folder) {
  const fs::path in = folder / "write-test", file = in / "a.txt", renamed = in / "b.txt";
  const std::string text = "a test of the drive, it can be deleted\n";
  std::error_code ec, clean;
  fs::create_directories(in, ec);
  std::string error = ec ? "no folder can be made: " + ec.message() : "";
  if (error.empty()) {
    if (const std::string e = safe_file::Replace(file, text, false); !e.empty()) error = "no file can be written: " + e;
  }
  if (error.empty()) {
    fs::rename(file, renamed, ec);
    if (ec) error = "no file can be renamed: " + ec.message();
    else if (safe_file::Read(renamed).value_or("") != text) error = "a file is not read back as it was written";
  }
  fs::remove(file, clean), fs::remove(renamed, clean);
  if (!fs::remove(in, ec) && error.empty()) error = "no folder can be deleted: " + ec.message();
  return error;
}

class Chooser {
 public:
  explicit Chooser(const Console& c) : c_(c), usual_(fs::path(kShared) / c.title_id) {}

  Choice Run() {
    if (const std::string_view wish = Trim(c_.wish); !wish.empty()) return Wish(Path(wish));
    const Note record = Read(c_.title);
    if (record.here() && !record.place.empty()) {
      Say("the record names " + Text(record.place));
      if (record.place == c_.title) return Title();
      if (DataIn(c_.title) != Data::kNo) Say("data in the title's folder too: not used");
      return Known(record.place, record.id, true);
    }
    if (const Data data = DataIn(c_.title); data != Data::kNo) {
      Say(data == Data::kYes ? "data in the title's folder: used there, as before" : "the title's folder cannot be listed: used as before");
      for (const fs::path& drive : c_.drives) {
        if (!c_.title_id.empty() && Read(drive / usual_).here()) Say("not used: another player's folder in " + Text(drive / usual_));
      }
      return Title();
    }
    if (record.is != Note::Is::kAbsent) {
      return Stop("The file player-data.txt in the title's folder cannot be read. It says where your saves are.");
    }
    if (c_.title_id.empty()) return Stop("The title's number cannot be read (sce_sys/param.json). Without it your saves cannot be found.");
    return Search();
  }

 private:
  void Say(std::string line) { out_.log.push_back(std::move(line)); }

  Choice Title() {
    out_.folder = c_.title;
    return out_;
  }
  Choice Stop(const std::string& why) {
    out_.folder = c_.title / "stopped";
    out_.stopped = why;
    Say("STOPPED: " + why);
    return out_;
  }
  Choice Outside(const fs::path& folder) {
    out_.folder = folder, out_.outside = true;
    return out_;
  }

  fs::path DriveOf(const fs::path& p) const {
    for (const fs::path& drive : c_.drives) {
      if (Below(p, drive)) return drive;
    }
    return {};
  }
  bool Connected(const fs::path& p) const {
    const fs::path drive = DriveOf(p);
    return drive.empty() || c_.connected(drive);
  }

  void Record(const std::string& id, const fs::path& place) {
    if (const Note old = Read(c_.title); old.here() && old.id == id && old.place == place) return;
    if (const std::string e = WriteRecord(c_.title, id, place); !e.empty()) Say("the record was not written: " + e);
  }

  /** The folder has a marker and it is the right one. */
  Choice Use(const fs::path& folder, Note marker) {
    if (const std::string e = TryWriting(folder); !e.empty()) {
      return Stop("Your saves are in " + Text(folder) + ", but the game cannot write there (" + e + ").");
    }
    if (marker.id.empty()) {  // made by hand. Its place stays open: FollowMove
      marker.id = c_.new_id();
      if (const std::string e = WriteMarker(folder, marker.id, marker.at); !e.empty()) {
        return Stop("Your saves are in " + Text(folder) + ", but player-data.txt cannot be written there (" + e + ").");
      }
    }
    Record(marker.id, folder);
    return Outside(folder);
  }

  /** A place that was chosen before. `move`: it may be on another drive now. */
  Choice Known(const fs::path& place, const std::string& id, bool move) {
    const Note marker = Read(place);
    const bool pointer = marker.here() && !marker.place.empty();
    if (marker.here() && !pointer && (marker.id == id || id.empty() || marker.id.empty())) return Use(place, marker);
    if (const fs::path drive = DriveOf(place); move && !id.empty() && !drive.empty()) {
      const fs::path rest = *Below(place, drive);
      for (const fs::path& other : c_.drives) {
        if (other == drive) continue;
        const Note there = Read(other / rest);
        if (!there.here() || there.id != id || !there.place.empty()) continue;
        Say("now on another drive: " + Text(other / rest));
        return Use(other / rest, there);
      }
    }
    if (marker.here()) {
      return Stop("The folder " + Text(place) + " is not the one that this game used last (another number in player-data.txt). Is another drive connected?");
    }
    if (marker.is != Note::Is::kAbsent) return Stop("The folder " + Text(place) + " with your saves cannot be read.");
    if (!Connected(place)) return Stop("The drive with your saves is not connected: " + Text(place) + ". Connect it and start the game again.");
    return Stop("Your saves should be in " + Text(place) + ", but the folder or its file player-data.txt is not there. Is the right drive connected?");
  }

  /** A new folder, the marker last. Empty when it is ready. */
  std::string Create(const fs::path& folder, const std::string& id) {
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) return ec.message();
    if (std::string e = TryWriting(folder); !e.empty()) return e;
    if (std::string e = WriteMarker(folder, id, folder); !e.empty()) return e;
    return Read(folder).id == id ? "" : "player-data.txt is not read back as it was written";
  }

  /** GHWOR_PLAYER_DATA. */
  Choice Wish(const fs::path& given) {
    const fs::path place = Clean(given);
    Say("ps5-env.txt asks for " + Text(place));
    const bool up = std::find(given.begin(), given.end(), fs::path("..")) != given.end();
    if (!place.is_absolute() || place == place.root_path() || up || (place != c_.title && Below(place, c_.title)) || DriveIs(place)) {
      return Stop("GHWOR_PLAYER_DATA in ps5-env.txt must be the full path of a folder outside the title's folder, or /app0. It is: " + Text(given));
    }
    const Note record = Read(c_.title);
    const bool elsewhere = record.here() && !record.place.empty() && record.place != place;
    const bool title_empty = DataIn(c_.title) == Data::kNo;
    if (place == c_.title) {
      if (elsewhere && title_empty) return Stop("ps5-env.txt asks for the title's folder, but your saves are in " + Text(record.place) + ".");
      if (elsewhere) Record("", place);
      return Title();
    }
    const Note marker = Read(place);
    if (marker.here() && !marker.place.empty()) return Stop("The folder " + Text(place) + " only names another one: " + Text(marker.place) + ".");
    if (marker.is == Note::Is::kBroken || marker.is == Note::Is::kDenied) return Stop("The folder " + Text(place) + " from ps5-env.txt cannot be read.");
    if (marker.here()) {
      if (!title_empty) Say("data in the title's folder too: not used");
      Choice used = Use(place, marker);
      if (used.stopped.empty()) Point(place), used.log = out_.log;
      return used;
    }
    if (record.here() && record.place == place) return Known(place, record.id, false);
    if (!Connected(place)) return Stop("The drive of " + Text(place) + " (ps5-env.txt) is not connected. Connect it and start the game again.");
    if (DataIn(place) != Data::kNo) return HalfMade(place);
    // Empty: only a new installation may begin there.
    if (elsewhere) return Stop("ps5-env.txt asks for " + Text(place) + ", which is empty. Your saves are in " + Text(record.place) + ".");
    if (!title_empty) {
      return Stop("ps5-env.txt asks for " + Text(place) + ", which is empty. Your saves are still in the title's folder. Copy them first, or take the line out.");
    }
    const std::string id = c_.new_id();
    if (const std::string e = Create(place, id); !e.empty()) return Stop("The folder " + Text(place) + " from ps5-env.txt cannot be used: " + e + ".");
    Record(id, place);
    Point(place);
    return Outside(place);
  }
  bool DriveIs(const fs::path& p) const { return std::find(c_.drives.begin(), c_.drives.end(), p) != c_.drives.end(); }

  /** The usual folder on the title's drive names the chosen one: an update may take ps5-env.txt away. */
  void Point(const fs::path& place) {
    if (c_.title_id.empty()) return Say("the title's number cannot be read: after an update ps5-env.txt must name the folder again");
    const fs::path drive = c_.own_drive();
    if (drive.empty()) return Say("the title's drive is not known: after an update ps5-env.txt must name the folder again");
    const fs::path usual = drive / usual_;
    if (usual == place) return;
    const std::string id = Read(place).id;
    const Note there = Read(usual);
    if (there.here() && there.place == place && there.id == id) return;
    if (there.is == Note::Is::kDenied || there.is == Note::Is::kBroken || (there.here() && there.place.empty()) || DataIn(usual) != Data::kNo) {
      return Say("other data in " + Text(usual) + ": after an update ps5-env.txt must name the folder again");
    }
    if (const std::string e = WritePointer(usual, id, place); !e.empty()) Say("no note in " + Text(usual) + ": " + e);
  }

  Choice HalfMade(const fs::path& folder) {
    return Stop("The folder " + Text(folder) + " has data but no file player-data.txt. Was it copied to the end? See docs/PS5-player-data.md.");
  }

  /** Neither a record nor data in the title's folder: after an update, or a new installation. */
  Choice Search() {
    const fs::path own = c_.own_drive();
    Say("the title's drive: " + (own.empty() ? "not known" : Text(own)));
    std::vector<fs::path> drives = c_.drives;
    std::stable_partition(drives.begin(), drives.end(), [&](const fs::path& d) { return d == own; });
    struct Found {
      fs::path place;
      std::string id;
    };
    std::vector<Found> found;
    for (const fs::path& drive : drives) {
      const fs::path folder = drive / usual_;
      const Note marker = Read(folder);
      if (marker.here()) {
        const fs::path place = marker.place.empty() ? folder : marker.place;
        Say("found " + Text(folder) + (marker.place.empty() ? "" : ", which names " + Text(place)));
        if (drive == own) return Known(place, marker.id, true);
        if (std::none_of(found.begin(), found.end(), [&](const Found& f) { return f.place == place; })) found.push_back({place, marker.id});
      } else if (marker.is != Note::Is::kAbsent) {
        Say(Text(folder) + (marker.is == Note::Is::kDenied ? ": not allowed" : ": cannot be read"));
        if (drive == own && marker.is == Note::Is::kBroken) return Stop("The drive with the game does not answer: " + Text(folder) + " cannot be read.");
      } else if (DataIn(folder) == Data::kYes) {
        return HalfMade(folder);
      }
    }
    if (found.size() > 1) {
      return Stop("Two folders have saves of this game: " + Text(found[0].place) + " and " + Text(found[1].place) + ". Name one in ps5-env.txt: GHWOR_PLAYER_DATA=...");
    }
    if (found.size() == 1) return Known(found[0].place, found[0].id, true);

    std::string error = "the title's drive is not known";
    if (!own.empty()) {
      const std::string id = c_.new_id();
      const fs::path folder = own / usual_;
      error = Create(folder, id);
      if (error.empty()) {
        Say("a new installation: " + Text(folder) + " made");
        Record(id, folder);
        return Outside(folder);
      }
    }
    Say("a new installation, in the title's folder: " + error);
    Record("", c_.title);
    return Title();
  }

  const Console& c_;
  const fs::path usual_;
  Choice out_;
};

/** `from` at the start of a path in the text becomes `to`. */
int ChangePaths(std::string& text, const std::string& from, const std::string& to) {
  const std::string old = from + "/", now = to + "/";
  std::string out;
  int changed = 0;
  size_t done = 0;
  for (size_t at = 0; (at = text.find(old, at)) != std::string::npos;) {
    const bool begins = at == 0 || std::strchr("=| \t\r\n", text[at - 1]) || (at == 3 && text.starts_with("\xEF\xBB\xBF"));
    if (!begins || (now.starts_with(old) && text.compare(at, now.size(), now) == 0)) {
      at += old.size();
      continue;
    }
    out.append(text, done, at - done), out += now;
    at += old.size(), done = at, ++changed;
  }
  if (changed) text = out.append(text, done);
  return changed;
}

}  // namespace

Choice Choose(const Console& console) { return Chooser(console).Run(); }

fs::path FindOwnDrive(const std::vector<fs::path>& drives, const std::string& title_id, const fs::path& mounted_from, std::string_view token) {
  const auto is_title = [&](const fs::path& folder) {
    std::FILE* const in = std::fopen((folder / "boot.txt").c_str(), "rb");
    if (!in) return false;
    std::string text(65536, '\0');
    text.resize(std::fread(text.data(), 1, text.size(), in));
    std::fclose(in);
    return !token.empty() && text.find(token) != std::string::npos;
  };
  for (const fs::path& drive : drives) {
    if (Below(mounted_from, drive) && is_title(mounted_from)) return drive;
  }
  std::set<std::string> names{title_id, Text(mounted_from.filename())};
  names.erase("");
  for (const fs::path& drive : drives) {
    for (const char* folder : {"homebrew", "etaHEN/games", "games", ""}) {
      for (const std::string& name : names) {
        if (is_title(drive / folder / Path(name))) return drive;
      }
    }
  }
  return {};
}

std::vector<std::string> FollowMove(const fs::path& folder, const fs::path& title) {
  std::vector<std::string> log;
  const Note marker = Read(folder);
  if (!marker.here() || !marker.place.empty() || marker.at == folder) return log;
  const fs::path user = folder / "userdata", game = user / "0000000000000000/41560883", songs = user / "clonehero";
  std::vector<fs::path> files = {songs / "library.txt", songs / "left_out.txt", songs / "list_names.txt", songs / "generation.txt",
                                 user / "import-done.txt"};
  std::error_code ec;
  for (fs::directory_iterator it(user / "Mods", ec), end; !ec && it != end; it.increment(ec)) files.push_back(it->path() / "highways.txt");
  const size_t packages = files.size();
  files.push_back(game / "dlc_library.txt");
  files.push_back(game / "content_packages.txt");
  bool whole = true, index = false;
  for (size_t i = 0; i < files.size(); ++i) {
    std::optional<std::string> text = safe_file::Read(files[i]);
    if (!text) continue;
    int changed = ChangePaths(*text, Text(title), Text(folder));
    if (!marker.at.empty() && marker.at != title) changed += ChangePaths(*text, Text(marker.at), Text(folder));
    if (!changed) continue;
    // The index first: after a stop between the two it is only made once too often.
    if (i >= packages && !index) {
      index = true;
      const fs::path note = user / "import-index.txt";
      if (!fs::exists(note, ec) && !safe_file::Replace(note, "0\n", true).empty()) whole = false;
    }
    const std::string error = safe_file::Replace(files[i], *text, true);
    if (!error.empty()) whole = false;
    log.push_back(Text(files[i]) + ": " + std::to_string(changed) + " paths " + (error.empty() ? "changed" : "not changed: " + error));
  }
  // Last: a start that ends before this does it again.
  if (whole) {
    if (const std::string e = WriteMarker(folder, marker.id, folder); !e.empty()) log.push_back("the marker was not written: " + e);
  }
  return log;
}

std::string TitleId(std::string_view json) {
  size_t at = json.find("\"titleId\"");
  if (at == std::string_view::npos) return {};
  at = json.find_first_not_of(" \t\r\n:", at + 9);
  if (at == std::string_view::npos || json[at] != '"') return {};
  const std::string_view id = json.substr(at + 1, 9);
  if (id.size() != 9 || at + 10 >= json.size() || json[at + 10] != '"') return {};
  const auto good = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
  return std::all_of(id.begin(), id.end(), good) ? std::string(id) : std::string();
}

}  // namespace ghwor::player_data
