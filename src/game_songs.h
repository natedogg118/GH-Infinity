// game_songs - which Guitar Hero and Rock Band games have a song: the lists of ps5/import/songs inside the game and
// ghwor-import. A song is often in several games (a disc and another game's packages), so the answer is a list.
#pragma once

#include <string_view>
#include <vector>

namespace game_songs {

struct Game {
  const char *key, *name;  // "ghwt_dlc", "Guitar Hero World Tour DLC"
};

// The games, Guitar Hero's first, each series the oldest first.
std::vector<Game> Games();
// The games with this song, in the same order. Compared as the song list's duplicates are (song_match.h). An artist's
// "featuring ..." may differ. Empty: not in the list, which is no proof (the wiki's page does not have every song).
std::vector<Game> Of(std::string_view title, std::string_view artist);

}  // namespace game_songs
