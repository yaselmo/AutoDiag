#include "autodiag/monitor.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace autodiag {
namespace {

using Clock = std::chrono::steady_clock;

DiagnosticSnapshot demoDiagnostics() {
    DiagnosticSnapshot snapshot;
    snapshot.confirmed.timestamp = snapshot.pending.timestamp = snapshot.permanent.timestamp = utcTimestamp();
    snapshot.confirmed.codes = {"P0171"};
    snapshot.pending.codes = {"P0300"};
    snapshot.confirmed.details = "DEMO data. No adapter connected.\n";
    snapshot.readiness = "Demo MIL ON\nCatalyst: complete\nEVAP: incomplete\nOxygen sensor: complete";
    snapshot.freeze = {"Demo frame 0\nP0171\nEngine speed: 820 rpm\nVehicle speed: 0 km/h\nCoolant: 83 C",
                       {"P0171"}, 820, 0, 83};
    return snapshot;
}

Sample demoSample(unsigned tick) {
    Sample sample{};
    sample.timestamp = utcTimestamp();
    const double wave = (1 + std::sin(tick * 0.25)) / 2;
    const SensorValues values{770 + 1800 * wave, 75 * wave, 83 + 7 * wave, 24 + 44 * wave,
        12 + 32 * wave, 24.5, 39 + 28 * wave, 6 + 12 * wave, 68.0, 3 + 6 * wave, 12.0,
        {}, {}, 0.12 + 0.72 * wave, 0.51, {}, {}, {}, {}, {}, {}, 2.0, {}, 14.1, 400.0 + tick};
    for (std::size_t i = 0; i < values.size(); ++i) {
        sample.readings[i].value = values[i];
        sample.readings[i].unsupported = !values[i];
    }
    return sample;
}

}  // namespace

std::string connectionText(Connection state) {
    switch (state) {
    case Connection::Connecting: return "Connecting";
    case Connection::Connected: return "Connected";
    case Connection::Demo: return "DEMO · simulated";
    case Connection::Failed: return "Disconnected · error";
    default: return "Disconnected";
    }
}

std::string sensorState(const MonitorView& view, std::size_t index) {
    if (view.connection != Connection::Connected && view.connection != Connection::Demo) {
        return "Disconnected";
    }
    if (!view.last) {
        return "Unavailable";
    }
    const auto& reading = view.last->readings[index];
    if (reading.unsupported) {
        return "Unsupported";
    }
    if (view.paused || (!reading.value && view.previous[index])) {
        return "Stale";
    }
    return reading.value ? "Live" : "Unavailable";
}

Monitor::~Monitor() { stop(); }

void Monitor::start(MonitorSettings settings) {
    stop();
    {
        std::lock_guard lock(mutex_);
        view_ = {};
        view_.connection = Connection::Connecting;
        view_.demo = settings.demo;
        record_.reset();
        recordPending_ = false;
        stopRecord_ = false;
        rescan_ = true;
    }
    stop_ = false;
    worker_ = std::thread([this, settings = std::move(settings)] { run(settings); });
}

void Monitor::stop() {
    stop_ = true;
    wake_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void Monitor::rescan() {
    std::lock_guard lock(mutex_);
    rescan_ = true;
    wake_.notify_all();
}

void Monitor::pause(bool paused) {
    std::lock_guard lock(mutex_);
    view_.paused = paused;
    wake_.notify_all();
}

void Monitor::record(std::string csv, std::string report) {
    std::lock_guard lock(mutex_);
    if (view_.recording || recordPending_ || (view_.connection != Connection::Connecting &&
            view_.connection != Connection::Connected && view_.connection != Connection::Demo)) {
        view_.outputStatus = "Recording requires an active connection and a fresh output path";
        return;
    }
    recordPending_ = true;
    record_ = Recording{std::move(csv), std::move(report)};
    wake_.notify_all();
}

void Monitor::stopRecording() {
    std::lock_guard lock(mutex_);
    stopRecord_ = true;
    wake_.notify_all();
}

MonitorView Monitor::view() const {
    std::lock_guard lock(mutex_);
    return view_;
}

void Monitor::trace(std::string_view chunk) {
    std::lock_guard lock(mutex_);
    view_.trace.append(chunk);
    if (view_.trace.size() > 32768) {
        view_.trace.erase(0, view_.trace.find('\n', view_.trace.size() - 32768) + 1);
    }
}

void Monitor::run(const MonitorSettings& settings) {
    std::optional<CsvLog> csv;
    std::optional<OutputFile> report;
    Session session;
    Clock::time_point started;
    auto finish = [&] {
        if (!csv && !report) {
            return;
        }
        const auto data = view();
        std::string status = "Recording saved";
        session.seconds = std::chrono::duration<double>(Clock::now() - started).count();
        try {
            if (report) {
                auto scan = summarize(data.diagnostics);
                scan.details += diagnosticGuidance(data.diagnostics, data.last);
                session.endReason = data.error;
                writeReport(*report, scan, data.last, session);
            }
            if (csv) {
                csv->finish();
            }
        } catch (const std::exception& error) {
            status = error.what();
        }
        report.reset();
        csv.reset();
        std::lock_guard lock(mutex_);
        view_.recording = false;
        view_.recordingElapsed = session.seconds;
        view_.outputStatus = std::move(status);
    };
    try {
        std::optional<Elm327> adapter;
        std::optional<Diagnostics> diagnostics;
        if (!settings.demo) {
            adapter.emplace(settings.port, settings.baud, std::chrono::milliseconds(settings.timeoutMs),
                nullptr, settings.debugRaw, &stop_, [this](std::string_view chunk) { trace(chunk); });
            diagnostics.emplace(*adapter, settings.legacyDtc);
        }
        {
            std::lock_guard lock(mutex_);
            view_.connection = settings.demo ? Connection::Demo : Connection::Connected;
        }
        unsigned tick = 0, errors = 0, empty = 0;
        auto next = Clock::now();
        while (!stop_) {
            std::unique_lock lock(mutex_);
            wake_.wait_until(lock, view_.paused ? Clock::now() + std::chrono::milliseconds(250) : next,
                [&] { return stop_.load() || rescan_ || record_ || stopRecord_; });
            if (stop_) {
                break;
            }
            const bool scan = std::exchange(rescan_, false);
            const bool end = std::exchange(stopRecord_, false);
            auto record = std::exchange(record_, {});
            const bool sampleDue = !view_.paused && Clock::now() >= next;
            lock.unlock();
            if (end) {
                finish();
                std::lock_guard update(mutex_);
                recordPending_ = false;
            }
            if (record && !end) {
                try {
                    if (!record->csv.empty()) csv.emplace(record->csv);
                    if (!record->report.empty()) report.emplace(record->report);
                    if (!csv && !report) throw std::invalid_argument("Specify a CSV or report path");
                    session = {};
                    started = Clock::now();
                    std::lock_guard update(mutex_);
                    recordPending_ = false;
                    view_.recording = true;
                    view_.recordingStarted = started;
                    view_.recordingElapsed = 0;
                    view_.recordingSamples = 0;
                    view_.outputStatus = "Recording";
                } catch (const std::exception& error) {
                    csv.reset();
                    report.reset();
                    std::lock_guard update(mutex_);
                    recordPending_ = false;
                    view_.outputStatus = error.what();
                }
            }
            if (scan) {
                auto data = settings.demo ? demoDiagnostics() : inspect(*diagnostics, true);
                std::lock_guard update(mutex_);
                view_.diagnostics = std::move(data);
            }
            if (!sampleDue || stop_) {
                continue;
            }
            auto sample = settings.demo ? demoSample(tick) : diagnostics->sample(utcTimestamp());
            ++tick;
            {
                std::lock_guard update(mutex_);
                SensorValues values{};
                for (std::size_t i = 0; i < values.size(); ++i) {
                    values[i] = sample.readings[i].value;
                    if (values[i]) view_.previous[i] = values[i];
                }
                view_.history.push_back(values);
                view_.historyTimes.push_back(Clock::now());
                if (view_.history.size() > 180) {
                    view_.history.pop_front();
                    view_.historyTimes.pop_front();
                }
                view_.last = sample;
            }
            if (csv || report) {
                session.collect(sample);
                if (csv) csv->append(sample);
                std::lock_guard update(mutex_);
                view_.recordingSamples = session.samples;
            }
            if (!sample.transportError.empty()) throw TransportError(sample.transportError);
            errors = std::any_of(sample.readings.begin(), sample.readings.end(),
                [](const Reading& reading) { return reading.failed; }) ? errors + 1 : 0;
            empty = std::none_of(sample.readings.begin(), sample.readings.end(),
                [](const Reading& reading) { return reading.value.has_value(); }) ? empty + 1 : 0;
            if (errors >= 3 || empty >= 3) throw ResponseError("Stopped after repeated unusable ECU readings");
            if (settings.sampleLimit && tick >= static_cast<unsigned>(settings.sampleLimit)) break;
            next = Clock::now() + std::chrono::milliseconds(settings.intervalMs);
        }
    } catch (const std::exception& error) {
        std::lock_guard lock(mutex_);
        if (!stop_) view_.error = error.what();
    }
    finish();
    std::lock_guard lock(mutex_);
    view_.connection = view_.error.empty() ? Connection::Disconnected : Connection::Failed;
}

}  // namespace autodiag
