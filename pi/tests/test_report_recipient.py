"""Both report types use the configurable recipient; sharing remains opt-in."""
import tempfile
import unittest
from pathlib import Path

from easyscreen_pi.config import Config


class ReportRecipientTests(unittest.TestCase):
    def test_default_recipient(self):
        self.assertEqual(Config().share_email, "easyscreenpi@outlook.com")

    def test_fresh_install_template(self):
        template = Path(__file__).resolve().parents[1] / "easyscreen-pi.conf"
        self.assertEqual(Config(template).share_email, "easyscreenpi@outlook.com")

    def test_existing_override_and_download_only(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "pi.conf"
            for recipient in ("person@example.com", ""):
                with self.subTest(recipient=recipient):
                    path.write_text("[share]\nemail = " + recipient + "\n")
                    self.assertEqual(Config(path).share_email, recipient)


if __name__ == "__main__":
    unittest.main()
