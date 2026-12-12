#include "autodiag/elm327.hpp"
#include "autodiag/obd.hpp"
#include "autodiag/output.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <sstream>
#include <string_view>
#include <system_error>
#include <unistd.h>

namespace {

using namespace autodiag;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

volatile std::sig_atomic_t interrupted = 0;

void interrupt(int signal) {
    interrupted = signal;
}

struct Options {
    std::string port;
    std::string csv;
    std::string report;
    int baud = 38400;
    int samples = 0;
    int interval = 1000;
    int timeout = 3000;
    bool live = false;
    bool record = false;
    bool details = false;
    bool legacyDtc = false;
    bool debugRaw = false;
};

void usage(std::ostream& out) {
    out << "Usage: autodiag <serial-port> [options]\n"
        << "  --live                Open the interactive dashboard\n"
        << "  --record              Record unattended until interrupted or sample limit\n"
        << "  --details             Read pending/permanent DTCs, readiness and freeze frame\n"
        << "  --samples N           Collect N live samples and exit\n"
        << "  --interval-ms N       Delay between samples (default 1000)\n"
        << "  --timeout-ms N        Serial request timeout (default 3000)\n"
        << "  --baud N              Serial rate: 9600, 38400 or 115200\n"
        << "  --csv PATH            Log live readings to a new CSV file\n"
        << "  --report PATH         Save diagnostics and session statistics to a new text file\n"
        << "  --legacy-dtc          Read count-less Mode 03 data from older emulators\n"
        << "  --debug-raw           Trace raw adapter TX/RX bytes to stderr\n"
        << "  --help                Show usage\n";
}

int number(std::string_view flag, std::string_view text, int maximum) {
    int value = 0;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || value < 1 || value > maximum) {
        throw std::invalid_argument(std::string(flag) + " requires an integer from 1 to " +
                                    std::to_string(maximum));
    }
    return value;
}

Options parseArgs(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--live") {
            options.live = true;
            continue;
        }
        if (arg == "--details") {
            options.details = true;
            continue;
        }
        if (arg == "--record") {
            options.record = true;
            continue;
        }
        if (arg == "--debug-raw") {
            options.debugRaw = true;
            continue;
        }
        if (arg == "--legacy-dtc") {
            options.legacyDtc = true;
            continue;
        }
        if (arg.empty()) {
            throw std::invalid_argument("Empty argument");
        }
        if (arg.front() != '-') {
            if (!options.port.empty()) {
                throw std::invalid_argument("Only one serial port may be supplied");
            }
            options.port = arg;
            continue;
        }
        if (arg != "--csv" && arg != "--report" && arg != "--samples" &&
            arg != "--interval-ms" && arg != "--timeout-ms" && arg != "--baud") {
            throw std::invalid_argument("Unknown option " + std::string(arg));
        }
        if (i + 1 == argc || argv[i + 1][0] == '\0' ||
            std::string_view(argv[i + 1]).substr(0, 2) == "--") {
            throw std::invalid_argument("Missing value for " + std::string(arg));
        }
        const std::string_view value = argv[++i];
        if (arg == "--csv") {
            options.csv = value;
        } else if (arg == "--report") {
            options.report = value;
        } else if (arg == "--samples") {
            options.samples = number(arg, value, 1000000);
        } else if (arg == "--interval-ms") {
            options.interval = number(arg, value, 60000);
        } else if (arg == "--timeout-ms") {
            options.timeout = number(arg, value, 60000);
        } else {
            options.baud = number(arg, value, 115200);
        }
    }
    if (options.port.empty()) {
        throw std::invalid_argument("A serial port is required");
    }
    if (options.baud != 9600 && options.baud != 38400 && options.baud != 115200) {
        throw std::invalid_argument("Baud must be 9600, 38400 or 115200");
    }
    if (options.record && (options.live || options.csv.empty() || options.report.empty())) {
        throw std::invalid_argument("--record requires --csv and --report and excludes --live");
    }
    if (!options.csv.empty() && !options.live && !options.samples && !options.record) {
        throw std::invalid_argument("--csv requires --live or --samples");
    }
    if (!options.csv.empty() && options.csv == options.report) {
        throw std::invalid_argument("CSV and report require separate output paths");
    }
    if (options.live && (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO))) {
        throw std::invalid_argument("--live requires a terminal. Use --samples or --record for batch collection");
    }
    return options;
}

class DashboardInput {
public:
    explicit DashboardInput(bool enabled) : enabled_(enabled) {
        if (enabled_) {
            if (tcgetattr(STDIN_FILENO, &saved_) < 0) {
                throw std::system_error(errno, std::generic_category(), "Reading terminal settings");
            }
            termios settings = saved_;
            settings.c_lflag &= ~(ICANON | ECHO);
            settings.c_cc[VMIN] = 1;
            settings.c_cc[VTIME] = 0;
            if (tcsetattr(STDIN_FILENO, TCSANOW, &settings) < 0) {
                throw std::system_error(errno, std::generic_category(), "Configuring dashboard input");
            }
        }
    }

    ~DashboardInput() {
        if (enabled_) {
            tcsetattr(STDIN_FILENO, TCSANOW, &saved_);
        }
    }

    DashboardInput(const DashboardInput&) = delete;
    DashboardInput& operator=(const DashboardInput&) = delete;

    char wait(std::chrono::milliseconds timeout) const {
        pollfd input{STDIN_FILENO, POLLIN, 0};
        const int result = poll(&input, enabled_ ? 1 : 0, static_cast<int>(std::min(timeout, 100ms).count()));
        if (result < 0 && errno != EINTR) {
            throw std::system_error(errno, std::generic_category(), "Waiting for dashboard input");
        }
        if (result > 0) {
            char key = '\0';
            if ((input.revents & POLLIN) && read(STDIN_FILENO, &key, 1) == 1) {
                return key;
            }
            if (input.revents & (POLLHUP | POLLERR | POLLNVAL)) {
                return 'q';
            }
        }
        return '\0';
    }

private:
    bool enabled_;
    termios saved_{};
};

Scan runScan(Diagnostics& diagnostics, bool details) {
    Scan scan{};
    scan.timestamp = utcTimestamp();
    scan.details = "ELM protocol ID: " + std::string(1, diagnostics.protocol()) +
        '\n' + diagnostics.discovery() + '\n';
    try {
        scan.codes = diagnostics.scan();
    } catch (const Unsupported& error) {
        scan.error = error.what();
        scan.unsupported = true;
    } catch (const ResponseError& error) {
        scan.error = error.what();
    }
    if (!details) {
        return scan;
    }
    std::ostringstream extra;
    const auto add = [&](const char* label, auto read) {
        extra << '\n' << label << '\n';
        try {
            read();
        } catch (const Unsupported& error) {
            extra << "Unsupported: " << error.what() << '\n';
        } catch (const ResponseError& error) {
            extra << "Unavailable: " << error.what() << '\n';
        }
    };
    for (const auto query : {Query::PendingDtc, Query::PermanentDtc}) {
        add(query == Query::PendingDtc ? "Pending DTCs" : "Permanent DTCs", [&] {
            Scan section{};
            section.codes = diagnostics.scan(query);
            printScan(extra, section);
        });
    }
    add("MIL and readiness since clearing", [&] { extra << diagnostics.readiness() << '\n'; });
    add("Freeze frame 0", [&] { extra << diagnostics.freezeFrame() << '\n'; });
    scan.details += extra.str();
    return scan;
}

void drawDashboard(const Scan& scan, const std::optional<Sample>& sample, bool paused) {
    std::cout << "\033[2J\033[HAutoDiag | " << (paused ? "Paused" : "Monitoring")
              << "\n[p] Pause/resume   [r] Rescan faults   [q] Quit\n\n"
              << "Stored faults, scanned " << scan.timestamp << '\n';
    printScan(std::cout, scan);
    if (sample) {
        std::cout << '\n';
        printSample(std::cout, *sample);
    }
    std::cout << std::flush;
}

int run(const Options& options) {
    if (std::signal(SIGINT, interrupt) == SIG_ERR || std::signal(SIGTERM, interrupt) == SIG_ERR) {
        throw std::runtime_error("Could not install interrupt handlers");
    }
    std::optional<CsvLog> log;
    std::optional<OutputFile> report;
    if (!options.report.empty()) {
        report.emplace(options.report);
    }
    Scan scan{};
    scan.timestamp = utcTimestamp();
    Session session;
    std::optional<Sample> last;
    bool anyReading = false;
    const auto started = Clock::now();
    try {
        if (!options.csv.empty()) {
            log.emplace(options.csv);
        }
        Elm327 adapter(options.port, options.baud, std::chrono::milliseconds(options.timeout),
                       &interrupted, options.debugRaw);
        Diagnostics diagnostics(adapter, options.legacyDtc);
        scan = runScan(diagnostics, options.details);
        if (!scan.error.empty() && !scan.unsupported) {
            ++session.scanFailures;
        }
        const DashboardInput input(options.live);
        if (!options.live) {
            printScan(std::cout, scan);
        }

        bool paused = false;
        bool quit = false;
        int collected = 0;
        unsigned degraded = 0;
        unsigned empty = 0;
        auto nextSample = Clock::now();
        auto nextScan = nextSample + 60s;
        while (!interrupted && !quit &&
               (options.samples ? collected < options.samples : (options.live || options.record))) {
            if (!paused && Clock::now() >= nextSample) {
                last = diagnostics.sample(utcTimestamp());
                const bool usable = std::any_of(last->readings.begin(), last->readings.end(),
                    [](const auto& reading) { return reading.value.has_value(); });
                anyReading |= usable;
                empty = usable ? 0 : empty + 1;
                ++collected;
                const auto previousFailures = session.failures;
                session.collect(*last);
                degraded = previousFailures == session.failures ? 0 : degraded + 1;
                if (log) {
                    log->append(*last);
                }
                if (options.live) {
                    drawDashboard(scan, last, paused);
                } else {
                    printSample(std::cout, *last);
                }
                if (!last->transportError.empty()) {
                    throw TransportError(last->transportError);
                }
                if (degraded >= 3) {
                    throw TransportError("Stopping after three consecutive samples with ECU response errors");
                }
                if (empty >= 3) {
                    throw ResponseError("Stopping after three samples without usable telemetry");
                }
                nextSample = Clock::now() + std::chrono::milliseconds(options.interval);
                const bool finished = options.samples && collected == options.samples;
                if (options.record && !interrupted && (finished || Clock::now() >= nextScan)) {
                    Scan followup{};
                    followup.timestamp = utcTimestamp();
                    try {
                        followup.codes = diagnostics.scan();
                    } catch (const Unsupported& error) {
                        followup.unsupported = true;
                        followup.error = error.what();
                    } catch (const ResponseError& error) {
                        followup.error = error.what();
                        ++session.scanFailures;
                    } catch (const TransportError&) {
                        ++session.scanFailures;
                        throw;
                    }
                    std::ostringstream history;
                    history << "\nStored DTCs, scanned " << followup.timestamp << '\n';
                    printScan(history, followup);
                    for (const auto& code : followup.codes) {
                        if (std::find(session.observedCodes.begin(), session.observedCodes.end(), code) ==
                            session.observedCodes.end()) {
                            session.observedCodes.push_back(code);
                        }
                    }
                    std::cout << history.str();
                    nextScan = Clock::now() + 60s;
                }
                if (finished) {
                    break;
                }
            }
            const auto delay = paused ? 250ms :
                std::max(0ms, std::chrono::ceil<std::chrono::milliseconds>(nextSample - Clock::now()));
            switch (input.wait(delay)) {
            case 'q':
                quit = true;
                break;
            case 'p':
                paused = !paused;
                nextSample = Clock::now();
                drawDashboard(scan, last, paused);
                break;
            case 'r':
                scan = runScan(diagnostics, options.details);
                drawDashboard(scan, last, paused);
                break;
            default:
                break;
            }
        }
    } catch (const std::exception& error) {
        session.endReason = error.what();
        if (scan.details.empty()) {
            scan.error = error.what();
        }
        std::cerr << "AutoDiag: " << error.what() << '\n';
    }
    session.seconds = std::chrono::duration<double>(Clock::now() - started).count();
    if (interrupted && session.endReason.empty()) {
        session.endReason = "Interrupted by signal " + std::to_string(interrupted);
    }
    if (report) {
        writeReport(*report, scan, last, session);
    }
    if (log) {
        log->finish();
    }
    if (interrupted) {
        return 128 + interrupted;
    }
    return session.endReason.empty() && !session.scanFailures &&
        (scan.error.empty() || scan.unsupported) &&
        (!last || anyReading) ? EXIT_SUCCESS : EXIT_FAILURE;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        usage(std::cout);
        return EXIT_SUCCESS;
    }
    try {
        return run(parseArgs(argc, argv));
    } catch (const std::invalid_argument& error) {
        std::cerr << "AutoDiag: " << error.what() << '\n';
        usage(std::cerr);
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "AutoDiag: " << error.what() << '\n';
        return interrupted ? 128 + interrupted : EXIT_FAILURE;
    }
}
