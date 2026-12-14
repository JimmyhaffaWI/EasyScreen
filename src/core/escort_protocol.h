// escort_protocol.h
// Escort / Beltronics detectors over Bluetooth: packet framing, the login (challenge and response), the command ids and
// the BLE GATT layout (service and characteristic ids). Pure C++ (no Arduino dependencies) so it can be unit-tested on a
// PC (test/esc_test.cpp).
//   - Framing, login and command ids: from the protocol description published by https://github.com/qoq/esclib.github.io
//     (credited in README); the code here is our own.
//   - GATT service/characteristic ids (the uuid namespace below): recovered from the Drive Smarter Android app's own
//     constant table (classes3.dex), not from a detector capture and not from the detector's firmware.
// NOT wired into any firmware build yet (DETECTOR_ESCORT stays 0). With the ids below we now know WHERE to connect and WHAT
// to write/subscribe; what remains before this can talk to a real detector is (1) the exact alert byte layout -- the
// records in RS_ALERTS / RS_ALERTS_FR are still handed back raw, their band/frequency/strength/direction meaning unverified
// -- and (2) a capture from a real detector to confirm the whole connect -> login -> subscribe -> alert flow end to end,
// including which of ESCORT_LIVE_TX / _RX is write vs notify.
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

// ---------------------------------------------------------------- BLE GATT layout
// Service and characteristic ids, recovered from the Drive Smarter Android app (classes3.dex -- the app's own BtUuid
// constant table), not from a detector capture. The names are the app's. TX / RX are named from the app's point of view:
// the app WRITES its F5 requests to ESCORT_LIVE_TX and SUBSCRIBES to ESCORT_LIVE_RX for the detector's replies. That is the
// usual convention, but confirm it against a real capture before trusting it (TX/RX are sometimes labelled the other way).
// Only the radar path is listed: the app's camera, Wi-Fi, account, turn-by-turn and user-credential characteristics are
// deliberately left out (a radar display has no business reading those, and we exclude them by policy).
namespace uuid {
// Escort / Beltronics (all Escort characteristics share the base b5e22dXX-31ee-42ab-be6a-9be0837aa344). The app's own code
// (its E1 method) writes to ESCORT_LIVE_TX and subscribes to the radar RX, so TX = write, RX = notify as named -- that is
// the app's direction, still to be confirmed on hardware. A detector reports its brand (Escort / Beltronics / Cincinnati /
// Cobra) inside the F5 protocol once connected (see Maker below), so a Cobra, Beltronics or Cincinnati unit that exposes
// this Escort service speaks the very same F5 framing, login and commands -- only the brand byte differs.
static const char* const ESCORT_SERVICE  = "b5e22de9-31ee-42ab-be6a-9be0837aa344";
static const char* const ESCORT_LIVE_TX  = "b5e22dea-31ee-42ab-be6a-9be0837aa344";   // app -> detector (write): send F5 requests here
static const char* const ESCORT_LIVE_RX  = "b5e22deb-31ee-42ab-be6a-9be0837aa344";   // detector -> app (notify): subscribe for F5 replies
// Cobra iRadar: Cobra's own, separate service, used by the older iRadar models. The app matches on this id to recognise a
// Cobra, but its characteristics were NOT recovered from the app (unlike Escort's), so a detector that exposes only this
// service cannot be read yet -- its TX / RX characteristic ids need a capture from a real Cobra. Newer Cobra models (the
// RAD 4xx / 7xx i series) are built on the Escort platform and are expected to expose ESCORT_SERVICE above and report brand
// 0x0F in the F5 reply, in which case the Escort characteristics and all of this code apply unchanged -- unconfirmed.
static const char* const COBRA_IRADAR_SERVICE = "2a668fa4-2902-4468-8568-3ebe69a930a0";
// Standard Device Information (model, serial, firmware, maker) -- same service every detector exposes.
static const uint16_t DEVICE_INFO_SERVICE = 0x180A;
static const uint16_t DI_MODEL = 0x2A24, DI_SERIAL = 0x2A25, DI_SW_REVISION = 0x2A28, DI_MANUFACTURER = 0x2A29, DI_PNP_ID = 0x2A50;
static const uint16_t CCCD = 0x2902;                 // the notify descriptor, written 0x0001 to turn ESCORT_LIVE_RX on
}  // namespace uuid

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

// Brand (maker) byte, the first data byte of the F5 95 model-info reply. These are the Drive Smarter app's own brand codes
// (its ProtocolDeviceType table): one shared F5 protocol, the brand is just a field. So Beltronics, Cincinnati Microwaves
// and Cobra are the same protocol as Escort; this is what lets one code path serve all four.
enum : uint8_t { MK_ESCORT = 0x00, MK_BELTRONICS = 0x05, MK_CINCINNATI = 0x0A, MK_COBRA = 0x0F };
inline const char* makerName(uint8_t m) {
  switch (m) { case MK_ESCORT: return "Escort"; case MK_BELTRONICS: return "Beltronics"; case MK_CINCINNATI: return "Cincinnati Microwaves"; case MK_COBRA: return "Cobra"; default: return "Unknown"; }
}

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
// Alert replies carry several records (4 bytes each in RS_ALERTS, 5 bytes each, with front and rear, in RS_ALERTS_FR). The
// 5-byte extended-record size is corroborated by the app (F5 A9, record_bytes 5). What the bytes in a record mean (band,
// frequency, strength, direction) is still not resolved -- the app's own notes mark the per-model format unverified -- so
// for now they are handed back as they are, pending a capture from a real detector.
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
// Model info reply (F5 95): first data byte = brand/maker (see MK_* and makerName), the rest is the model name in ASCII
// (the app reads the name from offset 2 of the packet, i.e. the byte after the brand). Pass maker to learn the brand; a
// Cobra answers here with MK_COBRA (0x0F), which is how one code path tells the four brands apart.
inline std::string modelName(const Packet& p, int* maker = nullptr) {
  if (p.cmd != RS_MODEL_INFO || p.data.empty()) return "";
  if (maker) *maker = p.data[0];
  std::string s; for (size_t i = 1; i < p.data.size(); i++) if (p.data[i] >= 32 && p.data[i] < 127) s += (char)p.data[i];
  return s;
}
// Advertised names are not documented; the ones the Escort app shows start with the model ("MAX 360", "Redline ...").
// The surest match is the advertised service id (uuid::ESCORT_SERVICE / uuid::COBRA_IRADAR_SERVICE); use the name only as a
// fallback when the advertisement does not carry the service id.
inline bool nameLooksEscort(const std::string& n) {
  std::string l; for (char c : n) l += (char)tolower((unsigned char)c);
  return l.find("escort") != std::string::npos || l.find("max 3") != std::string::npos || l.find("max360") != std::string::npos ||
         l.find("redline") != std::string::npos || l.find("beltronics") != std::string::npos;
}
// Cobra detectors (Cobra and Escort are both Cedar Electronics brands; the Drive Smarter app handles them as two separate
// services). The model list the app recognises: RAD 480i / 490i / 700i, DualPro 360, Road Scout.
inline bool nameLooksCobra(const std::string& n) {
  std::string l; for (char c : n) l += (char)tolower((unsigned char)c);
  return l.find("cobra") != std::string::npos || l.find("iradar") != std::string::npos ||
         l.find("rad ") != std::string::npos || l.find("dualpro") != std::string::npos || l.find("road scout") != std::string::npos;
}

// Known detector models the Drive Smarter app lists (from its supported-device registry). Escort/Beltronics first, then Cobra.
// Only a hint for a picker / for choosing which service id to look for; being on this list is not proof a given unit works.
static const char* const ESCORT_MODELS[] = {
  "MAXcam 360c", "MAX 360c MKII", "MAX 360c", "MAX 360 MKII", "MAX 360", "MAX 4", "MAX 3", "Redline 360c", "Redline EX", "iXc",
};
static const char* const COBRA_MODELS[] = {
  "Cobra DualPro 360", "Cobra RAD 700i", "Cobra RAD 490i", "Cobra RAD 480i", "Cobra Road Scout",
};

}  // namespace esc
