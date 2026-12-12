# Architecture

AutoDiag builds a C++17 core library and Linux executable. The executable owns a single serial session and processes one diagnostic request at a time.

| Module | Responsibility |
| --- | --- |
| `elm327` | Own and lock a Linux TTY, configure the adapter, pace and bound prompt-delimited exchanges, and enforce the query allowlist |
| `obd` | Decode payloads and numbered segments, discover supported PIDs, decode DTCs/readiness/freeze frame and collect samples |
| `dtc` | Look up descriptions in a sorted compiled catalog |
| `output` | Format measurements and faults, write CSV and reports, and accumulate session statistics |
| `main.cpp` | Parse arguments, schedule and stop sampling, dispatch dashboard keys and finalize outputs |

## Transport and decoding

The serial connection uses raw 8N1 with an advisory exclusive lock and restores the previous termios settings when possible. Partial reads and writes share a monotonic deadline. A 32 KiB response cap bounds memory. After a serial timeout, disconnect or oversized response, AutoDiag tears down the session. Restarting opens a fresh session with adapter setup, protocol detection and support discovery.

Adapter setup uses `ATZ`, `ATE0`, `ATL0`, `ATS1`, `ATH0`, `ATSP0` and `ATCAF1`. `0100` establishes communication and `ATDPN` reports the detected protocol. Further bitmap pages are queried only if advertised. The parser unions support across responders, de-duplicates DTCs and takes the first measurement in adapter order after validating the reply. Headerless output cannot reliably attribute replies to specific modules. Replies with invalid framing, lengths or sequencing fail validation. The emulator compatibility switch supports its unusual count-less stored-code output. [ELM327 data sheet](https://www.elmelectronics.com/wp-content/uploads/2017/01/ELM327DS.pdf)

## Scheduling and output

Each exchange has a 50 ms minimum spacing before transmission. Sample delay starts after collection. A sample timestamp marks the start of a group of sequential queries. Sampling halts after a transport failure or three successive degraded samples. CSV flushes each row and preserves available readings in a partial final sample. Reports include diagnostic observations and sample aggregates. Files use exclusive creation.
