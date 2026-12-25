#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/gen_motion.py assets/motion.json build/motion_data.h
c++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -Ibuild core/*.cpp tests/core_test.cpp -o build/core_test
build/core_test
