#include "terminal.hpp"

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace autodiag {
namespace {

using namespace ftxui;

std::string displayValue(const MonitorView& view, std::size_t index) {
    const auto state = sensorState(view, index);
    if (state != "Live" && state != "Stale") return state;
    const auto value = view.previous[index];
    if (!value) return state;
    std::ostringstream out;
    out << std::fixed << std::setprecision(index >= 13 && index <= 20 ? 3 : 1)
        << *value << ' ' << sensors[index].unit;
    if (state == "Stale") out << " · stale";
    return out.str();
}

Element meter(const MonitorView& view, std::size_t i, double top, Color hue) {
    const auto value = sensorState(view, i) == "Live" ? view.previous[i] : std::nullopt;
    return vbox({
        text(std::string(sensors[i].label)) | bold,
        text(displayValue(view, i)),
        gauge(value ? std::clamp(*value / top, 0.0, 1.0) : 0.0) | color(hue)
    }) | borderRounded | flex;
}

Element plot(const MonitorView& view, std::size_t i, double low, double high) {
    // The built-in graph takes integer heights. Missing samples have height zero.
    return vbox({
        text(std::string(sensors[i].label) + "  " + displayValue(view, i)),
        graph([history = view.history, i, low, high](int width, int height) {
            std::vector<int> points(width);
            const auto count = std::min(history.size(), points.size());
            for (std::size_t k = 0; k < count; ++k) {
                if (const auto value = history[history.size() - count + k][i]) {
                    points[points.size() - count + k] = static_cast<int>(
                        std::clamp((*value - low) / (high - low), 0.0, 1.0) * height);
                }
            }
            return points;
        }) | size(HEIGHT, EQUAL, 4) | color(Color::Cyan)
    }) | borderRounded;
}

Elements lines(const std::string& input) {
    Elements result;
    std::istringstream stream(input);
    std::string line;
    while (std::getline(stream, line)) result.push_back(paragraph(line));
    return result;
}

}  // namespace

int runTerminal(const MonitorSettings& settings, VehicleFamily family,
                const std::string& csv, const std::string& report) {
    auto screen = ftxui::ScreenInteractive::Fullscreen();
    Monitor monitor;
    monitor.start(settings);
    if (!csv.empty() || !report.empty()) monitor.record(csv, report);
    const std::vector<std::string> pages{"Dashboard", "Diagnostics", "Sensors", "Graphs", "Debug"};
    int page = 0;
    int scroll = 0;
    std::atomic_bool repaint{true};
    std::thread ticker([&] {
        while (repaint) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            screen.PostEvent(ftxui::Event::Custom);
        }
    });
    auto renderer = ftxui::Renderer([&] {
        using namespace ftxui;
        const auto data = monitor.view();
        Elements tabs;
        for (std::size_t i = 0; i < pages.size(); ++i) {
            auto label = text(" " + std::to_string(i + 1) + " " + pages[i] + " ");
            tabs.push_back(static_cast<int>(i) == page ? label | inverted : label);
        }
        Elements body;
        if (page == 0) {
            body.push_back(hbox({meter(data, 0, 7000, Color::Cyan), meter(data, 1, 220, Color::Green)}));
            body.push_back(hbox({meter(data, 2, 120, Color::Yellow), meter(data, 8, 100, Color::Green)}));
            body.push_back(hbox({meter(data, 4, 100, Color::Blue), meter(data, 3, 100, Color::Cyan)}));
        } else if (page == 1) {
            auto scan = summarize(data.diagnostics);
            std::ostringstream out;
            if (scan.timestamp.empty()) {
                out << "Waiting for diagnostic results";
            } else {
                printScan(out, scan);
                out << diagnosticGuidance(data.diagnostics, data.last, family);
            }
            body = lines(out.str());
        } else if (page == 2) {
            for (std::size_t i = 0; i < sensors.size(); ++i) {
                body.push_back(hbox({text(std::string(sensors[i].label)) | flex,
                                     text(displayValue(data, i)) | color(Color::Cyan)}));
            }
        } else if (page == 3) {
            for (const auto& item : std::array<std::array<int, 3>, 15>{{
                    {0, 0, 7000}, {2, -40, 130}, {5, -40, 100}, {9, -30, 30}, {10, -30, 30},
                    {11, -30, 30}, {12, -30, 30}, {13, 0, 2}, {14, 0, 2}, {15, 0, 2},
                    {16, 0, 2}, {17, 0, 2}, {18, 0, 2}, {19, 0, 2}, {20, 0, 2}}}) {
                body.push_back(plot(data, item[0], item[1], item[2]));
            }
        } else {
            body = lines(data.trace.empty() ? "No adapter traffic yet" : data.trace);
        }
        if (body.empty()) body.push_back(text("No data"));
        const auto selected = std::min<std::size_t>(scroll, body.size() - 1);
        body[selected] = body[selected] | focus;
        auto status = connectionText(data.connection);
        if (data.recording) status += "  ● REC";
        if (data.paused) status += "  Paused";
        return vbox({
            hbox({text(" AutoDiag ") | bold | color(Color::Cyan), filler(), text(status + " ")}),
            hbox(std::move(tabs)),
            separator(),
            vbox(std::move(body)) | vscroll_indicator | frame | flex,
            paragraph(data.error.empty() ? data.outputStatus : data.error) | color(Color::Yellow),
            text(" Tab / 1–5 Page   ↑↓ Scroll   p Pause   r Scan   w Record   c Connect   q Quit ")
        }) | borderRounded;
    });
    auto app = ftxui::CatchEvent(renderer, [&](ftxui::Event event) {
        using ftxui::Event;
        if (event == Event::Custom && settings.sampleLimit > 0) {
            const auto data = monitor.view();
            if ((data.connection == Connection::Disconnected || data.connection == Connection::Failed) &&
                !data.recording) {
                screen.Exit();
            }
            return false;
        }
        if (event == Event::Character('q') || event == Event::CtrlC) {
            screen.Exit();
        } else if (event == Event::Tab || event == Event::ArrowRight) {
            page = (page + 1) % pages.size();
            scroll = 0;
        } else if (event == Event::ArrowLeft) {
            page = (page + pages.size() - 1) % pages.size();
            scroll = 0;
        } else if (event == Event::ArrowDown) {
            scroll = std::min(scroll + 1, 5000);
        } else if (event == Event::ArrowUp) {
            scroll = std::max(scroll - 1, 0);
        } else if (event == Event::Character('r')) {
            monitor.rescan();
        } else if (event == Event::Character('p')) {
            monitor.pause(!monitor.view().paused);
        } else if (event == Event::Character('c')) {
            const auto connection = monitor.view().connection;
            if (connection == Connection::Disconnected || connection == Connection::Failed) monitor.start(settings);
            else monitor.stop();
        } else if (event == Event::Character('w')) {
            if (monitor.view().recording) {
                monitor.stopRecording();
            } else {
                auto prefix = std::string("logs/") + (settings.demo ? "demo-" : "session-") + utcTimestamp();
                std::replace(prefix.begin(), prefix.end(), ':', '-');
                std::error_code error;
                std::filesystem::create_directories("logs", error);
                monitor.record(prefix + ".csv", prefix + "-report.txt");
            }
        } else if (event.is_character() && event.character().size() == 1 &&
                   event.character()[0] >= '1' && event.character()[0] <= '5') {
            page = event.character()[0] - '1';
            scroll = 0;
        } else {
            return false;
        }
        return true;
    });
    screen.Loop(app);
    repaint = false;
    ticker.join();
    monitor.stop();
    return monitor.view().error.empty() ? 0 : 1;
}

}  // namespace autodiag
