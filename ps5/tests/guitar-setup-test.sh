#!/bin/sh
# The guitar check's steps, the calibration and the saved setup (src/ps5/guitar/guitar_setup.*), on the Mac or Linux.
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
clang++ -std=c++23 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Isrc/ps5/guitar -Isrc \
  ps5/tests/guitar-setup-test.cpp src/ps5/guitar/guitar_setup.cpp src/ps5/guitar/guitar.cpp -o "$out/test"
"$out/test" "$out"
echo "guitar setup test: every check passed"
