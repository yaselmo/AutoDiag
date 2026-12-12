#include "autodiag/dtc.hpp"
#include "autodiag/obd.hpp"
#include "autodiag/output.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

using namespace autodiag;

void check(bool condition, const char* description) {
    if (!condition) {
        throw std::runtime_error(description);
    }
}

template <typename Callback>
void rejects(Callback callback, const char* description) {
    try {
        callback();
    } catch (const ResponseError&) {
        return;
    }
    throw std::runtime_error(description);
}

void testDtcs() {
    check(decodeDtc(0x03, 0x00) == "P0300", "Powertrain decoding");
    check(decodeDtc(0x52, 0xAF) == "C12AF", "Chassis decoding");
    check(decodeDtc(0xA0, 0x01) == "B2001", "Body decoding");
    check(decodeDtc(0xC1, 0x01) == "U0101", "Network decoding");
    check(describeDtc("P0420").find("Catalyst") != std::string_view::npos, "Catalog lookup");
    check(describeDtc("B3999").find("unavailable") != std::string_view::npos, "Unknown code");

    check(parseStoredDtcs("03\r43 00\r", DtcLayout::Counted).empty(), "Empty CAN scan");
    check(parseStoredDtcs("43 00 00 00 00 00 00", DtcLayout::Legacy).empty(), "Padded legacy empty scan");
    check(parseStoredDtcs("43 03 00 01 71 04 20", DtcLayout::Legacy) ==
          std::vector<std::string>{"P0300", "P0171", "P0420"}, "Legacy scan");
    check(parseStoredDtcs("SEARCHING...\r43 01 03 00 00 00\r4301C101\r43 01 03 00", DtcLayout::Counted) ==
          std::vector<std::string>{"P0300", "U0101"}, "Multiple CAN replies and deduplication");
    check(parseStoredDtcs("00A\r0: 43 04 01 71 03 00\r1: 04 20 C1 01\r", DtcLayout::Counted) ==
          std::vector<std::string>{"P0171", "P0300", "P0420", "U0101"}, "Multiline CAN scan");

    const std::vector<std::string> fiveCodes{"P0171", "P0300", "P0420", "U0101", "P0118"};
    for (const auto query : {Query::StoredDtc, Query::PendingDtc, Query::PermanentDtc}) {
        const std::string service = query == Query::StoredDtc ? "43" :
            (query == Query::PendingDtc ? "47" : "4A");
        const auto frames = "00C\r0: " + service + " 05 01 71 03 00\r1: 04 20 C1 01 01 18";
        for (const auto* suffix : {"", " 00", " CC", " AA", " 55", " FF"}) {
            check(parseStoredDtcs(frames + suffix, DtcLayout::Counted, query) == fiveCodes,
                  "Five DTCs in a numbered CAN response");
        }
        check(parseStoredDtcs(frames + " 00\r" + frames + " CC\r" + service + " 01 01 71",
                              DtcLayout::Counted, query) == fiveCodes, "Sequential multi-ECU replies");
        rejects([&] { parseStoredDtcs(frames + " 01", DtcLayout::Counted, query); },
                "Accepted arbitrary excess data");
        rejects([&] { parseStoredDtcs(frames + " 00 00", DtcLayout::Counted, query); },
                "Accepted oversized continuation");
    }
    check(parseStoredDtcs("00A\r0: 43 04 01 71 03 00\r1: 04 20 C1 01 CC CC CC",
                          DtcLayout::Counted).size() == 4, "Uniform multi-byte padding");
    rejects([] { parseStoredDtcs("00A\r0: 43 04 01 71 03 00\r1: 04 20 C1 01 CC 00 CC",
                                DtcLayout::Counted); }, "Accepted mixed padding");
    rejects([] { parseStoredDtcs("00C\r0: 43 05 01 71 03\r1: 00 04 20 C1 01 01 18",
                                DtcLayout::Counted); }, "Accepted short first frame");
    rejects([] { parseStoredDtcs("00C\r0: 43 05 01 71 03 00\r1: 04 20 C1 01 01",
                                DtcLayout::Counted); }, "Accepted short final payload");
    rejects([] { parseStoredDtcs("00C\r0: 43 06 01 71 03 00\r1: 04 20 C1 01 01 18 00",
                                DtcLayout::Counted); }, "Used transport padding to satisfy DTC count");
    rejects([] { parseStoredDtcs("00C\r0: 43 05 01 71 03 00\r00C\r0: 43 05 01 71 03 00",
                                DtcLayout::Counted); }, "Accepted interleaved headerless responses");
    check(parseStoredDtcs("7F 07 11\r47 01 01 71", DtcLayout::Counted, Query::PendingDtc) ==
          std::vector<std::string>{"P0171"}, "Unsupported ECU does not hide another ECU's codes");

    check(parseStoredDtcs("09 43 03 00 01 71 04\r20 C1 01 00 00 00 00", DtcLayout::Emulator) ==
          std::vector<std::string>{"P0300", "P0171", "P0420", "U0101"}, "Emulator multiline scan");
    rejects([] { parseStoredDtcs("09 43 03 00 01 71 04", DtcLayout::Emulator); },
            "Accepted incomplete emulator payload");

    rejects([] { parseStoredDtcs("NO DATA", DtcLayout::Counted); }, "NO DATA reported as a clean scan");
    rejects([] { parseStoredDtcs("43 02 03 00", DtcLayout::Counted); }, "Accepted wrong DTC count");
    rejects([] { parseStoredDtcs("43 01 00 00", DtcLayout::Counted); }, "Accepted missing counted DTC");
    rejects([] { parseStoredDtcs("43000300", DtcLayout::Counted); }, "Accepted extra DTC");
    rejects([] { parseStoredDtcs("43 01 03 ZZ", DtcLayout::Counted); }, "Accepted malformed hex");
    rejects([] { parseStoredDtcs("43 01 03 00 blurb", DtcLayout::Counted); }, "Accepted garbage suffix");
    rejects([] { parseStoredDtcs("7F 03 11", DtcLayout::Counted); }, "Accepted negative ECU reply");
    rejects([] { parseStoredDtcs("008\r0: 43 03 01 71 03 00\r2: 04 20", DtcLayout::Counted); },
            "Accepted missing CAN segment");
    rejects([] { parseStoredDtcs("008\r0: 43 03 01 71 03 00", DtcLayout::Counted); },
            "Accepted truncated CAN payload");
}

void testGuidance() {
    check(!faultGuide("P1133") && faultGuide("P1133", VehicleFamily::GM), "OEM code scope");
    check(!faultGuide("P3999"), "Unknown guide");
    DiagnosticSnapshot snapshot;
    snapshot.confirmed.codes = {"P0171"};
    snapshot.pending.codes = {"P0171", "P3999"};
    snapshot.freeze.codes = {"P0171"};
    snapshot.freeze.rpm = 800;
    Sample live{};
    live.readings[10].value = 14;
    auto text = diagnosticGuidance(snapshot, live);
    check(text.find("800 rpm") != std::string::npos && text.find("+14") == std::string::npos,
          "Matching freeze-frame evidence, with no closed-loop evidence");
    live.readings[21].value = 2;
    text = diagnosticGuidance(snapshot, live);
    check(text.find("+14%") != std::string::npos && text.find("hypotheses") != std::string::npos,
          "Qualified fuel-trim evidence");
}

void testLive() {
    check(parseSensor("010C\r410c1af9\r", Query::Rpm) == 1726.25, "RPM scaling");
    check(parseSensor("41 0C FF FF", Query::Rpm) == 16383.75, "Maximum RPM");
    check(parseSensor("41 0D 00\r41 0D 55", Query::Speed) == 0, "First ECU speed including zero");
    check(parseSensor("41 05 28", Query::Coolant) == 0, "Coolant offset");
    check(parseSensor("41 05 00", Query::Coolant) == -40, "Negative coolant temperature");
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
    check(near(parseSensor("41 04 80", Query::Load), 12800.0 / 255), "Load scaling");
    check(parseSensor("41 11 FF", Query::Throttle) == 100, "Throttle percentage");
    check(parseSensor("41 0F 19", Query::Intake) == -15, "Intake temperature");
    check(parseSensor("41 0B 64", Query::Map) == 100, "MAP kPa");
    check(near(parseSensor("41 10 04 D2", Query::Maf), 12.34), "MAF g/s");
    check(parseSensor("41 2F 00", Query::FuelLevel) == 0, "Fuel level");
    check(parseSensor("41 06 00", Query::ShortTrim1) == -100, "Short-term trim");
    check(near(parseSensor("41 09 FF", Query::LongTrim2), 99.21875), "Long-term trim");
    check(near(parseSensor("41 14 C8 FF", Query::Oxygen1), 1), "Narrowband oxygen voltage");
    check(near(parseSensor("41 14 FF FF", Query::Oxygen1), 1.275), "Maximum oxygen voltage");
    check(parseSensor("41 14 00 FF", Query::Oxygen1) == 0, "Zero oxygen voltage");
    for (unsigned status = 1; status <= 16; status *= 2) {
        constexpr char hex[] = "0123456789ABCDEF";
        std::string reply = "41 03 00 00";
        reply[6] = reply[9] = hex[status >> 4];
        reply[7] = reply[10] = hex[status & 0xF];
        check(parseSensor(reply, Query::FuelStatus, 0) == status &&
              parseSensor(reply, Query::FuelStatus, 1) == status, "Fuel status bit");
    }
    rejects([] { parseSensor("41 03 03 00", Query::FuelStatus); }, "Combined fuel status bits");
    rejects([] { parseSensor("41 03 20 00", Query::FuelStatus); }, "Reserved fuel status bit");
    check(parseSensor("41 03 02 10", Query::FuelStatus, 1) == 16, "Second fuel status");
    rejects([] { parseSensor("41 03 02 00", Query::FuelStatus, 1); }, "Absent fuel system");
    check(near(parseSensor("41 42 30 39", Query::Voltage), 12.345), "Control module voltage");
    check(parseSensor("41 1F FF FF", Query::Runtime) == 65535, "Engine runtime");
    check(parseSensor("42 0C 00 0C 80", Query::FreezeRpm) == 800, "Freeze frame RPM");
    rejects([] { parseSensor("42 0C 01 0C 80", Query::FreezeRpm); }, "Wrong freeze frame");
    check(parseStoredDtcs("47 01 01 71", DtcLayout::Counted, Query::PendingDtc) ==
        std::vector<std::string>{"P0171"}, "Pending code");
    check(parseStoredDtcs("4A 01 04 20", DtcLayout::Counted, Query::PermanentDtc) ==
        std::vector<std::string>{"P0420"}, "Permanent code");
    try {
        wireCommand(static_cast<Query>(4));
        throw std::runtime_error("Dangerous query accepted");
    } catch (const std::logic_error&) {
    }
    rejects([] { parseSensor("41 05", Query::Coolant); }, "Accepted truncated PID");
    rejects([] { parseSensor("41 05 28", Query::Speed); }, "Accepted wrong PID");
    rejects([] { parseSensor("CAN ERROR", Query::Speed); }, "Accepted adapter failure");
    rejects([] { parseSensor("7F 01 12", Query::Speed); }, "Accepted denied PID");
}

}  // namespace

int main() {
    try {
        testDtcs();
        testLive();
        testGuidance();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
