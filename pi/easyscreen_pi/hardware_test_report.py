"""Durable, non-secret hardware test evidence, independent of the data USB."""
import contextlib
import json
import os
import secrets
import stat

from .persist import Persist, _LOCK
from .secure_enrollment import EnrollmentStore

FILENAME = "easyscreen-hardware-test.json"
MAX_BYTES = 32768


class TestReportStore:
    filename = FILENAME

    def __init__(self, persist=None):
        self.persist = persist or Persist()

    @contextlib.contextmanager
    def _directory(self, identity):
        root, expected, filesystem = identity
        if filesystem != "ext4":
            raise OSError("Durable EXT4 system storage required for hardware test reports")
        flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC
        root_fd = os.open(root, flags)
        try:
            info = os.fstat(root_fd)
            if f"{os.major(info.st_dev)}:{os.minor(info.st_dev)}" != expected:
                raise OSError("System storage identity changed")
            directory = os.open("etc", flags, dir_fd=root_fd)
            try:
                parent = os.fstat(directory)
                if parent.st_uid != 0 or parent.st_mode & 0o022 or parent.st_dev != info.st_dev:
                    raise OSError("Unsafe report directory")
                yield directory
            finally:
                os.close(directory)
        finally:
            os.close(root_fd)

    def _load_raw(self):
        with _LOCK, self._directory(EnrollmentStore(self.persist)._durable_root()) as directory:
            try:
                fd = os.open(self.filename, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC,
                             dir_fd=directory)
            except FileNotFoundError:
                return None
            with os.fdopen(fd, "rb") as stream:
                info = os.fstat(stream.fileno())
                if (not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077
                        or info.st_nlink != 1 or info.st_dev != os.fstat(directory).st_dev
                        or not 0 < info.st_size <= MAX_BYTES):
                    raise OSError("Unsafe test report")
                record = json.loads(stream.read(MAX_BYTES + 1))
        return record

    def load(self):
        record = self._load_raw()
        if record is None:
            return None
        if (not isinstance(record, dict) or record.get("version") != 1
                or type(record.get("running")) is not bool
                or record.get("status") not in {"running", "passed", "failed", "interrupted", "rejected"}
                or not isinstance(record.get("steps"), list)
                or not isinstance(record.get("events"), list)):
            raise ValueError("Invalid test report")
        return record

    def save(self, record):
        data = json.dumps(record, allow_nan=False, sort_keys=True).encode("ascii")
        if len(data) > MAX_BYTES:
            raise ValueError("Test report too large")
        with _LOCK:
            identity = EnrollmentStore(self.persist)._durable_root()
            # Do not call Persist._rw(): its global os.sync() would also wait
            # for the very USB device this diagnostic is trying to monitor.
            if self.persist.active:
                self.persist._remount(self.persist.lower, True)
            try:
                with self._directory(identity) as directory:
                    temporary = ".hardware-test-" + secrets.token_hex(16)
                    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL |
                                 os.O_NOFOLLOW | os.O_CLOEXEC, 0o600, dir_fd=directory)
                    try:
                        with os.fdopen(fd, "wb") as output:
                            output.write(data)
                            output.flush()
                            os.fsync(output.fileno())
                        os.replace(temporary, self.filename, src_dir_fd=directory, dst_dir_fd=directory)
                        os.fsync(directory)
                    finally:
                        try:
                            os.unlink(temporary, dir_fd=directory)
                        except FileNotFoundError:
                            pass
            finally:
                if self.persist.active:
                    self.persist._remount(self.persist.lower, False)
