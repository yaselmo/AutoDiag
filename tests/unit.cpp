#include "autodiag/dtc.hpp"
#include "autodiag/obd.hpp"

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
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
