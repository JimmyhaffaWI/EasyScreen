// escort_keys.h
// The fixed keys Escort / Beltronics detectors use for their Bluetooth login (see escort_protocol.h). They are constants of
// the detectors' own protocol, so any client has to use these exact values to be accepted. They were published by the
// reverse-engineering project https://github.com/qoq/esclib.github.io (AGPL-3.0, by "qoq"), which this project credits.
// KEYS_BT / KEYS_BLE answer the detector's challenge; KEYS_BLE_DETECTOR checks the detector's answer to ours. One set is for classic Bluetooth detectors, the other for Bluetooth LE detectors.
#pragma once
#include <cstdint>

namespace esc {
static const uint32_t KEYS_BT[4]  = {0x713A2B5A, 0x49752D5C, 0x7B496D7B, 0x3D5F667C};
static const uint32_t KEYS_BLE[4] = {0xB67423AB, 0x7B7F599E, 0x831E63EB, 0x535C1285};
// The set a Bluetooth LE detector answers OUR challenge with (published by the same project). Verified on our MAXcam 360c
// (2026-12-13): its answer to our challenge equals the XTEA of the challenge under this set, not under KEYS_BLE.
static const uint32_t KEYS_BLE_DETECTOR[4] = {0xEFC62E92, 0xFB676A4B, 0xE29946BD, 0xF9AF55CB};
}  // namespace esc
