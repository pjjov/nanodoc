#!/bin/sh
# Usage: golden.sh NANODOC FORMAT EXT [NAME] [--update]
# Runs nanodoc on test/NAME.h (default: sample) and compares the output with
# test/expected/NAME.EXT.
set -e
exe=$(realpath "$1") fmt=$2 ext=$3 name=sample
shift 3
if [ $# -gt 0 ] && [ "$1" != "--update" ]; then
    name=$1
    shift
fi
cd "$(dirname "$0")/.."
out=$("$exe" -f "$fmt" --strict -k test/keywords.txt "test/$name.h")
if [ "$1" = "--update" ]; then
    printf '%s\n' "$out" > "test/expected/$name.$ext"
    exit 0
fi
printf '%s\n' "$out" | diff -u "test/expected/$name.$ext" -
