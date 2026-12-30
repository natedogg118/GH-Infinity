#!/bin/bash
# player-data-test.sh: where the player's data are (src/player_data.cpp), with folders in place of the drives.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); bin=$(mktemp -d)/player-data-test
clang++ -std=c++23 -O1 -g -fsanitize=address,undefined -Wall -Wextra -I"$here/../../src" -o "$bin" "$here/player-data-test.cpp" "$here/../../src/player_data.cpp"
"$bin"
# No fixed path of the player's may come back into the program or the page.
if grep -rnE '/app0/(userdata|assets|songs|dlc|import|logs|ghwor|radv|profile-)|"/app0"' "$here/../../src" "$here/../phone" | grep -vE '^[^:]*:[0-9]+: *(//|\*|#)' |
   grep -vE 'player_data\.h:[0-9]+:.*title = "/app0"|ps5_title\.cpp:[0-9]+:.*(chdir|setenv)\("?(HOME)?'; then
  echo "FAILED: a fixed path of the player's data"; exit 1
fi
echo "no fixed path of the player's data"
