"""Exercise Qt rendering, serial sampling, and recording against ELM327-emulator."""
from pathlib import Path
import subprocess
import sys
import time

from elm import Elm, obd_message

binary = Path(sys.argv[1]).resolve()
emulator = Elm()
emulator.set_sorted_obd_msg("car")
with emulator:
    deadline = time.monotonic() + 5
    while emulator.threadState == emulator.THREAD.STARTING and time.monotonic() < deadline:
        time.sleep(.02)
    assert emulator.threadState == emulator.THREAD.ACTIVE
    port = emulator.get_pty()
    assert port and Path(port).exists(), port
    obd_message.DTC_STORED[:] = ["0171", "0300", "0420", "C101"]
    run = subprocess.run([binary, "--port", port, "--legacy-dtc", "--self-test"],
                         capture_output=True, text=True, timeout=36)
    assert run.returncode == 0 and "Error:" not in run.stderr and "qrc:/ui/Main.qml:" not in run.stderr, (run.stdout, run.stderr)
