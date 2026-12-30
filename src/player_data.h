// player_data - where the player's data are: saves, settings, songs, imports, packages, the game's files from the disc, caches
// and logs. In the title's folder, as always, or in a folder of its own that an update of the title does not touch.
// The rules and their reasons: docs/PS5-player-data.md. Nothing here moves, copies or deletes the player's data.
//
// The idea of a data folder outside the title is from GHWoR-PS5 by gangouskhan (github.com/gangouskhan/GHWoR-PS5, GPL-3.0, the
// same terms); the code is our own.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ghwor::player_data {

/** In the title's folder: the record of the place chosen. In the player's folder: the marker that it is whole and in use. */
inline constexpr const char* kNote = "player-data.txt";
/** <drive>/ghwor-infinity/<title ID> */
inline constexpr const char* kShared = "ghwor-infinity";

/** What the choice depends on. ps5/player_data_ps5.cpp fills it in on the console, ps5/tests/player-data-test.cpp in the tests. */
struct Console {
  std::filesystem::path title = "/app0";
  std::string title_id;                       // empty: it could not be read
  std::string wish;                           // GHWOR_PLAYER_DATA, empty without one
  std::vector<std::filesystem::path> drives;  // where a folder of the player's may be
  std::function<std::filesystem::path()> own_drive = [] { return std::filesystem::path(); };  // the title's, empty: not known
  std::function<bool(const std::filesystem::path& drive)> connected = [](const std::filesystem::path&) { return true; };
  std::function<std::string()> new_id;
};

struct Choice {
  std::filesystem::path folder;   // stopped: a folder in the title's, only for the log
  bool outside = false;           // not the title's folder
  std::string stopped;            // for the TV: why the game must not start. Empty: all is well
  std::vector<std::string> log;
};

/** Decides, and makes the folder of a new installation. With data in the title's folder and nothing else said it writes nothing. */
Choice Choose(const Console& console);

/** The drive that the title runs from. `token` was just written to boot.txt in the title's folder; `mounted_from` is what the
 *  system says is mounted there. Opens single files only. Empty when no copy of boot.txt has the token. */
std::filesystem::path FindOwnDrive(const std::vector<std::filesystem::path>& drives, const std::string& title_id,
                                   const std::filesystem::path& mounted_from, std::string_view token);

/** For an outside folder, before anything reads it: when it is not where its marker says, the full paths in the player's
 *  lists become the present ones. Returns lines for the log. */
std::vector<std::string> FollowMove(const std::filesystem::path& folder, const std::filesystem::path& title);

/** "titleId" of a param.json's text, empty when there is no proper one. */
std::string TitleId(std::string_view param_json);

/** The choice of this run, made at the first call (ps5/player_data_ps5.cpp). Not before main. */
const Choice& Current();
inline const std::filesystem::path& Folder() { return Current().folder; }

}  // namespace ghwor::player_data
