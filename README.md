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
