// song_import - the launcher's Clone Hero importer (recomp_launcher/guitar_hero/clonehero_import.h) inside the game, for the
// PS5, which has no launcher: src/ps5/song_import.cpp, a library of its own (ghwor_song_import) with the import tool's
// replacements for the Windows functions (ps5/import/compat). Nothing of the launcher is in this header.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace song_import {

struct Song {
  std::string id, title, artist, album, charter, genre, year;
  int duration = 0;
  int levels[4] = {};  // guitar, bass, drums, vocals: 1 to 10, 0 for none
  std::filesystem::path folder;  // its folder, its .sng file, or <its Rock Band package>/<its name in it>
};
struct LeftOut {
  std::string why, title;
  std::filesystem::path folder;
};
struct Library {
  std::vector<Song> songs;
  std::vector<LeftOut> left_out;
};
struct Result {
  bool ok = false;
  std::string error;
  int songs = 0, converted = 0, left_out = 0;
};

// `library`: the folder of library.txt (<user root>/clonehero).
Library Read(const std::filesystem::path& library);
// The titles of the songs in a Rock Band package (an Xbox 360 LIVE, PIRS or CON file, as .rb3con is); none for any other file.
std::vector<std::string> PackageSongs(const std::filesystem::path& file);
// Converts the songs of `chosen` (their folders, .sng files or Rock Band packages, each package in a folder of its own, in `songs`), and takes those of them that are gone out of
// library.txt. Every other song stays as it is, also one that looks changed: the files' dates on the console's drive are not
// those of the PC that converted them, so without the choice every song would be converted again.
Result Scan(const std::filesystem::path& songs, const std::filesystem::path& library,
            const std::vector<std::filesystem::path>& chosen);

}  // namespace song_import
