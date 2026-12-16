#!/usr/bin/env python3
"""Register real Nexus host-rendered previews and refresh installer metadata."""
import json
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GALLERIES = {
    "cyd": [
        ("idle.png", "Dashboard (host render)", (640, 480)),
        ("connecting.png", "Disconnected demo (host render)", (640, 480)),
        ("alert.png", "Radar alert (synthetic host render)", (640, 480)),
        ("menu.png", "Settings menu (host render)", (640, 480)),
    ],
    "t4s3": [
        ("landscape-idle.png", "Landscape dashboard (host render)", (600, 450)),
        ("landscape-connecting.png", "Disconnected demo (host render)", (600, 450)),
        ("landscape-alert.png", "Radar alert (synthetic host render)", (600, 450)),
        ("landscape-menu.png", "Settings menu (host render)", (600, 450)),
        ("landscape-colors.png", "Color settings (host render)", (600, 450)),
        ("portrait-idle.png", "Portrait dashboard (host render)", (450, 600)),
    ],
}


def register(input_root):
    # Validate all previews and metadata before changing files.
    plans = []
    for board, pictures in GALLERIES.items():
        cfg = ROOT / board / "tools" / "board.json"
        data = json.loads(cfg.read_text(encoding="utf-8"))
        themes = [t for t in data["themes"] if t["name"] == "Nexus"]
        if len(themes) != 1:
            raise ValueError(f"{board}: expected exactly one Nexus theme")
        dest = ROOT / "docs" / "images" / f"{board}-nexus-theme"
        shots = []
        for name, caption, size in pictures:
            src = input_root / board / name
            raw = src.read_bytes()
            if (len(raw) < 128 or raw[:8] != b"\x89PNG\r\n\x1a\n"
                    or raw[12:16] != b"IHDR"
                    or struct.unpack(">II", raw[16:24]) != size):
                raise ValueError(f"Invalid PNG or wrong size: {src} (expected {size})")
            shots.append([(dest / name).relative_to(ROOT).as_posix(), caption])
        themes[0]["shots"] = shots
        plans.append((board, pictures, dest, cfg, data))
    for board, pictures, dest, cfg, data in plans:
        dest.mkdir(parents=True, exist_ok=True)
        for name, _, _ in pictures:
            shutil.copyfile(input_root / board / name, dest / name)
        cfg.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"{board}: registered {len(pictures)} real host-rendered Nexus previews")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: register_nexus_previews.py <directory containing cyd/ and t4s3/>")
    register(Path(sys.argv[1]))
