// ghwor - the launcher's converter of the other Guitar Hero games' discs, inside the game (docs/PS5.md, "Imported content").
// src/ps5/game_convert.cpp has it, in the library of the launcher's importers. src/game_import.cpp uses it.
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace game_convert {

struct Game {
  std::string id, name;  // "ghm", "Guitar Hero: Metallica"
  std::string pack;      // its folder in Mods
  std::string songs;     // its folder in the DLC folder
  int venues = 0, highways = 0, song_count = 0;
  std::string song_folders;  // Guitar Hero II's, III's and Aerosmith's songs are song folders, in this folder of the title's songs; "" for the others
};
std::vector<Game> Games();

// The id of the game that this disc image (or folder of a disc's files) holds; "" when it is none of Games.
std::string Find(const std::filesystem::path& source);

struct Result {
  bool ok = false;
  std::string error;
  int characters = 0, instruments = 0, venues = 0, highways = 0, songs = 0, left_out = 0;
};
// Converts all of a game into `out`/userdata, laid out as the game's own userdata, and song folders into `out`/songs. `archives`: assets/data/pak/archive.
// `progress` runs on the calling thread or a worker's and may wait: the work waits with it.
Result Convert(const std::string& id, const std::filesystem::path& source, const std::filesystem::path& archives,
               const std::filesystem::path& out, const std::function<void(int done, int total)>& progress,
               const std::atomic<bool>& cancel);

// The index of every package's songs, made again. `root`: the folder that holds userdata. `packages`: the DLC packages.
// Returns a line for the log.
std::string MakeIndex(const std::filesystem::path& root, const std::filesystem::path& packages,
                      const std::filesystem::path& assets);

}  // namespace game_convert
