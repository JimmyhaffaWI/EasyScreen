// escort_protocol.h
// Escort / Beltronics detectors over Bluetooth: packet framing, the login (challenge and response) and the command ids.
// Pure C++ (no Arduino dependencies) so it can be unit-tested on a PC (test/esc_test.cpp). Written from the protocol
// description published by https://github.com/qoq/esclib.github.io (credited in README); the code here is our own.
// NOT wired into any firmware build yet: the Bluetooth service ids and the alert byte layout are still unknown (they need a
// capture from a real detector), so there is nothing to connect it to. DETECTOR_ESCORT stays 0.
//
//   Packet:  F5 | len | cmd | data ...      len counts the command byte plus the data (F5 03 8A 01 05 = cmd 8A, data 01 05).
//            The command byte has bit 7 set. The published notes say data bytes have bit 7 clear, but real replies carry
//            values such as A9 in the status data, so the parser does not enforce it.
//   Login:   both sides prove they know the detector's key: each sends a random 64-bit challenge (10 bytes, 7 bits each),
//            the other answers with the same value XTEA-encrypted (35 rounds, own delta). Order on the wire:
//              client: status request  -> detector (not logged in): login request -> client: login answer ->
//              [client: its own login request -> detector: login answer, checked by the client]
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "escort_keys.h"

namespace esc {

enum : uint8_t { SOP = 0xF5 };

// ---- requests (client -> detector)
enum : uint8_t {
  RQ_LOCK = 0x80, RQ_UNLOCK = 0x81, RQ_SETTING_INFO = 0x82, RQ_SETTING_SET = 0x83, RQ_SETTINGS = 0x84,
  RQ_BANDS_SET = 0x85, RQ_BANDS = 0x86, RQ_VERSION = 0x89, RQ_MODEL_INFO = 0x91, RQ_STATUS = 0x94, RQ_GPS_EQUIPPED = 0x97,
  RQ_MUTE = 0x9E, RQ_MODEL_NUMBER = 0xA0, RQ_LIVE_ALERT = 0xA2, RQ_LOGIN = 0xA3, RQ_LOGIN_ANSWER = 0xA4, RQ_LOGIN_STATUS = 0xA5,
  RQ_SERIAL = 0xA8, RQ_COMM_INIT = 0xC0,
};
// ---- replies (detector -> client)
enum : uint8_t {
  RS_MUTE_BUTTON = 0x80, RS_ALERTS = 0x82, RS_LOCK = 0x84, RS_UNLOCK = 0x86, RS_ERROR = 0x88, RS_MODEL_NUMBER = 0x89,
  RS_SETTINGS = 0x8A, RS_SETTING_INFO = 0x8B, RS_BANDS = 0x8C, RS_VERSION = 0x92, RS_MODEL_INFO = 0x95, RS_STATUS = 0x99,
  RS_LOGIN_REQUEST = 0xA1, RS_LOGIN_ANSWER = 0xA2, RS_LOGIN_STATUS = 0xA3, RS_ALERTS_FR = 0xA9, RS_BAND_DIR = 0xAA,
  RS_UNSUPPORTED = 0xF0, RS_SETTING_UNKNOWN = 0xF3, RS_SETTING_UNSUPPORTED = 0xF4, RS_INVALID = 0xFF,
};
// Settings numbers (setting-change requests and the settings reply: one number byte and one value byte each)
enum : uint8_t { ST_SENSITIVITY = 0x01, ST_BRIGHTNESS = 0x02, ST_PILOT = 0x04, ST_METER = 0x06, ST_MUTE = 0x07, ST_UNITS = 0x0E, ST_COLOR = 0x16, ST_ARROW_MODE = 0x1B };
static const char* const SENSITIVITY_NAMES[6] = {"Auto", "AutoNoX", "City", "CityLoX", "CityNoX", "Highway"};
static const char* const COLOR_NAMES[5] = {"Amber", "Red", "Green", "Blue", "Copper"};

// ---------------------------------------------------------------- packets
struct Packet {
  uint8_t cmd = 0;
  std::vector<uint8_t> data;
};

// Builds F5 | len | cmd | data. Returns the bytes to write.
inline std::vector<uint8_t> build(uint8_t cmd, const uint8_t* data = nullptr, size_t n = 0) {
  std::vector<uint8_t> o;
  o.push_back(SOP); o.push_back((uint8_t)(n + 1)); o.push_back(cmd);
  for (size_t i = 0; i < n; i++) o.push_back(data[i]);
  return o;
}
inline std::vector<uint8_t> buildMute(bool on) { const uint8_t d = on ? 1 : 0; return build(RQ_MUTE, &d, 1); }
inline std::vector<uint8_t> buildSettingSet(uint8_t number, uint8_t value) { const uint8_t d[2] = {number, value}; return build(RQ_SETTING_SET, d, 2); }

// Byte stream in, whole packets out. Bytes before an F5 are dropped, and a length or command byte that cannot be right makes
// it start over at the next F5, so a lost byte only costs one packet. Bluetooth may split a packet over several notifications
// or put several in one, so feed every received byte.
class Parser {
 public:
  // Returns true when p holds a complete packet.
  bool feed(uint8_t b, Packet& p) {
    switch (st_) {
      case 0: if (b == SOP) st_ = 1; return false;
      case 1:
        if (b == 0 || b > MAX_LEN) { st_ = (b == SOP) ? 1 : 0; return false; }
        len_ = b; got_ = 0; p_.data.clear(); st_ = 2; return false;
      default:
        if (got_ == 0) {
          if (!(b & 0x80)) { st_ = (b == SOP) ? 1 : 0; return false; }       // the command byte always has bit 7 set
          p_.cmd = b;
        } else p_.data.push_back(b);
        if (++got_ < len_) return false;
        st_ = 0; p = p_; return true;
    }
  }
  void reset() { st_ = 0; }
 private:
  static const uint8_t MAX_LEN = 64;
  uint8_t st_ = 0, len_ = 0, got_ = 0;
  Packet p_;
};

// ---------------------------------------------------------------- login
// A challenge is 64 bits, sent as ten 7-bit groups (every byte keeps bit 7 clear). Group k holds bits 7k..7k+6 of a 70-bit
// stream, low bits first: v0 = bits 0..31, v1 = bits 32..63, the last 6 bits are always 0.
struct Pair { uint32_t v0, v1; };

inline void pack10(const Pair& v, uint8_t out[10]) {
  uint64_t x = ((uint64_t)v.v1 << 32) | v.v0;
  for (int k = 0; k < 10; k++) { out[k] = (uint8_t)(x & 0x7F); x >>= 7; }
}
inline Pair unpack10(const uint8_t in[10]) {
  uint64_t x = 0;
  for (int k = 9; k >= 0; k--) x = (x << 7) | (in[k] & 0x7F);
  return Pair{(uint32_t)x, (uint32_t)(x >> 32)};
}

// XTEA with this protocol's constants: 35 rounds and a delta of 0xF160A3D8 (not the usual 0x9E3779B9).
static const uint32_t DELTA = 0xF160A3D8u;
static const int ROUNDS = 35;
inline Pair xtea(Pair v, const uint32_t key[4]) {
  uint32_t v0 = v.v0, v1 = v.v1, sum = 0;
  for (int i = 0; i < ROUNDS; i++) {
    v0 += (((v1 << 4) ^ (v1 >> 5)) + v1) ^ (key[sum & 3] + sum);
    sum += DELTA;
    v1 += (((v0 << 4) ^ (v0 >> 5)) + v0) ^ (key[(sum >> 11) & 3] + sum);
  }
  return Pair{v0, v1};
}
inline Pair xteaDecrypt(Pair v, const uint32_t key[4]) {          // inverse of xtea(), used by the tests
  uint32_t v0 = v.v0, v1 = v.v1, sum = DELTA * (uint32_t)ROUNDS;
  for (int i = 0; i < ROUNDS; i++) {
    v1 -= (((v0 << 4) ^ (v0 >> 5)) + v0) ^ (key[(sum >> 11) & 3] + sum);
    sum -= DELTA;
    v0 -= (((v1 << 4) ^ (v1 >> 5)) + v1) ^ (key[sum & 3] + sum);
  }
  return Pair{v0, v1};
}

// One login session. ble picks the key set (Bluetooth LE detectors or classic Bluetooth ones).
class Login {
 public:
  explicit Login(bool ble) : key_(ble ? KEYS_BLE : KEYS_BT) {}
  // Our answer to the detector's login request (reply RS_LOGIN_REQUEST, 10 data bytes): a ready-to-send packet.
  std::vector<uint8_t> answer(const Packet& req) const {
    if (req.data.size() < 10) return {};
    uint8_t o[10]; pack10(xtea(unpack10(req.data.data()), key_), o);
    return build(RQ_LOGIN_ANSWER, o, 10);
  }
  // Our own login request to the detector. random64 comes from the caller (esp_random on the board); it is kept to check the
  // detector's answer. Optional: some detectors do not need it, but it proves the other end is real.
  std::vector<uint8_t> request(uint32_t r0, uint32_t r1) {
    mine_ = Pair{r0 & 0x7FFFFFFFu, r1 & 0x7FFFFFFFu}; expect_ = xtea(mine_, key_); armed_ = true;
    uint8_t o[10]; pack10(mine_, o);
    return build(RQ_LOGIN, o, 10);
  }
  // The detector's answer to our request (reply RS_LOGIN_ANSWER). True only if it matches what we expect.
  bool verify(const Packet& ans) const {
    if (!armed_ || ans.data.size() < 10) return false;
    const Pair g = unpack10(ans.data.data());
    return g.v0 == expect_.v0 && g.v1 == expect_.v1;
  }
 private:
  const uint32_t* key_;
  Pair mine_{0, 0}, expect_{0, 0};
  bool armed_ = false;
};

// ---------------------------------------------------------------- reading replies
// Alert replies carry several records (4 bytes each in RS_ALERTS, 5 bytes each, with front and rear, in RS_ALERTS_FR).
// What the bytes in a record mean (band, frequency, strength, direction) is not published yet: it needs a capture from a
// detector, so for now they are handed back as they are.
struct AlertRaw { uint8_t b[5]; uint8_t n; };
inline std::vector<AlertRaw> alertRecords(const Packet& p) {
  std::vector<AlertRaw> out;
  const size_t sz = p.cmd == RS_ALERTS ? 4 : p.cmd == RS_ALERTS_FR ? 5 : 0;
  if (!sz) return out;
  for (size_t i = 0; i + sz <= p.data.size(); i += sz) { AlertRaw a{}; a.n = (uint8_t)sz; memcpy(a.b, &p.data[i], sz); out.push_back(a); }
  return out;
}
// Settings reply: pairs of (number, value). Calls f(number, value) for each.
template <class F> inline void eachSetting(const Packet& p, F f) {
  if (p.cmd != RS_SETTINGS) return;
  for (size_t i = 0; i + 2 <= p.data.size(); i += 2) f(p.data[i], p.data[i + 1]);
}
// Model info reply: first data byte = maker (0 Escort, 1 Beltronics, 2 Cincinnati Microwave), the rest is the name in ASCII.
inline std::string modelName(const Packet& p, int* maker = nullptr) {
  if (p.cmd != RS_MODEL_INFO || p.data.empty()) return "";
  if (maker) *maker = p.data[0];
  std::string s; for (size_t i = 1; i < p.data.size(); i++) if (p.data[i] >= 32 && p.data[i] < 127) s += (char)p.data[i];
  return s;
}
// Advertised names are not documented; the ones the Escort app shows start with the model ("MAX 360", "Redline ...").
inline bool nameLooksEscort(const std::string& n) {
  std::string l; for (char c : n) l += (char)tolower((unsigned char)c);
  return l.find("escort") != std::string::npos || l.find("max 3") != std::string::npos || l.find("max360") != std::string::npos ||
         l.find("redline") != std::string::npos || l.find("beltronics") != std::string::npos;
}

}  // namespace esc
