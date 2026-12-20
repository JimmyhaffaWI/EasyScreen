"""Regression tests for firmware CI selection."""
import unittest
from select_ci import ALL, select


class SelectionTests(unittest.TestCase):
    def test_pi_only(self):
        self.assertEqual(select(["pi/install.sh", "test/pi/run.sh",
                                 ".github/workflows/pi-storage-validation.yml"]), [])
        self.assertEqual(select([".github/workflows/pi-storage-validation.yml",
                                 "src/core/main.cpp"]), ALL)

    def test_documentation(self):
        docs = ["README.md", "docs/BOARDS.md", "AGENTS.md", "PROJECT_MAP.md", "DEVELOPMENT_STATUS.md"]
        for path in docs:
            self.assertEqual(select([path]), [])
        self.assertEqual(select(docs), [])
        self.assertEqual(select(docs + ["src/core/commands.h"]), ALL)
        self.assertEqual(select(docs + ["src/boards/strata_style.h"]),
                         select(["src/boards/strata_style.h"]))
        self.assertEqual(select(["unknown.md"]), ALL)

    def test_installer_only(self):
        paths = ["tools/tool_template.html", "tools/test_installer_settings.py",
                 "crowpanel/tools/board.json", "tools/test_crowpanel_catalog.py",
                 "tools/select_ci.py", ".github/workflows/installer-settings.yml",
                 ".github/workflows/installer-refresh.yml", "index.html", "dist/EasyScreen-1.05.10.html"]
        self.assertEqual(select(paths), [])
        self.assertEqual(select(paths + ["src/core/commands.h"]), ALL)
        self.assertEqual(select(["dist/EasyScreen-1.05.10.bin"]), ALL)

    def test_uniden_native_regression_only(self):
        self.assertEqual(select(["test/crowpanel_uniden/test_uniden.cpp"]),
                         ["crowpanel_uniden", "crowpanel_uniden_demo"])

    def test_spotter(self):
        self.assertEqual(select(["src/spotter/main.cpp"]), ["spotter_esp32"])

    def test_cyd_shared_with_crowpanel(self):
        self.assertEqual(select(["src/boards/cyd/cyd_ui.h"]),
                         [e for e in ALL if e.startswith(("cyd", "crowpanel"))])

    def test_t4s3(self):
        self.assertEqual(select(["src/boards/t4s3/board.h"]),
                         [e for e in ALL if e.startswith("t4s3")])

    def test_unknown_and_shared(self):
        for path in ("platformio.ini", "src/core/main.cpp", "tools/release_images.py"):
            self.assertEqual(select(["pi/install.sh", path]), ALL)

    def test_strata_cosmetic_only(self):
        self.assertEqual(select(["src/boards/strata_style.h"]),
                         ["t4s3_strata", "t4s3_strata_demo", "cyd_strata", "cyd_strata_demo",
                          "crowpanel_strata", "crowpanel_strata_demo"])

    def test_strata_with_shared_change(self):
        self.assertEqual(select(["src/boards/strata_style.h", "src/core/main.cpp"]), ALL)

    def test_strata_unknown_header(self):
        self.assertEqual(select(["src/boards/strata_new.h"]), ALL)

    def test_nexus_cosmetic_only(self):
        self.assertEqual(select(["src/boards/nexus_style.h"]),
                         ["t4s3_nexus", "t4s3_nexus_demo", "cyd_nexus", "cyd_nexus_demo"])

    def test_nexus_shared_change(self):
        self.assertEqual(select(["src/boards/nexus_style.h", "src/core/main.cpp"]), ALL)

    def test_mixed_cosmetic_themes(self):
        self.assertEqual(select(["src/boards/nexus_style.h", "src/boards/strata_style.h"]),
                         [e for e in ALL if "_nexus" in e or "_strata" in e])

    def test_horizon_cosmetic_only(self):
        self.assertEqual(select(["src/boards/horizon_style.h"]),
                         ["t4s3_horizon", "t4s3_horizon_demo", "cyd_horizon", "cyd_horizon_demo",
                          "crowpanel_horizon", "crowpanel_horizon_demo"])

    def test_horizon_shared_change(self):
        self.assertEqual(select(["src/boards/horizon_style.h", "src/core/main.cpp"]), ALL)

    def test_horizon_mixed_cosmetic(self):
        self.assertEqual(select(["src/boards/horizon_style.h", "src/boards/nexus_style.h"]),
                         [e for e in ALL if "_horizon" in e or "_nexus" in e])

    def test_scope_cosmetic_only(self):
        self.assertEqual(select(["src/boards/scope_style.h"]),
                         ["t4s3_scope", "t4s3_scope_demo", "cyd_scope", "cyd_scope_demo"])

    def test_scope_shared_change(self):
        self.assertEqual(select(["src/boards/scope_style.h", "src/core/main.cpp"]), ALL)

    def test_scope_mixed_cosmetic(self):
        self.assertEqual(select(["src/boards/scope_style.h", "src/boards/horizon_style.h"]),
                         [e for e in ALL if "_scope" in e or "_horizon" in e])

    def test_redline_cosmetic_only(self):
        self.assertEqual(select(["src/boards/redline_style.h"]),
                         ["t4s3_redline", "t4s3_redline_demo", "cyd_redline", "cyd_redline_demo"])

    def test_redline_shared_change(self):
        self.assertEqual(select(["src/boards/redline_style.h", "src/core/main.cpp"]), ALL)

    def test_redline_mixed_cosmetic(self):
        self.assertEqual(select(["src/boards/redline_style.h", "src/boards/scope_style.h"]),
                         [e for e in ALL if "_redline" in e or "_scope" in e])

    def test_valentine_cosmetic_only(self):
        self.assertEqual(select(["src/boards/valentine_style.h"]),
                         ["t4s3_valentine", "t4s3_valentine_demo", "cyd_valentine", "cyd_valentine_demo"])

    def test_valentine_shared_change(self):
        self.assertEqual(select(["src/boards/valentine_style.h", "src/core/main.cpp"]), ALL)

    def test_valentine_mixed_cosmetic(self):
        self.assertEqual(select(["src/boards/valentine_style.h", "src/boards/redline_style.h"]),
                         [e for e in ALL if "_valentine" in e or "_redline" in e])

    def test_classic_cosmetic_only(self):
        self.assertEqual(select(["src/boards/classic_style.h"]),
                         ["t4s3_classic", "t4s3_classic_demo", "cyd_classic", "cyd_classic_demo",
                          "crowpanel_classic", "crowpanel_classic_demo", "crowpanel_uniden", "crowpanel_uniden_demo"])

    def test_classic_shared_change(self):
        self.assertEqual(select(["src/boards/classic_style.h", "src/core/main.cpp"]), ALL)

    def test_classic_mixed_cosmetic(self):
        self.assertEqual(select(["src/boards/classic_style.h", "src/boards/valentine_style.h"]),
                         [e for e in ALL if "_classic" in e or "_valentine" in e or e.startswith("crowpanel_uniden")])

    def test_mixed_families(self):
        self.assertEqual(select(["src/spotter/main.cpp", "src/boards/crowpanel/board.h"]),
                         [e for e in ALL if e == "spotter_esp32" or e.startswith("crowpanel")])


if __name__ == "__main__":
    unittest.main()

