#!/bin/bash
#
# Builds the blackboard test and runs it.
#
# Usage: ./test.sh, or CXX=clang++ ./test.sh

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"

mkdir -p build

"${CXX:-g++}" -std=c++20 -fno-exceptions -fno-rtti -O0 -g -Wall -I. -Isrc src/test/*.cpp src/core/*.cpp -o build/test
./build/test
