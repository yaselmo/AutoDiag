"""Exercise the CLI and POSIX serial transport with a scripted ELM327 PTY."""
import contextlib
import csv
import errno
import os
from pathlib import Path
import pty
import select
import signal
import subprocess
import sys
import tempfile
import termios
import threading
import time

BINARY = str(Path(sys.argv[1]).resolve())
STARTUP = ["ATZ", "ATE0", "ATL0", "ATS1", "ATH0", "ATSP0", "ATCAF1", "0100", "ATDPN"]
SENSORS = ["010C", "010D", "0105"]
REPLIES = {
    **{command: b"OK\r\r>" for command in STARTUP[1:7]},
    "ATZ": b"ATZ\rELM327 v1.5\r>",
    "0100": b"SEARCHING...\r41 00 08 18 00 00\r>",
    "ATDPN": b"A6\r>",
    "03": b"008\r0: 43 03 03 00 04 20\r1: C1 01\r43010300\r>",
    "010C": b"010C\r41 0C FF FF\r>",
    "010D": b"410D00\r>",
    "0105": b"41 05 14\r>",
}


@contextlib.contextmanager
def emulator(overrides=None):
    master, slave = pty.openpty()
    commands = []
    errors = []
    stop = threading.Event()
    replies = {**REPLIES, **(overrides or {})}

    def serve():
        pending = b""
        try:
            while not stop.is_set():
                if not select.select([master], [], [], 0.05)[0]:
                    continue
                pending += os.read(master, 1024)
                while b"\r" in pending:
                    raw, pending = pending.split(b"\r", 1)
                    command = raw.decode("ascii")
                    commands.append(command)
                    reply = replies[command]  # Reject any command outside the tested command set.
                    if reply is None:
                        os.close(master)
                        return
                    if reply:
                        os.write(master, reply[:-1])
                        time.sleep(0.002)
                        os.write(master, reply[-1:])
        except Exception as error:
            errors.append(error)

    original = termios.tcgetattr(slave)
    thread = threading.Thread(target=serve)
    thread.start()
    try:
        yield os.ttyname(slave), commands
        if None not in replies.values():
            assert termios.tcgetattr(slave) == original, "Serial settings were not restored"
    finally:
        stop.set()
        thread.join(timeout=2)
        os.close(slave)
        with contextlib.suppress(OSError):
            os.close(master)
    if errors:
        raise errors[0]


def run(port, *args):
    return subprocess.run([BINARY, port, "--timeout-ms", "180", *args],
                          capture_output=True, text=True, timeout=6)


def expect(condition, result):
    assert condition, f"exit={result.returncode}\nstdout={result.stdout}\nstderr={result.stderr}"


def test_batch(paths):
    csv_path, report = paths / "live.csv", paths / "report.txt"
    with emulator({"010D": b"NO DATA\r>"}) as (port, commands):
        result = run(port, "--samples", "2", "--interval-ms", "5",
                     "--report", str(report), "--csv", str(csv_path))
        expect(result.returncode == 0 and "Total faults: 3" in result.stdout, result)
        expect("N/A (No data returned by the ECU)" in result.stdout, result)
        assert commands == STARTUP + ["03"] + SENSORS * 2, commands
    with csv_path.open() as handle:
        rows = list(csv.reader(handle))
    assert rows[0][:4] == ["timestamp_utc", "rpm", "speed_kmh", "coolant_c"], rows
    assert len(rows) == 3 and all(row[1:4] == ["16383.75", "", "-20"] and not any(row[4:]) for row in rows[1:]), rows
    saved = report.read_text()
    assert "P0420  Catalyst" in saved and "Coolant temperature: -20 C" in saved, saved

    with emulator() as (port, _):
        result = run(port, "--report", str(report))
        expect(result.returncode == 1 and "Creating" in result.stderr, result)
    assert report.read_text() == saved, "An existing report was overwritten"


def test_errors(paths):
    with emulator({"03": b"NO DATA\r>"}) as (port, commands):
        result = run(port, "--report", str(paths / "failed.txt"))
        expect(result.returncode == 1 and "Fault scan failed" in result.stdout, result)
        assert "Fault scan failed" in (paths / "failed.txt").read_text()
        assert commands == STARTUP + ["03"], commands
    with emulator({"03": b"43 00\r>"}) as (port, _):
        result = run(port)
        expect(result.returncode == 0 and "No faults detected" in result.stdout, result)
    with emulator({"03": b"43 00\r"}) as (port, commands):
        result = run(port)
        expect(result.returncode == 1 and "Timed out" in result.stderr, result)
        assert commands == STARTUP + ["03"], commands
    with emulator({"ATDPN": b"A3\r>", "03": b"43 03 00 01 71 04 20\r>"}) as (port, _):
        result = run(port)
        expect(result.returncode == 0 and "Total faults: 3" in result.stdout, result)
    with emulator({"03": b"0" * (32 * 1024 + 1) + b">"}) as (port, _):
        result = run(port)
        expect(result.returncode == 1 and "exceeded 32 KiB" in result.stderr, result)
    result = run(str(paths / "missing-serial"))
    expect(result.returncode == 1 and "Opening" in result.stderr, result)


def test_dashboard():
    with emulator() as (port, commands):
        master, slave = pty.openpty()
        original = termios.tcgetattr(slave)
        screen = b""
        try:
            with subprocess.Popen([BINARY, port, "--classic-live", "--interval-ms", "2000"],
                                  stdin=slave, stdout=slave, stderr=slave) as process:
                def wait_for(label, occurrences=1):
                    nonlocal screen
                    deadline = time.monotonic() + 4
                    while screen.count(label) < occurrences and time.monotonic() < deadline:
                        if select.select([master], [], [], 0.05)[0]:
                            try:
                                screen += os.read(master, 4096)
                            except OSError as error:
                                if error.errno != errno.EIO:
                                    raise
                                break
                    assert screen.count(label) >= occurrences, screen

                try:
                    wait_for(b"Coolant temperature")
                    os.write(master, b"p")
                    wait_for(b"AutoDiag | Paused")
                    os.write(master, b"r")
                    wait_for(b"AutoDiag | Paused", 2)
                    os.write(master, b"p")
                    wait_for(b"AutoDiag | Monitoring", 2)
                    os.write(master, b"q")
                    assert process.wait(timeout=4) == 0, screen
                    assert termios.tcgetattr(slave) == original
                finally:
                    if process.poll() is None:
                        process.kill()
            assert commands == STARTUP + ["03"] + SENSORS + ["03"] + SENSORS, commands
        finally:
            os.close(slave)
            os.close(master)


def test_details(paths):
    replies = {
        "0100": b"41 00 80 00 00 01\r41 00 08 00 00 00\r>",
        "0120": b"41 20 00 02 00 01\r>",
        "0140": b"41 40 40 00 00 00\r>",
        "07": b"47 01 01 71\r>",
        "0A": b"7F 0A 11\r>",
        "0101": b"41 01 81 77 01 01\r>",
        "020000": b"42 00 00 48 10 00 00\r>",
        "020200": b"42 02 00 03 00\r>",
        "020C00": b"42 0C 00 0C 80\r>",
        "020500": b"42 05 00 50\r>",
        "012F": b"41 2F FF\r>",
        "0142": b"41 42 36 B0\r>",
    }
    with emulator(replies) as (port, commands):
        result = run(port, "--details", "--samples", "1")
        for label in ("MIL ON", "Catalyst: incomplete", "P0171", "Unsupported:",
                      "800 rpm", "100 %", "14 V", "Vehicle speed: N/A"):
            expect(label in result.stdout and result.returncode == 0, result)
        assert commands == STARTUP + ["0120", "0140", "03", "07", "0A", "0101",
                                      "020000", "020200", "020C00", "020500",
                                      "0105", "012F", "0142"], commands


def test_raw_dtcs():
    responses = {
        command: (
            f"00C\r0: {service} 05 01 71 03 00\r1: 04 20 C1 01 01 18 00\r>"
        ).encode()
        for command, service in (("03", "43"), ("07", "47"), ("0A", "4A"))
    }
    responses["020000"] = b"NO DATA\r>"
    with emulator(responses) as (port, commands):
        result = run(port, "--baud", "115200", "--details", "--debug-raw")
        expect(result.returncode == 0 and result.stdout.count("Total faults: 5") == 3, result)
        expect("TX " not in result.stdout and "RX " not in result.stdout, result)
        expected = STARTUP + ["03", "07", "0A", "020000"]
        assert commands == expected, commands

        # Rejoin serial chunks because PTY read boundaries are nondeterministic.
        trace = {"TX": "", "RX": ""}
        for line in result.stderr.splitlines():
            direction, chunk = line.split(" ", 1)
            trace[direction] += chunk
        assert trace["TX"] == "".join(command + r"\r" for command in expected), trace
        replies = {**REPLIES, **responses}
        assert trace["RX"] == "".join(
            replies[command].decode().replace("\r", r"\r").replace("\n", r"\n")
            for command in expected
        ), trace

    with emulator({"03": b"43 00\r\x01"}) as (port, _):
        result = run(port, "--debug-raw")
        received = "".join(line[3:] for line in result.stderr.splitlines() if line.startswith("RX "))
        expect(result.returncode == 1 and "Timed out" in result.stderr and
               received.endswith(r"43 00\r\x01"), result)


def test_record(paths):
    report, output = paths / "record.txt", paths / "record.csv"
    with emulator() as (port, commands):
        with subprocess.Popen([BINARY, port, "--record", "--interval-ms", "30000",
                               "--report", str(report), "--csv", str(output)],
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as process:
            deadline = time.monotonic() + 5
            while (not output.exists() or output.read_text().count("\n") < 2):
                assert process.poll() is None and time.monotonic() < deadline
                time.sleep(.02)
            process.send_signal(signal.SIGINT)
            _, error = process.communicate(timeout=3)
            assert process.returncode == 130, error
        assert commands == STARTUP + ["03"] + SENSORS, commands
    assert "Samples: 1" in report.read_text() and "mean 16383.75" in report.read_text()

    for label, reply, message in (("timeout", b"", "Timed out"),
                                  ("disconnect", None, "disconnected")):
        report = paths / f"{label}.txt"
        with emulator({"010D": reply}) as (port, commands):
            result = run(port, "--samples", "2", "--report", str(report))
            expect(result.returncode == 1 and message in result.stderr, result)
            assert commands == STARTUP + ["03", "010C", "010D"], commands
        saved = report.read_text()
        assert "Telemetry request failures: 1" in saved and "mean 16383.75" in saved, saved

    report, output = paths / "reopened.txt", paths / "reopened.csv"
    with emulator() as (port, commands):
        result = run(port, "--record", "--samples", "1", "--report", str(report),
                     "--csv", str(output))
        expect(result.returncode == 0, result)
        assert commands == STARTUP + ["03"] + SENSORS + ["03"], commands
    assert "Observed in repeat scan: P0300" in report.read_text()

    with emulator({query: b"NO DATA\r>" for query in SENSORS}) as (port, commands):
        result = run(port, "--samples", "5", "--interval-ms", "5")
        expect(result.returncode == 1 and "three consecutive samples" in result.stderr, result)
        assert commands == STARTUP + ["03"] + SENSORS * 3, commands


def test_arguments():
    for args in ([], ["/dev/null", "--bad"], ["/dev/null", "--baud", "42"],
                 ["/dev/null", "--record"], ["/dev/null", "--timeout-ms", "0"],
                 ["/dev/null", "--samples"], ["/dev/null", "--csv", "out.csv"]):
        result = subprocess.run([BINARY, *args], capture_output=True, text=True, timeout=3)
        expect(result.returncode == 2 and "Usage:" in result.stderr, result)


if __name__ == "__main__":
    # Keep test artifacts under the CTest build directory.
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as directory:
        test_batch(Path(directory))
        test_errors(Path(directory))
        test_details(Path(directory))
        test_record(Path(directory))
    test_raw_dtcs()
    test_arguments()
    test_dashboard()
