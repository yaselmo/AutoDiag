# AutoDiag validation report

**CONDITIONALLY READY for a parked first test on a 2009 Chevrolet Aveo.** Complete the ignition-on scan and parked idle checks before a driving session. Physical hardware compatibility and actual vehicle data quality remain unverified.

## Audit findings and fixes

| Area | Finding | Resolution |
| --- | --- | --- |
| Discovery | Initial bitmap was syntax-checked and discarded. The three original telemetry queries were always sent. | Union bitmap responses, follow advertised pages 20 and 40, expose detected protocol/PIDs, and gate every telemetry and freeze-frame measurement on its relevant bitmap. |
| Diagnostics | The original implementation read only stored DTCs. MIL, readiness, pending/permanent codes and freeze frame were absent. | Added optional `--details` and validated the distinct positive services, code layouts, readiness bits and frame index. Explicit unsupported rejections, positive empty scans, missing data and malformed replies have separate handling. |
| Measurements | Only RPM, speed and coolant were decoded. | Retained original formulas and added the measurements in the user guide, including narrowband oxygen voltage and both fuel status bytes. Unsupported readings display N/A and use empty CSV cells. |
| Serial transport | Single-threaded RAII ownership and bounded exchanges were already in place. A transport fault bypassed reporting, and a long wait could defer shutdown. | Kept TTY restoration, advisory locking and size/deadline bounds. Added interrupt checks, short wait slices, partial sample retention and final report generation on handled errors. No in-session retry across a lost prompt. |
| Polling | A very short sample interval could produce closely spaced commands. Repeated ECU response errors did not stop sampling. | Added 50 ms between commands, capped a sample after three consecutive failed replies, and stopped after three consecutive degraded or empty samples. Usual adapter and ECU response times add to this spacing. |
| Outputs and CLI | Only interactive or fixed-count sampling existed. Reports held the latest sample without statistics. Baud errors were deferred. | Added unattended recording, periodic stored-code checks, online statistics, failure and missing counts, millisecond UTC timestamps, early CLI validation and exclusive output creation. |
| Test harness | Fixtures advertised PIDs they never implemented. The packaged emulator PTY could race its initialization. | Corrected bitmap fixtures, added command-sequence and failure coverage, and waited for the emulator to become active before launching the executable. |
| Workspace | The root has older executable, build and sample output artifacts. The supplied `.git` directory is empty. | Used fresh out-of-tree build directories for validation and documented a clean build path. Git history/status could not be audited. |

## Transmit review

The entire production path writes through one private ELM327 exchange. Adapter-side commands are `ATZ`, `ATE0`, `ATL0`, `ATS1`, `ATH0`, `ATSP0`, `ATCAF1` and `ATDPN`. `ATZ` resets the adapter during startup. Protocol auto-detection may perform the bus initialization required by the adapter.

The read-only vehicle allowlist covers Mode 01 PIDs `00 01 03 04 05 06 07 08 09 0B 0C 0D 0F 10 11 14–1B 1F 20 2F 40 42`, Mode 02 frame 00 PIDs `00 02 05 0C 0D`, and DTC Modes `03 07 0A`. Startup and discovery run by default. `--details` enables additional fault and freeze-frame queries. There is no interface for arbitrary frames, fault clearing, ECU resets or writes, actuator tests, engine control, or diagnostics aimed at braking, steering, airbags or immobilizers. [ELM327 data sheet](https://www.elmelectronics.com/wp-content/uploads/2017/01/ELM327DS.pdf)

## Executed checks

| Check | Result |
| --- | --- |
| GNU C++ 16.2.1 Release build with `-Wall -Wextra -Wpedantic` | Completed without compiler warnings |
| C++ decode tests | Passed. Covered DTC classes, counted/legacy/emulator layouts, multi-response/segmented replies, malformed input, negative replies, scaling, freeze-frame indexing and rejection of a write-service query |
| Scripted PTY integration | Passed. Covered exact command sequences, multiresponder and chained bitmap discovery, optional diagnostics, partial/fragmented serial replies, serial timeout/disconnect, new session after failure, CSV/report generation, invalid arguments, terminal restoration, dashboard controls, repeated ECU-error cutoff and Ctrl+C |
| Packaged ELM327-emulator 4.0.0 | Passed. Empty and populated scans, two samples, CSV and report through the emulator's real Linux PTY. The initial race was addressed by waiting for the emulator thread |
| AddressSanitizer and UndefinedBehaviorSanitizer | All three suites passed with `ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1`. LeakSanitizer with leak detection enabled failed to initialize in this environment and provided no leak verdict |
| GCC static analyzer | `-fanalyzer -Werror` build completed without diagnostics |
| Physical vehicle and host devices | No physical adapter, Aveo, Bluetooth link or Raspberry Pi OS target was used |

## Known limitations and hardware validation

- The parser cannot reliably distinguish ECU identities in headerless output or reassemble ambiguous interleaved data. Where a reply contains multiple valid measurements, it uses the first in adapter order. An invalid constituent reply can cause the entire request to be marked unavailable.
- `NO DATA` alone cannot distinguish unsupported service, missing freeze frame or a nonresponding ECU. Optional Mode 07/0A support varies. Freeze frame is limited to frame 0 and a small PID subset. Wideband oxygen PIDs and enhanced manufacturer-specific data remain outside scope.
- A lost serial link requires a new invocation and new filenames. AutoDiag preserves data already written and attempts a report after handled errors. Files are not guaranteed against power loss or hard termination.
- The owner's manual for the North American 2009 Aveo describes OBD-II emissions monitoring. Generic protocol detection, stored codes and common engine telemetry are expected on a compliant matching variant with a compatible adapter. Engine, market and ECU affect protocol, supported PIDs and optional functions. Verify protocol, bitmap, code/readiness agreement, idle RPM/coolant and stationary logging on the actual car. Confirm serial or Bluetooth operation on the chosen host. Low-quality clones can advertise capabilities they do not implement. [Chevrolet owner’s manual](https://www.chevrolet.com/ownercenter/content/dam/gmownercenter/gmna/dynamic/manuals/2009/chevrolet/aveo/2009_chevrolet_aveo_owners.pdf#page=152)

## Exact first-run commands

Run from the repository root. Set the port to the actual adapter TTY, use new filenames and follow the [parked procedure](VEHICLE_TEST_CHECKLIST.md).

```sh
cmake -S . -B build-vehicle -DCMAKE_BUILD_TYPE=Release
cmake --build build-vehicle --parallel
ctest --test-dir build-vehicle --output-on-failure

port=/dev/ttyUSB0
./build-vehicle/autodiag "$port" --details --report aveo-koeo.txt
./build-vehicle/autodiag "$port" --samples 5 --interval-ms 2000 --csv aveo-idle.csv --report aveo-idle.txt
./build-vehicle/autodiag "$port" --record --interval-ms 2000 --csv aveo-drive.csv --report aveo-drive.txt
```
