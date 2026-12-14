#!/bin/bash
#
# Builds the blackboard test and runs it.
#
# Usage: ./test.sh, or CXX=clang++ ./test.sh

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"

mkdir -p build

# The static blackboard test's typedefs, from its text files.
python3 tools/state2h.py src/test/test.state build/TestState.h src/test/test.alarms
python3 tools/share2h.py sender src/test/sender.share build/TestState.h build/TestShareSender.h
python3 tools/share2h.py receiver src/test/receiver.share build/TestState.h build/TestShareReceiver.h
python3 tools/alarms2h.py src/test/test.alarms build/TestState.h build/TestAlarms.h

"${CXX:-g++}" -std=c++20 -fno-exceptions -fno-rtti -O0 -g -Wall -I. -Isrc -Ibuild src/test/*.cpp src/core/*.cpp -o build/test
./build/test
