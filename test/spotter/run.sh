#!/bin/sh
# Builds and runs the Spotter matcher's host test.
set -e
cd "$(dirname "$0")"
c++ -std=c++17 -Wall -Wno-unused-function -o /tmp/spotter_match_test match_test.cpp && /tmp/spotter_match_test
