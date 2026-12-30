#!/bin/bash
# game-import-test.sh: builds and runs game-import-test.cpp.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); bin=$(mktemp -d)/game-import-test
clang++ -std=c++23 -O1 -g -fsanitize=address,undefined -Wall -I"$here/../../src" -o "$bin" "$here/game-import-test.cpp" "$here/../../src/game_import.cpp"
"$bin"
