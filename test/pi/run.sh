#!/bin/sh
# Host tests for the Pi box (needs python3 and pyserial).
cd "$(dirname "$0")" && exec python3 -m unittest -v test_pi
