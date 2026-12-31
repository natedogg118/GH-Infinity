#!/bin/bash
# problem-report-test.sh [<log> [<notes>]]: what a problem report has, and that planted private values never come into it.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); bin=$(mktemp -d)/problem-report-test
clang++ -std=c++23 -O1 -g -fsanitize=address,undefined -Wall -Wextra -I"$here/../../src" -o "$bin" "$here/problem-report-test.cpp" "$here/../../src/problem_report.cpp" "$here/../../src/qr_code.cpp"
"$bin" "$@"
