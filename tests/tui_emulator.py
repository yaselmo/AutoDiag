"""Exercise FTXUI keyboard navigation, recording and serial data through two PTYs."""
import errno
import fcntl
import os
from pathlib import Path
import pty
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

from elm import Elm, obd_message

binary = Path(sys.argv[1]).resolve()
emulator = Elm()
emulator.set_sorted_obd_msg("car")
with emulator, tempfile.TemporaryDirectory() as folder:
    deadline = time.monotonic() + 5
    while emulator.threadState == emulator.THREAD.STARTING and time.monotonic() < deadline:
        time.sleep(.02)
    assert emulator.threadState == emulator.THREAD.ACTIVE
    port = emulator.get_pty()
    assert port and Path(port).exists(), port
    obd_message.DTC_STORED[:] = ["0171", "0300", "0420", "C101"]
    csv = Path(folder) / "data.csv"
    report = Path(folder) / "report.txt"
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 36, 110, 0, 0))
    with subprocess.Popen([binary, port, "--live", "--legacy-dtc", "--csv", csv, "--report", report],
                          stdin=slave, stdout=slave, stderr=slave,
                          env={**os.environ, "TERM": "xterm-256color"}) as process:
        os.close(slave)
        screen = bytearray()

        def wait_for(label):
            deadline = time.monotonic() + 20
            while label not in screen and time.monotonic() < deadline:
                if select.select([master], [], [], .1)[0]:
                    try:
                        screen.extend(os.read(master, 4096))
                    except OSError as error:
                        if error.errno != errno.EIO:
                            raise
                        break
            assert label in screen, bytes(screen[-4000:])

        try:
            wait_for(b"Connected")
            os.write(master, b"2")
            wait_for(b"P0171")
            os.write(master, b"5")
            wait_for(b"TX ATZ")
            sample_deadline = time.monotonic() + 8
            while time.monotonic() < sample_deadline:
                if csv.exists() and csv.read_text().count("\n") >= 2:
                    break
                time.sleep(.05)
            assert csv.exists() and csv.read_text().count("\n") >= 2
            os.write(master, b"q")
            assert process.wait(timeout=5) == 0
        finally:
            if process.poll() is None:
                process.kill()
            os.close(master)

    assert csv.read_text().count("\n") >= 2
    assert "P0171" in report.read_text()
