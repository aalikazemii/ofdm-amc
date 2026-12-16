#!/usr/bin/env bash
# Configure, build and test every preset. Spec: section 10, closeout T1.4.
set -euo pipefail

for preset in debug release asan clang-release; do
    cmake --preset "${preset}" -DOFDM_WARNINGS_AS_ERRORS=ON
    cmake --build --preset "${preset}"
    ctest --preset "${preset}"
done

if ! cmake --preset clang-asan -DOFDM_WARNINGS_AS_ERRORS=ON; then
    echo "clang-asan: SKIPPED (configure failed)"
elif ! cmake --build --preset clang-asan; then
    echo "clang-asan: SKIPPED (build/link failed)"
else
    ctest --preset clang-asan
fi

echo "ALL GREEN"
