#include "autodiag/obd.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <utility>
#include <sstream>
#include <iomanip>

namespace autodiag {
namespace {

using Bytes = std::vector<std::uint8_t>;

unsigned hexNumber(std::string_view text) {
    unsigned value = 0;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value, 16);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw ResponseError("Invalid hexadecimal ECU response");
    }
    return value;
}

Bytes decodeBytes(std::string_view text) {
    if (text.empty() || text.size() % 2 != 0) {
        throw ResponseError("Incomplete ECU byte");
    }
    Bytes bytes;
    for (std::size_t offset = 0; offset < text.size(); offset += 2) {
        bytes.push_back(static_cast<std::uint8_t>(hexNumber(text.substr(offset, 2))));
    }
    return bytes;
}

bool isCanPadding(Bytes::const_iterator first, Bytes::const_iterator last) {
    const auto fill = *first;
    // Recognize uniform fill only. Arbitrary excess bytes may be a framing error.
    switch (fill) {
    case 0x00: case 0x55: case 0xAA: case 0xCC: case 0xFF:
        return std::all_of(first, last, [fill](auto byte) { return byte == fill; });
    default:
        return false;
    }
}

std::vector<Bytes> payloads(std::string_view reply, std::string_view echo) {
    std::vector<Bytes> messages;
    Bytes assembled;
    unsigned expectedLength = 0;
    unsigned sequence = 0;

    while (!reply.empty()) {
        const auto end = reply.find_first_of("\r\n");
        std::string line;
        for (unsigned char c : reply.substr(0, end)) {
            if (!std::isspace(c)) {
                line += static_cast<char>(std::toupper(c));
            }
        }
        reply.remove_prefix(end == std::string_view::npos ? reply.size() : end + 1);
        if (line.compare(0, 12, "SEARCHING...") == 0) {
            line.erase(0, 12);
        }
        if (line.empty() || line == echo || (line == "BUSINIT:OK" || line == "BUSINIT:...OK")) {
            continue;
        }
        if (line == "NODATA") {
            throw ResponseError("No data returned by the ECU");
        }
        if (line == "UNABLETOCONNECT" || line == "STOPPED" || line == "BUSERROR" ||
            line == "CANERROR" || line == "BUFFERFULL" || line == "DATAERROR" ||
            line == "BUSINIT:ERROR" || line == "BUSINIT:...ERROR" || line == "?") {
            throw ResponseError("ELM327 reported " + line);
        }

        if (line.size() == 3 && expectedLength == 0) {
            expectedLength = hexNumber(line);
            sequence = 0;
            if (expectedLength <= 7) {
                throw ResponseError("Invalid CAN multi-frame payload length");
            }
            continue;
        }

        if (expectedLength != 0) {
            if (line.size() < 4 || line[1] != ':' ||
                hexNumber(std::string_view(line).substr(0, 1)) != sequence) {
                throw ResponseError("Missing or out-of-order CAN response segment");
            }
            const auto segment = decodeBytes(std::string_view(line).substr(2));
            // CAF1 prints at most six payload bytes in the first Classic CAN
            // frame (two PCI bytes) and seven in each continuation (one PCI byte).
            const std::size_t capacity = assembled.empty() ? 6 : 7;
            const auto remaining = expectedLength - assembled.size();
            if (segment.size() > capacity || segment.size() < std::min(capacity, remaining)) {
                throw ResponseError("Invalid CAN response segment size");
            }
            const auto used = std::min(remaining, segment.size());
            if (segment.size() > used &&
                !isCanPadding(segment.begin() + used, segment.end())) {
                throw ResponseError("CAN payload exceeds declared length without recognized final padding");
            }
            assembled.insert(assembled.end(), segment.begin(), segment.begin() + used);
            sequence = (sequence + 1) % 16;
            if (assembled.size() == expectedLength) {
                messages.push_back(std::move(assembled));
                assembled.clear();
                expectedLength = 0;
            }
            continue;
        }
        messages.push_back(decodeBytes(line));
    }

    if (expectedLength != 0) {
        throw ResponseError("Incomplete CAN payload");
    }
    if (messages.empty()) {
        throw ResponseError("Empty ECU response");
    }
    return messages;
}

std::vector<Bytes> emulatorDtcs(std::vector<Bytes> frames) {
    std::vector<Bytes> messages;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const auto& first = frames[i];
        // This emulator strips ISO-TP PCI bytes, exposing the length's low byte
        // on the first frame and leaving zero padding on continuation frames.
        if (first.size() != 7 || first[0] <= 7 || first[1] != 0x43 ||
            first[0] == 0x43 || first[0] == 0x7F) {
            messages.push_back(first);
            continue;
        }
        const std::size_t length = first[0];
        Bytes message(first.begin() + 1, first.end());
        while (message.size() < length) {
            if (++i == frames.size() || frames[i].size() != 7) {
                throw ResponseError("Incomplete emulator DTC payload");
            }
            const auto& frame = frames[i];
            const auto used = std::min(frame.size(), length - message.size());
            if (std::any_of(frame.begin() + used, frame.end(), [](auto byte) { return byte != 0; })) {
                throw ResponseError("Invalid emulator Mode 03 padding");
            }
            message.insert(message.end(), frame.begin(), frame.begin() + used);
        }
        messages.push_back(std::move(message));
    }
    return messages;
}

void rejectNegative(const Bytes& data, unsigned service) {
    if (data.size() == 3 && data[0] == 0x7F && data[1] == service) {
        constexpr char hex[] = "0123456789ABCDEF";
        std::string code{hex[data[2] >> 4], hex[data[2] & 15]};
        if (data[2] == 0x11 || data[2] == 0x12 || data[2] == 0x31) {
            throw Unsupported("ECU reports service or parameter unsupported (NRC 0x" + code + ")");
        }
        throw ResponseError("ECU rejected the request (NRC 0x" + code + ")");
    }
}

}  // namespace

std::string decodeDtc(std::uint8_t first, std::uint8_t second) {
    constexpr char types[] = "PCBU";
    constexpr char hex[] = "0123456789ABCDEF";
    return {types[first >> 6], hex[(first >> 4) & 3], hex[first & 15],
            hex[second >> 4], hex[second & 15]};
}

std::vector<std::string> parseStoredDtcs(std::string_view reply, DtcLayout layout, Query query) {
    const bool can = layout == DtcLayout::Counted;
    const auto service = static_cast<unsigned>(query);
    auto messages = payloads(reply, wireCommand(query));
    if (layout == DtcLayout::Emulator && query == Query::StoredDtc) {
        messages = emulatorDtcs(std::move(messages));
    }
    std::vector<std::string> codes;
    std::string unsupported;
    bool positive = false;
    for (const auto& data : messages) {
        try {
            rejectNegative(data, service);
        } catch (const Unsupported& error) {
            unsupported = error.what();
            continue;
        }
        if (data.front() != 0x40 + service) {
            throw ResponseError("Unexpected diagnostic service in DTC response");
        }
        positive = true;
        // Some adapters emit the CAN empty response regardless of protocol.
        if (data.size() == 2 && data[1] == 0) {
            continue;
        }
        const std::size_t offset = can ? 2 : 1;
        if (data.size() < offset || (!can && data.size() == 1) ||
            (data.size() - offset) % 2 != 0) {
            throw ResponseError("Invalid DTC payload length");
        }
        const auto pairs = (data.size() - offset) / 2;
        const auto count = can ? static_cast<std::size_t>(data[1]) : pairs;
        if (count > pairs) {
            throw ResponseError("DTC response has fewer code slots than advertised");
        }
        for (std::size_t i = 0; i < pairs; ++i) {
            const auto first = data[offset + 2 * i];
            const auto second = data[offset + 2 * i + 1];
            if (first == 0 && second == 0) {
                if (can && i < count) {
                    throw ResponseError("Missing DTC within advertised DTC count");
                }
                continue;
            }
            if (i >= count) {
                throw ResponseError("Nonzero DTC beyond advertised DTC count");
            }
            auto code = decodeDtc(first, second);
            if (std::find(codes.begin(), codes.end(), code) == codes.end()) {
                codes.push_back(std::move(code));
            }
        }
    }
    if (!positive && !unsupported.empty()) {
        throw Unsupported(unsupported);
    }
    return codes;
}

namespace {

std::vector<Bytes> pidData(std::string_view reply, Query query, std::size_t size) {
    const auto id = static_cast<unsigned>(query);
    const bool freeze = id > 0xFFFF;
    const unsigned mode = freeze ? 2 : 1;
    const unsigned pid = (freeze ? id >> 8 : id) & 0xFF;
    const std::size_t offset = freeze ? 3 : 2;
    auto messages = payloads(reply, wireCommand(query));
    for (auto& data : messages) {
        rejectNegative(data, mode);
        if (data.size() != size + offset || data[0] != 0x40 + mode || data[1] != pid ||
            (freeze && data[2] != 0)) {
            throw ResponseError("Unexpected PID payload for " + wireCommand(query));
        }
        data.erase(data.begin(), data.begin() + offset);
    }
    return messages;
}

void mergePids(std::array<bool, 97>& supported, const std::vector<Bytes>& messages, unsigned base) {
    for (const auto& data : messages) {
        for (unsigned bit = 0; bit < 32; ++bit) {
            supported[base + bit + 1] |= (data[bit / 8] & (0x80 >> (bit % 8))) != 0;
        }
    }
}

std::string readinessText(const Bytes& data) {
    constexpr const char* common[] = {"Misfire", "Fuel system", "Comprehensive components"};
    constexpr const char* spark[] = {"Catalyst", "Heated catalyst", "EVAP", "Secondary air",
        "A/C refrigerant", "Oxygen sensor", "Oxygen sensor heater", "EGR/VVT"};
    constexpr const char* compression[] = {"NMHC catalyst", "NOx/SCR", nullptr, "Boost pressure",
        nullptr, "Exhaust gas sensor", "PM filter", "EGR/VVT"};
    std::ostringstream text;
    text << "MIL " << (data[0] & 0x80 ? "ON" : "OFF") << ", "
         << (data[0] & 0x7F) << " confirmed DTC(s)";
    const auto monitor = [&](const char* name, bool supported, bool incomplete) {
        if (name) {
            text << "\n  " << name << ": " <<
                (supported ? (incomplete ? "incomplete" : "complete") : "unsupported");
        }
    };
    for (unsigned bit = 0; bit < 3; ++bit) {
        monitor(common[bit], data[1] & (1 << bit), data[1] & (0x10 << bit));
    }
    const auto& names = data[1] & 8 ? compression : spark;
    for (unsigned bit = 0; bit < 8; ++bit) {
        monitor(names[bit], data[2] & (1 << bit), data[3] & (1 << bit));
    }
    return text.str();
}

}  // namespace

double parseSensor(std::string_view reply, Query query, unsigned channel) {
    const auto id = static_cast<unsigned>(query);
    const bool oxygen = query >= Query::Oxygen1 && query <= Query::Oxygen8;
    const bool twoBytes = oxygen || query == Query::FuelStatus || query == Query::Rpm ||
        query == Query::FreezeRpm || query == Query::Maf || query == Query::Voltage ||
        query == Query::Runtime;
    const auto decoded = pidData(reply, query, twoBytes ? 2 : 1);
    const auto& data = decoded.front();
    const double a = data[0];
    const double word = 256 * a + (twoBytes ? data[1] : 0);
    if (oxygen) {
        return a / 200;
    }
    switch (query) {
    case Query::Rpm: case Query::FreezeRpm: return word / 4;
    case Query::Coolant: case Query::Intake: case Query::FreezeCoolant: return a - 40;
    case Query::Speed: case Query::Map: case Query::FreezeSpeed: return a;
    case Query::Load: case Query::Throttle: case Query::FuelLevel: return a * 100 / 255;
    case Query::ShortTrim1: case Query::ShortTrim2: case Query::LongTrim1:
    case Query::LongTrim2: return (a - 128) * 100 / 128;
    case Query::Maf: return word / 100;
    case Query::Voltage: return word / 1000;
    case Query::Runtime: return word;
    case Query::FuelStatus: {
        const auto status = data.at(channel);
        switch (status) {
        case 0: throw Unsupported("Fuel system status unavailable for this channel");
        case 1: case 2: case 4: case 8: case 16: return status;
        default: throw ResponseError("Invalid fuel system status byte");
        }
    }
    default: throw std::logic_error("Query is not a live sensor: " + std::to_string(id));
    }
}

Diagnostics::Diagnostics(Elm327& adapter, bool legacyDtc) : adapter_(adapter) {
    mergePids(supported_, pidData(adapter_.request(Query::SupportedPids), Query::SupportedPids, 4), 0);
    protocol_ = adapter_.protocol();
    dtcLayout_ = legacyDtc ? DtcLayout::Emulator :
        (protocol_ >= '6' ? DtcLayout::Counted : DtcLayout::Legacy);
    try {
        if (supported_[32]) {
            mergePids(supported_, pidData(adapter_.request(Query::Supported20), Query::Supported20, 4), 32);
        }
        if (supported_[64]) {
            mergePids(supported_, pidData(adapter_.request(Query::Supported40), Query::Supported40, 4), 64);
        }
    } catch (const ResponseError& error) {
        discoveryWarning_ = error.what();
    }
}

std::string Diagnostics::discovery() const {
    std::ostringstream text;
    text << "Advertised Mode 01 PIDs (through 60 hex):";
    for (unsigned pid = 1; pid < supported_.size(); ++pid) {
        if (supported_[pid]) {
            text << ' ' << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << pid;
        }
    }
    if (!discoveryWarning_.empty()) {
        text << "\nPID discovery incomplete: " << discoveryWarning_;
    }
    return text.str();
}

std::vector<std::string> Diagnostics::scan(Query query) {
    const auto layout = dtcLayout_ == DtcLayout::Emulator && query != Query::StoredDtc ?
        (protocol_ >= '6' ? DtcLayout::Counted : DtcLayout::Legacy) : dtcLayout_;
    return parseStoredDtcs(adapter_.request(query), layout, query);
}

std::string Diagnostics::readiness() {
    if (!supported_[1]) {
        throw Unsupported("PID 01 was not advertised");
    }
    std::string result;
    const auto frames = pidData(adapter_.request(Query::Readiness), Query::Readiness, 4);
    for (const auto& frame : frames) {
        if (!result.empty()) {
            result += '\n';
        }
        result += readinessText(frame);
    }
    return result;
}

FreezeFrame Diagnostics::freezeFrame() {
    FreezeFrame frame;
    std::array<bool, 97> supported{};
    mergePids(supported, pidData(adapter_.request(Query::FreezePids), Query::FreezePids, 4), 0);
    std::ostringstream result;
    if (supported[2]) {
        for (const auto& data : pidData(adapter_.request(Query::FreezeDtc), Query::FreezeDtc, 2)) {
            if (data[0] || data[1]) {
                frame.codes.push_back(decodeDtc(data[0], data[1]));
                result << frame.codes.back() << '\n';
            } else {
                result << "No triggering DTC reported\n";
            }
        }
    }
    const std::array<Query, 3> freezeQueries{Query::FreezeRpm, Query::FreezeSpeed, Query::FreezeCoolant};
    const std::array<std::optional<double>*, 3> values{&frame.rpm, &frame.speed, &frame.coolant};
    for (std::size_t i = 0; i < freezeQueries.size(); ++i) {
        const auto query = freezeQueries[i];
        result << sensors[i].label << ": ";
        if (!supported[(static_cast<unsigned>(query) >> 8) & 0xFF]) {
            result << "N/A (not advertised)";
        } else {
            try {
                *values[i] = parseSensor(adapter_.request(query), query);
                result << **values[i] << ' ' << sensors[i].unit;
            } catch (const ResponseError& error) {
                result << "N/A (" << error.what() << ')';
            }
        }
        result << '\n';
    }
    frame.text = result.str();
    return frame;
}

Sample Diagnostics::sample(std::string timestamp) {
    Sample result{std::move(timestamp), {}, {}};
    std::string fuelReply;
    unsigned failed = 0;
    for (std::size_t i = 0; i < sensors.size(); ++i) {
        const auto query = sensors[i].query;
        const bool secondFuel = i > 0 && query == Query::FuelStatus && sensors[i - 1].query == query;
        auto& reading = result.readings[i];
        if (!supported_[static_cast<unsigned>(query) & 0xFF]) {
            reading.error = "PID not advertised";
            reading.unsupported = true;
            continue;
        }
        if (failed >= 3) {
            reading.error = "Polling stopped after repeated response errors";
            continue;
        }
        try {
            if (query != Query::FuelStatus) {
                reading.value = parseSensor(adapter_.request(query), query);
            } else {
                if (!secondFuel) {
                    fuelReply = adapter_.request(query);
                }
                reading.value = parseSensor(fuelReply, query, secondFuel ? 1 : 0);
            }
            failed = 0;
        } catch (const Unsupported& error) {
            reading.error = error.what();
            reading.unsupported = true;
        } catch (const ResponseError& error) {
            reading.error = error.what();
            reading.failed = !secondFuel || !result.readings[i - 1].failed;
            failed += reading.failed;
        } catch (const TransportError& error) {
            reading.error = error.what();
            reading.failed = true;
            result.transportError = error.what();
            for (std::size_t rest = i + 1; rest < sensors.size(); ++rest) {
                result.readings[rest].error = "Serial session ended";
            }
            break;
        }
    }
    return result;
}

}  // namespace autodiag
