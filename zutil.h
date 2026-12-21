/* zutil.h -- internal interface and configuration of the compression library
 * Copyright (C) 1995-2026 Jean-loup Gailly, Mark Adler
 * For conditions of distribution and use, see copyright notice in zlib.h
 */

/* WARNING: this file should *not* be used by applications. It is
   part of the implementation of the compression library and is
   subject to change. Applications should only use zlib.h.
 */

/* @(#) $Id$ */

#ifndef ZUTIL_H
#define ZUTIL_H

#ifdef HAVE_HIDDEN
#  define ZLIB_INTERNAL __attribute__((visibility ("hidden")))
#else
#  define ZLIB_INTERNAL
#endif

#include "zlib.h"

/* Safe C (see PORT.md): the annotation header. Under -fsafe-c the compiler
   includes its own copy first and this one is a no-op (same include guard);
   for every other compiler it defines the annotations as nothing and _Set()
   as the two assignments it stands for, so the library sources compile
   unchanged. */
#include "safec.h"

/* Safe C: forge a bounded (bidirectionally indexable) view of an array. The
   third argument to __unsafe_forge_bidi_indexable is a byte size, not an
   element count, so it is the count times the element size; pass the target
   pointer type T and the pointer P and this computes the byte size from P's
   pointee, so the result's __counted_by(count) matches what the forge
   records. For a one-byte element type this is the count itself. Defined here
   (not in safec.h) because -fsafe-c auto-includes its own safec.h, which
   makes the local one a no-op; zutil.h is always processed. */
#define Z_FORGE_VIEW(T, P, count) \
    __unsafe_forge_bidi_indexable(T, (P), (z_size_t)(count) * sizeof(*((P))))

#if defined(STDC) && !defined(Z_SOLO)
#  if !(defined(_WIN32_WCE) && defined(_MSC_VER))
#    include <stddef.h>
#  endif
#  include <string.h>
#  include <stdlib.h>
#endif

#ifndef local
#  define local static
#endif
/* since "static" is used to mean two completely different things in C, we
   define "local" for the non-static meaning of "static", for readability
   (compile with -Dlocal if your debugger can't find static symbols) */

/* Keep the copyright strings in the object files and in linked binaries. */
#ifdef __has_attribute
#  if __has_attribute(used)
#    define Z_KEEP_USED __attribute__((used))
#  endif
#endif
#ifdef HAVE_RETAIN
#  define Z_KEEP_RETAIN __attribute__((retain))
#endif
#ifndef Z_KEEP_USED
#  define Z_KEEP_USED
#endif
#ifndef Z_KEEP_RETAIN
#  define Z_KEEP_RETAIN
#endif
#define Z_KEEP Z_KEEP_USED Z_KEEP_RETAIN

extern const char deflate_copyright[];
extern const char inflate_copyright[];
extern const char inflate9_copyright[];

typedef unsigned char  uch;
typedef uch FAR uchf;
typedef unsigned short ush;
typedef ush FAR ushf;
typedef unsigned long  ulg;

/* Find an eight-byte unsigned integer type, Z_U8, the same way as Z_U4 in
   zconf.h: first from the predefined sizes, then for MSVC, lastly from
   limits.h. */
#if !defined(Z_U8) && defined(__CHAR_BIT__) && defined(__SIZEOF_INT__) && \
    defined(__SIZEOF_LONG__) && defined(__SIZEOF_LONG_LONG__)
#  if __CHAR_BIT__ != 8
#  elif __SIZEOF_LONG__ == 8
#    define Z_U8 unsigned long
#  elif __SIZEOF_LONG_LONG__ == 8
#    define Z_U8 unsigned long long
#  elif __SIZEOF_INT__ == 8
#    define Z_U8 unsigned
#  endif
#endif
#if !defined(Z_U8) && defined(_MSC_VER)
#  if _MSC_VER >= 1400
#    define Z_U8 unsigned long long
#  endif
#endif
#if !defined(Z_U8) && !defined(Z_SOLO) && defined(STDC)
#  include <limits.h>
#  if (ULONG_MAX == 0xffffffffffffffff)
#    define Z_U8 unsigned long
#  elif (ULLONG_MAX == 0xffffffffffffffff)
#    define Z_U8 unsigned long long
#  elif (ULONG_LONG_MAX == 0xffffffffffffffff)
#    define Z_U8 unsigned long long
#  elif (UINT_MAX == 0xffffffffffffffff)
#    define Z_U8 unsigned
#  endif
#endif

/* Define Z_REG64 if the machine has 64-bit general registers. crc32.c uses
   this to choose how many braids to compute, and inffast.c to choose its
   decoding loop (along with Z_UNALIGNED_FAST -- see below). Each macro tested
   here is defined by gcc, clang, or other compiler for that architecture if,
   and only if, the general registers are 64 bits, including ABIs with 32-bit
   pointers on 64-bit registers.

   The logic here can be overridden by defining Z_REG64 to use the 64-bit code
   on a machine not listed, or Z_REG32 to use the 32-bit code on one that is.
   Z_REG64 is defined only if a 64-bit type has been found, that is, Z_U8 is
   defined. */
#if defined(Z_REG64) && defined(Z_REG32)
#  error Only one of Z_REG64 and Z_REG32 can be defined
#endif
#if defined(Z_REG64) && !defined(Z_U8)
#  error Z_REG64 needs a 64-bit integer type (Z_U8), which was not found
#endif
#if !defined(Z_REG64) && !defined(Z_REG32) && defined(Z_U8) && ( \
        defined(__x86_64__) || defined(_M_X64) || \
        defined(__aarch64__) || defined(_M_ARM64) || \
        defined(__powerpc64__) || (defined(_AIX) && defined(__64BIT__)) || \
        defined(__s390x__) || \
        (defined(__riscv_xlen) && __riscv_xlen == 64) || \
        (defined(__loongarch_grlen) && __loongarch_grlen == 64) || \
        defined(__mips64) || \
        defined(__arch64__) || defined(__sparcv9))
#  define Z_REG64
#endif

/* Define Z_UNALIGNED_FAST if the machine loads and stores words at unaligned
   addresses at about the same speed as aligned addresses. This important to
   know in zlib where the compiler converts a zmemcpy() between memory and a
   variable in the code into a single load or store instruction. Define
   Z_UNALIGNED_SLOW if it is noticably slower, e.g. the processor traps
   unaligned accesses to simulate them, like many RISC-V processors or early
   ARM. If neither is defined, it is not known. inffast.c uses this to choose
   its decoding loop. 32-bit ARM is considered fast when the compiler says so
   (__ARM_FEATURE_UNALIGNED, ARMv6 and later), and RISC-V when the compiler
   says so (__riscv_misaligned_fast, as with -mno-strict-align, or a -mcpu for
   a core with fast misaligned access). RISC-V hardware that traps misaligned
   accesses and emulates them, makes inflate's "fast" loop many times slower,
   so -mno-strict-align should be given only for hardware known to conform.
   LoongArch is fast, except with clang before 17, which assembles unaligned
   loads from bytes. MIPS is slow, since its unaligned loads are pairs of
   instructions (lwl/lwr, ldl/ldr).

   The builder can define either Z_UNALIGNED_FAST or Z_UNALIGNED_SLOW to
   override what would be found here. */
#if defined(Z_UNALIGNED_FAST) && defined(Z_UNALIGNED_SLOW)
#  error Only one of Z_UNALIGNED_FAST and Z_UNALIGNED_SLOW can be defined
#endif
#if !defined(Z_UNALIGNED_FAST) && !defined(Z_UNALIGNED_SLOW)
#  if defined(__x86_64__) || defined(_M_X64) || \
      defined(__i386__) || defined(_M_IX86) || \
      defined(__aarch64__) || defined(_M_ARM64) || \
      defined(__ARM_FEATURE_UNALIGNED) || defined(_M_ARM) || \
      defined(__powerpc__) || defined(__powerpc64__) || defined(_ARCH_PPC) || \
      defined(__s390__) || defined(__s390x__) || \
      (defined(__loongarch__) && \
       !(defined(__clang__) && __clang_major__ < 17)) || \
      defined(__riscv_misaligned_fast)
#    define Z_UNALIGNED_FAST
#  elif defined(__arm__) || \
        defined(__riscv_misaligned_slow) || \
        defined(__riscv_misaligned_avoid) || \
        defined(__mips__) || defined(__mips) || \
        defined(__sparc__) || defined(__sparc)
#    define Z_UNALIGNED_SLOW
#  endif
#endif

extern ZLIB_INTERNAL z_const char * const z_errmsg[10];
/* (size given to avoid silly warnings with Visual C++) */

#define ERR_MSG(err) z_errmsg[(err) < -6 || (err) > 2 ? 9 : 2 - (err)]

#define ERR_RETURN(strm,err) \
  return (strm->msg = ERR_MSG(err), (err))
/* To be used only when the state is known to be valid */

        /* common constants */
#if MAX_WBITS < 9 || MAX_WBITS > 15
#  error MAX_WBITS must be in 9..15
#endif
#ifndef DEF_WBITS
#  define DEF_WBITS MAX_WBITS
#endif
/* default windowBits for decompression. MAX_WBITS is for compression only */

#if MAX_MEM_LEVEL >= 8
#  define DEF_MEM_LEVEL 8
#else
#  define DEF_MEM_LEVEL  MAX_MEM_LEVEL
#endif
/* default memLevel */

#define STORED_BLOCK 0
#define STATIC_TREES 1
#define DYN_TREES    2
/* The three kinds of block type */

#define MIN_MATCH  3
#define MAX_MATCH  258
/* The minimum and maximum match lengths */

#define PRESET_DICT 0x20 /* preset dictionary flag in zlib header */

        /* target dependencies */

#if defined(MSDOS) || (defined(WINDOWS) && !defined(WIN32))
#  define OS_CODE  0x00
#  ifndef Z_SOLO
#    if defined(__TURBOC__) || defined(__BORLANDC__)
#      if (__STDC__ == 1) && (defined(__LARGE__) || defined(__COMPACT__))
         /* Allow compilation with ANSI keywords only enabled */
         void _Cdecl farfree( void *block );
         void *_Cdecl farmalloc( unsigned long nbytes );
#      else
#        include <alloc.h>
#      endif
#    else /* MSC or DJGPP */
#      include <malloc.h>
#    endif
#  endif
#endif

#ifdef AMIGA
#  define OS_CODE  1
#endif

#if defined(VAXC) || defined(VMS)
#  define OS_CODE  2
#  define F_OPEN(name, mode) \
     fopen((name), (mode), "mbc=60", "ctx=stm", "rfm=fix", "mrs=512")
#endif

#ifdef __370__
#  if __TARGET_LIB__ < 0x20000000
#    define OS_CODE 4
#  elif __TARGET_LIB__ < 0x40000000
#    define OS_CODE 11
#  else
#    define OS_CODE 8
#  endif
#endif

#if defined(ATARI) || defined(atarist)
#  define OS_CODE  5
#endif

#ifdef OS2
#  define OS_CODE  6
#  if defined(M_I86) && !defined(Z_SOLO)
#    include <malloc.h>
#  endif
#endif

#if defined(MACOS)
#  define OS_CODE  7
#endif

#if defined(__acorn) || defined(__riscos)
#  define OS_CODE 13
#endif

#if defined(WIN32) && !defined(__CYGWIN__)
#  define OS_CODE  10
#endif

#ifdef _BEOS_
#  define OS_CODE  16
#endif

#ifdef __TOS_OS400__
#  define OS_CODE 18
#endif

#ifdef __APPLE__
#  define OS_CODE 19
#endif

#if defined(__BORLANDC__) && !defined(MSDOS)
  #pragma warn -8004
  #pragma warn -8008
  #pragma warn -8066
#endif

/* provide prototypes for these when building zlib without LFS */
#ifndef Z_LARGE64
   ZEXTERN uLong ZEXPORT adler32_combine64(uLong, uLong, z_off64_t);
   ZEXTERN uLong ZEXPORT crc32_combine64(uLong, uLong, z_off64_t);
   ZEXTERN uLong ZEXPORT crc32_combine_gen64(z_off64_t);
#endif

        /* common defaults */

#ifndef OS_CODE
#  define OS_CODE  3     /* assume Unix */
#endif

#ifndef F_OPEN
#  define F_OPEN(name, mode) fopen((name), (mode))
#endif

         /* functions */

#if defined(pyr) || defined(Z_SOLO)
#  define NO_MEMCPY
#endif
#if defined(SMALL_MEDIUM) && !defined(_MSC_VER) && !defined(__SC__)
 /* Use our own functions for small and medium model with MSC <= 5.0.
  * You may have to use the same strategy for Borland C (untested).
  * The __SC__ check is for Symantec.
  */
#  define NO_MEMCPY
#endif
#if defined(STDC) && !defined(HAVE_MEMCPY) && !defined(NO_MEMCPY)
#  define HAVE_MEMCPY
#endif
#ifdef HAVE_MEMCPY
#  ifdef SMALL_MEDIUM /* MSDOS small or medium model */
#    define zmemcpy _fmemcpy
#    define zmemcmp _fmemcmp
#    define zmemzero(dest, len) _fmemset(dest, 0, len)
#  else
#    define zmemcpy memcpy
#    define zmemcmp memcmp
#    define zmemzero(dest, len) memset(dest, 0, len)
#  endif
#else
   void ZLIB_INTERNAL zmemcpy(void FAR *, const void FAR *, z_size_t);
   int ZLIB_INTERNAL zmemcmp(const void FAR *, const void FAR *, z_size_t);
   void ZLIB_INTERNAL zmemzero(void FAR *, z_size_t);
#endif

/* Report whether the vector Adler-32 and hardware CRC-32 code are compiled in,
   for zlibCompileFlags() */
int ZLIB_INTERNAL adler32_simd_built(void);
int ZLIB_INTERNAL crc32_hw_built(void);

/* Diagnostic functions */
#ifdef ZLIB_DEBUG
#  include <stdio.h>
   extern int ZLIB_INTERNAL z_verbose;
   extern void ZLIB_INTERNAL z_error(char *m);
#  define Assert(cond,msg) {if(!(cond)) z_error(msg);}
#  define Trace(x) {if (z_verbose>=0) fprintf x ;}
#  define Tracev(x) {if (z_verbose>0) fprintf x ;}
#  define Tracevv(x) {if (z_verbose>1) fprintf x ;}
#  define Tracec(c,x) {if (z_verbose>0 && (c)) fprintf x ;}
#  define Tracecv(c,x) {if (z_verbose>1 && (c)) fprintf x ;}
#else
#  define Assert(cond,msg)
#  define Trace(x)
#  define Tracev(x)
#  define Tracevv(x)
#  define Tracec(c,x)
#  define Tracecv(c,x)
#endif

#ifndef Z_SOLO
   voidpf Z_NULLABLE ZLIB_INTERNAL zcalloc(voidpf opaque, unsigned items,
                                unsigned size);
   void ZLIB_INTERNAL zcfree(voidpf opaque, voidpf ptr);
#endif

#ifdef __SAFE_C__
/* Safe C: the length of a caller's zero-terminated string (a gzip header
   name or comment). The sanctioned __null_terminated_to_indexable conversion
   scans for the terminator at run time (trapping if the caller broke the
   contract) and the converted pointer's upper bound is the terminator's
   address, so the length is the distance; the NUL itself is not in the
   view. */
__attribute__((unused)) static z_size_t
Z_TERM_LEN(const Bytef *Z_NULLABLE Z_NULL_TERMINATED s) {
    if (s == Z_NULL) return 0;
    const Bytef *__bidi_indexable q = __null_terminated_to_indexable(s);
    return (z_size_t)(__ptr_upper_bound(q) - q);
}

/* Safe C: the stream's allocator and free are function pointers that may be
   null (the stream checks them before use). Z_ALLOC calls the allocator and
   forges the result with the size asked for, as an owner; the cast to the
   type a caller wants is done in Z_CAST_PTR, a small __unsafe function (the
   memory is fresh, so the cast forges no pointer). Trusted: the application's
   allocator returns the bytes it was asked for, or null (zlib.h's contract). */
__unsafe static void *_Owned Z_NULLABLE
Z_ALLOC_RAW(void *Z_NULLABLE opaque, alloc_func a, unsigned items, unsigned size) {
    void *__single Z_NULLABLE p = a(opaque, items, size);
    return __unsafe_forge_bidi_indexable(void *_Owned, p,
        (z_size_t)items * size);
}
/* Safe C: read the stream's opaque pointer (a Z_UNCHECKED borrow of the
   application's private data, never followed) into a plain pointer for the
   allocator calls. The one __unsafe the allocator helpers need. */
__attribute__((unused)) static voidpf Z_NULLABLE
Z_opaque(z_streamp strm) {
    voidpf __single Z_NULLABLE op;
    __unsafe { op = (strm)->opaque; }
    return op;
}

__attribute__((unused)) static void *_Owned Z_NULLABLE
Z_ALLOC(z_streamp strm, unsigned items, unsigned size) {
    alloc_func a = (strm)->zalloc;
    if (a == Z_NULL) return Z_NULL;
    return Z_ALLOC_RAW(Z_opaque(strm), a, items, size);
}
/* Safe C: cast a fresh allocation to the type it holds. */
__attribute__((unused)) static void *_Owned Z_NULLABLE
Z_CAST_PTR(void *_Owned Z_NULLABLE p) {
    return p;
}
__unsafe __attribute__((unused)) static void
Z_FREE(z_streamp strm, void *_Owned Z_NULLABLE addr) {
    free_func f = (strm)->zfree;
    void *__single Z_NULLABLE op = (strm)->opaque;
    if (addr != Z_NULL && f != Z_NULL)
        f(op, addr);
}
#define ZALLOC(strm, items, size) Z_CAST_PTR(Z_ALLOC((strm), (items), (size)))
#define ZFREE(strm, addr)  Z_FREE((strm), (addr))
#define TRY_FREE(s, p) {if (p) ZFREE(s, p);}
#else
#define ZALLOC(strm, items, size) \
           (*((strm)->zalloc))((strm)->opaque, (items), (size))
#define ZFREE(strm, addr)  (*((strm)->zfree))((strm)->opaque, (voidpf)(addr))
#define TRY_FREE(s, p) {if (p) ZFREE(s, p);}
#endif

#ifdef __SAFE_C__
/* Safe C (see PORT.md): a bounded view of a caller buffer, given once where it
   comes in. The API pairs each buffer pointer with a size (zlib.h's contract);
   this gives the pointer that size, so the library's accesses are checked
   against it. A null buffer (size 0) becomes an empty view no access can
   reach. Trusted: the caller's buffer really holds n bytes, or is null. The
   forge is the only unsafe part; the rest is ordinary code. Other compilers:
   casts. */
__attribute__((unused)) static Bytef *__counted_by(n)
Z_BYTES(Bytef *Z_NULLABLE p, z_size_t n) {
    static const Bytef noBytes[1] = { 0 };
    if (p == Z_NULL) __unsafe { return __unsafe_forge_bidi_indexable(Bytef *, (Bytef *)noBytes, 0); }
    __unsafe { return __unsafe_forge_bidi_indexable(Bytef *, p, n); }
}
__attribute__((unused)) static const Bytef *__counted_by(n)
Z_CBYTES(const Bytef *Z_NULLABLE p, z_size_t n) {
    static const Bytef noBytes[1] = { 0 };
    if (p == Z_NULL) __unsafe { return __unsafe_forge_bidi_indexable(const Bytef *, noBytes, 0); }
    __unsafe { return __unsafe_forge_bidi_indexable(const Bytef *, p, n); }
}

/* Safe C: copy n bytes from a bounded source to a caller buffer. The source
   is given its bounds (it is the window, counted by its size), so the copy is
   checked; the destination is the caller's own buffer. */
__attribute__((unused)) static void
Z_COPY_BYTES(Bytef *Z_COUNTED_BY(n) dst, const Bytef *Z_COUNTED_BY(n) src, z_size_t n) {
    zmemcpy(dst, src, n);
}

/* Safe C: the stream's input and output buffers are borrows of the caller's
   memory (z_stream's next_in / next_out, _Unchecked Z_UNSAFE_INDEXABLE), kept
   for their value and followed only through these views, which give them the
   bounds of avail_in / avail_out. The stream's entry points reject a null
   next_out, and a null next_in only with avail_in 0, so the view is empty
   exactly when there is no work. Trusted: the API pairs each pointer with its
   count (zlib.h). The cursor fields are __unsafe_indexable (they can land
   one-past-the-end when the buffer is consumed), so they cannot be converted
   to a plain pointer implicitly; reading one goes through __unsafe_forge_single,
   the sanctioned conversion (a bounds-less single pointer), inside __unsafe. */
/* The view functions carry the count in their result type, so a caller that
   assigns the result to a local keeps the bounds (a plain helper function's
   result would come back uncounted). */
/* Safe C: read a __unsafe_indexable cursor field into a plain pointer. The
   field can hold a one-past-the-end value (the cursor after the last byte was
   consumed), so it has no implicit conversion to a plain pointer; this is the
   sanctioned conversion, a bounds-less single pointer. The function is __unsafe
   (the forge turns off the checks); trusted: the field is a borrow of the
   caller's buffer, kept for its value, and the caller has checked the matching
   avail count before following it. */
__attribute__((unused)) __unsafe static const Bytef *Z_NULLABLE
Z_READ_IN(z_streamp strm) {
    return __unsafe_forge_single(const Bytef *Z_NULLABLE, strm->next_in);
}
__attribute__((unused)) __unsafe static Bytef *Z_NULLABLE
Z_READ_OUT(z_streamp strm) {
    return __unsafe_forge_single(Bytef *Z_NULLABLE, strm->next_out);
}
__attribute__((unused)) static const Bytef *Z_NULLABLE __counted_by(n)
Z_IN_VIEW_T(z_streamp strm, z_size_t n) {
    /* Safe C: next_in is a borrow (Z_UNCHECKED Z_UNSAFE_INDEXABLE); read it and
       let Z_CBYTES give it its bounds, which is the trusted step. */
    const Bytef *Z_NULLABLE p = Z_READ_IN(strm);
    return Z_CBYTES(p, n);
}
__attribute__((unused)) static Bytef *Z_NULLABLE __counted_by(n)
Z_OUT_VIEW_T(z_streamp strm, z_size_t n) {
    Bytef *Z_NULLABLE p = Z_READ_OUT(strm);
    return Z_BYTES(p, n);
}
#define Z_IN(strm) Z_IN_VIEW_T((strm), (strm)->avail_in)
#define Z_OUT(strm) Z_OUT_VIEW_T((strm), (strm)->avail_out)

/* Safe C: ZALLOC goes through the stream's allocator, a function pointer whose
   result size the compiler cannot verify. These do the allocation and then
   forge the result with the size asked for, so assigning it to a bounded field
   or indexing it is checked; they return null on failure, as ZALLOC does.
   Trusted: the application's allocator returns the bytes it was asked for, or
   null (zlib.h's contract). The forge is the only unsafe part. Z_ALLOC_BYTES
   bounds items*size bytes; Z_ALLOC_USH bounds items elements of a two-byte
   type (Pos). Other compilers: the plain ZALLOC casts. */
__attribute__((unused)) static voidpf Z_NULLABLE
Z_ALLOC_CALL(z_streamp strm, uInt items, uInt size) {
    alloc_func a = (strm)->zalloc;
    if (a == Z_NULL) return Z_NULL;
    return a(Z_opaque(strm), items, size);
}
__attribute__((unused)) static Bytef *Z_NULLABLE __counted_by(items * size)
Z_ALLOC_BYTES(z_streamp strm, uInt items, uInt size) {
    voidpf __single Z_NULLABLE p = Z_ALLOC_CALL(strm, items, size);
    if (p == Z_NULL) return Z_NULL;
    __unsafe { return __unsafe_forge_bidi_indexable(Bytef *, p, (z_size_t)items * size); }
}
__attribute__((unused)) static ush *Z_NULLABLE __counted_by(items)
Z_ALLOC_USH(z_streamp strm, uInt items, uInt size) {
    voidpf __single Z_NULLABLE p = Z_ALLOC_CALL(strm, items, size);
    if (p == Z_NULL) return Z_NULL;
    /* Safe C: a fresh allocation forges cleanly only as bytes (a multi-byte
       element type trips the runtime forge bounds check), so forge items*size
       bytes, then cast to the two-byte element type. */
    __unsafe {
        Bytef *b = __unsafe_forge_bidi_indexable(Bytef *, p, (z_size_t)items * size);
        return (ush *)b;
    }
}
/* Safe C: Z_FORGE_STATE / Z_ALLOC_STATE are defined in deflate.h, after the
   complete struct internal_state definition (the forge needs the complete
   type for its runtime bounds check). */
/* Safe C: free a struct that holds pointers. The allocator takes a void*,
   which would let it write any bytes and forge a pointer; the cast is done
   here, in a small __unsafe function that only casts. */
__unsafe __attribute__((unused)) static voidpf Z_NULLABLE
Z_VOIDPTR(struct internal_state *Z_NULLABLE p) {
    return (voidpf)p;
}

#else
#  define Z_BYTES(p, n) ((Bytef *)(p))
#  define Z_TERM_LEN(s) ((z_size_t)strlen((const char *)(s)))
#  define Z_CBYTES(p, n) ((z_const Bytef *)(p))
#  define Z_COPY_BYTES(d, s, n) zmemcpy((d), (s), (n))
#  define Z_ALLOC_CALL(strm, items, size) (ZALLOC((strm), (items), (size)))
#  define Z_ALLOC_BYTES(strm, items, size) ((Bytef *)ZALLOC((strm), (items), (size)))
#  define Z_ALLOC_USH(strm, items, size) ((ush *)ZALLOC((strm), (items), (size)))
#  define Z_ALLOC_STATE(strm) ((struct internal_state *)ZALLOC((strm), 1, sizeof(struct internal_state)))
#  define Z_VOIDPTR(p) ((voidpf)(p))
#  define Z_IN(strm) ((strm)->next_in)
#  define Z_OUT(strm) ((strm)->next_out)
#  define Z_READ_IN(strm) ((strm)->next_in)
#  define Z_READ_OUT(strm) ((strm)->next_out)
#endif

/* Reverse the bytes in a 32-bit value */
#define ZSWAP32(q) ((((q) >> 24) & 0xff) + (((q) >> 8) & 0xff00) + \
                    (((q) & 0xff00) << 8) + (((q) & 0xff) << 24))

/*
  Define Z_HWCAP when ARM and RISC-V hardware instruction support can be
  queried. Then the z_hwcap() function in zutil.c uses getauxval() on Linux
  (Z_AUXV) or elf_aux_info() on FreeBSD and OpenBSD (Z_ELFAUX). z_hwcap(0)
  returns the AT_HWCAP bits, and z_hwcap(1) the AT_HWCAP2 bits.
 */
#if defined(__aarch64__) || defined(__arm__) || defined(__riscv)
#  if defined(__linux__)
#    if defined(__has_include)
#      if __has_include(<sys/auxv.h>)
#        define Z_AUXV
#      endif
#    elif defined(__GLIBC__) && (__GLIBC__ > 2 || \
                                 (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 16))
#      define Z_AUXV
#    endif
#    if defined(__ANDROID__) && defined(__ANDROID_API__) && \
        __ANDROID_API__ < 18
#      undef Z_AUXV
#    endif
#  elif defined(__FreeBSD__) && __FreeBSD__ >= 12
#    define Z_ELFAUX
#  elif defined(__OpenBSD__) && defined(__has_include)
#    if __has_include(<sys/auxv.h>)
#      define Z_ELFAUX
#    endif
#  endif
#  if defined(Z_AUXV) || defined(Z_ELFAUX)
#    define Z_HWCAP
     unsigned long ZLIB_INTERNAL z_hwcap(int hwcap2);
#  endif
#endif

/* Define Z_HWPROBE on 64-bit RISC-V Linux. */
#if defined(__riscv) && defined(__riscv_xlen) && __riscv_xlen == 64 && \
    defined(__linux__) && (defined(__GNUC__) || defined(__clang__))
#  define Z_HWPROBE
   unsigned long ZLIB_INTERNAL z_hwprobe(long key);
#endif

#ifdef Z_ONCE
/*
  Create a local z_once() function depending on the availability of atomics.
 */

/* Check for the availability of atomics. */
#if defined(__STDC__) && __STDC_VERSION__ >= 201112L && \
    !defined(__STDC_NO_ATOMICS__)

#include <stdatomic.h>
typedef struct {
    atomic_flag begun;
    atomic_int done;
} z_once_t;
#define Z_ONCE_INIT {ATOMIC_FLAG_INIT, 0}

/*
  Run the provided init() function exactly once, even if multiple threads
  invoke once() at the same time. The state must be a once_t initialized with
  Z_ONCE_INIT.
 */
local void z_once(z_once_t *state, void (*init)(void)) {
    if (!atomic_load(&state->done)) {
        if (atomic_flag_test_and_set(&state->begun))
            while (!atomic_load(&state->done))
                ;
        else {
            init();
            atomic_store(&state->done, 1);
        }
    }
}

#else   /* no atomics */

#if defined(__GNUC__) || defined(__clang__) || \
    (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L)
#  warning zlib not thread-safe
#else
#  pragma message("zlib not thread-safe")
#endif

typedef struct z_once_s {
    volatile int begun;
    volatile int done;
} z_once_t;
#define Z_ONCE_INIT {0, 0}

/* Test and set. Alas, not atomic, but tries to limit the period of
   vulnerability. */
local int test_and_set(int volatile *flag) {
    int was;

    was = *flag;
    *flag = 1;
    return was;
}

/* Run the provided init() function once. This is not thread-safe. */
local void z_once(z_once_t *state, void (*init)(void)) {
    if (!state->done) {
        if (test_and_set(&state->begun))
            while (!state->done)
                ;
        else {
            init();
            state->done = 1;
        }
    }
}

#endif /* ?atomics */

#endif /* Z_ONCE */

#endif /* ZUTIL_H */
