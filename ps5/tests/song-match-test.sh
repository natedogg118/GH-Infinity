#!/bin/sh
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
clang++ -std=c++20 -Wall -Wextra -Isrc ps5/tests/song-match-test.cpp -o "$out/test"
"$out/test"
