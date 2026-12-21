#!/bin/sh
# Host tests for the Pi box (needs python3 and pyserial).
set -e
cd "$(dirname "$0")"
python3 -m unittest -v test_pi
PYTHONPATH=../../pi python3 -m unittest discover -s ../../pi/tests -p test_report_envelope.py -v
PYTHONPATH=../../pi exec python3 -m unittest discover -s ../../pi/tests -p test_health_report.py -v
