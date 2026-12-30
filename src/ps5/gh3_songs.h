// gh3_songs - the songs of a Guitar Hero III disc (Xbox 360) as song folders that the importer of Clone Hero songs reads
// (src/song_import.h). The C++ of ps5/import/gh3_songs.py, for the import on the console.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "character_import.h"

namespace gh3_songs {

// Guitar Hero III, or Guitar Hero: Aerosmith, which has the same engine and the same files.
struct Disc {
  const char* id;  // song.ini's ghwor_game: its row in the song list (src/clonehero_songs.cpp)
  int folders;     // a song with a co-op version is two
};
constexpr Disc kGh3{"gh3", 75}, kAerosmith{"gha", 47};

// An XMA stream (version 1, one or two channels) as 16-bit samples, interleaved. False: `error` says why.
using Decode = bool (*)(std::span<const uint8_t> data, int channels, int rate, std::vector<int16_t>& out, std::string& error);
bool DecodeXma(std::span<const uint8_t> data, int channels, int rate, std::vector<int16_t>& out, std::string& error);

struct Result {
  int folders = 0;
  std::vector<std::string> left_out;  // "name: why"
};
// Each song into `out`/<name>/: notes.chart, song.ini, song.wav, guitar.wav, rhythm.wav. Throws when a file cannot be
// written: the drive is full or gone. `progress` may wait.
Result Convert(const Disc& game, const launcher::SourceFiles& disc, const std::filesystem::path& out, Decode decode,
               const std::function<void(int done, int total)>& progress, const std::atomic<bool>& cancel);

}  // namespace gh3_songs
