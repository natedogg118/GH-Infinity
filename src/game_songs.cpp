// See game_songs.h.
#include "game_songs.h"

#include <cstdint>
#include <iterator>
#include <string>
#include <unordered_map>

#include "song_match.h"

namespace game_songs {
namespace {

struct Row {
  const char *title, *artist;
  uint64_t games;
};
#include "game_songs_table.inc"
static_assert(std::size(kGames) <= 64);

// The artist without its guests and the wiki's remarks: "Slash (With Iggy Pop)", "Flo Rida featuring T-Pain".
std::string Artist(std::string_view artist) {
  std::string s = song_match::Fold(artist, false);
  for (const char* word : {" featuring ", " feat ", " ft ", " with "}) {
    if (const size_t at = s.find(word); at != std::string::npos && at) s.resize(at);
  }
  return s;
}

std::string Key(std::string_view title, std::string_view artist) {
  return song_match::Fold(title, true) + '\n' + Artist(artist);
}

const std::unordered_map<std::string, uint64_t>& Table() {
  static const auto table = [] {
    std::unordered_map<std::string, uint64_t> t;
    for (const Row& row : kRows) t[Key(row.title, row.artist)] |= row.games;
    return t;
  }();
  return table;
}

}  // namespace

std::vector<Game> Games() { return {std::begin(kGames), std::end(kGames)}; }

std::vector<Game> Of(std::string_view title, std::string_view artist) {
  std::vector<Game> out;
  const auto it = Table().find(Key(title, artist));
  if (it == Table().end()) return out;
  for (size_t i = 0; i < std::size(kGames); ++i) {
    if (it->second >> i & 1) out.push_back(kGames[i]);
  }
  return out;
}

}  // namespace game_songs
