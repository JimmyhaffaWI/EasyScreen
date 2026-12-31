"""Require paired published images before a newly registered CrowPanel look appears."""
import base64
import json
import struct
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent

class CatalogTest(unittest.TestCase):
    def test_optional_look_is_never_advertised_without_both_images(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tools").mkdir()
            shutil.copy(ROOT / "tools/make_tool.py", root / "tools/make_tool.py")
            (root / "tools/tool_template.html").write_text("const BOARDS = __BOARDS__;\n__BOARD_INFO__")
            (root / "src/core").mkdir(parents=True)
            (root / "src/core/fw_version.h").write_text('#define FW_VERSION "1.5.10"\n')
            for b in ("t4s3", "cyd", "crowpanel", "spotter"):
                p = root / b / "tools"; p.mkdir(parents=True)
                cfg = (json.loads((ROOT / b / "tools/board.json").read_text()) if b == "crowpanel"
                       else {"button": b, "real": f"{b}/real.bin", "demo": f"{b}/demo.bin"})
                (p / "board.json").write_text(json.dumps(cfg))
                (p / "board_info.html").write_text(b)
                for key in ("real", "demo"):
                    file = root / cfg[key]; file.parent.mkdir(parents=True, exist_ok=True); file.write_bytes(b"fixture")
            cfg = json.loads((root / "crowpanel/tools/board.json").read_text())
            for theme in cfg["themes"]:
                for path, caption in theme["shots"]:
                    pic = root / path
                    pic.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(ROOT / path, pic)
            def build():
                return subprocess.run([sys.executable, str(root / "tools/make_tool.py"), str(root / "out.html")],
                                      capture_output=True, text=True)
            def looks():
                raw = (root / "out.html").read_text()
                data = json.loads(re.search(r"const BOARDS = (.*);", raw).group(1))
                return [th["name"] for th in data["crowpanel"].get("themes", [])]
            self.assertEqual(build().returncode, 0)
            self.assertEqual(looks(), [])  # Strata fallback, no choices before publication.
            raw = (root / "out.html").read_text()
            self.assertIn('class="thmset" data-bd="crowpanel" data-th="0"', raw)
            self.assertNotIn('class="thmset" data-bd="crowpanel" data-th="1"', raw)
            for theme in cfg["themes"][1:]:
                real = root / theme["real"]; real.parent.mkdir(parents=True, exist_ok=True); real.write_bytes(b"fixture")
                self.assertNotEqual(build().returncode, 0)  # half-published pair must fail.
                demo = root / theme["demo"]; demo.write_bytes(b"fixture")
            result = build()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(looks(), ["Strata", "Classic", "Uniden", "Horizon"])
            raw = (root / "out.html").read_text()
            galleries = re.findall(r'<div class="thmset" data-bd="crowpanel" data-th="(\d+)" hidden>(.*?)</div></div></div>', raw)
            self.assertEqual([int(index) for index, _ in galleries], [0, 1, 2, 3])
            for theme, (_, gallery) in zip(cfg["themes"], galleries):
                self.assertIn("How it looks", gallery)
                self.assertGreaterEqual(len(theme["shots"]), 4)
                pictures = re.findall(r'<img alt="([^"]+)" src="data:image/png;base64,([^"]+)">', gallery)
                self.assertEqual(len(pictures), len(theme["shots"]))
                for (path, caption), (alt, encoded) in zip(theme["shots"], pictures):
                    self.assertEqual(alt, caption)
                    png = base64.b64decode(encoded, validate=True)
                    self.assertEqual(png, (ROOT / path).read_bytes())
                    self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
                    self.assertEqual(struct.unpack(">II", png[16:24]), (480, 320))

    def test_all_in_one_replaces_look_buttons_only_when_published(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tools").mkdir()
            shutil.copy(ROOT / "tools/make_tool.py", root / "tools/make_tool.py")
            (root / "tools/tool_template.html").write_text("const BOARDS = __BOARDS__;\n__BOARD_INFO__")
            (root / "src/core").mkdir(parents=True)
            (root / "src/core/fw_version.h").write_text('#define FW_VERSION "1.5.10"\n')
            crow = json.loads((ROOT / "crowpanel/tools/board.json").read_text())
            aio = crow["allInOne"]
            for b in ("t4s3", "cyd", "crowpanel", "spotter"):
                p = root / b / "tools"; p.mkdir(parents=True)
                cfg = (dict(crow, themes=[]) if b == "crowpanel"
                       else {"button": b, "real": f"{b}/real.bin", "demo": f"{b}/demo.bin"})
                (p / "board.json").write_text(json.dumps(cfg))
                (p / "board_info.html").write_text(b)
                for key in ("real", "demo"):
                    file = root / cfg[key]; file.parent.mkdir(parents=True, exist_ok=True); file.write_bytes(b"fixture")
            for path, _ in aio["shots"]:
                pic = root / path; pic.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(ROOT / path, pic)
            def build():
                return subprocess.run([sys.executable, str(root / "tools/make_tool.py"), str(root / "out.html")],
                                      capture_output=True, text=True)
            self.assertEqual(build().returncode, 0)
            self.assertNotIn("All eight looks", (root / "out.html").read_text())
            real = root / aio["real"]; real.parent.mkdir(parents=True, exist_ok=True); real.write_bytes(b"fixture")
            self.assertNotEqual(build().returncode, 0)  # half-published pair must fail.
            (root / aio["demo"]).write_bytes(b"fixture")
            self.assertEqual(build().returncode, 0)
            raw = (root / "out.html").read_text()
            self.assertIn("All eight looks, one install", raw)
            self.assertNotIn('class="thb', raw)
            self.assertEqual(raw.count("<figure>"), 16)

if __name__ == "__main__":
    unittest.main()
