# First vehicle test checklist

Vehicle: 2009 Chevrolet Aveo. Before testing, record the market, engine configuration if known, adapter model and connection type, serial device and baud.

- [ ] Build and run CTest as described in the [user guide](USER_GUIDE.md). Expect the unit and scripted PTY suites to pass. Run the packaged emulator smoke test when available. Stop if a test fails.
- [ ] Park on level ground outdoors, apply the parking brake and select Park or Neutral as appropriate. With ignition off, identify the OBD-II connector and connect the adapter. Secure the adapter, cable and computer away from pedals, steering and airbag deployment paths. Stop if anything is loose or obstructs the driver.
- [ ] Identify the Linux serial port and check user permissions. Close competing scanners. For Bluetooth, confirm Classic SPP pairing and the correct RFCOMM channel.
- [ ] Switch ignition on with the engine off. Run `./build-vehicle/autodiag "$port"` with the actual port. Expect an ELM protocol ID and advertised Mode 01 PIDs. Stop and investigate if adapter initialization or discovery fails.
- [ ] Run `./build-vehicle/autodiag "$port" --details --report aveo-koeo.txt`. Expect a stored-code result or an explicit problem reading it. Compare ECU MIL/readiness where available. Optional modes may be unavailable. Save the report and leave codes intact.
- [ ] Start the engine normally while safely parked outdoors. Stop for warning lights beyond normal startup behavior, a flashing MIL, unusual operation or an unsecured cable.
- [ ] Run `./build-vehicle/autodiag "$port" --live --interval-ms 2000`. Expect plausible idle RPM if advertised, zero speed when stationary and temperature consistent with the warm-up state if available. Press **q** while parked. Investigate unexpected readings before continuing.
- [ ] Record five stationary samples with `./build-vehicle/autodiag "$port" --samples 5 --interval-ms 2000 --csv aveo-idle.csv --report aveo-idle.txt`. Expect UTC rows, units in column names, blank fields for unavailable data, and non-fabricated statistics. Stop if the primary scan or required readings repeatedly fail.
- [ ] After the stationary test passes, start `./build-vehicle/autodiag "$port" --record --interval-ms 2000 --csv aveo-drive.csv --report aveo-drive.txt` before moving. Secure the computer and leave controls untouched during the drive. If there is a problem, pull over safely before inspecting equipment. End with **Ctrl+C** once parked.
- [ ] Review the CSV row count and timestamps, session duration, available sensor statistics, observed codes, communication failures and missing counts. Treat the output as observations. Investigate frequent gaps or new symptoms before further tests.
- [ ] Confirm AutoDiag has exited and outputs are readable. Switch ignition off. Unplug the adapter and remove the cable. If using RFCOMM, release the binding after the application exits.
