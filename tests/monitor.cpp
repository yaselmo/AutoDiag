#include "autodiag/monitor.hpp"

#include <iostream>

int main() {
    using namespace autodiag;
    using namespace std::chrono_literals;
    Monitor monitor;
    MonitorSettings settings;
    settings.demo = true;
    settings.intervalMs = 30;
    monitor.start(settings);
    auto view = monitor.view();
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (view.history.size() < 2 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(10ms);
        view = monitor.view();
    }
    if (view.connection != Connection::Demo || view.history.size() < 2 ||
        sensorState(view, 0) != "Live" || sensorState(view, 20) != "Unsupported" ||
        view.diagnostics.confirmed.codes != std::vector<std::string>{"P0171"}) {
        std::cerr << "Demo worker did not publish expected data\n";
        return 1;
    }
    monitor.pause(true);
    if (sensorState(monitor.view(), 0) != "Stale") return 1;
    monitor.stop();
    if (sensorState(monitor.view(), 0) != "Disconnected") return 1;

    settings.demo = false;
    settings.port = "/dev/null";
    monitor.start(settings);
    view = monitor.view();
    const auto failureDeadline = std::chrono::steady_clock::now() + 2s;
    while (view.connection == Connection::Connecting && std::chrono::steady_clock::now() < failureDeadline) {
        std::this_thread::sleep_for(10ms);
        view = monitor.view();
    }
    return view.connection == Connection::Failed && !view.error.empty() ? 0 : 1;
}
