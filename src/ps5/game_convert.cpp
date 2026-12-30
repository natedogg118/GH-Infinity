// game_convert - see game_convert.h. Built with ps5/import/compat's windows.h, as the import tool (ps5/import/main.cpp) is.
#include "../game_convert.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>

#include "character_import.h"
#include "dlc.h"
#include "dlc_index.h"
#include "gh2_songs.h"
#include "gh3_songs.h"
#include "launcher_log.h"
#include "highway_import.h"
#include "song_import.h"
#include "venue_import.h"

namespace game_convert {

namespace fs = std::filesystem;

namespace {

constexpr const char *kGh3Folder = "Guitar Hero III Disc", *kAerosmithFolder = "Guitar Hero Aerosmith Disc";
// Guitar Hero II is none of the launcher's games: only its songs are converted. Its pack has no files for the game: it
// says that the import is there and on.
constexpr const char *kGh2 = "gh2", *kGh2Folder = "Guitar Hero II Disc", *kGh2Pack = "imported-gh2";

const launcher::SourceGameInfo* Info(const std::string& id) {
  for (const launcher::SourceGameInfo& g : launcher::SourceGames()) {
    if (id == g.id && g.game != launcher::SourceGame::kGhwtde) return &g;
  }
  return nullptr;
}

std::unique_ptr<launcher::SourceFiles> Open(const fs::path& source) {
  return fs::is_regular_file(source) ? launcher::DiscSource(source) : launcher::FolderSource(source);
}

// The title number that the disc's program gives, 0 without one. HasGame alone does not do: Metallica, Van Halen and Smash
// Hits have the same files for it, because the launcher's player says which game it is.
uint32_t TitleId(const launcher::SourceFiles& files) {
  const auto x = files.ReadRange("default.xex", 0, 0x4000);
  if (!x || x->size() < 0x18 || std::memcmp(x->data(), "XEX2", 4) != 0) return 0;
  const auto u32 = [&](size_t at) -> uint32_t {
    if (at + 4 > x->size()) return 0;
    const uint8_t* b = x->data() + at;
    return uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3];
  };
  const uint32_t headers = std::min<uint32_t>(u32(0x14), 256);
  for (uint32_t i = 0; i < headers; ++i) {
    if (u32(0x18 + 8 * i) == 0x40006) return u32(size_t(u32(0x1C + 8 * i)) + 12);  // the execution info
  }
  return 0;
}

bool Holds(const launcher::SourceFiles& files, const launcher::SourceGameInfo& game) {
  return TitleId(files) == game.title_id && launcher::HasGame(files, game.game);
}

bool HoldsGh2(const launcher::SourceFiles& files) { return TitleId(files) == gh2_songs::kTitle && files.Exists("gen/main.hdr"); }

// The two discs whose songs become song folders (gh3_songs.h); null for any other game.
struct SongDisc {
  gh3_songs::Disc disc;
  const char* folder;
};
const SongDisc* SongsOf(launcher::SourceGame game) {
  static constexpr SongDisc kGh3{gh3_songs::kGh3, kGh3Folder}, kAerosmith{gh3_songs::kAerosmith, kAerosmithFolder};
  return game == launcher::SourceGame::kGh3 ? &kGh3 : game == launcher::SourceGame::kGha ? &kAerosmith : nullptr;
}

Result ConvertGh2(const launcher::SourceFiles& files, const fs::path& out, const std::function<void(int, int)>& progress,
                  const std::atomic<bool>& cancel) {
  Result result;
  const gh2_songs::Result songs = gh2_songs::Convert(files, out / "songs" / kGh2Folder, [&](int done, int total) {
    progress(900 * done / std::max(total, 1), 1000);  // the game's library is the last tenth
  }, cancel);
  result.songs = songs.folders, result.left_out = int(songs.left_out.size());
  for (const std::string& line : songs.left_out) launcher::Log("[import] left out: %s", line.c_str());
  result.ok = !cancel.load() && songs.folders > 0;
  if (!result.ok) {
    result.error = cancel.load() ? "cancelled" : "no song could be read";
    return result;
  }
  const fs::path pack = launcher::GameUserDataFolder(out) / "Mods" / kGh2Pack;
  fs::create_directories(pack);
  std::ofstream(pack / "readme.txt") << "Guitar Hero II's songs are in the folder songs/" << kGh2Folder << ".\n";
  return result;
}

}  // namespace

std::vector<Game> Games() {
  std::vector<Game> out{{kGh2, "Guitar Hero II", kGh2Pack, "imported-songs-gh2", 0, 0, gh2_songs::kFolders, kGh2Folder}};
  for (const launcher::SourceGameInfo& g : launcher::SourceGames()) {
    if (g.game == launcher::SourceGame::kGhwtde) continue;  // a folder of mods, not a disc
    out.push_back({g.id, g.name, launcher::PackFolderName(g.game), launcher::SongFolderName(g.game),
                   launcher::VenueCount(g.game), launcher::HighwayCount(g.game), launcher::SongCount(g.game), {}});
    if (const SongDisc* const own = SongsOf(g.game)) out.back().song_count = own->disc.folders, out.back().song_folders = own->folder;
  }
  return out;
}

std::string Find(const fs::path& source) {
  const auto files = Open(source);
  if (!files) return {};
  if (HoldsGh2(*files)) return kGh2;
  for (const launcher::SourceGameInfo& g : launcher::SourceGames()) {
    if (g.game != launcher::SourceGame::kGhwtde && Holds(*files, g)) return g.id;
  }
  return {};
}

Result Convert(const std::string& id, const fs::path& source, const fs::path& archives, const fs::path& out,
               const std::function<void(int, int)>& progress, const std::atomic<bool>& cancel) {
  Result result;
  if (id == kGh2) {
    const auto disc = Open(source);
    if (disc && HoldsGh2(*disc)) return ConvertGh2(*disc, out, progress, cancel);
    result.error = "the file does not hold this game";
    return result;
  }
  const launcher::SourceGameInfo* const info = Info(id);
  const auto files = info ? Open(source) : nullptr;
  if (!files || !Holds(*files, *info)) {
    result.error = "the file does not hold this game";
    return result;
  }
  launcher::ImportWhat what;
  what.venues = launcher::VenueCount(info->game) > 0;
  what.highways = launcher::HighwayCount(info->game) > 0;
  what.songs = launcher::SongCount(info->game) > 0;
  what.highway_folder = launcher::GameUserDataFolder(out) / "Highways";
  what.songs_folder = launcher::DlcFolder(out);
  const fs::path mods = launcher::GameUserDataFolder(out) / "Mods";
  fs::create_directories(mods);
  fs::create_directories(what.songs_folder);
  // With song folders: the characters are the first tenth, the songs up to nine tenths; the game's library is the last.
  const SongDisc* const own = SongsOf(info->game);
  const std::function<void(int, int)> part = !own ? progress : [&](int done, int total) {
    progress(100 * done / std::max(total, 1), 1000);
  };
  const launcher::ImportResult r = launcher::ImportCharacters(info->game, *files, archives, mods / launcher::PackFolderName(info->game),
                                                              launcher::ImportTexts{}, part, &cancel, what);
  result = {r.ok, r.error, r.characters, r.instruments, r.venues, r.highways, r.songs, int(r.skipped.size())};
  if (!r.ok || !own) return result;
  const gh3_songs::Result songs = gh3_songs::Convert(own->disc, *files, out / "songs" / own->folder, gh3_songs::DecodeXma,
                                                     [&](int done, int total) { progress(100 + 800 * done / std::max(total, 1), 1000); }, cancel);
  result.songs = songs.folders, result.left_out += int(songs.left_out.size());
  for (const std::string& line : songs.left_out) launcher::Log("[import] left out: %s", line.c_str());
  result.ok = !cancel.load() && songs.folders > 0;
  if (!result.ok) result.error = cancel.load() ? "cancelled" : "no song could be read";
  return result;
}

std::string MakeIndex(const fs::path& root, const fs::path& packages, const fs::path& assets) {
  launcher::SetDlcLibraryFolder(root, packages);
  const launcher::DlcLibrary library = launcher::ScanDlcLibrary(root);
  int on = 0;
  for (const launcher::LibraryDlc& p : library.packages) on += p.on;
  return std::to_string(library.packages.size()) + " packages, " + std::to_string(on) + " on; " +
         launcher::BuildDlcIndex(root, assets).summary;
}

}  // namespace game_convert
