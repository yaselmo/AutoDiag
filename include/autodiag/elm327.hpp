#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <csignal>
#include <stdexcept>
#include <string>
#include <string_view>
#include <termios.h>

namespace autodiag {

class TransportError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class Query : unsigned {
    SupportedPids = 0x0100, Readiness = 0x0101, FuelStatus = 0x0103,
    Load = 0x0104, Coolant = 0x0105, ShortTrim1 = 0x0106, LongTrim1 = 0x0107,
    ShortTrim2 = 0x0108, LongTrim2 = 0x0109, Map = 0x010B, Rpm = 0x010C,
    Speed = 0x010D, Intake = 0x010F, Maf = 0x0110, Throttle = 0x0111,
    Oxygen1 = 0x0114, Oxygen2, Oxygen3, Oxygen4, Oxygen5, Oxygen6, Oxygen7, Oxygen8,
    Runtime = 0x011F, Supported20 = 0x0120, FuelLevel = 0x012F,
    Supported40 = 0x0140, Voltage = 0x0142,
    FreezePids = 0x020000, FreezeDtc = 0x020200, FreezeRpm = 0x020C00,
    FreezeSpeed = 0x020D00, FreezeCoolant = 0x020500,
    StoredDtc = 3, PendingDtc = 7, PermanentDtc = 10
};
std::string wireCommand(Query query);

using RawTrace = std::function<void(std::string_view)>;

class Elm327 {
public:
    Elm327(const std::string& port, int baud, std::chrono::milliseconds timeout,
           const volatile std::sig_atomic_t* interrupted = nullptr, bool debugRaw = false,
           const std::atomic_bool* stop = nullptr, RawTrace trace = {});
    ~Elm327();
    Elm327(const Elm327&) = delete;
    Elm327& operator=(const Elm327&) = delete;

    std::string request(Query query);
    char protocol();

private:
    std::string exchange(std::string_view command, std::chrono::milliseconds timeout);
    void configure();
    void closePort() noexcept;

    int fd_ = -1;
    termios original_{};
    bool restore_ = false;
    std::chrono::milliseconds timeout_;
    const volatile std::sig_atomic_t* interrupted_;
    bool debugRaw_;
    const std::atomic_bool* stop_;
    RawTrace trace_;
};

}  // namespace autodiag
