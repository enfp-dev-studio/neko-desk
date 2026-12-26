#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/gen_motion.py assets/motion.json build/motion_data.h
c++ -std=c++17 -O2 -g -Wall -Wextra -fsanitize=address,undefined -Ibuild core/*.cpp tests/core_test.cpp -o build/core_test
parts=8 running=() failed=0
for ((i = 0; i < parts; i++)); do build/core_test $i $parts & running+=($!); done
for one in "${running[@]}"; do wait "$one" || failed=1; done
exit $failed
