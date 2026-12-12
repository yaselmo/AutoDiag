"""Smoke-test AutoDiag against the ELM327-emulator package and its real PTY."""
import csv
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from elm import Elm
from elm import obd_message

binary = str(Path(sys.argv[1]).resolve())
emulator = Elm()
emulator.set_sorted_obd_msg("car")

with emulator, tempfile.TemporaryDirectory(dir=Path.cwd()) as directory:
    deadline = time.monotonic() + 5
    while emulator.threadState == emulator.THREAD.STARTING and time.monotonic() < deadline:
        time.sleep(0.02)
    assert emulator.threadState == emulator.THREAD.ACTIVE, "ELM327 emulator failed to start"
    port = emulator.get_pty()
    assert port and Path(port).exists(), port
    obd_message.DTC_STORED.clear()
    clean = subprocess.run([binary, port], capture_output=True, text=True, timeout=40)
    assert clean.returncode == 0 and "No faults detected" in clean.stdout, (clean.stdout, clean.stderr)

    # The car scenario emits count-less codes, including unnumbered continuation lines.
    obd_message.DTC_STORED[:] = ["0300", "0171", "0420", "C101"]
    csv_path = Path(directory) / "live.csv"
    report = Path(directory) / "report.txt"
    result = subprocess.run(
        [binary, port, "--legacy-dtc", "--samples", "2", "--interval-ms", "10",
         "--csv", str(csv_path), "--report", str(report)],
        capture_output=True, text=True, timeout=40,
    )
    assert result.returncode == 0 and "Total faults: 4" in result.stdout, (result.stdout, result.stderr)
    report_text = report.read_text()
    for code in ["P0300", "P0171", "P0420", "U0101"]:
        assert f"Fault detected: {code}" in report_text, report_text
    with csv_path.open() as handle:
        rows = list(csv.DictReader(handle))
    assert len(rows) == 2 and all(all(row[key] for key in ("rpm", "speed_kmh", "coolant_c")) for row in rows), rows
    assert obd_message.DTC_STORED == ["0300", "0171", "0420", "C101"]
    print(f"ELM327 emulator on {port}: empty and populated scans, two live samples, CSV and report")
