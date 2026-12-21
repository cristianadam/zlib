#!/bin/bash
# Show ownership errors for a file with line numbers (usage: ./errs.sh <file.c>)
DIR=$(cd "$(dirname "$0")" && pwd)
. "$DIR/safe-c-env.sh"
safe_c_require
f="$1"
out=$("$SAFECC" -fsafe-c -fsyntax-only \
    -ferror-limit=0 -w -I"$DIR" "$f" 2>&1)
echo "$out" | grep -oE "${f}:[0-9]+:[0-9]+: error: [^;]*"
echo "TOTAL: $(echo "$out" | grep -c 'error:')"