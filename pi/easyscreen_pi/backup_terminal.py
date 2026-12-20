"""Linux private terminal primitives for age credential delivery."""
import os
import fcntl
import resource
import sys
import pty
import termios
from contextlib import contextmanager


@contextmanager
def private_terminal():
    """Yield non-inheritable master/slave descriptors with echo disabled.

    The caller must explicitly attach the slave as the child's controlling
    terminal. This helper does not start a process or transmit credentials.
    Descriptors are owned by this context and must not be closed by callers.
    """
    master, slave = pty.openpty()
    try:
        os.set_inheritable(master, False)
        os.set_inheritable(slave, False)
        attrs = termios.tcgetattr(slave)
        attrs[0] &= ~(termios.ISTRIP | termios.INLCR | termios.IGNCR |
                      termios.IXON | termios.IXOFF | getattr(termios, 'IUCLC', 0))
        attrs[3] &= ~(termios.ECHO | termios.ECHONL)
        termios.tcsetattr(slave, termios.TCSAFLUSH, attrs)
        if termios.tcgetattr(slave)[3] & (termios.ECHO | termios.ECHONL):
            raise RuntimeError("Unable to disable credential terminal echo")
        yield master, slave
    finally:
        try:
            os.close(slave)
        finally:
            os.close(master)


def _launch_age():
    """Executed in a fresh session by Popen, never via preexec_fn."""
    if len(sys.argv) not in (3, 4):
        return 125
    executable, descriptor = sys.argv[1:3]
    operation = sys.argv[3] if len(sys.argv) == 4 else "encrypt"
    if operation not in ("encrypt", "decrypt"):
        return 125
    arguments = (["--encrypt", "--passphrase"] if operation == "encrypt"
                 else ["--decrypt"])
    try:
        slave = int(descriptor)
        if os.getsid(0) != os.getpid() or not os.isatty(slave):
            return 125
        fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
        if termios.tcgetattr(slave)[3] & (termios.ECHO | termios.ECHONL):
            return 125
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        os.close(slave)
        os.execve(executable, [executable] + arguments,
                  {"PATH": "/usr/bin:/bin", "LC_ALL": "C"})
    except (OSError, ValueError):
        return 125


if __name__ == "__main__":
    sys.exit(_launch_age())
