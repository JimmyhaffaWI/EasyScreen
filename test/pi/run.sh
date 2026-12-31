#!/bin/sh
# Host tests for the Pi box (needs python3, pyserial and Node.js).
set -e
cd "$(dirname "$0")"
python3 -m unittest -v test_pi
python3 -m unittest -v replay_test
python3 -m unittest -v bughunt_test
python3 -m unittest -v dual_spotter_test
PYTHONPATH=../../pi python3 -m unittest discover -s ../../pi/tests -p test_report_envelope.py -v
PYTHONPATH=../../pi python3 -m unittest discover -s ../../pi/tests -p test_health_report.py -v
PYTHONPATH=../../pi python3 -m unittest discover -s ../../pi/tests -p test_autoupdate.py -v
exec node --test ../../pi/tests/installer_simulator/simulator.test.cjs
