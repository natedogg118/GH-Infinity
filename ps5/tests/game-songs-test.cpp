// See game-songs-test.sh.
#include <cstdio>
#include <string>

#include "game_songs.h"

int main() {
  int bad = 0;
  const auto check = [&](const char* title, const char* artist, const std::string& want) {
    std::string got;
    for (const auto& game : game_songs::Of(title, artist)) got += (got.empty() ? "" : " ") + std::string(game.key);
    if (got == want) return;
    ++bad;
    std::printf("BAD %s / %s: \"%s\", not \"%s\"\n", title, artist, got.c_str(), want.c_str());
  };
  check("Mississippi Queen", "Mountain", "gh3 rb1");
  check("Ace of Spades", "Motorhead", "gh1 gh2_dlc ghm");  // without its accent, and in three games
  check("2nd Sucks", "A Day To Remember", "ghwor_dlc");
  check("KINGS AND QUEENS", "Aerosmith", "gha");
  check("Kings And Queens", "30 Seconds To Mars", "gh5_dlc");  // the same title, another artist
  check("The Kill", "30 Seconds to Mars", "ghwt ghl rbtp1");
  check("Love Story", "Taylor Swift", "bh");
  check("Free Ride", "Edgar Winter", "ghwor");
  check("Kings and Queens", "Nobody", "");
  check("Helter Skelter", "The Beatles", "tbrb");
  check("Basket Case", "Green Day", "gdrb");
  check("Bohemian Rhapsody", "Queen", "ghwor rb3");
  check("Painkiller", "Judas Priest", "ghvh ghtv rb2");
  check("Bloodlines", "Dethklok", "ghwor");  // the fans' list has it in Rock Band 3
  check("", "", "");
  if (game_songs::Games().size() != 37) ++bad;
  std::puts(bad ? "FAILED" : "every check passed");
  return bad != 0;
}
