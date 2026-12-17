"""Summarize privacy-filtered automatic learning reports for HUMAN review only.

Use one latest cumulative report per contributor. Exact duplicate files are
ignored; overlapping reports cannot be linked without an identifier, by design.
Never writes to the community rules or promotes a radar association to police.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pi"))
from easyscreen_pi.learning import shareable

COUNTS = ("encounters","ka","laser","k125","k150","background_windows","manual_positive","manual_negative")


def summarize(reports):
    seen = set()
    out = collections.defaultdict(collections.Counter)
    for report in reports:
        if not isinstance(report,dict) or report.get("kind")!="easyscreen-radar-learning" or report.get("format")!=1:
            raise ValueError("Not a format-1 automatic learning report")
        digest = hashlib.sha256(json.dumps(report,sort_keys=True,separators=(",",":")).encode()).hexdigest()
        if digest in seen:
            continue
        seen.add(digest)
        patterns = report.get("patterns")
        if not isinstance(patterns,list) or len(patterns)>1000:
            raise ValueError("Invalid automatic learning patterns")
        keys = set()
        for row in patterns:
            if not isinstance(row,dict):
                continue
            source, key = row.get("source"), row.get("signature")
            if source not in ("b","w","r") or not isinstance(key,str) or not shareable(key) or (source,key) in keys:
                continue
            nums = {k:row.get(k) for k in COUNTS}
            if any(type(n) is not int or not 0<=n<=100000000 for n in nums.values()) or nums["encounters"]<2:
                continue
            if any(nums[k]>nums["encounters"] for k in ("ka","laser","k125","k150")):
                continue
            keys.add((source,key))
            out[source,key].update(nums)
            out[source,key]["reports"]+=1
    rows = [{"source":source,"signature":key,**counts} for (source,key),counts in out.items()]
    rows.sort(key=lambda r:(-r["reports"],-r["encounters"],r["signature"]))
    return {"kind":"easyscreen-radar-learning-summary","format":1,"distinct_reports":len(seen),
            "note":"Unconfirmed encounter associations; use one latest cumulative report per contributor. No live rules created.",
            "patterns":rows}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reports",nargs="+",type=Path)
    args=parser.parse_args()
    data=[]
    for path in args.reports:
        if path.stat().st_size>2_000_000:
            parser.error("Report too large: "+path.name)
        data.append(json.loads(path.read_text(encoding="utf-8")))
    print(json.dumps(summarize(data),indent=2))


if __name__=="__main__":
    main()
