// gh2_songs - the songs of a Guitar Hero II disc (Xbox 360) as song folders that the importer of Clone Hero songs reads
// (src/song_import.h). The disc keeps its files in one archive (gen/main.hdr, gen/main_0.ark).
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "character_import.h"

namespace gh2_songs {

constexpr uint32_t kTitle = 0x415607E7;  // the disc's title number
constexpr int kFolders = 90;             // 74 songs; 16 have a co-op version with notes of its own

struct Result {
  int folders = 0;
  std::vector<std::string> left_out;  // "name: why"
};
// Each song into `out`/<name>/: notes.chart, song.ini, song.wav, guitar.wav and, when the disc has one, rhythm.wav.
// Throws when the disc has no list of songs that can be read, and std::filesystem::filesystem_error when a file cannot be
// written: the drive is full or gone. `progress` may wait.
Result Convert(const launcher::SourceFiles& disc, const std::filesystem::path& out,
               const std::function<void(int done, int total)>& progress, const std::atomic<bool>& cancel);

}  // namespace gh2_songs
