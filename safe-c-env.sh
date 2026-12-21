#!/bin/bash
# Shared environment for the Safe C scripts (safe-c-test.sh, safe-c-count.sh,
# errs.sh, check-one.sh): locate the Safe C compiler and set SDKROOT on macOS.
# Source this; it defines SAFECC (empty when no toolchain is found) and lets
# the callers decide whether that is an error or a skip.
#
# Compiler resolution order:
#   1. $SAFECXX        - explicit path to the Safe C compiler (safecc)
#   2. safecc / safec++ on PATH
#   3. $SAFE_C_LOCAL   - a toolchain bin directory or the compiler path
#   4. ~/Tools/safe-c-*/bin/safecc   (local dev convention; the release
#      package unpacks to a safe-c-<os>-<arch> directory)
#
# Safe C needs the macOS SDK (its hardened libc++ bounds checks come from
# libc++); on other platforms SDKROOT is left alone.
#
# The plain-clang build uses $PLAIN_CC (default: clang from PATH).

if [ -n "${SAFECXX:-}" ] && command -v "$SAFECXX" >/dev/null 2>&1; then
    SAFECC=$SAFECXX
elif command -v safecc >/dev/null 2>&1; then
    SAFECC=safecc
elif command -v safec++ >/dev/null 2>&1; then
    SAFECC=safec++
elif [ -n "${SAFE_C_LOCAL:-}" ] && command -v "$SAFE_C_LOCAL" >/dev/null 2>&1; then
    SAFECC=$SAFE_C_LOCAL
elif [ -n "${SAFE_C_LOCAL:-}" ] && [ -x "$SAFE_C_LOCAL/safecc" ]; then
    SAFECC=$SAFE_C_LOCAL/safecc
else
    for c in "$HOME"/Tools/safe-c-*/bin/safecc; do
        if [ -x "$c" ]; then SAFECC=$c; break; fi
    done
    : "${SAFECC:=}"
fi

if [ -z "${SDKROOT:-}" ] && command -v xcrun >/dev/null 2>&1; then
    SDKROOT=$(xcrun --show-sdk-path 2>/dev/null) || SDKROOT=
    export SDKROOT
fi

: "${PLAIN_CC:=clang}"
export PLAIN_CC

# Report and exit when a script cannot run without the toolchain.
safe_c_require() {
    if [ -z "$SAFECC" ]; then
        echo "$0: Safe C compiler not found; set SAFECXX (or SAFE_C_LOCAL to a" \
             "toolchain bin directory), or install it and add it to PATH" >&2
        echo "  (https://github.com/safe-c-project/safe-c/releases)" >&2
        exit 1
    fi
}