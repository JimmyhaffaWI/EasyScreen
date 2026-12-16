#!/usr/bin/env python3
"""Keep only the listed car brands in src/boards/cyd/brands.h (saves flash; works on the compressed brands.h of tools/make_brands.py). Usage: python tools/trim_brands.py src/boards/cyd/brands.h
Edit KEEP to change the list. The full 70-logo version is in the git history (commit before 'trim car brands')."""
import re, sys
KEEP = ["Acura","Audi","BMW","Buick","Cadillac","Chevrolet","Chrysler","Ferrari","Ford","Honda","Hyundai","Infiniti",
        "Jaguar","Jeep","Kia","Lamborghini","Land Rover","Lexus","Lincoln","Mazda","Mercedes-Benz","Mitsubishi","Nissan",
        "Porsche","Ram","Subaru","Tesla","Toyota","Volkswagen","Volvo"]
p = sys.argv[1]; s = open(p).read()
ents = re.findall(r'  \{"([^"]+)", (\d+), (\d+), BRAND_(\d+), sizeof BRAND_\d+\},\n', s)
have = {n: (w, h, i) for n, w, h, i in ents}
missing = [k for k in KEEP if k not in have]
if missing: print("not in the file:", missing)
keep = [k for k in sorted(KEEP) if k in have]
arrays = dict((m.group(1), m.group(0)) for m in re.finditer(r'static const uint8_t BRAND_(\d+)\[\d+\] = \{.*?\n\};\n', s, re.S))
out = s[:s.index("static const uint8_t BRAND_")]
for new, k in enumerate(keep):
    a = arrays[have[k][2]]
    out += re.sub(r'BRAND_\d+\[', f'BRAND_{new}[', a, count=1)
out += "struct BrandImg { const char* name; uint8_t w, h; const uint8_t* z; uint16_t zlen; };   // w x h RGB565 once unpacked\nstatic const BrandImg BRANDS[] = {\n"
for new, k in enumerate(keep): out += f'  {{"{k}", {have[k][0]}, {have[k][1]}, BRAND_{new}, sizeof BRAND_{new}}},\n'
out += "};\n#define BRAND_COUNT %d\n" % len(keep)
open(p, "w").write(out); print(len(keep), "brands kept")
