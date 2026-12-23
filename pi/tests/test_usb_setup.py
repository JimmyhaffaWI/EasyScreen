"""Browser storage setup. Real enrollment files in a temp root; no device is touched."""
import contextlib
import http.client
import io
import json
import os
import ssl
import tempfile
import threading
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

from easyscreen_pi import secure_enrollment as enroll
from easyscreen_pi import setup_worker, tls, usb_setup, web
from easyscreen_pi import migration_worker as worker
from easyscreen_pi.migration_identity import MigrationError, TargetIdentity
from easyscreen_pi.persist import Persist

TARGET = TargetIdentity("/dev/sda", "8:0", "/dev/sda1", "8:1", "new-serial", "", 7,
                        "abcd1234-01", "AAAA-BBBB", "exfat", 64 * 10 ** 9)
OLD = enroll.Enrollment("active", "old12345-01", "old-serial", "",
                        "11111111-1111-4111-8111-111111111111",
                        "22222222-2222-4222-8222-222222222222", bytes(range(64)))
GOOD = "correct horse battery staple 9"


class SwitchTests(unittest.TestCase):
    """The key swap must never leave the Pi without a record once it had one."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        (root / "etc").mkdir(mode=0o755)
        os.chmod(root / "etc", 0o755)
        info = root.stat()
        identity = (str(root), f"{os.major(info.st_dev)}:{os.minor(info.st_dev)}", "ext4")
        real_fstat = os.fstat

        def owned_by_root(fd):
            # The key files must be root's; CI runs these tests as an ordinary user.
            seen = real_fstat(fd)
            fields = {n: getattr(seen, n) for n in dir(seen) if n.startswith("st_")}
            fields["st_uid"] = 0
            return SimpleNamespace(**fields)

        for p in (patch.object(enroll.EnrollmentStore, "_durable_root", return_value=identity),
                  patch.object(enroll.os, "fstat", owned_by_root),
                  patch.object(enroll, "require_service_stopped")):
            p.start()
            self.addCleanup(p.stop)
        self.store = enroll.EnrollmentStore(Persist(active=False))
        self.directory = root / "etc" / enroll.DIRECTORY

    def seed_old(self):
        self.directory.mkdir(mode=0o700)
        path = self.directory / enroll.RECORD
        path.write_text(json.dumps(enroll._record(OLD)))
        path.chmod(0o600)

    def test_first_drive_activates(self):
        new = self.store.begin_new(TARGET)
        self.assertTrue(self.store.quick_pending())
        self.assertEqual(self.store.activate_new(new).state, "active")
        self.assertFalse(self.store.quick_pending())

    def test_cancel_restores_previous_drive(self):
        self.seed_old()
        self.store.begin_new(TARGET)
        self.assertEqual(self.store.load().state, "pending")
        self.store.cancel_quick()
        self.assertEqual(self.store.load(), OLD)

    def test_cancel_first_drive_removes_pending_key(self):
        self.store.begin_new(TARGET)
        self.store.cancel_quick()
        self.assertIsNone(self.store.load())

    def test_power_cut_at_every_write_keeps_a_record(self):
        self.seed_old()
        real = enroll.EnrollmentStore._replace_private
        for failing in (1, 2, 3):
            count = []
            def flaky(store, name, data):
                count.append(1)
                if len(count) == failing:
                    raise OSError("power cut")
                real(store, name, data)
            with patch.object(enroll.EnrollmentStore, "_replace_private", flaky):
                with self.assertRaises(OSError):
                    self.store.begin_new(TARGET)
            self.assertEqual(self.store.load(), OLD)

    def test_first_drive_power_cut_can_be_cancelled(self):
        real = enroll.EnrollmentStore._replace_private
        def flaky(store, name, data):
            if name == enroll.RECORD:
                raise OSError("power cut")
            real(store, name, data)
        with patch.object(enroll.EnrollmentStore, "_replace_private", flaky), self.assertRaises(OSError):
            self.store.begin_new(TARGET)
        self.assertTrue(self.store.quick_pending())
        self.store.cancel_quick()
        self.assertIsNone(enroll.EnrollmentStore(Persist(active=False)).load())

    def test_finished_drive_cannot_be_cancelled(self):
        self.store.activate_new(self.store.begin_new(TARGET))
        with self.assertRaises(enroll.SecureStorageError):
            self.store.cancel_quick()

    def test_pending_migration_is_not_cancellable(self):
        self.seed_old()
        pending = dict(enroll._record(OLD), state="pending")
        (self.directory / enroll.RECORD).write_text(json.dumps(pending))
        with self.assertRaises(enroll.SecureStorageError):
            self.store.cancel_quick()
        with self.assertRaises(enroll.SecureStorageError):
            self.store.begin_new(TARGET)


def disk(filesystem="exfat", system=False, parts=1, number=0):
    return {"system_disk": system, "major_minor": f"8:{number}", "path": "/dev/sda", "model": "Stick",
            "serial": "s", "wwn": "",
            "partitions": [{"major_minor": f"8:{number + i + 1}", "partuuid": "abcd1234-01", "uuid": "u",
                            "filesystem": {"type": filesystem}} for i in range(parts)]}


class CandidateTests(unittest.TestCase):
    def refused(self, inventory, text, originals=()):
        with patch.object(usb_setup, "_protected_originals", return_value=list(originals)), \
             patch.object(usb_setup, "holds_backups", return_value=False), \
             patch.object(usb_setup, "identify_target", return_value=TARGET):
            with self.assertRaisesRegex(MigrationError, text):
                usb_setup.candidate(inventory)

    def test_refusals(self):
        self.refused([], "Plug in the USB")
        self.refused([disk(system=True)], "Plug in the USB")
        self.refused([disk(system=None)], "system disk")
        self.refused([disk(), disk(number=16)], "exactly one")
        self.refused([disk("crypto_luks")], "already encrypted")
        self.refused([disk(parts=2)], "single")
        self.refused([disk("ntfs")], "single")

    def test_retained_original_is_never_offered(self):
        with patch("easyscreen_pi.replacement._ids_match", return_value=True):
            self.refused([disk()], "original", originals=[{}])

    def test_status_says_when_the_drive_holds_current_data(self):
        part = disk()["partitions"][0]
        store = Mock()
        store.quick_pending.return_value, store.load.return_value = False, None
        for target, expected in ((usb_setup.MOUNT, True), ("/mnt/elsewhere", False)):
            with patch.object(usb_setup, "EnrollmentStore", return_value=store), \
                 patch.object(usb_setup, "candidate", return_value=(TARGET, disk(), part)), \
                 patch.object(usb_setup, "_local_mounts",
                              return_value=[{"device": part["major_minor"], "target": target}]):
                drive = usb_setup.status()["drive"]
                self.assertEqual(drive["filesystem"], "exfat")
                self.assertIs(drive["current_data"], expected)

    def test_request_needs_every_confirmation(self):
        good = {"typed": usb_setup.phrase(TARGET), "no_data_needed": True, "recovery": GOOD, "repeat": GOOD}
        store = Mock()
        store.load.return_value = OLD
        with patch.object(usb_setup, "candidate", return_value=(TARGET, {}, {})), \
             patch.object(usb_setup, "EnrollmentStore", return_value=store):
            for change in ({"typed": "ERASE"}, {"no_data_needed": False}, {"repeat": GOOD + "x"}, {}):
                with self.assertRaises(MigrationError):
                    usb_setup.check_request({**good, **change})
            self.assertEqual(usb_setup.check_request({**good, "replace_enrolled": True}), TARGET)


class InitializeTests(unittest.TestCase):
    def run_setup(self, fail=None, thorough=False):
        calls, stages = [], []
        store = Mock()
        pending = enroll.Enrollment(**{**OLD.__dict__, "state": "pending"})
        store.begin_new.return_value = pending

        def step(name, result=None):
            def inner(*a, **k):
                calls.append(name)
                if name == fail:
                    raise MigrationError("boom")
                return result
            return inner

        session = SimpleNamespace(device="0:0")
        patches = [patch.object(usb_setup, "EnrollmentStore", return_value=store),
                   patch.object(usb_setup.os, "stat", return_value=SimpleNamespace(st_mode=0o100644, st_dev=0)),
                   patch("easyscreen_pi.migration_plan.check_conversion_dependencies",
                         return_value={"cryptsetup": "c", "mkfs_ext4": "m", "e2fsck": "e"}),
                   patch("easyscreen_pi.replacement.verify_health"),
                   patch("easyscreen_pi.secure_storage.install_pending_automatic_key", step("autokey"))]
        for module, name, value in (
                (usb_setup, "check_request", Mock(return_value=TARGET)),
                (usb_setup, "revalidate_target", Mock(return_value=TARGET)),
                (usb_setup, "_dev_id", Mock(return_value="0:0")),
                (usb_setup, "unmount_data", Mock()), (usb_setup, "_create_database", Mock()),
                (worker, "require_service_stopped", Mock()), (worker, "_settle", Mock()),
                (worker, "_offline_lock", Mock(return_value=contextlib.nullcontext())),
                (worker, "_partition_handle", Mock(return_value=contextlib.nullcontext(3))),
                (worker, "_overwrite", step("overwrite")), (worker, "_format_luks", step("luks")),
                (worker, "_open_for_filesystem", step("ext4", session)),
                (worker, "_mount_pending", step("mount")), (worker, "_close_pending", step("close")),
                (worker, "_reopen", step("reopen", session))):
            patches.append(patch.object(module, name, value))
        for active in patches:
            active.start()
        error = None
        try:
            usb_setup.quick_initialize({"recovery": GOOD, "repeat": GOOD, "thorough": thorough}, stages.append)
        except MigrationError as exc:
            error = exc
        finally:
            for active in reversed(patches):
                active.stop()
        return calls, stages, store, error

    def test_both_keys_reopen_before_activation(self):
        calls, _, store, error = self.run_setup()
        self.assertIsNone(error)
        self.assertEqual(calls.count("reopen"), 2)
        self.assertNotIn("overwrite", calls)
        store.activate_new.assert_called_once()

    def test_thorough_overwrites_before_encrypting(self):
        calls = self.run_setup(thorough=True)[0]
        self.assertLess(calls.index("overwrite"), calls.index("luks"))

    def test_any_failure_leaves_drive_unactivated(self):
        for step in ("luks", "autokey", "ext4", "mount", "reopen"):
            _, _, store, error = self.run_setup(fail=step)
            self.assertIsNotNone(error, step)
            store.activate_new.assert_not_called()


class JobTests(unittest.TestCase):
    def run_job(self, work, stop_fails=False):
        calls, stages = [], []
        def run(cmd, **k):
            calls.append(cmd[1])
            if stop_fails and cmd[1] == "stop":
                raise OSError("no")
        code = setup_worker.job({"action": "new"}, "x", run=run, status=lambda s, e="": stages.append((s, e)),
                                pages=lambda c: contextlib.nullcontext(), work=work, pause=lambda s: None)
        return code, calls, stages

    def test_service_restarts_after_success_and_failure(self):
        def fail(request, stage):
            raise ValueError("secret-bearing detail")
        for work, last in ((lambda r, s: None, "done"), (fail, "failed")):
            _, calls, stages = self.run_job(work)
            self.assertEqual(calls, ["stop", "start"])
            self.assertEqual(stages[-1][0], last)
            self.assertNotIn("secret", stages[-1][1])

    def test_nothing_runs_if_service_will_not_stop(self):
        work = Mock()
        code, calls, _ = self.run_job(work, stop_fails=True)
        work.assert_not_called()
        self.assertEqual((code, calls), (1, ["stop", "start"]))

    def test_passphrases_go_through_stdin_only(self):
        process, seen = Mock(), {}
        def popen(args, **k):
            seen["args"] = args
            return process
        with patch.object(setup_worker, "write_status"):
            setup_worker.launch({"action": "new", "recovery": GOOD}, "/etc/c",
                                run=Mock(return_value=SimpleNamespace(returncode=3)), popen=popen)
        self.assertNotIn(GOOD, " ".join(seen["args"]))
        self.assertIn(GOOD.encode(), process.stdin.write.call_args[0][0])

    def test_second_job_refused(self):
        with self.assertRaises(MigrationError):
            setup_worker.launch({"action": "new"}, "c", run=Mock(return_value=SimpleNamespace(returncode=0)),
                                popen=Mock())


class SecureChannelTests(unittest.TestCase):
    """Real sockets: HTTPS may carry passphrases, plain LAN HTTP may not."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        pem = os.path.join(temp.name, "pem")
        real = tempfile.TemporaryDirectory
        persist = SimpleNamespace(write=lambda p, d, m: Path(p).write_bytes(d))
        with patch.object(tls.tempfile, "TemporaryDirectory", lambda **k: real()):
            context = tls.context(persist, pem)
        self.assertEqual(len(tls.fingerprint(pem)), 95)
        self.app = SimpleNamespace(sessions={}, cfg=SimpleNamespace(web_password=web.hash_password("secret1", 1000)),
                                   usb_setup_action=Mock(return_value={"started": True}),
                                   usb_setup_status=Mock(return_value={}), login_note=lambda: "",
                                   https_port=8443, https_fingerprint="AA")
        handler = type("H", (web.Handler,), {"app": self.app})
        self.servers = []
        for secure in (False, True):
            server = web.Server(("127.0.0.1", 0), handler)
            server.secure = secure
            if secure:
                server.socket = context.wrap_socket(server.socket, server_side=True)
            threading.Thread(target=server.serve_forever, daemon=True).start()
            self.addCleanup(server.server_close)
            self.addCleanup(server.shutdown)
            self.servers.append(server)

    def request(self, secure, method, path, body=None, headers=()):
        port = self.servers[secure].server_address[1]
        if secure:
            unverified = ssl.create_default_context()
            unverified.check_hostname, unverified.verify_mode = False, ssl.CERT_NONE
            conn = http.client.HTTPSConnection("127.0.0.1", port, context=unverified, timeout=10)
        else:
            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        headers = dict(headers)
        headers.setdefault("Host", "easyscreen-pi.local")     # as a phone on the LAN would send
        conn.request(method, path, body, headers)
        response = conn.getresponse()
        return response.status, response.getheader("Set-Cookie") or "", response.read()

    def login(self, secure):
        return self.request(secure, "POST", "/login", "password=secret1",
                            {"Content-Type": "application/x-www-form-urlencoded"})[1]

    def post(self, secure, cookie, origin):
        return self.request(secure, "POST", "/api/usb-setup", '{"action":"new"}',
                            {"Cookie": cookie.split(";")[0], "X-ES": "1", "Origin": origin,
                             "Content-Type": "application/json"})[0]

    def test_plain_lan_refused(self):
        cookie = self.login(False)
        self.assertEqual(self.post(False, cookie, "http://easyscreen-pi.local"), 403)
        self.app.usb_setup_action.assert_not_called()

    def test_https_accepted_with_its_own_cookie(self):
        cookie = self.login(True)
        self.assertIn("Secure", cookie)
        self.assertEqual(self.post(True, cookie, "https://easyscreen-pi.local"), 202)

    def test_https_rejects_cross_origin_and_cleartext_cookie(self):
        self.assertEqual(self.post(True, self.login(True), "https://evil.example"), 403)
        self.assertEqual(self.post(True, self.login(False), "https://easyscreen-pi.local"), 401)
        self.app.usb_setup_action.assert_not_called()


def mounted(target, device):
    return [{"target": target, "device": device}]


class BackupDriveTests(unittest.TestCase):
    def test_mounted_backup_drive_is_never_offered_for_erase(self):
        with patch.object(usb_setup, "_local_mounts", return_value=mounted(usb_setup.BACKUP_MOUNT, "8:17")), \
             patch.object(usb_setup, "_protected_originals", return_value=[]), \
             patch.object(usb_setup, "holds_backups", return_value=False), \
             patch.object(usb_setup, "identify_target", return_value=TARGET):
            found = usb_setup.candidate([disk(), disk("ext4", number=16)])
            self.assertEqual(found[1]["major_minor"], "8:0")
            with self.assertRaisesRegex(MigrationError, "Plug in the USB"):
                usb_setup.candidate([disk("ext4", number=16)])

    def test_unmounted_backup_drive_is_refused(self):
        ran = []
        with tempfile.TemporaryDirectory() as probe:
            def run(command, **_):
                ran.append(command)
                if "-o" in command:
                    os.mkdir(os.path.join(probe, usb_setup.BACKUP_DIR))
                return SimpleNamespace(returncode=0)
            part = dict(disk("ext4")["partitions"][0], path="/dev/sda1")
            with patch.object(usb_setup, "_local_mounts", return_value=[]), \
                 patch.object(usb_setup, "_trusted", side_effect=lambda c: c[0]), \
                 patch.object(usb_setup, "PROBE_MOUNT", probe):
                self.assertTrue(usb_setup.holds_backups(part, run=run))
                self.assertIn("ro,", ran[0][2])                       # looked at read-only, then let go
                self.assertEqual(ran[-1], ["/usr/bin/umount", probe])
                broken = Mock(return_value=SimpleNamespace(returncode=1))
                with self.assertRaisesRegex(MigrationError, "could not be checked"):
                    usb_setup.holds_backups(part, run=broken)         # can't look: never erased
        with patch.object(usb_setup, "_local_mounts", return_value=[]), \
             patch.object(usb_setup, "_protected_originals", return_value=[]), \
             patch.object(usb_setup, "holds_backups", return_value=True), \
             patch.object(usb_setup, "identify_target", return_value=TARGET):
            with self.assertRaisesRegex(MigrationError, "holds EasyScreen backups"):
                usb_setup.candidate([disk("ext4")])

    def test_mount_needs_exactly_one_unused_ext4_drive(self):
        run = Mock()
        for drives, mounts in (([disk()], []), ([disk("ext4"), disk("ext4", number=16)], []),
                               ([disk("ext4")], mounted("/mnt/easyscreen-usb", "8:1"))):
            with patch.object(usb_setup, "_local_mounts", return_value=mounts), \
                 patch.object(usb_setup, "usb_system_exclusion", return_value=drives):
                with self.assertRaisesRegex(MigrationError, "exactly one"):
                    usb_setup.mount_backup(run=run)
        run.assert_not_called()

    def test_restore_request_is_refused_before_anything_stops(self):
        name = "easyscreen-20261221T000000Z-0123456789abcdef.tar.age"
        good = {"name": name, "backup": "a separate backup passphrase 5", "recovery": GOOD}
        with patch.object(usb_setup, "backup_mounted", return_value=True), \
             patch.object(usb_setup, "check_request", return_value=TARGET):
            self.assertEqual(usb_setup.check_restore_request(good), TARGET)
            for change in ({"name": "../drives.db"}, {"backup": GOOD}):
                with self.assertRaises(MigrationError):
                    usb_setup.check_restore_request({**good, **change})
        with patch.object(usb_setup, "backup_mounted", return_value=False):
            with self.assertRaisesRegex(MigrationError, "Mount the backup"):
                usb_setup.check_restore_request(good)

    def test_bad_backup_erases_nothing(self):
        @contextlib.contextmanager
        def volume(**kw):
            yield Path("/nonexistent"), 0, None, "8:16", "uuid", True

        with patch.object(worker, "require_service_stopped"), \
             patch.object(usb_setup, "check_restore_request", return_value=TARGET), \
             patch("easyscreen_pi.backup_jobs._backup_volume", volume), \
             patch("easyscreen_pi.backup_jobs._scratch", return_value=contextlib.nullcontext("s")), \
             patch("easyscreen_pi.backup_verify.verify_encrypted_backup", side_effect=MigrationError("bad")), \
             patch.object(usb_setup, "quick_initialize") as erase:
            with self.assertRaisesRegex(MigrationError, "bad"):
                usb_setup.restore({"name": "n", "backup": "b"}, lambda s: None)
        erase.assert_not_called()


class InterruptedJobTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = os.path.join(temp.name, "status.json")

    def test_failure_says_whether_anything_was_erased(self):
        for stage, untouched in (("reading", True), ("restoring", False), ("migrating", False)):
            setup_worker.write_status("starting", path=self.path)
            setup_worker.write_status(stage, path=self.path)
            setup_worker.write_status("failed", "x", self.path)
            self.assertEqual(setup_worker.read_status(self.path)["untouched"], untouched)

    def test_dead_job_is_not_shown_as_running(self):
        setup_worker.write_status("restoring", path=self.path)
        job = dict(setup_worker.read_status(self.path), time=0)
        alive = Mock(return_value=SimpleNamespace(returncode=0))
        dead = Mock(return_value=SimpleNamespace(returncode=3))
        self.assertTrue(setup_worker.settle(job, run=alive, path=self.path)["running"])
        self.assertFalse(setup_worker.settle(job, run=dead, path=self.path)["running"])


if __name__ == "__main__":
    unittest.main()
