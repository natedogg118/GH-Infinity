#!/bin/bash
# The list of the Guitar Hero games' songs (src/game_songs.cpp), on this machine.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
cp src/game_songs_table.inc "$out/before"; python3 -I ps5/import/songs/make_table.py; cmp "$out/before" src/game_songs_table.inc
c++ -std=c++23 -Wall -Wextra -Isrc ps5/tests/game-songs-test.cpp src/game_songs.cpp -o "$out/test"
"$out/test"
