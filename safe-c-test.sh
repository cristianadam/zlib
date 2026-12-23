#!/bin/bash
# Build plain and Safe C zlib; verify round-trip, byte-identical output
# (gzip MTIME normalized) and cross-decode, plus the example self-test.
# Models the reference ports' gates (lz4-safe-c/PORT.md).
set -u
ROOT=$(cd "$(dirname "$0")" && pwd)
cd "$ROOT"
. "$ROOT/safe-c-env.sh"
safe_c_require
CC=$PLAIN_CC
CF="-O2 -I$ROOT -DHAVE_UNISTD_H=1"
# Plain build must be warning-clean (PORT.md gate); -Werror makes that a build failure.
CF_WARN="$CF -Wall -Wextra -Werror"
CORE="adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil"
SUPPORT="gzclose gzlib gzread gzwrite"
B=${TMPDIR:-/tmp}/zlib-sct
rm -rf "$B"; mkdir -p "$B/plain" "$B/safec"

die() { echo "BUILD FAILED: $*"; exit 1; }

for f in $CORE $SUPPORT; do $CC $CF_WARN -c "$ROOT/$f.c" -o "$B/plain/$f.o" || die "plain $f"; done
ar rcs "$B/plain/libz.a" "$B"/plain/*.o || die "plain ar"
$CC $CF -o "$B/plain/minigzip" "$ROOT/test/minigzip.c" "$B/plain/libz.a" || die "plain minigzip"
$CC $CF -o "$B/plain/example"  "$ROOT/test/example.c"  "$B/plain/libz.a" || die "plain example"
$CC $CF -o "$B/plain/gzhead"   "$ROOT/test/gzhead_safe.c" "$B/plain/libz.a" || die "plain gzhead"

for f in $CORE; do $SAFECC -fsafe-c -mllvm -safe-c-ownership=false -Wno-unused-unsafe $CF -c "$ROOT/$f.c" -o "$B/safec/$f.o" || die "safec $f"; done
for f in $SUPPORT; do $CC $CF -c "$ROOT/$f.c" -o "$B/safec/$f.o" || die "safec-support $f"; done
ar rcs "$B/safec/libz.a" "$B"/safec/*.o || die "safec ar"
$CC $CF -o "$B/safec/minigzip" "$ROOT/test/minigzip.c" "$B/safec/libz.a" || die "safec minigzip"
$CC $CF -o "$B/safec/example"  "$ROOT/test/example.c"  "$B/safec/libz.a" || die "safec example"
$CC $CF -o "$B/safec/gzhead"   "$ROOT/test/gzhead_safe.c" "$B/safec/libz.a" || die "safec gzhead"
echo "BUILDS OK"

# zero the gzip MTIME field (bytes 4..7) so two runs compare byte-for-byte
norm() { cp "$1" "$2"; printf '\000\000\000\000' | dd of="$2" bs=1 seek=4 count=4 conv=notrunc 2>/dev/null; }
pass=0; fail=0
# chk NAME CMD... -- run CMD directly (no eval); record pass/fail.
chk() { local name=$1; shift; if "$@"; then echo "PASS $name"; pass=$((pass+1)); else echo "FAIL $name"; fail=$((fail+1)); fi; }

# Every listed input is required: a missing file must fail the run, not
# silently reduce the gate count (previously /usr/share/dict/words was
# skipped with `continue` and the total still looked like 19/19).
INPUTS=("$ROOT/zlib.h" "$ROOT/deflate.c" "$ROOT/trees.c" "$ROOT/zlib.3.pdf" /usr/share/dict/words)
for in1 in "${INPUTS[@]}"; do [ -f "$in1" ] || die "required test input missing: $in1"; done
EXPECTED=$((3 * ${#INPUTS[@]} + 4))

for in1 in "${INPUTS[@]}"; do
  b=$(basename "$in1")
  "$B/safec/minigzip"  < "$in1" > "$B/safec/$b.gz" 2>/dev/null
  "$B/safec/minigzip" -d < "$B/safec/$b.gz" > "$B/safec/$b.rt" 2>/dev/null
  chk "roundtrip $b" cmp -s "$in1" "$B/safec/$b.rt"
  "$B/plain/minigzip" < "$in1" > "$B/plain/$b.gz" 2>/dev/null
  norm "$B/plain/$b.gz" "$B/plain/$b.n"; norm "$B/safec/$b.gz" "$B/safec/$b.n"
  chk "byte-identical $b" cmp -s "$B/plain/$b.n" "$B/safec/$b.n"
  "$B/plain/minigzip" -d < "$B/safec/$b.gz" > "$B/cross-$b.rt" 2>/dev/null
  chk "cross-decode $b" cmp -s "$in1" "$B/cross-$b.rt"
done

"$B/safec/example" > "$B/ex_safec.txt" 2>&1; es=$?
"$B/plain/example" > "$B/ex_plain.txt" 2>&1; ep=$?
chk "example exit codes" test "$es" -eq 0 -a "$ep" -eq 0
# ARM64 Safe C builds now include the NEON/CRC paths too.  Filter the two
# feature-report lines on both sides so this test also works on architectures
# where the Safe C port still uses the portable paths.
grep -v 'vector code compiled in\|hardware code compiled in' "$B/ex_plain.txt" > "$B/ex_plain_filt.txt"
grep -v 'vector code compiled in\|hardware code compiled in' "$B/ex_safec.txt" > "$B/ex_safec_filt.txt"
chk "example output matches plain" diff "$B/ex_plain_filt.txt" "$B/ex_safec_filt.txt"

# Gzip-header regression (the deflateSetHeader path; see PORT.md's review
# pass): both builds must compress identically and round-trip. The Safe C
# build used to trap here (the gz_header name count was 0 on the write path).
"$B/plain/gzhead" > "$B/gh_plain.txt" 2>&1; ghp=$?
"$B/safec/gzhead" > "$B/gh_safec.txt" 2>&1; ghs=$?
chk "gzhead exit codes" test "$ghp" -eq 0 -a "$ghs" -eq 0
chk "gzhead byte-identical" cmp -s "$B/gh_plain.txt" "$B/gh_safec.txt"

# Front-end / warning gate (PORT.md): ownership-on errors are documented
# (104), but front-end errors and warnings must stay at 0.
if [ -x "$ROOT/safe-c-count.sh" ]; then
  counts=$("$ROOT/safe-c-count.sh" 2>&1) || die "safe-c-count.sh failed"
  total_line=$(printf '%s\n' "$counts" | tail -1)
  front=$(printf '%s' "$total_line" | awk '{print $1}')
  warn=$(printf '%s' "$total_line" | awk '{print $3}')
  chk "safe-c front-end errors == 0" test "$front" -eq 0
  chk "safe-c warnings == 0" test "$warn" -eq 0
  EXPECTED=$((EXPECTED + 2))
fi

echo "RESULT: $pass passed, $fail failed (expected $EXPECTED)"
[ "$fail" -eq 0 ] && [ "$pass" -eq "$EXPECTED" ]
