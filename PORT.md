# zlib under Safe C

The port of zlib 1.4.0.1-motley (branch `safe-c`) to Safe C, following the
conventions of the two reference ports:
`safe-c-project/lz4-safe-c` and `safe-c-project/zstd-safe`.

**Toolchain**: Safe C 0.5.25. The scripts find the compiler via
`safe-c-env.sh`, in this order: `$SAFECXX`, then `safecc`/`safec++` on
`PATH`, then `$SAFE_C_LOCAL` (a toolchain bin directory or the compiler
path), then `~/Tools/safe-c-*/bin/safecc` (the release package unpacks to a
`safe-c-<os>-<arch>` directory). `SDKROOT` is set from `xcrun` on macOS;
the plain build uses `$PLAIN_CC` (default `clang`).

## Scope

The **10 core compression files** are ported: `adler32.c`, `compress.c`,
`crc32.c`, `deflate.c`, `infback.c`, `inffast.c`, `inflate.c`, `inftrees.c`,
`trees.c`, `uncompr.c`, plus `zutil.c` and the annotated headers
(`zconf.h`, `zlib.h`, `deflate.h`, `inflate.h`, `zutil.h`, `safec.h`).

**Out of scope** (phase 2, as zstd-safe left `programs/`): the `gz*` I/O
wrappers (`gzclose.c`, `gzlib.c`, `gzread.c`, `gzwrite.c`) stay plain C; the
test programs (`test/`) are plain C too. Plain code may call Safe C code
(Safe C objects link with stock objects).

## Gates

`./safe-c-test.sh` rebuilds everything and reruns the functional gates.
`./safe-c-count.sh` prints the front / all / warn error columns per file.
Results at the last commit:

| Gate | Result |
|---|---|
| Front-end errors (`-fsafe-c -mllvm -safe-c-ownership=false`) | **0** on all 10 files |
| Warnings (all, except `-Wunused-unsafe`, which is suppressed) | **0** |
| Ownership-on errors | **105** (adler32 1, compress 1, crc32 1, deflate 14, infback 15, inffast 15, inflate 34, inftrees 21, trees 2, uncompr 1) — categories below |
| Plain clang `-O2 -Wall -Wextra` (15 files incl. `gz*` and the tests) | **no warnings** |
| Round trip (compress + decompress, 5 files) | **pass** |
| Byte-identical output vs the plain-clang build (gzip MTIME normalized) | **pass** (5/5 files) |
| Cross-decode (each build decodes the other's output) | **pass** (5/5 files) |
| `example` self-test (Safe C library) | **pass**, output matches the plain build except the two SIMD "compiled in" lines (Safe C disables the asm/SIMD paths; the portable C paths compute identical results, as the byte-identical gates prove) |
| `safe-c-test.sh` total | **21 / 21** (19 functional + 2 Safe C front-end/warning gates; see below) |

## Scripts

| Script | What |
|---|---|
| `safe-c-env.sh` | shared toolchain lookup (sourced by the scripts below; see Toolchain above) |
| `safe-c-count.sh [-v]` | front / all / warn error counts per in-scope file |
| `safe-c-test.sh` | builds plain and Safe C libraries, runs round trip, byte-identical, cross-decode and the example gates |
| `errs.sh <file.c>` | ownership errors of one file, with line numbers |
| `check-one.sh <file.c>` | ownership error count of one file |

## Performance

Measured on this machine (Apple arm64, both builds `-O2`, the Safe C library
exactly as `safe-c-test.sh` builds it), on a 26.6 MB mixed text/source/PDF
input, best of 5 runs. Two harnesses: `minigzip -6` end to end, and small
raw-stream harnesses (raw deflate / raw inflate, no wrapper and no
checksums) that isolate the compression core from the checksum paths.

### Core (raw streams, no checksums)

| Operation | plain | safe-c | ratio |
|---|---|---|---|
| raw inflate | 58.3 ms (456 MB/s) | 58.8 ms (452 MB/s) | 1.01x |
| raw deflate -6 | 1114 ms | 1151 ms | 1.03x |
| raw deflate -9 | 2677 ms | 2713 ms | 1.01x |
| raw deflate -1 | 190 ms | 261 ms | 1.37x |

The Safe C core is at parity for inflate and levels 6/9: the run-time bounds
checks cost ~1-3%. Level 1 is the outlier (+37%): it does the least per-byte
work, so the fixed overhead of the checks and the non-SWAR match loops weighs
relatively more. This is better than the ~1.16-1.6x residual the reference
ports report.

### Checksums (SIMD/asm paths disabled under `__SAFE_C__`)

| | plain | safe-c | ratio |
|---|---|---|---|
| adler32 | 7.5 ms | 15.7 ms | 2.1x |
| crc32 | 10.1 ms | 71.9 ms | 7.1x |

### End to end (`minigzip -6`)

| | plain | safe-c | ratio |
|---|---|---|---|
| compress | 1110 ms | 1208 ms | 1.09x |
| decompress | 73 ms | 137 ms | 1.88x |

The decompression gap is almost entirely the disabled hardware CRC-32, not
the Safe C code: the gzip trailer check runs crc32 over all 26.6 MB, and the
portable path costs ~62 ms more - ~96% of the 64.5 ms decompression
difference. The inflate core itself is at parity (1.01x). Re-enabling the
pclmul/zb and SIMD checksum paths (or optimizing the portable crc32) would
bring end-to-end close to the core's ratio.

## Design

### Annotation macros

All annotations go through macros defined in `zconf.h` (empty for every
compiler but the Safe C compiler), so the public headers keep their meaning
everywhere: `Z_NULLABLE`, `Z_COUNTED_BY(n)`, `Z_SIZED_BY(n)`, `Z_UNCHECKED`,
`Z_UNSAFE_INDEXABLE`, `Z_OWNED`, `Z_STATIC`, `Z_COUNT_PARAM`. Raw
`_Nullable`/`_Owned`/... appear only in `.c` bodies and in the Safe C helper
functions, never in the public structs.

`z_const` is `const` under `__SAFE_C__` (and under the upstream `ZLIB_CONST`
configuration): the input pointers are read-only, so the Safe C code can keep
its input const. For other compilers the upstream `ZLIB_CONST` behaviour is
restored, so the public header keeps its upstream meaning.

### Stream buffers (`next_in` / `next_out`)

They are borrows of the caller's memory: `Z_NULLABLE Z_UNCHECKED
Z_UNSAFE_INDEXABLE`. They are kept for their value and followed only through
bounded views forged once, where they come in:

- `Z_IN(strm)` / `Z_OUT(strm)` — views with the bounds of `avail_in` /
  `avail_out` (`Z_IN_VIEW_T` / `Z_OUT_VIEW_T`);
- `Z_READ_IN` / `Z_READ_OUT` — `__unsafe_forge_single` reads of the cursor
  fields (they can hold a one-past-the-end value);
- `Z_BYTES(p, n)` / `Z_CBYTES(p, n)` — forge a counted view of `n` bytes.

Trusted: the API pairs each buffer pointer with its count (zlib.h's
contract). Direct reads/writes of the cursor fields happen in `__unsafe`
blocks or functions.

### Internal state buffers

Deflate/inflate state buffers are `Z_OWNED` + `Z_COUNTED_BY(<size field>)`,
allocated via `Z_ALLOC_BYTES` / `Z_ALLOC_USH` / `Z_ALLOC_STATE` and assigned
with `_Set(field, count, ptr, count)` so pointer and count move together (the
count-group rule).

### State casts

`strm->state` is opaque; casts to the concrete types go through small
`__unsafe` functions (`Z_CAST_DEFLATE_STATE`, `Z_CAST_INFLATE_STATE`,
`Z_FORGE_STATE`, ...), followed by a null check.

### Runtime bounds model (what the port relies on)

Lessons learned while debugging — these shaped the code:

- `__unsafe_forge_bidi_indexable(T, p, n)` is pointer-identity at runtime; it
  records the view `[p, p+n)` and every later read/write is checked against
  it, **even inside `__unsafe`** (which lifts compile-time rules only).
- A pointer forged as a *single* (`__unsafe_forge_single`) keeps an **empty**
  runtime view: indexing it at all traps. Never hand such a pointer back as a
  write cursor.
- Converting a bounded pointer to a plain pointer is checked at runtime: it
  traps ("Pointer above bounds while casting") when the pointer sits at or
  above the view's end — e.g. an output cursor after the last buffer byte was
  consumed. Re-forge such a cursor with `__unsafe_forge_single` before
  passing it on (see `inf_leave` and `inflateSetDictionary`).
- Arithmetic on a plain (bounds-less) pointer is a compile error; on a
  bounded pointer it is allowed, but dereferencing outside the recorded view
  traps at runtime.
- Assigning a counted pointer requires a corresponding assignment of its
  count variable in the same scope (the count-group rule); a copy from a
  second local satisfies it without the plain-build `-Wself-assign`.
- The ownership checker reports cast/conversion errors even inside
  `__unsafe` (see "Ownership" below).

### Key call-site patterns

- **`inflate()` `inf_leave`**: `updatewindow` takes the output *cursor* as a
  plain pointer (as upstream). The local `put` carries the output view's
  bounds and sits at their end once the buffer is full, so it is re-forged
  with `__unsafe_forge_single` before the call.
- **`updatewindow`**: `end` is the cursor; the copy reads the last `wsize`
  bytes ending at it. A two-step forge anchors a view at `end` (arithmetic on
  the plain parameter is rejected) and then forges the view of the `wsize`
  bytes ending at the cursor; every read in the branches lands inside it.
- **`inflate_fast`**: the entry view covers only the *remaining* output, but
  match copies read output written earlier in the same `inflate()` call.
  `out` is re-forged over the whole region `[beg, beg + start)` this call may
  use (`beg` = the cursor when `inflate()` was entered, `start` its
  `avail_out`), keeping the current cursor: `forge(beg, start) + (out - beg)`.
- **`copy_back`** returns nothing; the caller advances `out` itself
  (`out += len`). A returned pointer would re-bind `out` to a narrow (or
  empty) runtime view, and the loop keeps writing past it under the
  output-space guards.
- **`Z_copy_window_strm` / `Z_copy_stored` / `deflateGetDictionary` /
  `Z_copy_pending_out`**: plain pointer parameters (or `next_out` cursors)
  are given the exact byte count they are copied with, in a small `__unsafe`
  forge, before the `zmemcpy`.

### SIMD / assembly paths

Disabled under `__SAFE_C__`: `adler32.c` defines `Z_NO_ADLER32_SIMD`;
`crc32.c` defines `Z_NO_PCLMUL`/`Z_NO_ZBC`, undefs the braided `W`, and
guards `ARMCRC32_WORD` with `!defined(__SAFE_C__)`. The portable C paths
compute identical results (the byte-identical and cross-decode gates prove
it; the `example` outputs match apart from the two "compiled in" lines).

### Callbacks (inflateBack)

The `in_func` callback takes a holder struct instead of a raw
pointer-to-pointer parameter under `__SAFE_C__` only (Safe C has no rule for
those); for other compilers the upstream `in_func` signature is kept
unchanged, and `infback.c`'s `PULL()` macro has a matching non-Safe-C form.
`inflateBack`'s
window is the caller's buffer, given its `wsize` bounds via `Z_BYTES`.

## `__unsafe` sites

~42 blocks and ~16 function-level `__unsafe` sites, each with a reason in the
comment above it. The recurring ones:

- forges of caller buffers and of freshly allocated memory (`Z_BYTES`,
  `Z_CBYTES`, `Z_ALLOC_*`, the state casts);
- reads/writes of the `next_in`/`next_out` cursor fields;
- casts the checker has no rule for (opaque state casts, `voidpf` for the
  allocator, `void*` for `zmemzero`);
- the overlapping copies (`copy_back`, the window copies) where the source
  and destination views overlap by design.

### Review pass: fewer blocks, checked gzip-header paths

A review pass removed `__unsafe` blocks that bought no safety and fixed a
latent crash in the gzip-header write path:

- **Redundant wrappers removed**: `Z_CAST_DEFLATE_STATE`, `Z_static_tree_view`
  and friends are function-level `__unsafe` already; the `__unsafe { }`
  blocks around their call sites (4 in deflate.c, 2 in trees.c) and an inline
  `s->strm` read (now `Z_of_strm`) were dropped.
- **GZIP_STATE / HCRC_STATE blocks removed**: those blocks only read scalar
  fields (`text`, `time`, `os`, `hcrc`, `extra_len`) and compare pointers
  through the checked `gh` local — no `__unsafe` needed. `HCRC_UPDATE` now
  takes the checked `gh` instead of dereferencing the unchecked `s->gzhead`.
- **Gzip-header bug fixed**: `gz_header.name`/`comment` were annotated
  `Z_UNCHECKED Z_COUNTED_BY(name_max)`, but `name_max`/`comm_max` are only
  valid when *reading* a header; on the write path they are 0, so the
  enforced runtime view was empty and any indexing trapped
  (`deflateSetHeader` + `deflate` panicked in the Safe C build — the test
  suite never exercised this path). The fields are now
  `Z_NULLABLE Z_NULL_TERMINATED` (the `deflateSetHeader` contract: they are
  zero-terminated). The write path uses the sanctioned
  `__null_terminated_to_indexable` conversion, which scans for the
  terminator at run time (trapping on a contract violation) and bounds the
  reads by the string's real length; the NUL is the view's upper bound, not
  in it, so the name/comment loops synthesize the terminator (`Z_TERM_LEN`
  gives the length). The read path (inflate) fills the caller's buffer
  bounded by `name_max`/`comm_max` through `Z_head_put_byte`, which forges
  that view. The `extra` field keeps its `extra_len` count and is read
  through `Z_gzextra`, so the extra-field copies are bounds-checked too.
- **New gate**: `safe-c-test.sh` now round-trips a gzip stream written with
  `deflateSetHeader` (name, comment, extra, hcrc), with both a large and a
  16-byte output buffer (the latter splits the header write across many
  `deflate()` calls, exercising the `gzindex` resume path), and compares the
  compressed bytes with the plain build's.
- **Second pass: 6 more blocks removed** (67 -> 61), each verified against
  the compiler (error counts unchanged, 19/19 gates, byte-identical output):
  - `read_buf()` (deflate.c): the whole copy/checksum/advance block was
    unnecessary — `Z_BYTES` is a plain function (its forge is internal), the
    cursor advance is legal as `strm->next_in = strm->next_in + len`, and an
    explicit `in == Z_NULL` check replaced the null-permissiveness the block
    had been hiding (a small safety gain, not just a count reduction);
  - `deflateResetKeep()` / `deflatePrime()` (deflate.c): the
    `s->pending_out = s->pending_buf` assignments need no `__unsafe` (the
    same assignment in `flush_pending()` never had one); deflatePrime's
    cursor read and copy loop merged into one block;
  - `deflate()` (deflate.c): the `strm_->next_out = strm_->next_out + len`
    advance, legal as a plain cursor-field arithmetic like elsewhere;
  - `inflateSync` (inflate.c): `ni += len` replaced by advancing the cursor
    field directly, same reason;
  - `Z_ALLOC` / `Z_ALLOC_CALL` (zutil.h): the two `opaque`-read blocks
    collapsed into one shared `Z_opaque()` helper (2 blocks -> 1).
  - Tried and rejected: routing `Z_detect_data_type` (trees.c) through
    `Z_of_strm` — the borrow does not survive the `detect_data_type(s)`
    call, so the function-level `__unsafe` stays; and unwrapping the gzip
    `wraplen` block — `Z_TERM_LEN(gh->name)` follows an `_Unchecked`
    pointer, so the block stays.
- **Third pass: 15 more blocks removed** (57 -> 42), each verified against
  the compiler (front-end errors 0, ownership errors 119 -> 104, 19/19
  gates, byte-identical output):
  - `inflate.c` / `infback.c` (9 blocks): the `state->lencode` /
    `state->distcode` table resets no longer forge — at those points
    `state->next == state->codes`, and `codes[]` is the state's own array,
    so `state->lencode = state->codes;` assigns the counted field
    (counted by the constant `ENOUGH`) directly. The `state->next =
    Z_FORGE_VIEW(code *, z_next, ...)` write-backs after `inflate_table`
    became plain `state->next = z_next;` (the field is owned and uncounted;
    the forge bought nothing). The `inflateCopy` window copy now relies on
    `state->window`'s own `wsize` count and the fresh destination's
    allocation count — with an explicit `state->window != Z_NULL` check
    (a small safety gain over the old block, which hid the null).
    Not removable: the `distcode` assignment from the *advanced* `next`
    ("assigning ... with count value of 1732 from 'code *__single' always
    fails" — an uncounted owned pointer cannot feed a counted field), and
    the `copy_back` inner launder block (arithmetic on the single pointer
    `out` is rejected even inside the outer `__unsafe`).
  - `infback.c` STORED copy (1 block): `next` and `put` already carry their
    bounded views (the callback input and the window), so the extra forge
    of `next` to `copy` bytes and the block around the copy/advance are
    redundant — `zmemcpy(put, next, copy); next += copy; put += copy;`.
  - `inftrees.c` (1 block): the `if (base == NULL)` forge of `lbase`/`lext`
    was dead — it only ran for `CODES` (where `base` stays null), and for
    `CODES` the `work[sym] >= match` read branch is never taken (match = 20
    is above every code-length symbol); for `LENS`/`DISTS` the branch is
    not taken and the reads happen inside the existing `__unsafe`.
  - `deflate.c` (3 blocks): the inner `__unsafe { }` blocks inside the
    function-level `__unsafe` helpers `Z_copy_in_window_supplant`,
    `Z_copy_in_window` and `Z_copy_window_strm` were redundant — the
    function-level annotation already lifts the rules for the whole body.
    (Error counts unchanged: those forges were already owned-error-free.)
  - Tried and rejected again: unwrapping the `deflateBound` gzip `wraplen`
    block a third way — reading `gh->name` out with the sanctioned
    `__null_terminated_to_indexable` conversion outside `__unsafe` is
    accepted in `deflate()`'s gzip path but refused in `deflateBound`
    ("an '_Unchecked' pointer is followed only inside '__unsafe'"), and
    marking `Z_TERM_LEN` function-level `__unsafe` is rejected by the
    compiler ("its body passes them"). The block stays.

## Ownership (105 left)

Not a gate: the reference port lz4-safe-c is considered done with 68 left.
Categories (identical in kind to lz4's):

- **56 "a pointer cast has no ownership rule"** — casts and forges inside the
  `__unsafe { }` blocks and helper functions: a block lifts every rule except
  ownership, and the checker still reports the cast. The suggested fix (a
  small `__unsafe` function per cast) would hide the trust from the call
  sites, so they stay, as in lz4.
- **20 "a pointer conversion between different types has no ownership
  rule"** — the same casts seen as conversions (`code*` table pointers,
  `internal_state` casts, `voidpf` for `ZFREE`).
- **10 "used after the call"** — borrow-liveness in `deflate()`/`inflate()`:
  the stream↔state ownership cycle (the state owns the window and the tables,
  the stream owns the state) and re-acquisition after `deflate()`/`flush()`
  calls; the code re-acquires the pointers, the checker wants the borrow
  proven dead.
- **5 "pointer to a pointer parameter has no rule"** — `inflate_table`'s
  `code **table` and the `gz`-adjacent out-parameters; lz4 accepted 3 of
  these.
- **5 "may still own memory when it is given another value"** —
  `compress.c`/`uncompr.c` early returns and `state->next` reassignments;
  the fix is `_Take()`/free-before-reassign, left for a follow-up.
- **3 "two arguments reach the same owner"** — `deflate()` passes the window
  and the stream state that owns it; worked around with the `FLUSH_BLOCK`
  stack copy, three sites remain.
- **3 "passed to Z_FREE: this is a borrow"** — freeing through the stream's
  allocator while the field is a borrow.
- **2 misc** — one may-still-own-at-return, one pointer to a temporary.

### `compress.c` / `uncompr.c`

Annotated in this pass: the public `compress*`/`uncompress*` declarations in
`zlib.h` and their definitions carry `Z_NULLABLE` and `Z_COUNTED_BY`
(`source` by its length, `dest` by `*destLen`); the bodies are unchanged
(they go through `deflate`/`inflate`, already ported). They compile under
`safecc` with the same 1 ownership error each as before.

### `adler32_z` null-buffer behaviour

The null check moved ahead of the `len == 1` fast path, so a null `buf` now
returns the initial value `1L` for every `len` (upstream crashed for
`len == 1` and returned `1L` only for `len != 1`). A strict improvement, but
a behaviour change for the previously-crashing case.

### Forge audit checklist

Every `__unsafe_forge_*` / `Z_BYTES` / `Z_CBYTES` / `Z_ALLOC_*` site is a
trusted claim that the caller supplied a buffer of the given size (the
forges do no runtime range validation). When adding a forge, record at the
site: (1) who guarantees the count, (2) whether the buffer may be null and
what the empty-view behaviour is, (3) whether the view may be advanced past
its end (cursors are re-forged with `__unsafe_forge_single` before being
handed back, per the runtime bounds model above). `gz_header.extra` is
counted by `extra_len` (the filled length, not `extra_max` capacity); the
read path fills it through `Z_head_put_byte`/`Z_gzextra` bounded by the
max, never by indexing through `extra_max`.

## Known limitations / compiler asks

- Safe C's ownership checker cannot check static initializers (ClangIR
  limitation): affects `trees.c`'s `static_l_desc`/`static_d_desc`/
  `static_bl_desc`; the table fields are borrows of global data.
- Chained assignment `a = b = expr` to two counted fields crashes the
  checker (`FinalizePreAssignCheck` assert); the code splits them.
- `__unsafe_forge_bidi_indexable` performs no runtime validation of the range
  it is given (by design — it is the trusted forge); the port's forges are
  documented as trusted at each site.

## Testing

`./safe-c-test.sh` (21/21 at the last commit; all five inputs are required
— a missing input fails the run instead of silently reducing the gate
count — and the expected total is asserted):

1. builds the plain and the Safe C libraries (Safe C objects with
   `-fsafe-c -mllvm -safe-c-ownership=false -Wno-unused-unsafe`, `gz*` and
   the tests plain);
2. round trip: compress and decompress 5 files (`zlib.h`, `deflate.c`,
   `trees.c`, `zlib.3.pdf`, `/usr/share/dict/words`) with the Safe C build;
3. byte-identical: Safe C output `cmp`s the plain build's (gzip MTIME
   normalized);
4. cross-decode: each build decodes the other's output;
5. the `example` self-test runs on the Safe C library and matches the plain
   build's output (modulo the SIMD lines);
6. the Safe C front-end/warning gate: `safe-c-count.sh` totals must show 0
   front-end errors and 0 warnings (ownership-on errors remain documented
   above and are not a gate);
7. the gzip-header regression (`test/gzhead_safe.c`): a `deflateSetHeader`
   stream (name, comment, extra, hcrc) compresses to the same bytes on both
   builds and round-trips, with a large and a 16-byte output buffer (see the
   review pass above — this path used to trap in the Safe C build).