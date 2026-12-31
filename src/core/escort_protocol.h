// escort_protocol.h
// Escort / Beltronics / Cobra detectors over Bluetooth: packet framing, the login (challenge and response), the command
// ids, the settings and the alert records. Pure C++ (no Arduino dependencies) so it can be unit-tested on a PC
// (test/esc_test.cpp, test/esc_alert_test.cpp).
//   - Framing, login and command ids: from the protocol description published by https://github.com/qoq/esclib.github.io
//     (credited in README), written for this project in C++ with changes for Bluetooth LE detectors, December 2026.
//   - GATT service and characteristic ids, the alert record layout, settings and the Cobra findings: from
//     https://github.com/vortexopenclaw/radar-detector-protocols, captured by passively observing the Bluetooth traffic
//     of real detectors.
// Wired into the builds with -DDETECTOR_ESCORT=1 (ble_task.h escSession). Tested on a MaxCam 360c, Redline 360c, Max 4,
// Cobra RAD 700i and RAD 490i.
//
//   Packet:  F5 | len | cmd | data ...      len counts the command byte plus the data (F5 03 8A 01 05 = cmd 8A, data 01 05).
//            The command byte has bit 7 set. The published notes say data bytes have bit 7 clear, but real replies carry
//            values such as A9 in the status data, so the parser does not enforce it.
//   Login:   both sides prove they know the detector's key: each sends a random 64-bit challenge (10 bytes, 7 bits each),
//            the other answers with the same value XTEA-encrypted (35 rounds, own delta). Order on the wire: see
//            LoginSeq (Drive Smarter: the client's own login request first, status only after the login). The Cobra
//            and MaxCam also answer a status request before any login (not known for a Redline).
//
// License of the esclib parts: GNU Affero General Public License v3.0, see LICENSES/AGPL-3.0.txt. esclib v1.0 is by "qoq",
// https://github.com/qoq/esclib.github.io. The framing and login (xtea, pack10, unpack10, Login) follow it.
// EasyScreen's own code is GPL-3.0. Section 13 of both licenses allows combining the two.
#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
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
  RQ_BANDS_SET = 0x85, RQ_BANDS = 0x86, RQ_VERSION = 0x89, RQ_MODEL_INFO = 0x91, RQ_MARKER_SET = 0x93, RQ_STATUS = 0x94,
  RQ_GPS_EQUIPPED = 0x97,
  RQ_MUTE = 0x9E, RQ_MODEL_NUMBER = 0xA0, RQ_LIVE_ALERT = 0xA2, RQ_LOGIN = 0xA3, RQ_LOGIN_ANSWER = 0xA4, RQ_LOGIN_STATUS = 0xA5,
  RQ_SERIAL = 0xA8, RQ_COMM_INIT = 0xC0,
  // RQ_MARKER_SET (0x93): write the GPS-marker switches, F5 03 93 <m1> <m2>; detector echoes RS_MARKERS. Cobra RAD 490i
  // (same command on the Escort Redline / Max 4). See cobra:: below. Write back every bit you read, including ones not in
  // the supported mask.
};
// ---- replies (detector -> client)
enum : uint8_t {
  RS_MUTE_BUTTON = 0x80, RS_GPS_EQUIPPED = 0x81, RS_ALERTS = 0x82, RS_LOCK = 0x84, RS_UNLOCK = 0x86, RS_ERROR = 0x88, RS_MODEL_NUMBER = 0x89,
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
// Cobra RAD 700i setting 29: Quiet Drive, 1 on, 0 off (bench 2026-12-13, verified by a change in its menu; the write
// F5 03 83 29 <1 / 0> verified from Drive Smarter 16:43). Shown and switched on the Detector page.
enum : uint8_t { ST_COBRA_QUIET_DRIVE = 0x29 };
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
// Mute: F5 02 9E 01 (sets muted; see MuteTrack). Redline / MaxCam have no unmute command.
inline std::vector<uint8_t> buildMute() { const uint8_t d = 1; return build(RQ_MUTE, &d, 1); }
// Cobra unmute: F5 02 9E 00 (verified, Drive Smarter 2026-12-13 16:49 on K, Ka and laser: echoed in about 100 ms, status
// 99 back from 07 to 03). Redline / MaxCam: never sent.
inline std::vector<uint8_t> buildUnmute() { const uint8_t d = 0; return build(RQ_MUTE, &d, 1); }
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
  bool idle() const { return st_ == 0; }          // between packets (no F5 seen yet)
  // A packet left open longer than STALE_MS since its last byte is junk that started with F5 (a Max 4 junk notification
  // does that about 1 time in 256), never a real packet split over notifications: those come in the same or the next
  // connection event (30 to 50 ms apart on the MaxCam). Review 2026-12-14 M4.
  static const uint32_t STALE_MS = 200;
  bool stale(uint32_t now) const { return !idle() && now - lastMs_ > STALE_MS; }
  void touch(uint32_t now) { lastMs_ = now; }
 private:
  static const uint8_t MAX_LEN = 64;
  uint8_t st_ = 0, len_ = 0, got_ = 0;
  uint32_t lastMs_ = 0;
  Packet p_;
};
// One Bluetooth notification into the parser; f(packet) for each whole packet. A Max 4 also sends notifications that are
// not F5 frames (9 to 19 random-looking bytes, some trailed by zeros, after login bursts and after every combined 99 frame;
// S22 snoop 2026-12-13 18:10). One that starts with anything but F5 while no packet is open is dropped whole, so a stray
// F5 inside it can't start a bogus packet. Returns false for a dropped notification.
// Inside a notification packets follow each other with no gap. So once a packet ends, the rest is dropped unless it
// starts with F5 at once, and a header the parser rejects (bad length or command byte) drops the rest too: hunting for
// the next F5 inside random bytes is how a stray F5 could open a bogus packet (bench 2026-12-14b 18:58:43, Max 4: one
// "8A" of garbage pairs, setting 02: 3 -> 166, 01: 0 -> 45, 1b=243, 30 s after a relink with nothing written).
template <class F> inline bool feedNotify(Parser& ps, const uint8_t* d, size_t n, F f) {
  if (n && ps.idle() && d[0] != SOP) return false;
  Packet p;
  for (size_t i = 0; i < n; i++) {
    const bool open = !ps.idle();
    if (ps.feed(d[i], p)) { f(p); if (i + 1 < n && d[i + 1] != SOP) break; continue; }
    if (open && ps.idle()) break;                 // the parser gave up on this packet's header
  }
  return true;
}
// The same, with the time of the notification: a packet still open from a notification more than Parser::STALE_MS ago
// is dropped first, so it can't take in the bytes of later real ones (up to 64).
template <class F> inline bool feedNotify(Parser& ps, const uint8_t* d, size_t n, F f, uint32_t now) {
  if (ps.stale(now)) ps.reset();
  ps.touch(now);
  return feedNotify(ps, d, n, f);
}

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
  explicit Login(bool ble) : key_(ble ? KEYS_BLE : KEYS_BT), vkey_(ble ? KEYS_BLE_DETECTOR : KEYS_BT) {}   // classic BT check set: unknown
  // Our answer to the detector's login request (reply RS_LOGIN_REQUEST, 10 data bytes): a ready-to-send packet.
  std::vector<uint8_t> answer(const Packet& req) const {
    if (req.data.size() < 10) return {};
    uint8_t o[10]; pack10(xtea(unpack10(req.data.data()), key_), o);
    return build(RQ_LOGIN_ANSWER, o, 10);
  }
  // Our own login request to the detector. random64 comes from the caller (esp_random on the board); it is kept to check the
  // detector's answer. Optional: some detectors do not need it, but it proves the other end is real.
  std::vector<uint8_t> request(uint32_t r0, uint32_t r1) {
    mine_ = Pair{r0, r1}; expect_ = xtea(mine_, vkey_); armed_ = true;   // all 64 bits, like Drive Smarter (its A3s have bit 63 set)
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
  const uint32_t* vkey_;
  Pair mine_{0, 0}, expect_{0, 0};
  bool armed_ = false;
};

// Drive Smarter's login, the same on every connect (S22 snoops 2026-12-13: Redline 360c 17:09:01, Cobra RAD 700i 11:27,
// 16:41, 16:42). The client speaks first, about 0.8 s after its last subscribe, and asks for status (94) only after it:
//   TX A3 <our challenge>                           RX A1 <detector's challenge>   (Redline: before it answers ours)
//   TX A4 <XTEA(A1, KEYS_BLE)>                      RX A2 <XTEA(A3, KEYS_BLE_DETECTOR)>
//   TX A5 00                                        RX A1 <new challenge> + A3 01  (Redline; the Cobra sends its A1 later)
//   TX A4 <XTEA(A1, KEYS_BLE)>                      RX A3 00 (logged in)
//   about 3 s after A5 00: TX 94, then 91, 84 00 ...
// Every A1 is answered, at any time. A5 00 goes out once, right after A2 (whether it checks out or not: the check is logged).
// Max 4 (snoop 2026-12-13 18:10:53): the first A3 got no answer, the app sent the same A3 again 2.4 s later, and the
// Max 4 sent A1 and A2 together (split over two notifications); later it sent A3 00 right after the A4, before any A5.
// The app's extra A3s (new challenges) only got more A2s, so we send none: the same A3 goes out again once, at
// RESEND_MS, if nothing came back (resendDue). Cobra RAD 490i (18:09:55): A3, A2, A5 00, A1 1 s later, A4, A3 00.
class LoginSeq {
 public:
  explicit LoginSeq(bool ble = true) : login_(ble) {}
  std::vector<uint8_t> start(uint32_t r0, uint32_t r1, uint32_t now) { tA3_ = now; started_ = true; a3_ = login_.request(r0, r1); return a3_; }
  // The same A3 again, once, RESEND_MS after start while neither A1 nor A2 has come. Empty otherwise.
  std::vector<uint8_t> resendDue(uint32_t now) {
    if (!started_ || resent_ || gotA2_ || a1n_ || now - tA3_ < RESEND_MS) return {};
    resent_ = true; return a3_;
  }
  // One packet from the detector: appends what to send now (in order) to out. Returns true if it was a login packet.
  bool feed(const Packet& p, uint32_t now, std::vector<std::vector<uint8_t>>& out) {
    switch (p.cmd) {
      case RS_LOGIN_REQUEST: { std::vector<uint8_t> a = login_.answer(p); if (!a.empty()) { out.push_back(a); a1n_++; } return true; }
      case RS_LOGIN_ANSWER:
        gotA2_ = true; verified_ = verified_ || login_.verify(p);   // a later stray A2 doesn't undo a good one
        if (started_ && !a5Sent_) { a5Sent_ = true; tA5_ = now; out.push_back(buildLoginStatus()); }
        return true;
      case RS_LOGIN_STATUS: status_ = p.data.empty() ? -1 : p.data[0]; return true;
      default: return false;
    }
  }
  // True once, STATUS_DELAY_MS after A5 00: time for the first 94.
  bool statusDue(uint32_t now) {
    if (!a5Sent_ || statusSent_ || now - tA5_ < STATUS_DELAY_MS) return false;
    statusSent_ = true; return true;
  }
  static std::vector<uint8_t> buildLoginStatus() { const uint8_t z = 0; return build(RQ_LOGIN_STATUS, &z, 1); }   // F5 02 A5 00
  static const uint32_t STATUS_DELAY_MS = 3000;     // Redline 17:09:01.951 -> 05.105 (3.15 s), Cobra 3.87 s and 1.2 s
  static const uint32_t RESEND_MS = 2400;           // Max 4 18:10:53.976 -> 56.384 (the app's resend)
  bool started() const { return started_; }
  bool resent() const { return resent_; }
  bool gotA2() const { return gotA2_; }
  bool verified() const { return verified_; }
  bool a5Sent() const { return a5Sent_; }
  int status() const { return status_; }            // last A3 reply byte: 00 logged in, 01 not yet, -1 none
  int a1Count() const { return a1n_; }
  bool done() const { return statusSent_; }         // the login is over (the first 94 went out)
  uint32_t sinceA3(uint32_t now) const { return now - tA3_; }
 private:
  Login login_;
  uint32_t tA3_ = 0, tA5_ = 0;
  std::vector<uint8_t> a3_;
  bool started_ = false, gotA2_ = false, verified_ = false, a5Sent_ = false, statusSent_ = false, resent_ = false;
  int status_ = -1, a1n_ = 0;
};

// Max 4 (bench 2026-12-13 20:20, 41_max4_soak): after the login it sends a new A1 every 7.5 s for the whole link, and
// after our A4 an A3 01 then A3 00 (32 times in 4 minutes, about 2,000 drive log lines an hour). Every A1 is still
// answered. The first re-challenge after the login is logged in full, the rest are counted: one line every REPORT_MS
// while more come, and one at link end.
struct ReLogin {
  static const uint32_t REPORT_MS = 600000;
  int n = 0, reported = 1;
  uint32_t tReport = 0;
  // A login packet (A1, A2 or A3) from the detector. done: the login was over before it. True = log it, and what we
  // send for it, in full.
  bool logIt(bool done, uint8_t cmd, uint32_t now) {
    if (!done) return true;
    if (cmd == RS_LOGIN_REQUEST) { if (!n) tReport = now; n++; }
    return n <= 1;
  }
  // The count to log now (more came since the last line, REPORT_MS after it), 0 = nothing.
  int reportDue(uint32_t now) {
    if (n <= reported || now - tReport < REPORT_MS) return 0;
    tReport = now; reported = n; return n;
  }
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
// A settings reply (8A) the display takes: whole pairs, setting numbers under 0x40, none of them twice, and each value
// within what the display knows of that setting. Every dump on record fits (MaxCam 360c, Max 4, Cobra, Redline 360c, and
// the one-pair echo after a write). The order is free: a Redline 360c sends 1B between 06 and 07 (bench 2026-12-30).
// Anything else is dropped whole, never shown or passed on: the Max 4 garbage of 2026-12-14b (02 a6 01 2d 0d 6b 02 99 01
// 82 1b f3 03 f5) has 02 and 01 twice.
inline uint8_t settingMax(uint8_t s) {
  switch (s) {
    case ST_SENSITIVITY: return 10;               // Escort 0, 1, 5, 6; Cobra 0, 7..10
    case ST_COLOR: return 7;                      // Escort 0..3; Cobra 1, 2, 3, 6, 7
    case ST_ARROW_MODE: return 4;                 // 1 Single, 2 Multiple, 4 Band
    case ST_COBRA_QUIET_DRIVE: return 1;
    default: return 0xFF;                         // ranges not known (cruise alert speeds and the like): any value
  }
}
inline bool settingsValid(const Packet& p) {
  if (p.cmd != RS_SETTINGS || p.data.size() < 2 || p.data.size() % 2) return false;
  uint64_t seen = 0;                               // one bit per setting number
  for (size_t i = 0; i + 1 < p.data.size(); i += 2) {
    const uint8_t s = p.data[i], v = p.data[i + 1];
    if (s >= 0x40 || ((seen >> s) & 1) || v > settingMax(s)) return false;
    seen |= (uint64_t)1 << s;
  }
  return true;
}
// Settings reply: pairs of (number, value). Calls f(number, value) for each.
template <class F> inline void eachSetting(const Packet& p, F f) {
  if (p.cmd != RS_SETTINGS) return;
  for (size_t i = 0; i + 2 <= p.data.size(); i += 2) f(p.data[i], p.data[i + 1]);
}
// Model info reply: first data byte = maker (0 Escort, 1 Beltronics, 2 Cincinnati Microwave, 3 Cobra: our RAD 700i sends
// F5 0B 95 03 "RAD 700i"), the rest is the name in ASCII.
inline std::string modelName(const Packet& p, int* maker = nullptr) {
  if (p.cmd != RS_MODEL_INFO || p.data.empty()) return "";
  if (maker) *maker = p.data[0];
  std::string s; for (size_t i = 1; i < p.data.size(); i++) if (p.data[i] >= 32 && p.data[i] < 127) s += (char)p.data[i];
  return s;
}
// Version reply 92: a first byte (40 on every model so far), then the version in ASCII. The MaxCam and RAD send a
// closing 00, the Max 4 doesn't ("10.050\3.006"). Returns the printable text up to a 00 or the end.
inline std::string versionText(const Packet& p) {
  if (p.cmd != RS_VERSION || p.data.size() < 2) return "";
  std::string s; for (size_t i = 1; i < p.data.size() && p.data[i]; i++) if (p.data[i] >= 32 && p.data[i] < 127) s += (char)p.data[i];
  return s;
}
inline std::string lowerStr(const std::string& n) { std::string l; for (char c : n) l += (char)tolower((unsigned char)c); return l; }
// Cobra models by name: RAD 700i, RAD 490i, or a name the picker built as "Cobra <name>". The model reply's maker byte
// is not enough: the RAD 490i sends 00 (Escort), the RAD 700i 03 (S22 snoop 2026-12-13 18:10).
inline bool nameIsCobra(const std::string& n) {
  const std::string l = lowerStr(n);
  return l.find("rad 700") != std::string::npos || l.find("rad700") != std::string::npos || l.find("rad 490") != std::string::npos ||
         l.find("rad490") != std::string::npos || l.find("rad 480") != std::string::npos || l.find("rad480") != std::string::npos ||
         l.find("cobra") != std::string::npos;
}
// The RAD 490i and RAD 480i: same login order, no GPS, no display color (the 480i from the protocol pages, not tried here).
inline bool nameIsRad490(const std::string& n) {
  const std::string l = lowerStr(n);
  return l.find("rad 490") != std::string::npos || l.find("rad490") != std::string::npos || l.find("rad 480") != std::string::npos ||
         l.find("rad480") != std::string::npos;
}
// Cobra DualPro 360: the Cobra service, but an Escort 360 on the wire (A9 alerts, Escort settings, mute doesn't toggle).
inline bool nameIsDualPro(const std::string& n) { return lowerStr(n).find("dualpro") != std::string::npos; }
// Escort M2 dash cam (S22 snoop 2026-12-13 18:10): advertises the short name "M2", the Cobra service id (not a GATT
// service on it) and c46b558b, and has no F5 protocol. Never a detector. "Escort M2" / "Cobra M2" are the picker's
// names for it.
inline bool nameIsCamera(const std::string& n) {
  std::string l = lowerStr(n);
  if (l.compare(0, 7, "escort ") == 0) l = l.substr(7); else if (l.compare(0, 6, "cobra ") == 0) l = l.substr(6);
  return l == "m2" || l.compare(0, 3, "m2 ") == 0;
}
// Advertised names are not documented; the ones the Escort app shows start with the model ("MAX 360", "Redline ...").
inline bool nameLooksEscort(const std::string& n) {
  if (nameIsCamera(n)) return false;
  const std::string l = lowerStr(n);
  return l.find("escort") != std::string::npos || l.find("max 3") != std::string::npos || l.find("max360") != std::string::npos ||
         l.find("redline") != std::string::npos || l.find("beltronics") != std::string::npos || l.find("maxcam") != std::string::npos ||
         l.find("rad 700") != std::string::npos || l.find("rad700") != std::string::npos || l.compare(0, 6, "cobra ") == 0 ||
         l.find("rad 490") != std::string::npos || l.find("rad490") != std::string::npos || l.find("rad 480") != std::string::npos ||
         l.find("rad480") != std::string::npos || l.find("dualpro") != std::string::npos ||
         l.find("max 4") != std::string::npos || l.find("max4") != std::string::npos || l.find("passport") != std::string::npos;
}
// An advert to leave out of the picker and auto-connect: an Escort camera, by name ("M2") or by the camera service
// c46b558b without the Escort detector service (a MaxCam advertises both, and is never left out by its name).
inline bool advIsCamera(const std::string& name, bool escortSvc, bool cameraSvc) {
  if (escortSvc || lowerStr(name).find("maxcam") != std::string::npos) return false;
  return nameIsCamera(name) || cameraSvc;
}
// Models with initial support (picker and docs): from one snoop of Drive Smarter, not yet tried with the display.
inline bool initialSupport(const std::string& n) {
  const std::string l = lowerStr(n);
  return nameIsRad490(n) || l.find("max 4") != std::string::npos || l.find("max4") != std::string::npos;
}

// ---------------------------------------------------------------- Bluetooth LE layout
// Read from our own REDLINE 360c (firmware 2.1, Device Information model "RL360CV2") and seen advertised by our MAXcam 360c.
// Both advertise the service below (the MAXcam also advertises UUID_MAXCAM_SERVICE). Every characteristic of the service
// needs an encrypted (bonded) link: unpaired writes and reads get "Insufficient Authentication". Which write/notify pair
// carries the F5 packets is inferred (first write + first notify, like the classic Bluetooth serial link); the session
// tries the second pair if the first stays silent.
static const char* const UUID_SERVICE = "b5e22de9-31ee-42ab-be6a-9be0837aa344";
static const char* const UUID_TX      = "b5e22dea-31ee-42ab-be6a-9be0837aa344";   // write (with response)
static const char* const UUID_RX      = "b5e22deb-31ee-42ab-be6a-9be0837aa344";   // notify
static const char* const UUID_TX2     = "b5e22dec-31ee-42ab-be6a-9be0837aa344";   // write
static const char* const UUID_RX2     = "b5e22ded-31ee-42ab-be6a-9be0837aa344";   // notify + read
static const char* const UUID_RX3     = "b5e22df0-31ee-42ab-be6a-9be0837aa344";   // notify + read
// Escort camera service: advertised by the MAXcam 360c (with UUID_SERVICE) and the M2 dash cam (without it). On the M2 it
// holds ...df7 (write, AA 55 frames) and ...df8 (notify): camera control and Wi-Fi handoff (snoop 2026-12-13 18:10).
static const char* const UUID_MAXCAM_SERVICE = "c46b558b-8dbb-46a8-a991-d0b6ea0ddd60";
// Subscribe order on an Escort, as the app does it before its login (S22 snoop, REDLINE 360c, 2026-12-13): ...ded (handle
// 0x0033), ...df0 (0x003A), ...deb (0x002D), then A3. Each CCCD must be set with a write request: the REDLINE 360c ignores
// a write command (bench 2026-12-30).
// Cobra RAD 700i: the same F5 protocol and login under Cobra's own service id (S22 capture of Drive Smarter, 2026-12-13:
// writes to handle 0x22, notifies on 0x24). The RAD 490i's characteristics there carry the b5e22dea / b5e22deb ids
// (verified 18:09); the 700i's are not verified, so the session falls back to the service's first write and first notify.
static const char* const UUID_COBRA_SERVICE = "2a668fa4-2902-4468-8568-3ebe69a930a0";

// A Bluetooth LE Escort-protocol detector seen by its advertised name ("REDLINE 360c", "ESCORT MAXcam 360c", "MAXcam360", "MAX 360c",
// "MAX 4", Cobra "RAD 700i", "RAD 490i").
inline bool nameIsEscort(const std::string& n) {
  const std::string l = lowerStr(n);
  if (l.find("display") != std::string::npos) return false;          // a display's relay, not a detector
  return nameLooksEscort(n);
}
// Product spelling on screen: "Redline", "MaxCam", "Max" (the detectors advertise "REDLINE", "MAXcam360", "MAX 4").
// Whole words only, so a name we don't know keeps its other words as sent.
inline std::string respell(const std::string& n) {
  std::string out, w;
  auto flush = [&]() {
    const std::string l = lowerStr(w);
    out += l == "redline" ? "Redline" : l == "maxcam" ? "MaxCam" : l == "max" ? "Max" : w;
    w.clear();
  };
  for (char c : n) { if (c == ' ') { flush(); out += c; } else w += c; }
  flush();
  return out;
}
// The model as the status bar and the picker show it (the product's own name, never a generic one).
inline std::string displayName(const std::string& n) {
  const std::string l = lowerStr(n);
  if (l.find("maxcam") != std::string::npos) return "MaxCam 360c";
  const bool r360 = l.find("360") != std::string::npos;               // a REDLINE EX (no arrows) must not become a 360c
  if (r360 && l.find("redline ci") != std::string::npos) return "Redline Ci 360c";
  if (r360 && l.find("redline") != std::string::npos) return "Redline 360c";
  if (l.find("max 360c") != std::string::npos || l.find("max360c") != std::string::npos) return "Max 360c";
  if (l.find("max 360") != std::string::npos || l.find("max360") != std::string::npos) return "Max 360";
  if (l.find("rad 700i") != std::string::npos || l.find("rad700i") != std::string::npos) return "RAD 700i";
  if (l.find("rad 490i") != std::string::npos || l.find("rad490i") != std::string::npos) return "RAD 490i";
  std::string s = n;
  if (l.compare(0, 7, "escort ") == 0 && nameLooksEscort(n.substr(7))) s = n.substr(7);   // keep "Escort" if the rest alone isn't recognised
  s = respell(s);                                                      // "REDLINE EX" -> "Redline EX", "MAX 4" -> "Max 4"
  if (s.size() > 15) s.resize(15);
  return s.empty() ? std::string("Escort") : s;
}

// ---------------------------------------------------------------- settings seen on our MAXcam 360c
// Setting 01 (sensitivity): the detector lists 00 01 06 05 as its values (setting info reply 8B 01 ...). 00 Auto and
// 05 Highway match a public MAX 360 log; 01 AutoNoX is from the public list; 06 is a mode that list lacks, which by
// elimination is AutoLoK (the 360c manuals list Highway, Auto, AutoNoX, AutoLoK). Writes (83 01 vv) are only accepted
// after the detector's login (verified: ignored before, accepted after, and read back).
inline const char* sensName(int v) {
  switch (v) { case 0: return "Auto"; case 1: return "AutoNoX"; case 5: return "Highway"; case 6: return "AutoLoK"; default: return nullptr; }
}
// Max 4 settings (84 00 reply, S22 snoop 2026-12-13 18:11; meanings from the Redline map, inferred): 01 sensitivity
// (lists 00 01 05 06 like the MaxCam: sensName), 02 brightness, 04 pilot, 06 meter mode (00 02 01 03), 07 auto mute,
// 08 tones, 09 laser shifter, 0A voice, 0D auto power off, 0E units, 0F GPS filter, 10 AutoLearn, 13 cruise alert,
// 14 over speed, 15 language, 16 display color (00 to 03, the 360c table), 17 speed display, 1A user mode, 23
// interface mode, 2A unknown. No 1B arrow mode and no 1C (no arrows). Band block 86 -> 8C is 6 bytes like the
// Redline's (22 02 3A 79 00 00), so the Cobra band tiles never apply.
// Cobra RAD 700i setting 01 (its sensitivity mode): Auto 0, Low 7, Medium 8, High 9, Extreme 10. Verified 2026-12-13
// 16:43 from Drive Smarter's writes (F5 03 83 01 vv, each matching the narrated tap); the earlier guess Auto 6 was wrong.
// The front button cycles Extreme -> High -> Medium -> Low -> Auto. The 360c names above do not apply.
inline const char* cobraSensName(int v) {
  switch (v) { case 10: return "Extreme"; case 9: return "High"; case 8: return "Medium"; case 7: return "Low"; case 0: return "Auto"; default: return nullptr; }
}
// Cobra mode write: F5 03 83 01 <val> (verified, Drive Smarter 2026-12-13 16:43). The display's long press steps
// Auto -> Low -> Medium -> High -> Extreme -> Auto from the mode the detector last reported. -1 while none is reported;
// a value not in the cycle starts over at Auto. Not for an Escort (Redline / MaxCam use their own listed values).
static const uint8_t COBRA_SENS_CYCLE[5] = {0, 7, 8, 9, 10};
inline int cobraSensNext(int cur) {
  if (cur < 0) return -1;
  for (int i = 0; i < 5; i++) if (cur == COBRA_SENS_CYCLE[i]) return COBRA_SENS_CYCLE[(i + 1) % 5];
  return COBRA_SENS_CYCLE[0];
}
// The name for the linked detector: a Cobra's own table, else the Escort one.
inline const char* sensNameFor(int v, bool cobra) { return cobra ? cobraSensName(v) : sensName(v); }
// ---------------------------------------------------------------- Cobra RAD 700i settings (Drive Smarter 2026-12-13)
// Writes F5 03 83 <n> <v>, read back with F5 02 84 00 (the 8A dump of <n> <v> pairs; the Cobra also sends one after
// every change made in its own menu). Verified from Drive Smarter's writes 16:43, each matching the narrated tap:
//   07 auto mute 1 on, 0 off      16 display color: 1 Red, 2 Green, 3 Blue, 6 Yellow, 7 White
//   29 Quiet Drive 1 on, 0 off    01 sensitivity (cobraSensName above)
// 13 (cruise alert mph) and 25 (screen saver) are not written by the display.
enum : uint8_t { ST_COBRA_AUTO_MUTE = 0x07, ST_COBRA_COLOR = 0x16 };
inline const char* cobraColorName(int v) {
  switch (v) { case 1: return "Red"; case 2: return "Green"; case 3: return "Blue"; case 6: return "Yellow"; case 7: return "White"; default: return nullptr; }
}
static const uint8_t COBRA_COLOR_CYCLE[5] = {1, 2, 3, 6, 7};
// The next color after the one the detector reports (-1 while none is reported; one not in the list starts at Red).
inline int cobraColorNext(int cur) {
  if (cur < 0) return -1;
  for (int i = 0; i < 5; i++) if (cur == COBRA_COLOR_CYCLE[i]) return COBRA_COLOR_CYCLE[(i + 1) % 5];
  return COBRA_COLOR_CYCLE[0];
}
// The Cobra setting writes the display may send: only the verified settings and values. hasColor false (RAD 490i): no 16.
inline bool cobraSettingOk(int n, int v, bool hasColor = true) {
  switch (n) {
    case ST_SENSITIVITY: return cobraSensName(v) != nullptr;
    case ST_COBRA_AUTO_MUTE: case ST_COBRA_QUIET_DRIVE: return v == 0 || v == 1;
    case ST_COBRA_COLOR: return hasColor && cobraColorName(v) != nullptr;
    default: return false;
  }
}
// Cobra RAD 490i (S22 snoop 2026-12-13 18:10): the same settings as the RAD 700i (01 with Auto 0, Low 7, Medium 8,
// High 9, Extreme 10, 07 auto mute, 29 Quiet Drive, 13 cruise alert, 25 screen saver) but no 16 display color (nor 10,
// 26, 28), so no Display Color tile. It answers the GPS question 97 with 81 00 (the 700i and Max 4: 81 01), so no
// lock-out from the display (the Cobra keeps a lock-out by GPS position). Its band block is 5 bytes like the 700i's
// (26 00 00 00 00, MultaRadar off). It answers each 82 <n> with 8B and also 8A <n> <v>, the current value.
inline bool cobraHasColor(const std::string& name) { return !nameIsRad490(name); }
// GPS fitted: the 97 reply (81 <v>: 1 yes, 0 no) when there is one (reply -1 = none yet), else 0 for a model known to
// have none (RAD 490i), else -1 (not known).
inline int gpsFitted(const std::string& name, int reply = -1) {
  if (reply == 0 || reply == 1) return reply;
  return nameIsRad490(name) ? 0 : -1;
}
// Band block: read with F5 01 86, reply F5 06 8C b0 b1 b2 b3 b4 (seen as b0 00 00 00 b4), written whole with
// F5 06 85 b0 b1 b2 b3 b4, so a change is read, modify, write: the bytes we don't change go back as read.
//   b0 bit 5 laser, bit 1 K, bit 2 Ka Super Wide (on = set; verified, default 0x26). Bit 0 is X on the RAD 490i
//      (cobra::BB_X), never changed by the display. Bit 1 is K band, not Ka (cobra::BB_K).
//   b4 MultaRadar: 06 on, 00 off (verified 17:03 from the detector's own menu). Drive Smarter's separate MRCD / MRCT
//      switches sent 02 and 04 (meaning unknown): any other value is shown as such and a tap turns it on (06).
enum CobraBand : uint8_t { CB_LASER = 1, CB_K, CB_KA_SW, CB_MULTI };
struct CobraBands { uint8_t b[5] = {0, 0, 0, 0, 0}; };
inline bool cobraBandsFrom(const Packet& p, CobraBands& o) {
  if (p.cmd != RS_BANDS || p.data.size() != 5) return false;
  for (int i = 0; i < 5; i++) o.b[i] = p.data[i];
  return true;
}
inline uint8_t cobraBandBit(CobraBand f) { return f == CB_LASER ? cobra::BB_LASER : f == CB_K ? cobra::BB_K : f == CB_KA_SW ? cobra::BB_KA_SUPERWIDE : 0; }
// 1 on, 0 off; MultaRadar: 2 for a value that is neither 06 nor 00.
inline int cobraBandOn(const CobraBands& c, CobraBand f) {
  if (f == CB_MULTI) return c.b[4] == 0x06 ? 1 : c.b[4] == 0 ? 0 : 2;
  return (c.b[0] & cobraBandBit(f)) ? 1 : 0;
}
inline CobraBands cobraBandsWith(CobraBands c, CobraBand f, bool on) {
  if (f == CB_MULTI) c.b[4] = on ? 0x06 : 0x00;
  else if (on) c.b[0] |= cobraBandBit(f); else c.b[0] &= (uint8_t)~cobraBandBit(f);
  return c;
}
inline std::vector<uint8_t> buildBandsSet(const CobraBands& c) { return build(RQ_BANDS_SET, c.b, 5); }
inline const char* cobraBandName(CobraBand f) { return f == CB_LASER ? "laser" : f == CB_K ? "K" : f == CB_KA_SW ? "Ka Super Wide" : "MultaRadar"; }

// Setting 16 (display colour): values listed 03 02 01 00 in the manual's order Blue, Green, Red, Amber; ours reads 03 Blue
// (the factory default). Setting 1B (arrow mode): values 01 02 04 = Single, Multiple, Band (manual order; ours 01 Single).
enum : uint8_t { COL_AMBER = 0, COL_RED = 1, COL_GREEN = 2, COL_BLUE = 3 };
enum : uint8_t { ARROWS_SINGLE = 1, ARROWS_MULTIPLE = 2, ARROWS_BAND = 4 };

// ---------------------------------------------------------------- alerts
// One alert record (RS_ALERTS_FR, 5 bytes; also inside a status reply after an A9 byte):
//   r0 r1  frequency in MHz, 7-bit groups low first ((r1 << 7) | r0), modulo 16384: add 16384 for K-band types and
//          32768 for Ka. Inferred from four samples, all landing inside their band: X 2F 52 -> 10.543, K 09 3C -> 24.073,
//          K 07 3C -> 24.071 (public), and our MAXcam's live Ka 5A 0E -> 34.650 GHz. Bench 2026-12-13 (82 form,
//          shown with 3 decimals like the official apps): K 57 3C -> 24.151, 59 3C -> 24.153, Ka 73 0E -> 34.675.
//          Laser: no frequency, the bytes carry the gun's pulse rate instead (laserRate). Shown only when the result lies in the
//          band's range; the raw bytes stay in freqStr ("0x093c") for the drive log.
//   r2     band: bits 2-4 pick the band, bit 6 picks the second table (photo radar types); bits 0-1 and 5 unknown.
//            table 1: X, Ku, K, -, Ka, POP (Ka-POP), Laser, Strelka     table 2: MRCD, MRCT, Gatso, VG-2, Robot
//   r3     bits 0-4 signal strength 0..31, bits 5-6 direction: 0 none, 1 front, 2 rear, 3 side
//   r4     unknown (changes during an alert)
// Source: public notes from an owner who logged a MAX 360's serial link (Arduino forum, 2021) and the examples in the
// qoq/esclib notes; checked against nothing from our own detectors yet.
inline const char* bandName(uint8_t b) {
  static const char* const t1[8] = {"X", "KU", "K", nullptr, "KA", "KA POP", "LASER", "STRELKA"};
  static const char* const t2[8] = {"MRCD", "MRCT", "GATSO", "VG2", "ROBOT", nullptr, nullptr, nullptr};
  const uint8_t i = (uint8_t)((b & 0x1F) >> 2);
  return (b & 0x40) ? t2[i] : t1[i];
}
// Frequency in GHz for a band, or 0 when it can't be shown (laser, unknown band, or outside the band's range).
inline float freqGhz(uint8_t r0, uint8_t r1, const std::string& band) {
  const int raw = ((r1 & 0x7F) << 7) | (r0 & 0x7F);
  if (raw == 0) return 0;
  struct B { const char* n; int base; float lo, hi; };
  static const B t[] = {{"X", 0, 10.40f, 10.60f}, {"KU", 0, 13.30f, 13.60f}, {"K", 16384, 23.90f, 24.30f}, {"KA", 32768, 33.30f, 36.10f},
                        {"KA POP", 32768, 33.30f, 36.10f}, {"MRCD", 16384, 23.90f, 24.30f}, {"MRCT", 16384, 23.90f, 24.30f},
                        {"GATSO", 16384, 23.90f, 24.30f}, {"STRELKA", 16384, 23.90f, 24.30f}, {"ROBOT", 16384, 23.90f, 24.30f}};
  for (const B& b : t) if (band == b.n) { const float g = (b.base + raw) / 1000.0f; return (g >= b.lo && g <= b.hi) ? g : 0; }
  return 0;
}
// Laser: a Cobra RAD 700i puts the gun's pulse rate in the frequency bytes, 7-bit groups low first like the frequency
// ((r1 << 7) | r0). Bench 2026-12-13, checked against the gun settings: 7D 00 = 125, 64 00 = 100, 39 01 = 185,
// 48 01 = 200. The Redline and MaxCam send 0 there. 0 = no rate.
inline int laserRate(uint8_t r0, uint8_t r1) { return ((r1 & 0x7F) << 7) | (r0 & 0x7F); }
// Lock-out in the band byte (bench 2026-12-13, Cobra RAD 700i): a K alert's band byte went 0x29 -> 0x09 when it was
// locked out with the detector's buttons (with 84 6F) and back to 0x29 on the unlock (with 86 6F). So bit 5 (0x20) clear
// = locked out (verified on K, and 17:01 from Drive Smarter's F5 01 80: 0x29 -> 0x09 on the next encounter). Read on X, K and Ka only: the Cobra's laser records come with bit 5 clear and set while
// not locked out (0x18 and 0x38), and photo radar (table 2) is not known.
inline bool bandIsRadar(uint8_t b) { if (b & 0x40) return false; const int i = (b & 0x1F) >> 2; return i == 0 || i == 2 || i == 4; }
inline bool bandLockedOut(uint8_t b) { return bandIsRadar(b) && !(b & 0x20); }
// X or K: the alerts a Cobra offers to lock out (its lock-out prompt, and LOCK OUT on the display).
inline bool bandIsXK(uint8_t b) { if (b & 0x40) return false; const int i = (b & 0x1F) >> 2; return i == 0 || i == 2; }
// Fills a (r8::Alert-compatible fields) from one record (n = 4: the 82 form, n = 5: the A9 form). Returns false if the
// band is not one we know: the alert is still filled, with the raw band byte as its name ("0x54"), so it shows.
// The 82 form (MAXcam 360c, Cobra RAD 700i) has no direction: r3 is the strength alone, so it never gets an arrow.
template <class A> inline bool decodeAlert(const uint8_t* r, size_t n, A& a) {
  if (n < 4) return false;
  const char* bn = bandName(r[2]);
  a = A();
  char raw[8]; snprintf(raw, sizeof raw, "0x%02X", r[2]);
  a.band = bn ? bn : raw;
  const int s = r[3] & 0x1F;
  a.strength = 1 + s * 7 / 31;                                       // 0..31 -> 1..8 (the display's scale)
  const int d = n >= 5 ? (r[3] >> 5) & 3 : 0;
  a.dir = d == 1 ? 'F' : d == 2 ? 'R' : d == 3 ? 'S' : 'N';
  char fs[8]; snprintf(fs, sizeof fs, "0x%02x%02x", r[0], r[1]); a.freqStr = fs;
  a.hasFreq = false;
  const float g = bn ? freqGhz(r[0], r[1], bn) : 0;
  if (g > 0) { a.hasFreq = true; a.freqGhz = g; }
  // Laser never gets an arrow: nothing verified says an Escort or Cobra reports a laser direction (R-Tach shows none)
  if (bn && !strcmp(bn, "LASER")) { a.laserRate = laserRate(r[0], r[1]); a.dir = 'N'; }
  a.lockedOut = bandLockedOut(r[2]);
  return bn != nullptr;
}
// Where the records of an alert table start and how long each is: RS_ALERTS_FR (5-byte records), RS_ALERTS (4-byte
// records), or a status reply whose second byte is A9 or 82 (records follow it). Returns 0 if p carries no alert table.
inline size_t tableRecords(const Packet& p, size_t& off) {
  const size_t n = p.data.size();
  off = 0;
  if (p.cmd == RS_ALERTS_FR) return 5;
  if (p.cmd == RS_ALERTS) return 4;
  if (p.cmd == RS_STATUS && n >= 2 && p.data[1] == RS_ALERTS_FR) { off = 2; return 5; }
  // Max 4: every 80 s a status with the whole 82 list, F5 07 99 03 82 74 0E 32 1E (idle F5 03 99 03 82, the all-clear)
  if (p.cmd == RS_STATUS && n >= 2 && p.data[1] == RS_ALERTS) { off = 2; return 4; }
  return 0;
}
// Alert packets (see tableRecords). Returns false if p carries no alert table (then the caller keeps what it shows). An
// alert table with no records is the all-clear.
template <class S> inline bool alertsFrom(const Packet& p, S& out) {
  size_t off = 0; const size_t sz = tableRecords(p, off);
  if (!sz) return false;
  const uint8_t* d = p.data.data() + off; const size_t n = p.data.size() - off;
  out = S();
  out.ok = true;
  for (size_t i = 0; i + sz <= n; i += sz) {
    typename std::remove_reference<decltype(out.alerts[0])>::type a;
    if (!decodeAlert(d + i, sz, a)) out.ok = false;                 // unknown band: shown by its code, flagged for the log
    out.alerts.push_back(a);
  }
  return true;
}
// A frame whose length can't be right for its command (review 2026-12-14 M4): an alert table that is not whole records
// (82: 4 bytes each, A9: 5, a status 99 with an 82 or A9 table after its status byte). Junk that made it through the
// parser would otherwise show a false alert or change the mute state. Dropped whole, before anything reads it. Every
// frame on record fits (MaxCam, Cobra, Max 4 status with its 82 list, the empty tables). Settings (8A): settingsValid.
inline bool frameValid(const Packet& p) {
  if (p.cmd == RS_ALERTS) return p.data.size() % 4 == 0;
  if (p.cmd == RS_ALERTS_FR) return p.data.size() % 5 == 0;
  if (p.cmd == RS_STATUS) { size_t off = 0; const size_t sz = tableRecords(p, off); return !sz || (p.data.size() - off) % sz == 0; }
  return true;
}
// ---------------------------------------------------------------- mute state
// Verified on the bench (2026-12-13, Cobra RAD 700i and MaxCam 360c):
//   - status reply 99: bit 2 (0x04) of the first data byte = the detector is muted (Cobra: 0B during an unmuted alert,
//     0F 2 to 7 s after a mute, back to 0B 20 to 30 s after the alert ends; on the MaxCam the bit can stay set across
//     alerts). Detectors send 99 about every 5 s.
//   - mute button on the detector: F5 02 80 01.  Our mute write F5 02 9E 01 is echoed as F5 02 9E 01 (60 ms to 0.7 s).
// Redline / MaxCam rule: an alert episode (from the first alert after an all-clear to the next all-clear) starts muted
// only if the latest 99 has bit 2 set. During the episode it becomes muted on a 99 with bit 2 set, a 9E 01 echo or an
// 80 01, and stays muted until the episode ends (a 99 that lags behind a mute must not undo it). Between alerts the latest
// 99 alone decides. 80 00 and 9E 00 say nothing there.
// A stronger band breaks through (bench 2026-12-30, MaxCam 360c): 9 s after a muted K, a laser alert was audible while 99
// still had bit 2 set from the K, and until 16 s after the laser. So a mute covers the band it was made on and weaker
// ones. A stronger band shows unmuted, and bit 2 is not believed again until it has been clear or a new mute comes.
//
// Cobra RAD 700i (toggle = true; bench 2026-12-13 13:30, by ear and in the display log):
//   - 9E 01 SETS muted. A second 9E 01 does not unmute (verified), so a 9E 01 echo = muted, never a toggle.
//   - 9E 00 unmutes (verified, Drive Smarter 16:49 on K, Ka and laser): its echo during an alert = unmuted, whoever
//     sent it.
//   - 80 01 is a press of the front button. Muted: one press unmutes (verified). Unmuted: it mutes. On an X or K alert,
//     the press that comes within PROMPT_MS of a mute opens the Cobra's lock-out prompt instead (it stays muted), and
//     a press within PROMPT_MS of that prompt locks the alert out (verified: press 1 mutes at 307.5 s, press 2 prompts at
//     308.6, press 3 locks out at 309.8 with 84 6F). While locked out a press doesn't change the mute.
//   - every episode starts unmuted; 99 is ignored (it doesn't reliably follow the button).
// Lock-out: only the band byte of an X / K / Ka record (bit 5 clear = locked out, verified on K, all models) decides.
// The Cobra's 84 6F / 86 6F are acks of a lock-out / unlock request, not proof (Drive Smarter 2026-12-13 16:50: 84 6F came
// back twice with no lock-out). A new episode starts clear.
// 3 laser, 2 Ka, 1 everything else, 0 no alert: which band breaks through a mute.
inline int bandRank(uint8_t b) { if (b & 0x40) return 1; const int i = (b & 0x1F) >> 2; return i == 6 ? 3 : i == 4 || i == 5 ? 2 : 1; }
struct MuteTrack {
  static const uint32_t PROMPT_MS = 3000;
  enum Press : uint8_t { PR_NONE = 0, PR_MUTE, PR_UNMUTE, PR_PROMPT, PR_CONFIRM, PR_LOCKED, PR_IDLE };
  bool toggle = false;      // Cobra: 9E 01 sets muted, the front button toggles (muteToggles)
  bool statusBit = false;   // bit 2 of the latest 99
  bool inEpisode = false;   // an alert is showing
  bool muted = false;
  int top = 0;              // the strongest band on show (bandRank)
  int covers = 9;           // the strongest band the mute covers, 9 = not known (muted before we saw an alert)
  bool broke = false;       // a stronger band broke through: bit 2 is stale
  bool locked = false;      // the alert on show is locked out on the detector (band byte bit 5)
  bool xk = false;          // the latest alert table had an X or K alert (the Cobra's lock-out prompt applies)
  uint32_t tMute = 0, tPrompt = 0; bool hasMute = false, hasPrompt = false;
  Press press = PR_NONE;    // what the last 80 01 was taken as (for the log)
  // p: every packet from the detector. nAlerts: the alert count if p carried an alert table (alertsFrom), else -1.
  // now: milliseconds (the Cobra's lock-out prompt timing). Returns true when the mute state changed.
  bool feed(const Packet& p, int nAlerts, uint32_t now = 0) {
    const bool was = muted;
    const bool b01 = p.data.size() == 1 && p.data[0] == 0x01, b00 = p.data.size() == 1 && p.data[0] == 0x00;
    press = PR_NONE;
    const bool bit0 = statusBit;
    if (p.cmd == RS_STATUS && !p.data.empty()) statusBit = (p.data[0] & 0x04) != 0;
    int ev = -1; bool anyXK = false;                  // band byte evidence: -1 none, 0 not locked, 1 locked out
    if (nAlerts > 0) {
      size_t off = 0; const size_t sz = tableRecords(p, off);
      for (size_t i = off; sz && i + sz <= p.data.size(); i += sz) {
        const uint8_t b = p.data[i + 2];
        if (i == off) top = 0;
        if (bandRank(b) > top) top = bandRank(b);
        if (bandIsRadar(b)) ev = (ev == 1 || bandLockedOut(b)) ? 1 : 0;
        if (bandIsXK(b)) anyXK = true;
      }
    }
    if (!toggle) {
      const bool ev01 = (p.cmd == RS_MUTE_BUTTON || p.cmd == RQ_MUTE) && b01;
      if (ev01 || (statusBit && !bit0 && covers == 9)) {   // bit 2 follows a mute we already know by up to 2 s
        covers = inEpisode || nAlerts > 0 ? top : 9; broke = false; }
      else if (!statusBit && !muted) { covers = 9; broke = false; }
      if (nAlerts > 0 && (statusBit || muted) && top > covers) { broke = true; muted = false; }
    }
    if (nAlerts > 0 && !inEpisode) { inEpisode = true; locked = false; hasMute = hasPrompt = false; if (toggle) muted = false; else muted = statusBit && !broke; }
    else if (nAlerts == 0) inEpisode = false;
    if (nAlerts > 0) xk = anyXK;
    if (ev >= 0 && inEpisode) locked = ev == 1;
    if (toggle) {
      if (p.cmd == RQ_MUTE && b01 && inEpisode && !muted) { muted = true; tMute = now; hasMute = true; }
      if (p.cmd == RQ_MUTE && b00 && inEpisode) muted = false;
      if (p.cmd == RS_MUTE_BUTTON && b01) {
        if (!inEpisode) press = PR_IDLE;
        else if (locked) press = PR_LOCKED;
        else if (!muted) { muted = true; tMute = now; hasMute = true; press = PR_MUTE; }
        else if (xk && hasPrompt && now - tPrompt <= PROMPT_MS) { hasPrompt = false; press = PR_CONFIRM; }
        else if (xk && hasMute && now - tMute <= PROMPT_MS) { hasMute = false; hasPrompt = true; tPrompt = now; press = PR_PROMPT; }
        else { muted = false; hasMute = hasPrompt = false; press = PR_UNMUTE; }
      }
      return muted != was;
    }
    if (p.cmd == RS_STATUS && (statusBit || !inEpisode)) muted = statusBit && !broke;   // between alerts: the latest 99 alone
    if ((p.cmd == RS_MUTE_BUTTON || p.cmd == RQ_MUTE) && b01) muted = true;
    return muted != was;
  }
  void reset() { const bool t = toggle; *this = MuteTrack(); toggle = t; }
};
inline const char* pressName(MuteTrack::Press p) {
  switch (p) {
    case MuteTrack::PR_MUTE: return "mute"; case MuteTrack::PR_UNMUTE: return "unmute";
    case MuteTrack::PR_PROMPT: return "lockout prompt, stays muted"; case MuteTrack::PR_CONFIRM: return "lockout confirm, stays muted";
    case MuteTrack::PR_LOCKED: return "on a locked-out alert"; case MuteTrack::PR_IDLE: return "no alert"; default: return "";
  }
}
// A command the detector refused because our login had lapsed. A Redline 360c forgets a third-party login about 5 s after
// it accepts it: the next command gets a new challenge (A1) instead of its reply and is dropped (bench 2026-12-30: 9E 01
// lost 9 of 12 times when sent 5.5 s or more after A3 00, echoed 27 of 28 times before that). Remember the last command and send it again
// once the login is accepted, until its reply comes. Never late: the command is given up LIMIT_MS after the tap, and as
// soon as an alert ends or a new one starts, so a refused mute can't silence the next alert (a Redline has no unmute).
struct Resend {
  static const uint32_t REFUSED_MS = 2000, LIMIT_MS = 3000; static const int MAX_TRIES = 3;
  std::vector<uint8_t> frame; uint32_t tTap = 0, tSent = 0; int left = 0; bool refused = false, hadAlert = false;
  bool open = false;                                  // the detector asked for the login again and has not accepted it yet
  void sent(const std::vector<uint8_t>& f, bool alertOn, uint32_t now) { frame = f; tTap = tSent = now; left = MAX_TRIES; refused = open; hadAlert = alertOn; }
  void clear() { left = 0; refused = false; }
  bool isMute() const { return frame.size() > 3 && frame[2] == RQ_MUTE; }
  // The reply to `frame`: 9E with the same value, or an 8A that holds the setting with the value we wrote.
  bool answers(const Packet& p) const {
    if (frame.size() < 4) return false;
    if (isMute()) return p.cmd == RQ_MUTE && p.data.size() == 1 && p.data[0] == frame[3];
    if (p.cmd != RS_SETTINGS || frame.size() < 5) return false;
    for (size_t i = 0; i + 1 < p.data.size(); i += 2) if (p.data[i] == frame[3] && p.data[i + 1] == frame[4]) return true;
    return false;
  }
  // Every packet from the detector, with its alert count if it carried an alert table (else -1). True = send `frame` again now.
  bool feed(const Packet& p, int nAlerts, uint32_t now) {
    if (p.cmd == RS_LOGIN_REQUEST) open = true;
    const bool accepted = p.cmd == RS_LOGIN_STATUS && p.data.size() == 1 && p.data[0] == 0;
    if (accepted) open = false;
    if (left <= 0) return false;
    if (now - tTap > LIMIT_MS || answers(p)) { clear(); return false; }
    if (isMute() && ((nAlerts >= 0 && (nAlerts > 0) != hadAlert) || p.cmd == RS_MUTE_BUTTON)) { clear(); return false; }   // another alert, or the detector's own button
    if (p.cmd == RS_LOGIN_REQUEST && now - tSent <= REFUSED_MS) refused = true;
    if (!accepted || !refused) return false;
    refused = false; left--; tSent = now; return true;
  }
};
// Whose mute button toggles: a Cobra (model info maker 3, or a Cobra name: nameIsCobra). maker -1 = not known yet.
// The RAD 490i sends maker 0, so its name (or the Cobra service) decides.
inline bool muteToggles(int maker, const std::string& name) { return maker == 3 || nameIsCobra(name); }

// ---------------------------------------------------------------- idle speed box
// The idle screen's speed box. An Escort-family detector sends no speed we read (a Cobra RAD 700i has none), so for one
// the box shows only once a speed has come in on this link; a dropped link forgets it. Other detectors always keep it.
struct SpeedSeen {
  bool seen = false;
  bool update(bool connected, bool hasSpeed) { if (!connected) seen = false; else if (hasSpeed) seen = true; return seen; }
};
inline bool showSpeedBox(bool escort, bool speedSeen) { return !escort || speedSeen; }

// ---------------------------------------------------------------- arrows by model
// Which detectors have direction arrows, from the model reply (95) or the advertised name. Arrow models: the 360 family
// (MAX 360, MAX 360c, MAX 360 MKII, REDLINE 360c, REDLINE Ci 360c, MAXcam 360c). No arrows: MAX 4, MAX, MAX II/3,
// Passport (all), REDLINE EX / non-360 REDLINEs, Beltronics, Cobra RAD 700i and 490i. Anything else is unknown: then only what a
// frame says counts (the A9 direction bits; the 82 form has none), so an unknown model never gets a made-up arrow.
enum Arrows : uint8_t { HAS_ARROWS_UNKNOWN = 0, HAS_ARROWS_YES, HAS_ARROWS_NO };
inline Arrows arrowsForModel(const std::string& model) {
  const std::string l = lowerStr(model);
  if (l.empty()) return HAS_ARROWS_UNKNOWN;
  if (l.find("360") != std::string::npos) return HAS_ARROWS_YES;
  if (nameIsCobra(l)) return HAS_ARROWS_NO;                            // RAD 700i, RAD 490i
  if (l.find("passport") != std::string::npos || l.find("beltronics") != std::string::npos) return HAS_ARROWS_NO;
  if (l.find("max") != std::string::npos || l.find("redline") != std::string::npos) return HAS_ARROWS_NO;   // MAX, MAX 4, MAX II, REDLINE EX
  return HAS_ARROWS_UNKNOWN;
}
// A model without arrows: every alert shows without one (whatever bits a frame carries).
template <class S> inline void applyArrows(S& snap, Arrows ar) {
  if (ar != HAS_ARROWS_NO) return;
  for (auto& a : snap.alerts) a.dir = 'N';
}

inline std::string hexBytes(const std::vector<uint8_t>& v) {
  static const char* H = "0123456789abcdef";
  std::string s; s.reserve(2 * v.size());
  for (uint8_t b : v) { s += H[b >> 4]; s += H[b & 15]; }
  return s;
}
inline std::string hex(const Packet& p) {
  static const char* H = "0123456789abcdef";
  std::string s; s.reserve(6 + 2 * p.data.size());
  s += "f5"; const uint8_t l = (uint8_t)(p.data.size() + 1); s += H[l >> 4]; s += H[l & 15]; s += H[p.cmd >> 4]; s += H[p.cmd & 15];
  for (uint8_t b : p.data) { s += H[b >> 4]; s += H[b & 15]; }
  return s;
}

}  // namespace esc
