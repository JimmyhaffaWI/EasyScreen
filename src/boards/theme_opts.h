// theme_opts.h - the flashed look's own settings over USB, so the web installer can offer what the screen's menu does.
// The installer builds its controls from these lines, so it never needs a per-look list of its own.
//   !opts              -> "@OPT <key> <current> <label>|<choice>|...", "@TXT <key> <label>|<text>", "@END opts"
//   !opt <key> <value> -> "@OK" and the list again, or "@ERR bad value"
// A board offers them by printing " opts=1" in cfgExtra() and passing its list and set functions to handle().
#pragma once
namespace opts {
static void pick(const char* key, const char* label, int cur, const char* const* names, int n) {
  Serial.printf("@OPT %s %d %s", key, cur, label);
  for (int i = 0; i < n; i++) { Serial.print('|'); Serial.print(names[i]); }
  Serial.println();
}
static void onOff(const char* key, const char* label, bool on) {
  static const char* const n[] = {"Off", "On"};
  pick(key, label, on ? 1 : 0, n, 2);
}
static void text(const char* key, const char* label, const char* value) { Serial.printf("@TXT %s %s|%s\n", key, label, value); }
// A whole number in 0..n-1 and nothing else.
static bool num(const char* v, int n, int& out) {
  if (!*v || strlen(v) > 3) return false;
  int x = 0;
  for (; *v; v++) { if (*v < '0' || *v > '9') return false; x = x * 10 + (*v - '0'); }
  if (x >= n) return false;
  out = x;
  return true;
}
template <class List, class Set> static bool handle(const char* c, List list, Set set) {
  if (!strcmp(c, "opts")) { list(); Serial.println("@END opts"); return true; }
  if (strncmp(c, "opt ", 4)) return false;
  char key[12] = "";
  const char* p = c + 4;
  const char* sp = strchr(p, ' ');
  const size_t n = sp ? (size_t)(sp - p) : strlen(p);
  if (n < sizeof key) { memcpy(key, p, n); key[n] = 0; }
  if (!key[0] || !set(key, sp ? sp + 1 : "")) { Serial.println("@ERR bad value"); return true; }
  Serial.println("@OK"); list(); Serial.println("@END opts");
  return true;
}
}  // namespace opts
