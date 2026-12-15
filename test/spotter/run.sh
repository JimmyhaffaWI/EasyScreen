#!/bin/sh
# Builds and runs the Spotter host tests: the matcher, and the display side "rides along" filter.
set -e
cd "$(dirname "$0")"
c++ -std=c++17 -Wall -Wno-unused-function -o /tmp/spotter_match_test match_test.cpp && /tmp/spotter_match_test
c++ -std=c++17 -Wall -Wno-unused-function -Wno-unused-variable -o /tmp/spotter_ride_test ride_test.cpp && /tmp/spotter_ride_test
