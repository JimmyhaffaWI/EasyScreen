"""Linux private terminal primitives for age credential delivery."""
import os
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
