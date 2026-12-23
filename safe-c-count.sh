#!/bin/bash
# Safe C error count for the in-scope zlib files (phase 1: the compression core).
# Usage: ./safe-c-count.sh [-v]   (-v prints each error line, ownership off)
# Two columns: "front" is -mllvm -safe-c-ownership=false (bounds, null, types, casts);
# "all" is the plain -fsafe-c count, which adds the ownership rules. Ownership errors
# appear only in a file whose other errors are gone. "warn" counts warnings with -w off
# (front-end rules). Headers count once per .c file.
set -u
cd "$(dirname "$0")"
. ./safe-c-env.sh
safe_c_require
CC=$SAFECC
FILES="adler32.c compress.c crc32.c deflate.c infback.c inffast.c inflate.c
inftrees.c trees.c uncompr.c"
# 0.5.27 diagnoses older, now-unneeded __unsafe helpers in shared headers.
# They are not front-end safety errors; keep the same warning policy as the
# libpng gate and the Safe C build in safe-c-test.sh.
FLAGS="-fsafe-c -fsyntax-only -ferror-limit=0 -Wno-unused-unsafe -w -I."
tf=0; ta=0; tw=0
printf '%6s %6s %6s\n' front all warn
for f in $FILES; do
  out=$("$CC" $FLAGS -mllvm -safe-c-ownership=false "$f" 2>&1)
  nf=$(printf '%s\n' "$out" | grep -c ' error: ')
  [ "${1:-}" = -v ] && printf '%s\n' "$out" | grep ' error: '
  na=$("$CC" $FLAGS "$f" 2>&1 | grep -c ' error: ')
  nw=$("$CC" ${FLAGS/ -w / } "$f" 2>&1 | grep -c ' warning: ')
  printf '%6d %6d %6d %s\n' "$nf" "$na" "$nw" "$f"
  tf=$((tf + nf)); ta=$((ta + na)); tw=$((tw + nw))
done
printf '%6d %6d %6d total\n' "$tf" "$ta" "$tw"
