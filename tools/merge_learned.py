#!/usr/bin/env python3
"""Builds the community police-gear list (pi/community/learned.json) from "Share what it learned" files that Pi box
owners emailed you. Run it at home; nothing here talks to the internet.

    python3 tools/merge_learned.py INBOX [--out pi/community/learned.json] [--min-boxes 3] [--report report.csv]

INBOX is a folder holding what came in, in any of these forms (mixed is fine):
  - the .json files themselves (attachments you saved)
  - whole emails saved as .eml (Mail: File > Save As, or drag the message to a folder); the file is read from the
    attachment, or from the text when it was small enough to go in the email itself
  - .txt files with the text of an email pasted in

What goes into the list: a pattern (maker, Bluetooth company + name pattern, Wi-Fi name pattern, service UUIDs...) that
at least --min-boxes different boxes called police gear (approved on their Learn tab, or 2+ police marks and no "not
police"), and that few boxes called not police (at most a third as many). One box counts once (its newest file), so
no single owner can put something on everyone's list. Single devices (addresses) are never in the files, and never
taken if one turns up.

Then check pi/community/learned.json (git diff), commit and push it yourself. Every Pi gets it with its next
"Radio channels" update (Update tab), and owners can still ignore any entry on their own Learn tab.

--report writes a CSV of how right each rule and combination has been across all boxes (for tuning the rules)."""
import argparse, csv, email, email.policy, json, os, re, sys, time

KIND = "easyscreen-learned"


def _json_objects(text):
    """Every {...} in a text that parses as a shared file (the email's own text may wrap or quote it)."""
    text = text.replace("\r\n", "\n")
    out, i = [], 0
    while True:
        i = text.find("{", i)
        if i < 0:
            return out
        depth, j, ins, esc = 0, i, False, False
        while j < len(text):
            c = text[j]
            if ins:
                esc = (c == "\\" and not esc)
                if c == '"' and not esc:
                    ins = False
            elif c == '"':
                ins = True
            elif c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        try:
            d = json.loads(text[i:j + 1])
            if isinstance(d, dict) and d.get("kind") == KIND:
                out.append(d)
                i = j + 1
                continue
        except ValueError:
            pass
        i += 1


def read_inbox(folder):
    found = []
    for root, _dirs, files in os.walk(folder):
        for n in sorted(files):
            p = os.path.join(root, n)
            try:
                raw = open(p, "rb").read()
            except OSError:
                continue
            if n.lower().endswith(".eml"):
                msg = email.message_from_bytes(raw, policy=email.policy.default)
                for part in msg.walk():
                    if part.is_multipart():
                        continue
                    try:
                        body = part.get_content()
                    except Exception:
                        continue
                    if isinstance(body, bytes):
                        body = body.decode("utf-8", "replace")
                    found += [(p, d) for d in _json_objects(body)]
            else:
                found += [(p, d) for d in _json_objects(raw.decode("utf-8", "replace"))]
    return found


def newest_per_box(files):
    best = {}
    for path, d in files:
        box = str(d.get("box") or path)
        if box not in best or str(d.get("month", "")) >= str(best[box][1].get("month", "")):
            best[box] = (path, d)
    return best


def merge(files, min_boxes=3):
    boxes = newest_per_box(files)
    keys = {}
    for box, (_path, d) in boxes.items():
        for r in d.get("patterns") or []:
            if not isinstance(r, dict):
                continue
            k = r.get("key")
            if not isinstance(k, str) or not k or k.startswith("id:") or len(k) > 120:
                continue
            try:
                pos, neg = int(r.get("pos") or 0), int(r.get("neg") or 0)
            except (TypeError, ValueError):
                continue
            st = r.get("status")
            e = keys.setdefault(k, {"key": k, "desc": str(r.get("desc") or k)[:80], "boxes": 0, "against": 0, "pos": 0, "neg": 0})
            e["pos"] += max(0, pos); e["neg"] += max(0, neg)
            if st == "rule" or (pos >= 2 and neg == 0):
                e["boxes"] += 1
            elif st == "ignore" or neg > pos:
                e["against"] += 1
    rules = [e for e in keys.values() if e["boxes"] >= min_boxes and e["against"] * 3 <= e["boxes"]]
    rules.sort(key=lambda e: (-e["boxes"], e["key"]))
    return {"format": 1, "made": time.strftime("%Y-%m-%d"), "boxes": len(boxes), "min_boxes": min_boxes, "rules": rules}, boxes


def report(boxes, path):
    rows = {}
    for _box, (_p, d) in boxes.items():
        acc = d.get("accuracy") or {}
        for kind in ("rules", "versions"):
            for r in acc.get(kind) or []:
                if not isinstance(r, dict):
                    continue
                e = rows.setdefault((kind[:-1], str(r.get("name"))), {"boxes": 0, "alerts": 0, "hints": 0, "police": 0, "not": 0, "unmarked": 0})
                e["boxes"] += 1
                for f in ("alerts", "hints", "police", "not", "unmarked"):
                    try:
                        e[f] += int(r.get(f) or 0)
                    except (TypeError, ValueError):
                        pass
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["what", "name", "boxes", "alerts", "hints", "police", "not police", "unmarked", "right %"])
        for (what, name), e in sorted(rows.items(), key=lambda x: (x[0][0], -(x[1]["police"] + x[1]["not"]))):
            n = e["police"] + e["not"]
            name = "'" + name if name[:1] in ("=", "+", "-", "@") else name
            w.writerow([what, name, e["boxes"], e["alerts"], e["hints"], e["police"], e["not"], e["unmarked"],
                        round(100 * e["police"] / n) if n else ""])
    return len(rows)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("inbox")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pi", "community", "learned.json"))
    ap.add_argument("--min-boxes", type=int, default=3)
    ap.add_argument("--report")
    a = ap.parse_args(argv)
    files = read_inbox(a.inbox)
    if not files:
        print("No shared files found in %s" % a.inbox)
        return 1
    out, boxes = merge(files, a.min_boxes)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "w") as f:
        json.dump(out, f, indent=1, sort_keys=True)
        f.write("\n")
    print("%d file(s) from %d box(es): %d pattern(s) on the list -> %s" % (len(files), len(boxes), len(out["rules"]), a.out))
    for e in out["rules"]:
        print("  %-48s %d boxes (%d against)  +%d / -%d" % (e["desc"][:48], e["boxes"], e["against"], e["pos"], e["neg"]))
    if a.report:
        print("%d row(s) of accuracy -> %s" % (report(boxes, a.report), a.report))
    return 0


if __name__ == "__main__":
    sys.exit(main())
