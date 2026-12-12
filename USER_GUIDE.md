# AutoDiag user guide

AutoDiag is a Linux command-line reader for generic emissions-related OBD-II. It scans faults, displays live measurements and records sessions through an ELM327-compatible serial adapter.

## Requirements and installation

Use a USB ELM327-compatible adapter or a Bluetooth Classic SPP adapter capable of presenting a Linux TTY. The adapter must support the vehicle's actual OBD-II protocol as well as ELM327 automatic protocol selection and formatted replies. BLE-only, Wi-Fi, J2534 and raw CAN devices are outside this interface. A C++17 compiler and CMake 3.16 or later are required. Python 3 runs the integration tests. The executable needs no third-party runtime library beyond the system C/C++ libraries.

Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake python
# Optional for Bluetooth Classic
sudo pacman -S --needed bluez bluez-utils
```

Raspberry Pi OS:

```sh
sudo apt update
sudo apt install build-essential cmake python3 python3-venv
# Optional for Bluetooth Classic
sudo apt install bluez
```

From the repository root:

```sh
cmake -S . -B build-vehicle -DCMAKE_BUILD_TYPE=Release
cmake --build build-vehicle --parallel
ctest --test-dir build-vehicle --output-on-failure
./build-vehicle/autodiag --help
```

For the optional packaged emulator test, use an existing virtual environment with ELM327-emulator 4.0.0 or install it into one, then rerun CMake and CTest:

```sh
python3 -m venv .venv-elm
.venv-elm/bin/python -m pip install ELM327-emulator==4.0.0
cmake -S . -B build-vehicle -DAUTODIAG_ELM_EMULATOR_PYTHON="$PWD/.venv-elm/bin/python"
ctest --test-dir build-vehicle --output-on-failure
```

## Connect an adapter

### USB

With the vehicle parked and ignition off, plug the adapter into the diagnostic connector and connect its USB cable to Linux. Check which serial device appears. Prefer the stable USB by-ID symlink when present.

```sh
ls -l /dev/serial/by-id/ /dev/ttyUSB* /dev/ttyACM* 2>/dev/null
port=/dev/ttyUSB0
stat -Lc '%A %U %G %n' "$port"
id -nG
```

Replace the example port with your actual device. If the adapter needs ignition power to respond, turn the ignition on with the engine off after securing the adapter and cable.

### Bluetooth Classic serial

Start BlueZ and pair using the adapter's documented PIN. Replace the example MAC address and verify the advertised Serial Port channel against the adapter documentation. Use the following binding example when the host supplies the BlueZ `rfcomm` utility and the adapter advertises channel 1. If `rfcomm` is absent, use a host-supported SPP utility that exposes a serial TTY, or use USB.

```sh
sudo systemctl enable --now bluetooth.service
bluetoothctl scan on
bluetoothctl pair 00:11:22:33:44:55
bluetoothctl info 00:11:22:33:44:55
command -v rfcomm
sudo rfcomm bind 0 00:11:22:33:44:55 1
port=/dev/rfcomm0
stat -Lc '%A %U %G %n' "$port"
```

The binding initiates the connection when AutoDiag opens the TTY. After exiting AutoDiag, release it with `sudo rfcomm release 0`. Simultaneous phone scanner sessions can occupy the adapter's only connection.

### Serial access

Check the device's group using `stat` above. If it is `uucp` on Arch or `dialout` on Raspberry Pi OS, add your user to that group and log out and back in. Execute the line matching the device's actual group.

```sh
sudo usermod -aG uucp "$USER"     # Arch, when this group owns the TTY
sudo usermod -aG dialout "$USER"  # Raspberry Pi OS, when this group owns the TTY
```

On missing devices, check adapter power, cable and USB enumeration with `udevadm monitor --udev` during a reconnect. On busy devices, close terminal programs and other scanners. Check for competing serial probes or a second AutoDiag process. Avoid changing permissions globally or running AutoDiag as root.

## Commands and examples

The only positional argument is the serial TTY. Set `port` to the discovered device before running these examples. Use fresh output paths each time.

```sh
# Command reference
./build-vehicle/autodiag --help

# Default stored DTC scan, including detected adapter protocol and advertised PIDs
./build-vehicle/autodiag "$port"

# Pending/permanent DTCs, MIL, readiness and freeze frame 0, where supported
./build-vehicle/autodiag "$port" --details --report scan.txt

# Terminal dashboard. p pauses or resumes, r rescans, q quits.
./build-vehicle/autodiag "$port" --live --interval-ms 1500

# Five samples and one report, useful while parked
./build-vehicle/autodiag "$port" --samples 5 --interval-ms 2000 --csv parked.csv --report parked.txt

# Unattended recording. Start and end it while parked.
./build-vehicle/autodiag "$port" --record --interval-ms 2000 --csv drive.csv --report drive.txt

# Set adapter-specific host serial settings
./build-vehicle/autodiag "$port" --baud 9600 --timeout-ms 5000
```

| Option | Behavior |
| --- | --- |
| `--help` | Run by itself to show usage |
| `--live` | Interactive dashboard, requires a terminal |
| `--record` | Unattended run with required `--csv` and `--report`. Incompatible with `--live`. Ctrl+C ends it, or add `--samples N` for a finite session |
| `--details` | Add pending/permanent DTC scans, MIL/readiness since clearing, and freeze frame 0 |
| `--samples N` | Collect up to N samples, 1–1,000,000. Can be combined with either mode |
| `--interval-ms N` | Delay after a sample, 1–60,000 ms. Default 1,000 ms. Sequential PID collection adds to this delay |
| `--timeout-ms N` | Per-exchange serial deadline, 1–60,000 ms. Default 3,000 ms. Startup reset and protocol search get at least 3 and 30 seconds respectively |
| `--baud N` | Host serial rate, 9600, 38400 (default), or 115200 |
| `--csv PATH` | New CSV output for `--live`, `--record`, or `--samples` |
| `--report PATH` | New text report written on orderly exit or handled session failure |
| `--debug-raw` | Trace escaped serial TX/RX bytes to stderr. See the [README capture example](README.md#capture-a-diagnostic-reply) |
| `--legacy-dtc` | Packaged emulator compatibility for its populated count-less Mode 03 format. Leave disabled on the Aveo |

For example, to use the emulator compatibility option with a manually started emulator and its printed PTY:

```sh
./build-vehicle/autodiag /dev/pts/2 --legacy-dtc --samples 2
```

## Interpret data and reports

- A valid empty DTC payload produces “No faults detected” for that service. An explicit unsupported ECU rejection produces “Unsupported.” A missing reply can mean a service is absent, an ECU is asleep, or communication failed. AutoDiag reports missing data as unavailable or a failed scan.
- Codes describe detected conditions. The built-in catalog covers common codes. Consult service information for the exact engine and market if a code is unfamiliar or manufacturer-specific. MIL and readiness come from Mode 01 PID 01 when advertised. Readiness “incomplete” indicates the applicable monitor has yet to complete.
- Relative output paths resolve from the working directory. The logger flushes each row. There is no power-loss durability guarantee. CSV timestamps are UTC with milliseconds at the beginning of each sequential sample. Empty fields correspond to N/A, and numeric zero is preserved. A partial final sample may survive a disconnect.
- The report contains the scan, last sample, elapsed monotonic time, failure counts, and min/sample mean/max over available numeric readings. It lists missing counts per measurement. Fuel status bytes are categorical. In record mode, stored codes are checked at startup, about once a minute, and after a finite run reaches its sample limit. Ctrl+C stops further requests. Sample means are neither time-weighted nor certified assessments of mechanical condition.
- Exit 0 means the primary operation completed. An explicit unsupported service can be reported on a successful session. Inspect optional sections for their individual outcomes. Exit 1 indicates a session, primary scan or output failure, or sampling without useful telemetry. Exit 2 signals invalid arguments. Ctrl+C returns 130 and SIGTERM returns 143.

## Supported measurements

`A` and `B` are the first two payload bytes after the service/PID prefix. AutoDiag requests these Mode 01 PIDs only when advertised. Mode 02 freeze frame 0 can display a triggering DTC and RPM, speed and coolant temperature according to its own bitmap.

| PID (hex) | Measurement | Unit and decoding |
| --- | --- | --- |
| 03 | Fuel systems 1 and 2 | Raw status bitmask per byte. 1 open loop with closed-loop conditions unmet, 2 feedback closed loop, 4 open loop due to driving conditions, 8 fault open loop, 16 feedback-fault closed loop. Zero is unavailable. Reserved or combined bits are invalid |
| 04 | Calculated engine load | %, A × 100 / 255 |
| 05 | Engine coolant temperature | °C, A − 40 |
| 06/07 | Bank 1 short-/long-term trim | %, (A − 128) × 100 / 128 |
| 08/09 | Bank 2 short-/long-term trim | %, same trim formula |
| 0B | Intake manifold absolute pressure | kPa, A |
| 0C | Engine speed | rpm, (256A + B) / 4 |
| 0D | Vehicle speed | km/h, A |
| 0F | Intake air temperature | °C, A − 40 |
| 10 | Mass airflow | g/s, (256A + B) / 100 |
| 11 | Throttle position | %, A × 100 / 255 |
| 14–1B | Narrowband oxygen sensor slots 1–8 | V, A / 200 (0–1.275 V). Slot numbering follows the PID, and this display omits the associated trim byte |
| 1F | Time since engine start | s, 256A + B |
| 2F | Fuel level input | %, A × 100 / 255 |
| 42 | Control module voltage | V, (256A + B) / 1,000 |

The table follows the generic Mode 01 PID definitions. [OBD-II PID reference](https://en.wikipedia.org/wiki/OBD-II_PIDs)

## First vehicle test and troubleshooting

1. Pass the tests and identify the adapter, port and required baud. Follow [the vehicle checklist](VEHICLE_TEST_CHECKLIST.md).
2. Park outdoors on level ground, apply the parking brake, select Park or Neutral as appropriate, and secure the cable well clear of pedals and steering. Turn the ignition on with the engine off.
3. Run a basic scan. Confirm the adapter reports a protocol and plausible supported PIDs. Compare the result with a known-working scan tool if the protocol, MIL or codes are unexpected.
4. Start the engine normally while parked. Run a small stationary collection, check plausible idle RPM, zero vehicle speed and reasonable coolant temperature for the vehicle's warm-up state. Inspect the CSV and report before a drive.
5. Start the unattended recording while still parked, secure the computer, and leave it alone while driving. Stop only once safely parked. Disconnect the adapter after AutoDiag exits and the ignition is off.

If initialization times out, verify the TTY, documented baud and adapter power. If the initial `0100` probe fails, verify ignition position and adapter support for the vehicle's bus. The ELM protocol ID maps 1/2 to J1850 PWM/VPW, 3 to ISO 9141-2, 4/5 to ISO 14230, and 6–9 to ISO 15765-4 CAN variants. A reported ID and valid PID reply are practical evidence of a live link.

A serial timeout, oversized reply or disconnection ends the run so stale adapter bytes cannot be mistaken for a new reply. Fix the link while parked, identify the TTY again and restart with new output filenames. Repeated malformed or missing telemetry can stop a session even if other measurements were received. An unadvertised PID normally has a blank CSV field. If repeated errors continue, stop physical testing and verify with another compatible scanner.

Stop for a flashing MIL, new vehicle warning, abnormal operation, an unsecured cable, repeated communication errors or implausible values. The 2009 Aveo owner's manual describes the OBD-II malfunction indicator and emissions readiness. [Chevrolet owner’s manual](https://www.chevrolet.com/ownercenter/content/dam/gmownercenter/gmna/dynamic/manuals/2009/chevrolet/aveo/2009_chevrolet_aveo_owners.pdf#page=152)

## Known limitations

Supported measurements, DTC services, freeze frame and readiness vary by ECU, engine and market. The North American owner's manual documents generic OBD-II. Physical compatibility for this particular 2009 Aveo, its adapter and Raspberry Pi OS remains to be checked. For multiple matching payloads, AutoDiag validates the reply and displays the first measurement in adapter order. Headerless replies carry no stable ECU identity. The parser rejects malformed or interleaved numbered messages it cannot separate. Manufacturer-specific enhanced diagnostics, wideband oxygen PIDs, additional freeze-frame values and individual piston performance are outside scope. Physical Bluetooth behavior depends on the host stack and adapter.
