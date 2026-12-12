#include "autodiag/elm327.hpp"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <system_error>
#include <unistd.h>
#include <cstdio>
#include <thread>
#include <utility>

namespace autodiag {
namespace {

using Clock = std::chrono::steady_clock;

[[noreturn]] void fail(const std::string& operation) {
    const int error = errno;
    throw TransportError(operation + ": " + std::generic_category().message(error));
}

speed_t serialRate(int baud) {
    switch (baud) {
    case 9600: return B9600;
    case 38400: return B38400;
    case 115200: return B115200;
    default: throw std::invalid_argument("Baud must be 9600, 38400 or 115200");
    }
}

void waitFor(int fd, short event, Clock::time_point deadline, std::string_view command,
             const volatile std::sig_atomic_t* interrupted, const std::atomic_bool* stop) {
    while (true) {
        if ((interrupted && *interrupted) || (stop && stop->load())) {
            throw TransportError("Session interrupted");
        }
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
        if (remaining.count() <= 0) {
            throw TransportError("Timed out waiting for ELM327 during " + std::string(command));
        }
        pollfd descriptor{fd, event, 0};
        const int ready = poll(&descriptor, 1, static_cast<int>(std::min<long long>(remaining.count(), 100)));
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            fail("Polling serial port");
        }
        if (ready > 0) {
            if (descriptor.revents & (POLLHUP | POLLERR | POLLNVAL)) {
                throw TransportError("Serial port disconnected during " + std::string(command));
            }
            if (descriptor.revents & event) {
                return;
            }
        }
    }
}

void traceBytes(const char* direction, std::string_view bytes, bool stderrEnabled, const RawTrace& trace) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string line = direction;
    line += ' ';
    for (unsigned char byte : bytes) {
        switch (byte) {
        case '\r': line += "\\r"; break;
        case '\n': line += "\\n"; break;
        case '\\': line += "\\\\"; break;
        default:
            if (byte >= 0x20 && byte <= 0x7E) {
                line += static_cast<char>(byte);
            } else {
                line += "\\x";
                line += hex[byte >> 4];
                line += hex[byte & 0x0F];
            }
        }
    }
    line += '\n';
    if (stderrEnabled) {
        std::fwrite(line.data(), 1, line.size(), stderr);
    }
    if (trace) {
        trace(line);
    }
}

bool hasLine(const std::string& response, std::string_view text) {
    std::size_t start = 0;
    while ((start = response.find(text, start)) != std::string::npos) {
        const auto end = start + text.size();
        if ((start == 0 || response[start - 1] == '\r' || response[start - 1] == '\n') &&
            (end == response.size() || response[end] == '\r' || response[end] == '\n')) {
            return true;
        }
        start = end;
    }
    return false;
}

}  // namespace

Elm327::Elm327(const std::string& port, int baud, std::chrono::milliseconds timeout,
               const volatile std::sig_atomic_t* interrupted, bool debugRaw,
               const std::atomic_bool* stop, RawTrace trace)
    : timeout_(timeout), interrupted_(interrupted), debugRaw_(debugRaw), stop_(stop),
      trace_(std::move(trace)) {
    const speed_t rate = serialRate(baud);
    fd_ = open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) {
        fail("Opening " + port);
    }

    try {
        if (flock(fd_, LOCK_EX | LOCK_NB) < 0) {
            fail("Locking " + port);
        }
        if (tcgetattr(fd_, &original_) < 0) {
            fail("Reading serial settings");
        }
        termios settings = original_;
        cfmakeraw(&settings);
        settings.c_cflag &= ~(CSTOPB | CRTSCTS | PARODD);
        settings.c_cflag |= CLOCAL | CREAD;
        settings.c_cc[VMIN] = 1;
        settings.c_cc[VTIME] = 0;
        if (cfsetispeed(&settings, rate) < 0 || cfsetospeed(&settings, rate) < 0 ||
            tcsetattr(fd_, TCSANOW, &settings) < 0) {
            fail("Applying serial settings");
        }
        restore_ = true;
        if (tcflush(fd_, TCIOFLUSH) < 0) {
            fail("Flushing serial port");
        }
        configure();
    } catch (...) {
        closePort();
        throw;
    }
}

Elm327::~Elm327() {
    closePort();
}

void Elm327::closePort() noexcept {
    if (restore_) {
        tcsetattr(fd_, TCSANOW, &original_);
    }
    close(fd_);
}

void Elm327::configure() {
    // Restore adapter defaults, then request a predictable, headerless format.
    exchange("ATZ", std::max(timeout_, std::chrono::milliseconds(3000)));
    for (const auto command : {"ATE0", "ATL0", "ATS1", "ATH0", "ATSP0", "ATCAF1"}) {
        if (!hasLine(exchange(command, timeout_), "OK")) {
            throw TransportError("ELM327 rejected adapter setup command " + std::string(command));
        }
    }
}

std::string Elm327::exchange(std::string_view command, std::chrono::milliseconds timeout) {
    if ((interrupted_ && *interrupted_) || (stop_ && stop_->load())) {
        throw TransportError("Session interrupted");
    }
    // Space requests even when the adapter responds immediately.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if ((interrupted_ && *interrupted_) || (stop_ && stop_->load())) {
        throw TransportError("Session interrupted");
    }
    const auto deadline = Clock::now() + timeout;
    const std::string wire = std::string(command) + '\r';
    std::size_t sent = 0;
    while (sent < wire.size()) {
        waitFor(fd_, POLLOUT, deadline, command, interrupted_, stop_);
        const auto count = write(fd_, wire.data() + sent, wire.size() - sent);
        if (count > 0) {
            if (debugRaw_ || trace_) {
                traceBytes("TX", std::string_view(wire).substr(sent, count), debugRaw_, trace_);
            }
            sent += static_cast<std::size_t>(count);
        } else if (count < 0 && errno != EINTR && errno != EAGAIN) {
            fail("Writing serial port");
        }
    }

    std::string response;
    constexpr std::size_t maxResponse = 32 * 1024;
    while (true) {
        waitFor(fd_, POLLIN, deadline, command, interrupted_, stop_);
        char chunk[512];
        const auto count = read(fd_, chunk, sizeof(chunk));
        if (count < 0) {
            if (errno == EINTR || errno == EAGAIN) {
                continue;
            }
            fail("Reading serial port");
        }
        if (count == 0) {
            throw TransportError("Serial port closed while reading ELM327");
        }
        if (debugRaw_ || trace_) {
            traceBytes("RX", std::string_view(chunk, count), debugRaw_, trace_);
        }
        for (ssize_t i = 0; i < count; ++i) {
            if (chunk[i] == '>') {
                return response;
            }
            if (response.size() == maxResponse) {
                throw TransportError("ELM327 response exceeded 32 KiB");
            }
            response += chunk[i];
        }
    }
}

std::string wireCommand(Query query) {
    switch (query) {
    case Query::SupportedPids: case Query::Readiness: case Query::FuelStatus:
    case Query::Load: case Query::Coolant: case Query::ShortTrim1: case Query::LongTrim1:
    case Query::ShortTrim2: case Query::LongTrim2: case Query::Map: case Query::Rpm:
    case Query::Speed: case Query::Intake: case Query::Maf: case Query::Throttle:
    case Query::Oxygen1: case Query::Oxygen2: case Query::Oxygen3: case Query::Oxygen4:
    case Query::Oxygen5: case Query::Oxygen6: case Query::Oxygen7: case Query::Oxygen8:
    case Query::Runtime: case Query::Supported20: case Query::FuelLevel:
    case Query::Supported40: case Query::Voltage:
    case Query::FreezePids: case Query::FreezeDtc: case Query::FreezeRpm:
    case Query::FreezeSpeed: case Query::FreezeCoolant:
    case Query::StoredDtc: case Query::PendingDtc: case Query::PermanentDtc: {
        const auto value = static_cast<unsigned>(query);
        char command[7];
        const int width = value > 0xFFFF ? 6 : (value > 0xFF ? 4 : 2);
        std::snprintf(command, sizeof(command), "%0*X", width, value);
        return command;
    }
    }
    throw std::logic_error("Unknown diagnostic query");
}

std::string Elm327::request(Query query) {
    const auto timeout = query == Query::SupportedPids ?
        std::max(timeout_, std::chrono::milliseconds(30000)) : timeout_;
    return exchange(wireCommand(query), timeout);
}

char Elm327::protocol() {
    auto protocol = exchange("ATDPN", timeout_);
    const auto last = protocol.find_last_not_of(" \r\n\t");
    if (last != std::string::npos) {
        const char id = protocol[last];
        auto first = protocol.find_last_of("\r\n", last);
        first = protocol.find_first_not_of(" \t", first == std::string::npos ? 0 : first + 1);
        if (first == last || (first != std::string::npos && first + 1 == last && protocol[first] == 'A')) {
            if (id >= '1' && id <= '9') {
                return id;
            }
        }
    }
    throw TransportError("ELM327 did not identify an OBD-II protocol (expected 1–9)");
}

}  // namespace autodiag
