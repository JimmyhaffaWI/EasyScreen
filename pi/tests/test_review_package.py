"""Contract vectors shared between the two repositories."""
import copy
import hashlib
import json
import unittest

try:
    from easyscreen_pi import review_package as contract
except ModuleNotFoundError:
    import review_package as contract

SUMMARY = {"stored_snapshots": 5, "valid_snapshots": 4, "receipt_linked_snapshots": 3,
           "metadata_consistent_snapshots": 2}

def encode(obj, *, sign=False):
    obj = copy.deepcopy(obj)
    if sign:
        obj.pop("content_sha256", None)
        obj["content_sha256"] = hashlib.sha256(json.dumps(obj, sort_keys=True,
            separators=(",", ":"), ensure_ascii=True, allow_nan=False).encode()).hexdigest()
    return json.dumps(obj, sort_keys=True, separators=(",", ":")).encode()


class ReviewPackageTests(unittest.TestCase):
    def setUp(self):
        self.raw = contract.build_summary_package(SUMMARY, "0.1.0-dev")
        self.obj = json.loads(self.raw)

    def test_roundtrip_inspection_only_and_deterministic(self):
        report = contract.inspect_package(self.raw)
        self.assertEqual(report["summary"], SUMMARY)
        self.assertTrue(report["integrity_consistent"])
        self.assertFalse(report["authenticated"])
        self.assertFalse(report["install_authorized"])
        self.assertEqual(self.raw, contract.build_summary_package(dict(reversed(list(SUMMARY.items()))), "0.1.0-dev"))

    def test_shared_reference_checksum(self):
        self.assertEqual(self.obj["content_sha256"],
                         "020ac98dccf578bc1f3512764c2b37e3adb396e55e8e3e4309b6e1680e3a0fc4")

    def test_zero_counts(self):
        raw = contract.build_summary_package(dict.fromkeys(SUMMARY, 0), "0.2.0")
        self.assertEqual(len(contract.inspect_package(raw)["report_formats"]), 1)

    def test_producer_version_is_metadata_not_compatibility_gate(self):
        raw = contract.build_summary_package(SUMMARY, "9.2.1")
        self.assertEqual(contract.inspect_package(raw)["producer"]["version"], "9.2.1")

    def test_tamper_manifest_and_payload(self):
        for field, value in [("producer", {"product":"easyscreen-intelligence-manager","version":"0.2.0"}),
                             ("report_formats", list(reversed(self.obj["report_formats"])))]:
            with self.subTest(field=field):
                obj = dict(self.obj, **{field: value})
                with self.assertRaisesRegex(contract.PackageError,"checksum mismatch"):
                    contract.inspect_package(encode(obj))
        obj = copy.deepcopy(self.obj)
        obj["payload"]["data"]["stored_snapshots"] += 1
        with self.assertRaisesRegex(contract.PackageError,"checksum mismatch"):
            contract.inspect_package(encode(obj))

    def test_unknown_versions_and_purpose_even_with_recomputed_digest(self):
        for field,value in [("format",2),("format",True),("purpose","deployment")]:
            with self.subTest(field=field,value=value):
                with self.assertRaises(contract.PackageError):
                    contract.inspect_package(encode(dict(self.obj, **{field:value}),sign=True))
        for kind, version in [("unknown",1),("archive-quality-summary",2),("archive-quality-summary",True)]:
            obj = copy.deepcopy(self.obj)
            obj["payload"].update(kind=kind,format=version)
            with self.assertRaises(contract.PackageError):
                contract.inspect_package(encode(obj,sign=True))
        obj = copy.deepcopy(self.obj)
        obj["report_formats"][0]["format"] = 2
        with self.assertRaisesRegex(contract.PackageError,"Unsupported report format"):
            contract.inspect_package(encode(obj,sign=True))

    def test_strict_counts_no_executable_or_path_fields(self):
        for value in [True,-1,2**63,1.5,2]:
            obj = copy.deepcopy(self.obj)
            obj["payload"]["data"]["stored_snapshots"] = value
            with self.assertRaises(contract.PackageError):
                contract.inspect_package(encode(obj,sign=True))
        for key,value in [("path","../file"),("command","execute"),("profile",{}),("install_authorized",True)]:
            with self.assertRaises(contract.PackageError):
                contract.inspect_package(encode(dict(self.obj,**{key:value}),sign=True))

    def test_duplicate_and_inconsistent_report_format_metadata(self):
        for formats in [self.obj["report_formats"][:1], self.obj["report_formats"]*2,
                        [{"kind":"easyscreen-learned","format":1}]]:
            with self.assertRaises(contract.PackageError):
                contract.inspect_package(encode(dict(self.obj, report_formats=formats),sign=True))

    def test_bounded_input_and_duplicate_keys(self):
        for raw in [b"",b"x"*(contract.MAX_BYTES+1),self.raw.decode(),b"\xff",
                    b'{"format":1,"format":1}',b'{"x":NaN}',b"["*2000+b"]"*2000]:
            with self.assertRaises(contract.PackageError):
                contract.inspect_package(raw)

    def test_invalid_versions_and_digest_recomputed_not_authenticated(self):
        for version in ["", "v0.2.0", "0.2", "0.2.0\n", True]:
            with self.assertRaises(contract.PackageError):
                contract.build_summary_package(SUMMARY,version)
        # A forged but internally consistent package is still not authenticated.
        obj = copy.deepcopy(self.obj)
        obj["payload"]["data"]["stored_snapshots"] += 10
        result = contract.inspect_package(encode(obj,sign=True))
        self.assertFalse(result["authenticated"])
        self.assertFalse(result["install_authorized"])
