"""Batch 12: run saved encounters through the current combination rule and a proposed one.

Only encounters the Pi saved (radar-triggered or marked by hand) can be replayed, so this can't show what a rule would
do anywhere else. Alerts from one device by itself are replayed as they happened. Nothing here changes live alerts.
"""
from .learning import WINDOW
from .rules import ALERT, CURRENT, combine


def _alert_spans(states, end, rules):
    """[(from, to)] during which the rules would have been alerting."""
    spans = []
    for i, (at, s) in enumerate(states):
        alert = bool(s["direct"])
        if not alert and not s["muted"]:
            alert = combine([(first, kind, appr, None) for first, kind, appr in s["parts"]], rules)[0] >= ALERT
        if alert:
            to = states[i + 1][0] if i + 1 < len(states) else max(at, end + WINDOW)
            spans.append((at, to))
    return spans


def run(encounters, marks, proposed, before, after, percent_from):
    """encounters: [(start, end, [(time, state)] or None)]; marks: [(time, "police"|"not")]."""
    def blank():
        return {"alerted": 0, "right": 0, "wrong": 0, "unknown": 0, "police_missed": 0}
    totals = {"current": blank(), "proposed": blank()}
    out = {"replayed": 0, "not_recorded": 0, "added": 0, "removed": 0, "earlier": 0, "later": 0}

    def covers(mark, spans):
        return any(a <= mark + after and b >= mark - before for a, b in spans)
    for start, end, states in encounters:
        if not states:
            out["not_recorded"] += 1
            continue
        out["replayed"] += 1
        police = [t for t, kind in marks if kind == "police" and covers(t, [(start, end)])]
        first = {}
        for name, rules in (("current", CURRENT), ("proposed", proposed)):
            spans, x = _alert_spans(states, end, rules), totals[name]
            if police and not any(covers(t, spans) for t in police):
                x["police_missed"] += 1
            if not spans:
                continue
            first[name] = spans[0][0]
            x["alerted"] += 1
            kinds = {kind for t, kind in marks if covers(t, spans)}
            x["right" if kinds == {"police"} else "wrong" if kinds == {"not"} else "unknown"] += 1
        if "current" in first and "proposed" in first:
            out["earlier"] += first["proposed"] < first["current"]
            out["later"] += first["proposed"] > first["current"]
        else:
            out["added"] += "proposed" in first
            out["removed"] += "current" in first
    for x in totals.values():
        n = x["right"] + x["wrong"]
        x["percent"] = round(100.0 * x["right"] / n) if n >= percent_from else None
    return dict(out, percent_from=percent_from, **totals)
