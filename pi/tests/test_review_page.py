"""The Pi page's review-package route: inspects, never stores."""
import io
import unittest
from types import SimpleNamespace

from easyscreen_pi import web
from easyscreen_pi.review_package import build_summary_package

GOOD = build_summary_package({"stored_snapshots": 3, "valid_snapshots": 2, "receipt_linked_snapshots": 1,
                              "metadata_consistent_snapshots": 0}, "0.1.0-dev")


def post(body, length=None):
    sent = []
    handler = SimpleNamespace(headers={"Content-Length": str(len(body) if length is None else length)},
                              rfile=io.BytesIO(body), _send=lambda code, data: sent.append((code, data)))
    web.Handler._review_package(handler)
    return sent[0]


class ReviewRouteTests(unittest.TestCase):
    def test_valid_package_is_reported_as_untrusted(self):
        code, data = post(GOOD)
        self.assertEqual((code, data["summary"]["valid_snapshots"]), (200, 2))
        self.assertFalse(data["authenticated"] or data["install_authorized"])

    def test_bad_input_is_refused(self):
        for body, length in ((GOOD.replace(b'"valid_snapshots":2', b'"valid_snapshots":3'), None),
                             (b"not json", None), (b"", None), (GOOD, 70000), (GOOD, "x")):
            self.assertEqual(post(body, length)[0], 400)
