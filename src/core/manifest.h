// manifest.h - the update manifest a display reads from GitHub (latest.json): a flat JSON object, one set of keys per
// build kind. Plain C++ with no Arduino types, so the host tests can run it (test/host_test.cpp).
//
//   {"build_real": "Dec 11 2026 07:52:31", "file_real": "cyd-update.bin", "size_real": 1830896,
//    "md5_real": "<32 hex>", "sha256_real": "<64 hex, optional>", "build_demo": ..., "file_demo": ..., ...}
//
// The format is the one the first CYD releases shipped (cyd/dist/latest.json); new keys may be added, never renamed,
// because displays already in the field read it. A display ignores keys it does not know.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string>

namespace manifest {

struct Entry {
  std::string build, file, md5, sha256;     // md5 is required; sha256 is checked too when the manifest has it
  uint32_t size = 0;                        // bytes of the app image
};

// The value of "key" in a flat JSON object: a quoted string or a bare number ("" if missing).
inline std::string jget(const std::string& j, const std::string& key) {
  const std::string k = "\"" + key + "\"";
  size_t i = j.find(k);
  if (i == std::string::npos) return "";
  i = j.find(':', i + k.size());
  if (i == std::string::npos) return "";
  i++;
  while (i < j.size() && (j[i] == ' ' || j[i] == '\n' || j[i] == '\r' || j[i] == '\t')) i++;
  if (i >= j.size()) return "";
  if (j[i] == '"') { size_t e = j.find('"', i + 1); return e == std::string::npos ? std::string() : j.substr(i + 1, e - i - 1); }
  size_t e = i;
  while (e < j.size() && j[e] != ',' && j[e] != '}' && j[e] != '\n') e++;
  std::string v = j.substr(i, e - i);
  while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '\t')) v.pop_back();
  return v;
}

inline bool isHex(const std::string& s, size_t n) {
  if (s.size() != n) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  return true;
}

// Reads the entry for this build kind. maxSize = the room in the app slot. False (with err) if the entry is unusable.
inline bool parse(const std::string& json, bool demo, uint32_t maxSize, Entry& out, std::string& err) {
  const std::string sfx = demo ? "_demo" : "_real";
  out.build = jget(json, "build" + sfx);
  out.file = jget(json, "file" + sfx);
  out.md5 = jget(json, "md5" + sfx);
  out.sha256 = jget(json, "sha256" + sfx);
  out.size = (uint32_t)strtoul(jget(json, "size" + sfx).c_str(), nullptr, 10);
  const bool nameOk = !out.file.empty() && out.file.find('/') == std::string::npos && out.file.find("..") == std::string::npos;   // a file next to the manifest only
  if (out.build.empty() || !nameOk || !isHex(out.md5, 32) || out.size < 100000 || out.size > maxSize ||
      (!out.sha256.empty() && !isHex(out.sha256, 64))) {
    err = "the update list is not valid";
    return false;
  }
  return true;
}

}  // namespace manifest
