# Converts every PPM in a directory to a PNG at the same size (pure Python, no packages).
import sys, os, zlib, struct
d = sys.argv[1]
def png(path, w, h, rows):
    raw = b''.join(b'\x00' + r for r in rows)
    def chunk(t, data): c = struct.pack('>I', len(data)) + t + data; return c + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
for n in sorted(os.listdir(d)):
    if not n.endswith('.ppm'): continue
    data = open(os.path.join(d, n), 'rb').read()
    parts = data.split(b'\n', 3); w, h = map(int, parts[1].split()); px = parts[3]
    png(os.path.join(d, n[:-4] + '.png'), w, h, [px[y * w * 3:(y + 1) * w * 3] for y in range(h)])
