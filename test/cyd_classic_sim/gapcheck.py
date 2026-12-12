# gapcheck.py <dir> <name>...: reads <name>.layers written by sim.cpp (per pixel: class, and which text string wrote it) and
# measures, on the rendered pixels, the clear gap in pixels between every text and every shape (arrows, bars, scan segments,
# lines, needle, frames, circles, button outlines), and between two different texts. Exit 1 if any gap is below MIN_GAP
# (a text that touches or overlaps a shape or another text). A text on its own button body or inside a frame is fine as long
# as it keeps MIN_GAP to the outline. Gap = Chebyshev distance in panel pixels minus 1 (0 = touching), measured left-right
# and up-down (row and column gaps).
import sys, os
MIN_GAP = 3
W, H = 320, 240
def load(path):
    d = open(path, 'rb').read()
    cls = d[:W * H]
    tid = [d[W * H + 2 * i] | (d[W * H + 2 * i + 1] << 8) for i in range(W * H)]
    return cls, tid
def check(path, name):
    cls, tid = load(path)
    R = 12
    tx = [(i % W, i // W) for i in range(W * H) if cls[i] == 1]
    worst = {}                                             # (kind) -> (gap, where)
    best_text_shape = (99, None); best_text_text = (99, None)
    for (x, y) in tx:
        t = tid[y * W + x]
        for yy in range(max(0, y - R), min(H, y + R + 1)):
            for xx in range(max(0, x - R), min(W, x + R + 1)):
                j = yy * W + xx; c = cls[j]
                if c == 2 or c == 3:
                    g = max(abs(xx - x), abs(yy - y)) - 1
                    if g < best_text_shape[0]: best_text_shape = (g, ((x, y), (xx, yy)))
                elif c == 1 and tid[j] != t:
                    g = max(abs(xx - x), abs(yy - y)) - 1
                    if g < best_text_text[0]: best_text_text = (g, ((x, y), (xx, yy)))
    ok = best_text_shape[0] >= MIN_GAP and best_text_text[0] >= MIN_GAP
    def f(b): return ('>%d' % R if b[0] > R else '%d px' % b[0]) + ('' if b[1] is None or b[0] >= MIN_GAP else ' at %s vs %s' % b[1])
    print('%-16s text-to-shape gap %-8s text-to-text gap %-8s %s' % (name, f(best_text_shape), f(best_text_text), 'ok' if ok else 'FAIL'))
    return ok
d = sys.argv[1]; allok = True
for n in sys.argv[2:]:
    allok &= check(os.path.join(d, n + '.layers'), n)
sys.exit(0 if allok else 1)
