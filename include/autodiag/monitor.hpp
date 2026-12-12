#pragma once

#include "autodiag/output.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace autodiag {

struct MonitorSettings {
    std::string port;
    int baud = 38400;
    int timeoutMs = 3000;
    int intervalMs = 1000;
    int sampleLimit = 0;
    bool demo = false;
    bool legacyDtc = false;
    bool debugRaw = false;
};

enum class Connection { Disconnected, Connecting, Connected, Demo, Failed };
using SensorValues = std::array<std::optional<double>, sensors.size()>;

struct MonitorView {
    Connection connection = Connection::Disconnected;
    std::string error;
    std::string outputStatus;
    std::optional<Sample> last;
    DiagnosticSnapshot diagnostics;
    SensorValues previous{};
    std::deque<SensorValues> history;
    std::deque<std::chrono::steady_clock::time_point> historyTimes;
    std::chrono::steady_clock::time_point recordingStarted{};
    double recordingElapsed = 0;
    std::size_t recordingSamples = 0;
    bool demo = false;
    std::string trace;
    bool recording = false;
    bool paused = false;
};

std::string sensorState(const MonitorView& view, std::size_t index);
std::string connectionText(Connection state);

class Monitor {
public:
    ~Monitor();
    void start(MonitorSettings settings);
    void stop();
    void rescan();
    void pause(bool paused);
    void record(std::string csv, std::string report = {});
    void stopRecording();
    MonitorView view() const;

private:
    struct Recording {
        std::string csv;
        std::string report;
    };

    void run(const MonitorSettings& settings);
    void trace(std::string_view chunk);

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    MonitorView view_;
    std::thread worker_;
    std::atomic_bool stop_{false};
    std::optional<Recording> record_;
    bool recordPending_ = false;
    bool stopRecord_ = false;
    bool rescan_ = false;
};

}  // namespace autodiag
