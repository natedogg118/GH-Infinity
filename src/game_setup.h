// game_setup - the first start without the game's files: they come from the player's own Warriors of Rock disc image
// (docs/PS5.md, "First start"). src/ps5/game_setup.cpp finds the image and takes the files from it, src/setup_screen.cpp
// shows it on the TV.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ghwor::game_setup {

struct Places {
  std::filesystem::path assets;  // where the game's files go
  std::filesystem::path import;  // the title's import folder
  std::filesystem::path patch;  // menus.patch: this version's menus as changes to the game's files. It need not exist
  std::filesystem::path mods;   // where the mod packs are; the menus are the pack new-menus
  std::vector<std::filesystem::path> drives;  // only the files at their root are looked at, never a folder
};
enum class Kind { kLooking, kGood, kOtherVersion, kOtherGame, kNoDisc, kDamaged };
struct Image {
  std::filesystem::path path;
  uint64_t bytes = 0;
  bool usb = false;
  Kind kind = Kind::kLooking;
};
struct Status {
  enum class State { kWaiting, kInstalling, kDone, kFailed } state = State::kWaiting;
  std::vector<Image> images;
  uint64_t done = 0, total = 0;  // bytes
  bool menus = false;            // the files are there, the menus are made now: done and total count their files
  int seconds = 0;
  std::string error;
};

/** Whether the game's files are missing (the disc's program is written last, so it stands for all of them), or the menus
 *  of this version. */
bool Needed(const Places& places);
/** Looks at the places every few seconds, on a thread of its own, until Stop. When only the menus are missing it makes them
 *  at once: that needs no disc image. */
void Start(const Places& places, void (*log)(const std::string&));
Status Get();
/** Takes the files from the first good image. False when there is none or it runs already. A file that is there with the
 *  right size stays, so an installation that was stopped goes on. */
bool Install();
/** Ends the thread; an installation stops after the block it writes. */
void Stop();

}  // namespace ghwor::game_setup
