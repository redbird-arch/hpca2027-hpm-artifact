#!/bin/sh

dir=$(dirname -- "$(realpath $BASH_SOURCE)")

if [ "$(basename -- "$0")" == "$(basename -- "$BASH_SOURCE")" ]; then
    echo "Don't run $0, source it" >&2
    echo "source `basename $BASH_SOURCE` in directory $dir"
    exit 1
fi

if [ "$(dirname -- "$(realpath $BASH_SOURCE)")" != "$PWD" ]; then
    echo "FAIL: source `basename $BASH_SOURCE` in directory $dir"
    return
fi

export BENCH_TOP=$(pwd)

# Benchmark sources are bundled; the artifact itself need not be a Git checkout.
# Only the cloned GemForge repository needs submodule initialization below.
cd gem-forge-framework
git apply $BENCH_TOP/patches/gem-forge-gitmodule.patch
git submodule update --init --recursive
# Pin the test dependency to a release compatible with this C++14 toolchain.
cd transform
if git apply --check "$BENCH_TOP/patches/googletest-version.patch"; then
    git apply "$BENCH_TOP/patches/googletest-version.patch"
elif ! git apply --reverse --check "$BENCH_TOP/patches/googletest-version.patch"; then
    echo "Cannot apply the pinned googletest dependency patch" >&2
    return 1
fi
cd ..
source envs.sh
cd ${BENCH_TOP}

# LLVM Debug and Release tools must load their matching libraries.
# Their installed RUNPATH ($ORIGIN/../lib) supplies the correct directory.
# Do not globally add either LLVM variant to LD_LIBRARY_PATH.
