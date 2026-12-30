#!/bin/sh
# The guitars' reports as the game's buttons, whammy bar and tilt (src/ps5/guitar), on the Mac or Linux.
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
clang++ -std=c++20 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Isrc/ps5/guitar ps5/tests/guitar-test.cpp src/ps5/guitar/guitar.cpp -o "$out/test"
"$out/test"
echo "guitar test: every check passed"
