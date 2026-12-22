// v1_protocol.h
// Valentine One Gen2 (built-in Bluetooth) over BLE: the Valentine "ESP" binary protocol.
// Pure C++ (no Arduino dependencies) so it can be unit-tested on a PC. Written from the published protocol facts
// (frame layout, packet ids, bit masks); the results are converted into the r8:: structs the UI already uses.
//
//   Frame:  AA | dest | origin | packet id | length | payload ... | checksum | AB
//           length counts the payload plus the checksum byte; checksum = sum of every byte from AA through the last
//           payload byte, modulo 256. Payload bytes can be AA, so a frame is only accepted once its length, checksum
//           and end byte all agree.
//   Packets we use:
//     0x01 reqVersion      0x02 respVersion (ASCII)
//     0x31 infDisplayData  8 bytes: d0 d1 = bogey counter digits (7-segment), d2 = signal bars, d3 d4 = band/arrow
//                          images, aux0 (bit 0 = soft mute), aux1, aux2
//     0x34 reqMuteOn       0x35 reqMuteOff
//     0x41 reqStartAlertData   0x42 reqStopAlertData
//     0x43 infAlertData    7 bytes: b0 = (row << 4) | count, b1 b2 = frequency in MHz (big endian), b3 = front signal,
//                          b4 = rear signal (0..255), b5 = band / arrow bits, b6 = aux (bit 7 priority, bit 6 junked)
//   Band bits: laser 01, Ka 02, K 04, X 08, Ku 10.  Arrow bits: front 20, side 40, rear 80.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "r8_protocol.h"

namespace v1 {

static const char* const UUID_SERVICE   = "92a0aff4-9e05-11e2-aa59-f23c91aec05e";
static const char* const UUID_NOTIFY_SHORT = "92a0b2ce-9e05-11e2-aa59-f23c91aec05e";   // V1 -> client, up to 20 bytes
static const char* const UUID_NOTIFY_LONG  = "92a0b4e0-9e05-11e2-aa59-f23c91aec05e";   // V1 -> client, long
static const char* const UUID_WRITE_SHORT  = "92a0b6d4-9e05-11e2-aa59-f23c91aec05e";   // client -> V1, up to 20 bytes
static const char* const UUID_WRITE_LONG   = "92a0b8d2-9e05-11e2-aa59-f23c91aec05e";   // client -> V1, long

enum : uint8_t {
  SOF = 0xAA, EOFB = 0xAB,
  DEST_V1_CHECKSUM = 0xDA, ORIG_CLIENT = 0xE4,
  PK_REQ_VERSION = 0x01, PK_RESP_VERSION = 0x02, PK_DISPLAY = 0x31, PK_MUTE_ON = 0x34, PK_MUTE_OFF = 0x35, PK_CHANGE_MODE = 0x36,
  PK_START_ALERTS = 0x41, PK_STOP_ALERTS = 0x42, PK_ALERT = 0x43,
  PK_REQ_BATTERY = 0x62, PK_RESP_BATTERY = 0x63,
  B_LASER = 0x01, B_KA = 0x02, B_K = 0x04, B_X = 0x08, B_KU = 0x10, A_FRONT = 0x20, A_SIDE = 0x40, A_REAR = 0x80,
};

// ---------------------------------------------------------------- discovery
inline std::string lower(const std::string& s) {
  std::string o = s;
  for (size_t i = 0; i < o.size(); i++) o[i] = (char)tolower((unsigned char)o[i]);
  return o;
}
// Advertised names: V1connection, V1C, Valentine..., V1 Gen2, V1G2, "V1 ...", or just "V1".
inline bool nameIsV1(const std::string& n) {
  std::string l = lower(n);
  if (l == "v1") return true;
  if (l.compare(0, 3, "v1 ") == 0) return true;
  return l.find("v1connection") != std::string::npos || l.find("v1c") != std::string::npos ||
         l.find("valentine") != std::string::npos || l.find("v1 gen2") != std::string::npos || l.find("v1g2") != std::string::npos;
}

// ---------------------------------------------------------------- frames
struct Frame {
  uint8_t dest = 0, orig = 0, id = 0;
  std::vector<uint8_t> payload;     // without the checksum
};

inline uint8_t checksum(const uint8_t* b, size_t n) {
  unsigned s = 0;
  for (size_t i = 0; i < n; i++) s += b[i];
  return (uint8_t)(s & 0xFF);
}

inline std::vector<uint8_t> buildFrame(uint8_t id, const std::vector<uint8_t>& payload = std::vector<uint8_t>(),
                                       uint8_t dest = DEST_V1_CHECKSUM, uint8_t orig = ORIG_CLIENT) {
  std::vector<uint8_t> f;
  f.push_back(SOF); f.push_back(dest); f.push_back(orig); f.push_back(id);
  f.push_back((uint8_t)(payload.size() + 1));
  f.insert(f.end(), payload.begin(), payload.end());
  f.push_back(checksum(f.data(), f.size()));
  f.push_back(EOFB);
  return f;
}

// Collects notification fragments and hands out complete, valid frames.
class Decoder {
 public:
  static const size_t MAX_BUF = 512;
  static const unsigned MAX_LEN = 64;      // longest valid payload + checksum
  uint32_t dropped = 0;                    // bytes thrown away while resyncing (diagnostics)

  void reset() { buf_.clear(); }

  // Returns the frames completed by this chunk.
  std::vector<Frame> feed(const uint8_t* d, size_t n) {
    std::vector<Frame> out;
    buf_.insert(buf_.end(), d, d + n);
    if (buf_.size() > MAX_BUF) { size_t x = buf_.size() - MAX_BUF; buf_.erase(buf_.begin(), buf_.begin() + x); dropped += (uint32_t)x; }
    for (;;) {
      size_t s = 0;
      while (s < buf_.size() && buf_[s] != SOF) s++;
      if (s) { buf_.erase(buf_.begin(), buf_.begin() + s); dropped += (uint32_t)s; }
      if (buf_.size() < 5) break;
      unsigned len = buf_[4];
      if (len < 1 || len > MAX_LEN) { buf_.erase(buf_.begin()); dropped++; continue; }
      size_t total = 6 + len;
      if (buf_.size() < total) break;                    // rest of the frame not here yet (payload may contain AA)
      bool good = buf_[total - 1] == EOFB && buf_[total - 2] == checksum(buf_.data(), total - 2);
      if (good) {
        Frame f; f.dest = buf_[1]; f.orig = buf_[2]; f.id = buf_[3];
        f.payload.assign(buf_.begin() + 5, buf_.begin() + 5 + (len - 1));
        out.push_back(f);
        buf_.erase(buf_.begin(), buf_.begin() + total);
      } else {
        buf_.erase(buf_.begin()); dropped++;             // false start: try the next AA
      }
    }
    return out;
  }
 private:
  std::vector<uint8_t> buf_;
};

// ---------------------------------------------------------------- decoded packets
struct Display {
  bool muted = false;                      // soft mute OR the V1's own mute LED (auto/rear/K mutes light only the LED)
  bool softMute = false, muteLed = false;
  uint8_t bandArrow = 0;                   // image 1 | image 2 (for the drive log)
  bool laser = false;
  char laserDir = 'N';
  uint8_t bars = 0;                        // d2 bar mask
  uint8_t mode = 0;                        // aux1 bits 2-3: 1 All Bogeys, 2 Logic, 3 Advanced Logic, 0 unknown
  uint8_t bogey1 = 0, bogey2 = 0;          // bogey counter 7-segment image (bit 0 a .. bit 6 g, bit 7 dp); 2 = blink phase
};
// The V1's sweep mode as its own display spells it out.
inline const char* modeName(uint8_t m) {
  switch (m) { case 1: return "ALL BOGEYS"; case 2: return "LOGIC"; case 3: return "ADV LOGIC"; default: return ""; }
}

struct Row {
  int index = 0, count = 0;
  int band = 0;                            // one of B_*, 0 = unknown
  int mhz = 0;
  int front = 0, rear = 0;                 // 0..8 bars
  char dir = 'N';
  bool priority = false, junked = false;
  int photo = 0;                           // photo radar type (V1 4.1037+): byte 6 bits 0-3, 0 = not photo
};

inline int rawToBars(int raw) {
  if (raw <= 0) return 0;
  if (raw > 255) raw = 255;
  int b = ((raw - 1) * 7) / 254 + 1;
  return b < 1 ? 1 : (b > 8 ? 8 : b);
}
inline char arrowDir(int b) {
  if (b & A_FRONT) return 'F';
  if (b & A_SIDE) return 'S';
  if (b & A_REAR) return 'R';
  return 'N';
}
inline int bandOf(int b) {
  if (b & B_LASER) return B_LASER;
  if (b & B_KA) return B_KA;
  if (b & B_K) return B_K;
  if (b & B_X) return B_X;
  if (b & B_KU) return B_KU;
  return 0;
}

inline bool parseDisplay(const std::vector<uint8_t>& p, Display& d) {
  if (p.size() < 8) return false;
  d = Display();
  // Mute: aux0 bit 0 is the soft mute (button or ESP request). The V1's automatic mutes (rear mute, K muting, low-speed
  // logic) only light the MUTE LED, bit 4 of the band/arrow image, so read both or an auto-muted alert shows unmuted.
  d.softMute = (p[5] & 0x01) != 0;
  d.muteLed = (p[3] & 0x10) != 0;
  d.muted = d.softMute || d.muteLed;
  d.bandArrow = p[3] | p[4];
  d.mode = (p[6] >> 2) & 0x03;
  d.bars = p[2];
  d.bogey1 = p[0]; d.bogey2 = p[1];
  int ba = (p[3] | p[4]) & ~0x10;        // bit 4 here is the MUTE LED, not Ku
  d.laser = (ba & B_LASER) != 0;
  d.laserDir = arrowDir(ba);
  return true;
}

inline bool parseAlertRow(const std::vector<uint8_t>& p, Row& r) {
  if (p.size() < 7) return false;
  r = Row();
  r.index = p[0] >> 4; r.count = p[0] & 0x0F;
  r.mhz = (p[1] << 8) | p[2];
  r.front = rawToBars(p[3]); r.rear = rawToBars(p[4]);
  r.band = bandOf(p[5]); r.dir = arrowDir(p[5]);
  r.priority = (p[6] & 0x80) != 0; r.junked = (p[6] & 0x40) != 0;
  r.photo = p[6] & 0x0F;
  return true;
}

// Photo radar type as the V1 reports it (ESP: 1 MRCT, 2 DriveSafe 3D, 3 DriveSafe 3DHD, 4 Redflex Halo, 5 Redflex NK7,
// 6 Ekin, 7 Gatso RT4). Short names so they fit where the band goes, like the Uniden's own MRCT / RT4.
inline const char* photoName(int t) {
  switch (t) { case 1: return "MRCT"; case 2: return "DS3D"; case 3: return "DS3D HD"; case 4: return "HALO";
               case 5: return "NK7"; case 6: return "EKIN"; case 7: return "RT4"; default: return nullptr; }
}
// Photo types exist from V1 firmware 4.1037 (as JBV1 checks); an unknown version is trusted (the bits are 0 when unused).
inline bool photoAvailable(const std::string& ver) {
  size_t i = ver.find_first_of("0123456789");
  if (i == std::string::npos) return true;
  return atof(ver.c_str() + i) >= 4.1037 - 1e-6;
}

inline std::string parseVersion(const std::vector<uint8_t>& p) {
  std::string s;
  for (size_t i = 0; i < p.size(); i++) if (p[i] >= 0x20 && p[i] <= 0x7E) s.push_back((char)p[i]);
  size_t b = s.find_first_not_of(' '), e = s.find_last_not_of(' ');
  return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
}

// ---------------------------------------------------------------- state: frames in, UI alert snapshot out
// The V1 sends the alert table one row per packet (row 1..count); the table is complete when row == count, and count 0
// means "no alerts". The table is only replaced once complete, so a half-received table never shows partial alerts.
class State {
 public:
  Display disp;
  bool haveDisp = false;
  std::string version;
  float volts = 0;                         // battery voltage (answer to PK_REQ_BATTERY), 0 = not known yet
  uint32_t frames = 0, alertRows = 0, displays = 0;
  std::vector<Row> table;                  // last complete table

  // Returns true when what the UI shows may have changed.
  bool onFrame(const Frame& f) {
    frames++;
    if (f.id == PK_DISPLAY) {
      Display d;
      if (!parseDisplay(f.payload, d)) return false;
      displays++;
      bool ch = !haveDisp || d.muted != disp.muted || d.laser != disp.laser || d.laserDir != disp.laserDir || d.mode != disp.mode ||
                d.bogey1 != disp.bogey1 || d.bogey2 != disp.bogey2;
      disp = d; haveDisp = true;
      return ch;
    }
    if (f.id == PK_ALERT) {
      Row r;
      if (!parseAlertRow(f.payload, r)) return false;
      alertRows++;
      if (r.count == 0) { pending_.clear(); expect_ = 0; bool ch = !table.empty(); table.clear(); return ch; }
      if (r.index < 1 || r.index > r.count) return false;
      if (r.index == 1 || r.count != expect_) { pending_.clear(); expect_ = r.count; }
      if (r.index != (int)pending_.size() + 1) { pending_.clear(); expect_ = 0; return false; }   // a row was missed
      pending_.push_back(r);
      if (r.index == r.count) {
        table = pending_; pending_.clear(); expect_ = 0;
        return true;
      }
      return false;
    }
    if (f.id == PK_RESP_VERSION) { version = parseVersion(f.payload); return false; }
    if (f.id == PK_RESP_BATTERY && f.payload.size() >= 2) {
      float v = f.payload[0] + f.payload[1] / 100.0f;
      bool ch = v != volts; volts = v; return ch;
    }
    return false;
  }

  // The V1 has no alerts at all.
  void clear() { table.clear(); pending_.clear(); expect_ = 0; haveDisp = false; disp = Display(); volts = 0; version.clear(); }

  r8::AlertSnapshot snapshot() const {
    r8::AlertSnapshot s;
    s.ok = true;
    const bool muted = disp.muted;
    bool laserInTable = false;
    // priority row first, then the rest in the V1's order
    for (int pass = 0; pass < 2; pass++)
      for (size_t i = 0; i < table.size(); i++) {
        const Row& r = table[i];
        if (r.junked || r.band == 0 || r.priority != (pass == 0)) continue;
        r8::Alert a;
        a.strength = r.front > r.rear ? r.front : r.rear;
        if (a.strength < 1) a.strength = 1;
        a.dir = r.dir;
        a.muted = muted; a.muteVal = muted ? 2 : 1;
        a.alertId = r.index;
        switch (r.band) {
          case B_LASER: a.band = "LASER"; a.strength = 8; laserInTable = true; break;
          case B_KA: a.band = "KA"; break;
          case B_K: case B_KU: a.band = "K"; break;
          default: a.band = "X"; break;
        }
        if (r.band != B_LASER && r.photo && photoAvailable(version)) {
          // shown where the band goes, frequency below; a type number we have no name for shows as "PHOTO <n>"
          if (const char* pn = photoName(r.photo)) a.band = pn;
          else { char pb[12]; snprintf(pb, sizeof pb, "PHOTO %d", r.photo); a.band = pb; }
        }
        if (r.band != B_LASER && r.mhz > 1000) {
          a.hasFreq = true; a.freqGhz = r.mhz / 1000.0f;
          char b[16]; snprintf(b, sizeof b, "%.4f", a.freqGhz); a.freqStr = b;
        }
        s.alerts.push_back(a);
      }
    if (disp.laser && !laserInTable) {      // laser shows on the V1's display before (or without) an alert row
      r8::Alert a; a.band = "LASER"; a.strength = 8; a.dir = disp.laserDir; a.muted = muted; a.muteVal = muted ? 2 : 1;
      s.alerts.insert(s.alerts.begin(), a);
    }
    return s;
  }
 private:
  std::vector<Row> pending_;
  int expect_ = 0;
};

}  // namespace v1
