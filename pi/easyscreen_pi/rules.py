"""The combination rule, shared by the live hub and by replay so the two can't drift apart."""
from collections import namedtuple

ALERT = 70
STRONG_KINDS = {"gear", "radio", "radarS"}
# window: seconds between the first sightings of parts that belong together. strong_pair / plain_pair: does a
# combination of two kinds (with / without a strong one) alert. approaching_only: combinations alert only while
# something in them is getting stronger.
Rules = namedtuple("Rules", "window strong_pair plain_pair approaching_only")
CURRENT = Rules(60, True, False, False)


def combine(parts, rules=CURRENT):
    """parts: [(first_heard, kind, approaching, item)]. Returns (score, items of the best group); (0, []) for none."""
    parts = sorted(parts, key=lambda p: p[0])
    best, best_group = 0, []
    for i, a in enumerate(parts):
        group = [b for b in parts[i:] if b[0] - a[0] <= rules.window]
        kinds = {b[1] for b in group}
        if len(kinds) >= 3:
            score = 85
        elif len(kinds) == 2 and kinds & STRONG_KINDS:
            score = 75 if rules.strong_pair else 60
        elif len(kinds) == 2:
            score = 75 if rules.plain_pair else 60
        else:
            score = 0
        if score > best:
            best, best_group = score, group
    if best and any(b[2] for b in best_group):
        best = min(95, best + 5)
    elif rules.approaching_only:
        best = min(best, ALERT - 1)
    return best, [b[3] for b in best_group]
