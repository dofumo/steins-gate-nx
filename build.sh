#!/bin/bash
# Builds sg-pc.nro next to this file. See README.md for what has to be installed.
#   TEST_KEYS=ON ./build.sh    also reads test-keys.txt (see README.md)
set -e
cd "$(dirname "$0")/src"
: "${VCPKG_ROOT:?set VCPKG_ROOT to your vcpkg folder}" "${DEVKITPRO:=/opt/devkitpro}"
export VCPKG_ROOT DEVKITPRO
bash mkromfs.sh
cmake --preset ci-release-switch -DSGPC_TEST_KEYS=${TEST_KEYS:-OFF}
ninja -C ci-build/ci-release-switch
cp ci-build/ci-release-switch/impacto.nro ../sg-pc.nro
echo "Done: sg-pc.nro (with symbols: src/ci-build/ci-release-switch/impacto)"
