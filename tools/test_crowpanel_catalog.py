"""Require both published CrowPanel all-in-one images before the page advertises them."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent

class CatalogTest(unittest.TestCase):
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
                cfg = (dict(crow, real="crowpanel/old.bin", demo="crowpanel/old_demo.bin") if b == "crowpanel"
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
            self.assertNotIn("All nine looks", (root / "out.html").read_text())
            real = root / aio["real"]; real.parent.mkdir(parents=True, exist_ok=True); real.write_bytes(b"fixture")
            self.assertNotEqual(build().returncode, 0)  # half-published pair must fail.
            (root / aio["demo"]).write_bytes(b"fixture")
            self.assertEqual(build().returncode, 0)
            raw = (root / "out.html").read_text()
            self.assertIn("All nine looks, one install", raw)
            self.assertNotIn('class="thb', raw)
            self.assertEqual(raw.count("<figure>"), 18)

if __name__ == "__main__":
    unittest.main()
