#!/bin/bash
# Builds the patched XNU tree with a current Xcode. Usage: build.sh <source dir> <board>
set -o pipefail
cd "$1" || exit 1
CLANG=$(xcrun -sdk iphoneos -find clang)
HOSTCC=$(xcrun -sdk macosx -find clang)
CC=$(command -v ccache || true)   # what was compiled before is taken from the cache
# The sources predate C99 strictness: keep these as warnings.
OLD="-Wno-error=implicit-function-declaration -Wno-error=implicit-int -Wno-error=int-conversion"
OLD="$OLD -Wno-error=incompatible-pointer-types -Wno-error=incompatible-function-pointer-types -Wno-error=return-type"
# C++98 rules allow the narrowing that IOKit's tables rely on.
make -k SDKROOT=iphoneos NO_DTRACE_SYMS=YES TAR=/usr/bin/tar \
    TARGET_CONFIGS="release arm $2" \
    DEPLOYMENT_TARGET_FLAGS=-miphoneos-version-min=6.0 \
    CC="$CC $CLANG $OLD" MIGCC="$CLANG" \
    CXX="$CC $CLANG++ -std=gnu++98" LD="$CLANG++ -nostdlib -Wl,-ld_classic" \
    HOST_CC="$HOSTCC -std=gnu89 -w" HOST_SPARSE_SDKROOT=/ \
    > ../build.log 2>&1
R=$?
tail -5 ../build.log
exit $R
