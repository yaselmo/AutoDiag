# AutoDiag

AutoDiag reads generic OBD-II through an ELM327-compatible Linux serial adapter. Scan emissions-related codes, check readiness, view supported live measurements, or record a drive with CSV and a text report.

## Install dependencies

AutoDiag requires a Linux serial device, a C++17 compiler, CMake 3.16 or newer, and Python 3 to run the integration tests. The executable uses the system C/C++ libraries.

Arch Linux:

```sh
sudo pacman -S --needed git base-devel cmake python
```

Raspberry Pi OS, Debian or Ubuntu:

```sh
sudo apt update
sudo apt install git build-essential cmake python3
```

## Build and test

From the repository root:

```sh
cmake -S . -B build-vehicle -DCMAKE_BUILD_TYPE=Release
cmake --build build-vehicle --parallel
ctest --test-dir build-vehicle --output-on-failure
./build-vehicle/autodiag --help
```

The default test suite includes a self-contained serial emulator. The [user guide](USER_GUIDE.md) explains how to add the optional ELM327-emulator smoke test.

## Run AutoDiag

With the vehicle parked and the ignition on with the engine off, replace the example port with your adapter's serial device. For USB device discovery, check `/dev/serial/by-id/`.

```sh
./build-vehicle/autodiag /dev/ttyUSB0 --details
```

For an example that builds, tests and runs without vehicle hardware, run the commands in **Build and test**. The serial integration test launches AutoDiag against a simulated adapter.

AutoDiag uses read-only diagnostic services. The software tests use emulators. Start the vehicle checks while parked and verify the actual ECU and adapter before recording any drive.

- [User guide](USER_GUIDE.md)
- [First vehicle test checklist](VEHICLE_TEST_CHECKLIST.md)
- [Validation report](VALIDATION_REPORT.md)
- [Architecture](docs/architecture.md)

## Capture a diagnostic reply

For the 2009 Aveo with a 115200-baud FTDI/ELM327 adapter, replace the example TTY with your device. With the vehicle safely parked, run:

```sh
./build-vehicle/autodiag /dev/ttyUSB0 --baud 115200 --details --debug-raw \
  > aveo-diagnostics.log 2> aveo-adapter-raw.log
```

`--debug-raw` records bytes actually written to and read from the serial adapter on stderr. Consecutive RX lines can belong to one response. The capture includes echoes when present, escaped line endings (`\r`, `\n`), the `>` prompt and any bytes received before a timeout. This option does not change the queries sent to the vehicle.

The CAN parser uses the ELM327's declared ISO-TP payload length. It accepts recognized uniform padding at the end of the last numbered segment and validates frame sizes, sequence order and DTC counts. Tests reproduce a padded five-code reply for Modes 03, 07 and 0A. The Aveo's actual reply format and decoded codes still require a parked retest. If a scan fails again, retain the complete trace, including the replies to `ATDPN`, `03`, `07` and `0A`. [ELM327 data sheet](https://www.elmelectronics.com/wp-content/uploads/2020/05/ELM327DSL.pdf#page=44)

## Offline guidance and terminal dashboard

Use `--details` for offline explanations and inspection guidance of covered codes. Add `--gm` to enable the scoped GM entries. Codes describe ECU observations, and the guidance identifies inspections to consider. [Catalog licensing and sources](docs/dtc-data.md)

The default build retains the classic terminal dashboard. To use the FTXUI 6 dashboard, install FTXUI with a CMake package visible to your compiler, or let CMake fetch the pinned release during configuration.

```sh
cmake -S . -B build-tui -DAUTODIAG_BUILD_TUI=ON -DAUTODIAG_FETCH_FTXUI=ON
cmake --build build-tui --parallel
ctest --test-dir build-tui --output-on-failure
./build-tui/autodiag --live --demo
./build-tui/autodiag /dev/ttyUSB0 --baud 115200 --live
```

Use **Tab** or **1–5** to change pages and the arrow keys to scroll. Press **p** to pause, **r** to rescan, **w** to start or stop recording in `logs/`, **c** to disconnect or reconnect, and **q** to quit. Startup recording can also use `--csv PATH` and `--report PATH`. Use `--classic-live` to open the original dashboard from an FTXUI-enabled build. The optional packaged emulator test also exercises the FTXUI dashboard when both dependencies are enabled.

## Qt 6 desktop application

Install Qt 6.4 or later and its Quick, Quick Controls, Quick Dialogs, Quick Shapes and SerialPort modules. These packages are in addition to the CLI build dependencies above.

Arch Linux:

```sh
sudo pacman -S --needed qt6-base qt6-declarative qt6-serialport
```

Debian 12+, Ubuntu 24.04+, or Raspberry Pi OS with Qt 6.4+:

```sh
sudo apt install qt6-base-dev qt6-declarative-dev libqt6serialport6-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-controls \
  qml6-module-qtquick-templates qml6-module-qtquick-layouts qml6-module-qtqml-workerscript \
  qml6-module-qtquick-dialogs qml6-module-qtquick-shapes
```

Build and try the desktop with simulated data:

```sh
cmake -S . -B build-gui -DAUTODIAG_BUILD_GUI=ON
cmake --build build-gui --parallel
ctest --test-dir build-gui --output-on-failure
./build-gui/autodiag-gui --demo
```

[Demo dashboard](docs/screenshots/desktop-demo.png) · [Compact dashboard](docs/screenshots/dashboard-compact.png) · [Diagnostics](docs/screenshots/diagnostics.png) · [Live sensors](docs/screenshots/live-sensors.png) · [Graphs](docs/screenshots/graphs.png)

To capture every desktop page with a short simulated recording:

```sh
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  ./build-gui/autodiag-gui --demo --capture-pages docs/screenshots
```

For an adapter connection, open **Settings**, choose the discovered serial port or enter the path, set the baud rate and select **Connect adapter**. **Recording** saves CSV and a text report to the chosen directory. **Session history** groups, previews and exports saved CSVs and reports. **Graphs** overlays sensors with the same unit. **Debug console** searches and exports retained serial traffic.

Both interfaces use the same serial worker, PID decoding, diagnostic guidance and CSV writer. The demo generates synthetic data and opens no serial device. The FTXUI and Qt builds can be enabled independently.

To enable the packaged emulator tests for an interface, set `-DAUTODIAG_ELM_EMULATOR_PYTHON=/absolute/path/to/venv/bin/python` when configuring that build. The guide covers installing the [optional emulator](USER_GUIDE.md#requirements-and-installation).
