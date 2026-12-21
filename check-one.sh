#!/bin/bash
# Show ownership errors for one file (usage: ./check-one.sh <file.c>)
DIR=$(cd "$(dirname "$0")" && pwd)
. "$DIR/safe-c-env.sh"
safe_c_require
f="$1"
out=$("$SAFECC" -fsafe-c -fsyntax-only \
    -ferror-limit=0 -w -I"$DIR" "$f" 2>&1)
n=$(echo "$out" | grep -c "error:")
echo "$f: $n ownership error(s)"
echo "$out" | grep "error:" | head -40