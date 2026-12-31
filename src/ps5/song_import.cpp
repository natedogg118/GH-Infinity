// song_import - see song_import.h. Built with ps5/import/compat's windows.h, as the import tool is.
#include "../song_import.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>

#include "clonehero_import.h"
#include "drum_ai.h"
#include "rockband_import.h"

namespace launcher {

// The AI that hears drums in a recording needs ONNX Runtime and its model: not on the console.
struct DrumAi::Runtime {};
DrumAi::DrumAi(bool, int) {}
DrumAi::~DrumAi() = default;
std::string DrumAiAdapter() { return {}; }
bool DrumAi::Available(std::string& error) {
  error = "not on the console";
  return false;
}
bool DrumAi::UsesGpu() { return false; }
bool DrumAi::Separate(std::span<const float, kSamples>, std::span<float, kSamples>, const std::atomic<bool>*,
                      std::string& error) {
  error = "not on the console";
  return false;
}

void Log(const char* format, ...) {
  static std::mutex mutex;
  std::lock_guard lock(mutex);
  va_list args;
  va_start(args, format);
  std::vfprintf(stderr, format, args);
  va_end(args);
  std::fputc('\n', stderr);
}

}  // namespace launcher

namespace song_import {

Library Read(const std::filesystem::path& library) {
  Library out;
  const launcher::CloneHeroLibrary have = launcher::ReadCloneHeroLibrary(library);
  for (const launcher::CloneHeroSong& s : have.songs) {
    Song song{s.id, s.title, s.artist, s.album, s.charter, s.genre, s.year, s.duration, {}, s.folder};
    for (int i = 0; i < 4; ++i) song.levels[i] = s.levels[i];
    out.songs.push_back(std::move(song));
  }
  for (const launcher::CloneHeroLeftOut& l : have.left_out) {
    const std::string why = l.kind == "encrypted" ? "its audio is encrypted" : l.kind;
    out.left_out.push_back({l.detail.empty() ? why : why + ": " + l.detail, l.title, l.folder});
  }
  return out;
}

std::vector<std::string> PackageSongs(const std::filesystem::path& file) {
  std::vector<std::string> out;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec)) return out;
  try {
    for (const launcher::RockBandSong& s : launcher::ReadRockBandPackage(file)) {
      const auto name = s.ini.find("name");
      out.push_back(name == s.ini.end() || name->second.empty() ? s.key : name->second);
    }
  } catch (const std::exception&) {  // damaged: not a package that can be used
    out.clear();
  }
  return out;
}

Result Scan(const std::filesystem::path& songs, const std::filesystem::path& library,
            const std::vector<std::filesystem::path>& chosen) {
  launcher::CloneHeroChoice choice;
  std::vector<std::filesystem::path> files;
  for (const std::filesystem::path& p : chosen) {
    // The importer looks for packages in folders, and knows each song of one as <package>/<name>.
    std::vector<launcher::RockBandSong> inside;
    std::error_code ec;
    if (p.extension() != ".sng" && std::filesystem::is_regular_file(p, ec)) inside = launcher::ReadRockBandPackage(p);
    for (const launcher::RockBandSong& s : inside) {
      choice.folders.insert(launcher::CloneHeroFolderKey(p / std::filesystem::path(std::u8string(s.key.begin(), s.key.end()))));
    }
    if (inside.empty()) choice.folders.insert(launcher::CloneHeroFolderKey(p));
    files.push_back(inside.empty() ? p : p.parent_path());
  }
  launcher::CloneHeroScan how;
  how.drums = launcher::CloneHeroDrums::kPlain;
  how.choice = &choice;
  how.files = files;
  const launcher::CloneHeroResult r = launcher::ScanCloneHero({songs}, library, how);
  return {r.ok, r.error, r.songs, r.converted, r.left_out};
}

}  // namespace song_import
