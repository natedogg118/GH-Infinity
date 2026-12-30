#!/bin/sh
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
clang++ -std=c++20 -Wall -Wextra -Isrc ps5/tests/fast-venues-test.cpp -o "$out/test"
"$out/test"
