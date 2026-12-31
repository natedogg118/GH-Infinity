// ghwor - other Guitar Hero games' discs and DLC, imported on the console (docs/PS5.md, "Imported content"). The phone page's
// Import tab lists the disc images and packages of two places: the `import` folder and the root of each USB drive. One disc is converted at a time, on a thread of its own, into a folder beside
// the live data, and waits while a song plays. The next start puts the result in its place, before the game reads anything.
// What was there before moves to `import-replaced`: nothing is deleted. Knows nothing of the game: it runs on a Mac for tests.
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game_convert.h"

namespace ghwor::game_import {

struct Folders {
  std::filesystem::path root;      // the title's folder: root/userdata, root/import
  std::filesystem::path assets;    // the game's data
  std::filesystem::path packages;  // the DLC packages
  std::vector<std::filesystem::path> drives;  // only the files at their root are looked at, never a folder
};
/** The converter: game_convert's, or a test's. */
struct Converter {
  std::vector<game_convert::Game> (*games)();
  std::string (*find)(const std::filesystem::path&);
  game_convert::Result (*convert)(const std::string&, const std::filesystem::path&, const std::filesystem::path&,
                                  const std::filesystem::path&, const std::function<void(int, int)>&, const std::atomic<bool>&);
  std::string (*index)(const std::filesystem::path&, const std::filesystem::path&, const std::filesystem::path&);
  /** The game's library of song folders with these new, or without these when they are gone. Returns what went wrong. */
  std::string (*songs)(const std::vector<std::filesystem::path>&);
  /** Rock Band packages, which go to the player's own songs: the titles in one (none: not one), the place of one with this
   *  name, and a whole copy of one (moved from there). */
  std::vector<std::string> (*rock_band)(const std::filesystem::path&) = nullptr;
  std::filesystem::path (*rock_band_place)(const std::string&) = nullptr;
  void (*rock_band_add)(const std::filesystem::path&, const std::string&) = nullptr;
};
using Log = void (*)(const std::string&);

/** At the game's start, before it reads its mods and packages: finished imports go live, and games are switched on or off
 *  as asked for on the page. Never throws. */
void ApplyAtStart(const Folders& folders, const Converter& converter, Log log);
/** Starts the thread. */
void Start(const Folders& folders, const Converter& converter, Log log);
/** While a song plays the conversion waits. */
void SetPlaying(bool playing);
/** "/imports" (GET); "/imports/scan", "/imports/start" (the file's path as the body), "/imports/dlc" (every new package),
 *  "/imports/delete" (a disc image's path: only one whose import is in place), "/imports/cancel",
 *  "/imports/switch/<game>" ("on" or "off" as the body), "/imports/discard/<game>" (POST). Status and JSON. */
std::pair<int, std::string> Handle(std::string_view method, std::string_view path, const std::string& body);

}  // namespace ghwor::game_import
