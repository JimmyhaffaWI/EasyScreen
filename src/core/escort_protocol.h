// escort_protocol.h
// Escort / Beltronics detectors over Bluetooth: packet framing, the login (challenge and response), the command ids and
// the BLE GATT layout (service and characteristic ids). Pure C++ (no Arduino dependencies) so it can be unit-tested on a
// PC (test/esc_test.cpp).
//   - Framing, login and command ids: from the protocol description published by https://github.com/qoq/esclib.github.io
//     (credited in README); the code here is our own.
//   - GATT service/characteristic ids (the uuid namespace below), the alert record layout, the family-byte behaviour and the
//     Cobra findings: from https://github.com/vortexopenclaw/radar-detector-protocols, captured by passively observing the
//     Bluetooth traffic of real detectors.
// Wired into the shipping builds (DETECTOR_ESCORT=1 in [core]); awaiting end-to-end verification on our own hardware. With
// the ids and the decoded alert layout below we know WHERE to connect, WHAT to write/subscribe and how to read an alert.
// The MaxCam 360c, Max 4 and both Cobra models log in from a third-party client; the Redline 360c and MAX 360c MKII do NOT:
// they need a withheld pre-login step first. The MKII additionally needs a bonded, encrypted link (numeric-comparison
// pairing) before it will even accept the account-characteristic write -- without the bond the write fails with ATT error
// 0x05 and the detector stays silent (vortexopenclaw/radar-detector-protocols 0.7.1). Those two models are excluded in the
// installer until the pre-login step is published.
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
// Service and characteristic ids, from passive Bluetooth captures of real detectors (vortexopenclaw/radar-detector-protocols).
// TX / RX are verified by direction on hardware: the client WRITES its F5 requests to ESCORT_LIVE_TX and SUBSCRIBES to
// ESCORT_LIVE_RX for the detector's replies. Only the radar path is listed; the camera, Wi-Fi and other characteristics some
// models expose are deliberately left out (a radar display has no business reading those).
namespace uuid {
// Escort / Beltronics (all Escort characteristics share the base b5e22dXX-31ee-42ab-be6a-9be0837aa344). A detector reports a
// "family" byte in its F5 95 model reply, but it does not identify the brand (see modelName): a Cobra speaks the very same
// F5 framing, login and commands on these same characteristics -- see COBRA_IRADAR_SERVICE below.
static const char* const ESCORT_SERVICE  = "b5e22de9-31ee-42ab-be6a-9be0837aa344";
static const char* const ESCORT_LIVE_TX  = "b5e22dea-31ee-42ab-be6a-9be0837aa344";   // app -> detector (write): send F5 requests here
static const char* const ESCORT_LIVE_RX  = "b5e22deb-31ee-42ab-be6a-9be0837aa344";   // detector -> app (notify): subscribe for F5 replies
// Cobra's own service id. Verified on a Cobra RAD 490i: it advertises THIS service, but inside it the characteristics are
// the same Escort ids as above -- ESCORT_LIVE_TX (b5e22dea, write) and ESCORT_LIVE_RX (b5e22deb, notify), each with a 2901
// user-description descriptor. So a Cobra speaks the identical F5 protocol on the identical characteristics; only the
// service id differs, and the F5 95 family byte does not mark it as Cobra (RAD 490i sends 0x00, RAD 700i sends 0x03). Note:
// the Escort M2 dash cam also advertises this service id but is NOT a detector (no b5e22dea/b5e22deb pair after connecting);
// filter it out by the name "M2", or by requiring the TX/RX pair to be present.
static const char* const COBRA_IRADAR_SERVICE = "2a668fa4-2902-4468-8568-3ebe69a930a0";
// Standard Device Information (model, serial, firmware, maker) -- same service every detector exposes.
static const uint16_t DEVICE_INFO_SERVICE = 0x180A;
static const uint16_t DI_MODEL = 0x2A24, DI_SERIAL = 0x2A25, DI_SW_REVISION = 0x2A28, DI_MANUFACTURER = 0x2A29, DI_PNP_ID = 0x2A50;
static const uint16_t CCCD = 0x2902;                 // the notify descriptor, written 0x0001 to turn ESCORT_LIVE_RX on
}  // namespace uuid

// ---- requests (client -> detector)
enum : uint8_t {
  RQ_LOCK = 0x80, RQ_UNLOCK = 0x81, RQ_SETTING_INFO = 0x82, RQ_SETTING_SET = 0x83, RQ_SETTINGS = 0x84,
  RQ_BANDS_SET = 0x85, RQ_BANDS = 0x86, RQ_VERSION = 0x89, RQ_MARKER_SET = 0x93, RQ_STATUS = 0x94, RQ_GPS_EQUIPPED = 0x97,
  RQ_MODEL_INFO = 0x91, RQ_MUTE = 0x9E, RQ_MODEL_NUMBER = 0xA0, RQ_LIVE_ALERT = 0xA2, RQ_LOGIN = 0xA3, RQ_LOGIN_ANSWER = 0xA4,
  RQ_LOGIN_STATUS = 0xA5, RQ_SERIAL = 0xA8, RQ_COMM_INIT = 0xC0,
  // RQ_MARKER_SET (0x93): write the GPS-marker switches, F5 03 93 <m1> <m2>; detector echoes RS_MARKERS. Cobra RAD 490i
  // (same command on the Escort Redline / Max 4). See cobra::marker below. Write back every bit you read, including ones
  // not in the supported mask.
};
// ---- replies (detector -> client)
enum : uint8_t {
  RS_MUTE_BUTTON = 0x80, RS_ALERTS = 0x82, RS_LOCK = 0x84, RS_UNLOCK = 0x86, RS_ERROR = 0x88, RS_MODEL_NUMBER = 0x89,
  RS_SETTINGS = 0x8A, RS_SETTING_INFO = 0x8B, RS_BANDS = 0x8C, RS_BAND_MASK = 0x8F, RS_VERSION = 0x92, RS_MODEL_INFO = 0x95,
  RS_MARKERS = 0x97, RS_STATUS = 0x99, RS_MARKER_MASK = 0x9B,
  RS_LOGIN_REQUEST = 0xA1, RS_LOGIN_ANSWER = 0xA2, RS_LOGIN_STATUS = 0xA3, RS_ALERTS_FR = 0xA9, RS_BAND_DIR = 0xAA,
  RS_UNSUPPORTED = 0xF0, RS_SETTING_UNKNOWN = 0xF3, RS_SETTING_UNSUPPORTED = 0xF4, RS_INVALID = 0xFF,
  // RS_BAND_MASK (0x8F) and RS_MARKER_MASK (0x9B) are sent once at login by the Cobra RAD 490i: which band and marker
  // switches that model actually has. RS_MARKERS (0x97) echoes the current marker bits after RQ_MARKER_SET and on button
  // presses. (0x97 is also RQ_GPS_EQUIPPED as a *request*; the two never collide -- one is client->detector, one back.)
};
// Settings numbers (setting-change requests and the settings reply: one number byte and one value byte each)
enum : uint8_t { ST_SENSITIVITY = 0x01, ST_BRIGHTNESS = 0x02, ST_PILOT = 0x04, ST_METER = 0x06, ST_MUTE = 0x07, ST_UNITS = 0x0E, ST_COLOR = 0x16, ST_ARROW_MODE = 0x1B };
static const char* const SENSITIVITY_NAMES[6] = {"Auto", "AutoNoX", "City", "CityLoX", "CityNoX", "Highway"};
static const char* const COLOR_NAMES[5] = {"Amber", "Red", "Green", "Blue", "Copper"};

// ---- Cobra RAD 490i settings and markers (verified, vortexopenclaw/radar-detector-protocols 0.7.1)
// Cobra uses the SAME request/reply commands as Escort (RQ_SETTING_SET 0x83 -> RS_SETTINGS 0x8A, RQ_MARKER_SET 0x93 ->
// RS_MARKERS 0x97) but its OWN setting numbers and values -- do not reuse the Escort ST_*/*_NAMES tables for a Cobra. The
// official app writes each change, trusts the echo, and re-sends a value even when it is already selected (it does not skip
// no-op writes). A RAD 700i is expected to share this map but only sensitivity/brightness are confirmed on it.
namespace cobra {
// Setting numbers for RQ_SETTING_SET / RS_SETTINGS on the RAD 490i.
enum : uint8_t {
  CST_SENSITIVITY = 0x01,   // 00 Auto, 07 Low, 08 Medium, 09 High, 0A Extreme
  CST_BRIGHTNESS  = 0x02,   // 00 Full dark, 01 Minimum, 02 Medium, 03 Maximum (no auto)
  CST_AUTO_MUTE   = 0x07,   // 00 Off, 01 On (a verified write as of 0.7.1)
  CST_VOICE       = 0x0A,   // 00 Off (writes 0A 00), 01 On
  CST_UNITS       = 0x0E,   // 00 Imperial, 01 Metric
  CST_CRUISE      = 0x13,   // speed mph 0x14..0xA0 (20..160) step 5; 00 Off
  CST_OVER_SPEED  = 0x14,   // Over Speed Alert: mph (On writes 0x14 = 20 mph), 00 Off; min20/max160/step5 inferred
  CST_LANGUAGE    = 0x15,   // 00 English, 01 Spanish
  CST_DETAIL      = 0x24,   // 00 Less, 01 More
  CST_SCREENSAVER = 0x25,   // 00 Off, 01 1 minute, 03 3 minutes
  CST_QUIET_DRIVE = 0x29,   // 00 Off, 01 On
  CST_K_LOW_BAND  = 0x2B,   // K Low Band Enable: 00 Off, 01 On
  CST_CAUTION_AREA= 0x2C,   // 00 Off, 01 On
};
// GPS markers: RQ_MARKER_SET (0x93) writes two bytes m1,m2; RS_MARKERS (0x97) echoes the current state. Only m1 is used;
// m2 stayed 0x00. At login the detector sends RS_MARKER_MASK (0x9B) = the supported switches (0x0B = bits 0,1,3) and
// RS_MARKERS with the current bits (e.g. 0x1B). Bit 4 is set in the live state but is NOT in the mask; the app preserves it
// in every write, so always send back every bit you read.
enum : uint8_t { MK_RED_LIGHT_CAM = 0x01, MK_SPEED_CAM = 0x02, MK_SPEED_TRAP = 0x08 };
// Band block (RQ_BANDS_SET 0x85 / RS_BANDS 0x8C), byte b0. At login the RAD 490i sends RS_BAND_MASK (0x8F) = 27 00 00 00 00
// (X, K, Ka Super Wide, laser). CORRECTION (0.7.1): b0 bit 1 is K band, NOT Ka -- the official app labels it K on the RAD
// 490i and the Escort Max 4, and the RAD 700i's old "Ka" label for this bit was also wrong. b0 bit 0 is X, bit 5 is laser.
// This is the band-ENABLE mask (which bands the detector watches); it is unrelated to the BAND_* codes decoded from a live
// alert record below, which are verified separately and unchanged.
enum : uint8_t { BB_X = 0x01, BB_K = 0x02, BB_KA_SUPERWIDE = 0x04, BB_LASER = 0x20 };
}  // namespace cobra

// Band codes, from the band byte of an alert record: (r2 & 0x1F) >> 2. Verified on real detectors for K, Ka and laser;
// the rest (X, Ku, POP, Strelka) are inferred. Photo-radar variants (band byte bit 6 set) are a second table, not seen on
// a real signal, so not decoded here.
enum : uint8_t { BAND_X = 0, BAND_KU = 1, BAND_K = 2, BAND_KA = 4, BAND_POP = 5, BAND_LASER = 6, BAND_STRELKA = 7, BAND_NONE = 0xFF };
inline const char* bandName(uint8_t b) {
  switch (b) { case BAND_X: return "X"; case BAND_KU: return "Ku"; case BAND_K: return "K"; case BAND_KA: return "Ka";
    case BAND_POP: return "POP"; case BAND_LASER: return "Laser"; case BAND_STRELKA: return "Strelka"; default: return "?"; }
}
// Alert direction, from the arrow bits of a long-form (A9) record. Short-form (82) records and no-arrow models have none.
enum : uint8_t { DIR_NONE = 0, DIR_FRONT = 1, DIR_REAR = 2, DIR_SIDE = 3 };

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
// Build a marker-write packet (F5 03 93 m1 m2), Cobra RAD 490i. Mirror RS_MARKERS: pass back every bit you last read,
// toggling only the one switch you mean to change (see cobra::MK_* and the undocumented bit 4 the app keeps set).
inline std::vector<uint8_t> buildMarkerSet(uint8_t m1, uint8_t m2 = 0) { const uint8_t d[2] = {m1, m2}; return build(RQ_MARKER_SET, d, 2); }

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
// Alert replies carry several records: 4 bytes each in RS_ALERTS (82, "short form"), 5 bytes each in RS_ALERTS_FR (A9,
// "long form", with front and rear strength). An empty one (F5 01 82 / F5 01 A9) is the all-clear. Which form a model
// uses is fixed per model. The record layout below is verified on real detectors (Redline, MAX 360c MKII, MaxCam, Max 4,
// Cobra RAD 700i/490i) per vortexopenclaw/radar-detector-protocols.
struct AlertRaw { uint8_t b[5]; uint8_t n; };
inline std::vector<AlertRaw> alertRecords(const Packet& p) {
  std::vector<AlertRaw> out;
  const size_t sz = p.cmd == RS_ALERTS ? 4 : p.cmd == RS_ALERTS_FR ? 5 : 0;
  if (!sz) return out;
  for (size_t i = 0; i + sz <= p.data.size(); i += sz) { AlertRaw a{}; a.n = (uint8_t)sz; memcpy(a.b, &p.data[i], sz); out.push_back(a); }
  return out;
}
// Is this reply an alert list (either form)? True even for the empty all-clear.
inline bool isAlertReply(const Packet& p) { return p.cmd == RS_ALERTS || p.cmd == RS_ALERTS_FR; }
inline bool isAllClear(const Packet& p) { return isAlertReply(p) && p.data.empty(); }

// A decoded alert record.
struct Alert {
  uint8_t band;       // BAND_* (BAND_NONE if the record is too short)
  uint16_t freqMHz;   // radar frequency in MHz (0 for laser)
  uint16_t laserField;// laser only: the raw r0/r1 field. On a Cobra this is the gun's pulse rate in pps; on an Escort it is
                      // a type/flag field (meaning open), NOT a pulse rate. 0 for a radar alert.
  uint8_t strength;   // 0..31 short form; the larger of front/rear for the long form (rear can exceed 31)
  uint8_t frontStr;   // long form only: front-antenna strength (r3 & 0x1F); 0 otherwise
  uint8_t rearStr;    // long form only: rear-antenna strength (r4); 0 otherwise
  uint8_t dir;        // DIR_* (long form arrow; DIR_NONE for short form / no-arrow models)
  bool suppressed;    // band-byte bit 5 clear: the detector is muting/locking this one out (seen on Cobra; Escort keeps it set)
  bool longForm;      // true for an A9 record, false for an 82 record
};
// Frequency / pulse-rate packing: one value as 2 + 7 + 7 bits across r2(low 2)/r1/r0. Verified.
inline uint16_t escFreq(uint8_t r0, uint8_t r1, uint8_t r2) { return (uint16_t)(((r2 & 0x03) << 14) | ((r1 & 0x7F) << 7) | (r0 & 0x7F)); }
inline Alert decodeAlert(const AlertRaw& r) {
  Alert a{}; a.band = BAND_NONE;
  if (r.n < 4) return a;
  const uint8_t r0 = r.b[0], r1 = r.b[1], r2 = r.b[2], r3 = r.b[3];
  a.longForm = r.n >= 5;
  a.band = (uint8_t)((r2 & 0x1F) >> 2);
  a.suppressed = !(r2 & 0x20);
  if (a.band == BAND_LASER) a.laserField = (uint16_t)(((r1 & 0x7F) << 7) | (r0 & 0x7F));   // Cobra: pps; Escort: 00 00 or a type field
  else a.freqMHz = escFreq(r0, r1, r2);
  if (a.longForm) {
    const uint8_t r4 = r.b[4];
    a.dir = (uint8_t)((r3 >> 5) & 0x03);
    a.frontStr = (uint8_t)(r3 & 0x1F);
    a.rearStr = r4;
    a.strength = a.frontStr > a.rearStr ? a.frontStr : a.rearStr;
  } else {
    a.dir = DIR_NONE;
    a.strength = (uint8_t)(r3 & 0x1F);
  }
  return a;
}
// Decode every record in an alert reply (empty for the all-clear or a non-alert packet).
inline std::vector<Alert> alerts(const Packet& p) {
  std::vector<Alert> out;
  for (const AlertRaw& r : alertRecords(p)) out.push_back(decodeAlert(r));
  return out;
}
// Settings reply: pairs of (number, value). Calls f(number, value) for each.
template <class F> inline void eachSetting(const Packet& p, F f) {
  if (p.cmd != RS_SETTINGS) return;
  for (size_t i = 0; i + 2 <= p.data.size(); i += 2) f(p.data[i], p.data[i + 1]);
}
// Model info reply (F5 95): first data byte is a "family" byte, the rest is the model name in ASCII (e.g. "REDLINE 360c",
// "ESCORT MAXcam 360c", "RAD 490i"). The family byte does NOT identify the brand: it is 0x00 on every Escort model AND the
// Cobra RAD 490i, and 0x03 on the Cobra RAD 700i (verified). Tell Escort from Cobra by the advertised name or service id
// (uuid::ESCORT_SERVICE vs uuid::COBRA_IRADAR_SERVICE), not by this byte. `familyByte`, when given, receives the raw byte.
inline std::string modelName(const Packet& p, int* familyByte = nullptr) {
  if (p.cmd != RS_MODEL_INFO || p.data.empty()) return "";
  if (familyByte) *familyByte = p.data[0];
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
// Cobra detectors (Cobra and Escort are both Cedar Electronics brands, sharing the F5 protocol over the Cobra service id).
inline bool nameLooksCobra(const std::string& n) {
  std::string l; for (char c : n) l += (char)tolower((unsigned char)c);
  return l.find("cobra") != std::string::npos || l.find("iradar") != std::string::npos ||
         l.find("rad ") != std::string::npos || l.find("dualpro") != std::string::npos || l.find("road scout") != std::string::npos;
}

// Detector models known to use this protocol. Escort/Beltronics first, then Cobra. Models marked (v) are confirmed on real
// hardware in vortexopenclaw/radar-detector-protocols; the rest are expected to be compatible but not yet captured. Only a
// hint for a picker / for choosing which service id to look for; being on this list is not proof a given unit works.
static const char* const ESCORT_MODELS[] = {
  "MAXcam 360c", "MAX 360c MKII", "MAX 4", "Redline 360c",          // (v) captured
  "MAX 360c", "MAX 360 MKII", "MAX 360", "MAX 3", "Redline EX", "Redline Ci 360c", "iXc",   // expected, untested
};
static const char* const COBRA_MODELS[] = {
  "Cobra RAD 700i", "Cobra RAD 490i",                              // (v) captured
  "Cobra RAD 480i", "Cobra DualPro 360", "Cobra Road Scout",       // expected, untested
};

}  // namespace esc
