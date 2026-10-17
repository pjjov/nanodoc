#!/bin/sh
# Usage: golden.sh NANODOC FORMAT EXT [--update]
# Runs nanodoc on test/sample.h and compares with test/expected/sample.EXT.
set -e
exe=$(realpath "$1") fmt=$2 ext=$3
cd "$(dirname "$0")/.."
out=$("$exe" -f "$fmt" --strict -k test/keywords.txt test/sample.h)
if [ "$4" = "--update" ]; then
    printf '%s\n' "$out" > "test/expected/sample.$ext"
    exit 0
fi
printf '%s\n' "$out" | diff -u "test/expected/sample.$ext" -
