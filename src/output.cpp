#include "autodiag/output.hpp"
#include "autodiag/dtc.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <ctime>
#include <iomanip>
#include <locale>
#include <sstream>
#include <system_error>

namespace autodiag {
namespace {

[[noreturn]] void fileError(const std::string& operation, const std::string& path) {
    const int error = errno;
    throw std::runtime_error(operation + " " + path + ": " + std::generic_category().message(error));
}

std::string numeric(double value) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::setprecision(8) << value;
    return text.str();
}

}  // namespace

std::string utcTimestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto seconds = floor<std::chrono::seconds>(now);
    const auto epoch = system_clock::to_time_t(seconds);
    const auto fraction = duration_cast<milliseconds>(now - seconds).count();
    std::tm utc{};
    std::array<char, 32> buffer{};
    if (!gmtime_r(&epoch, &utc) ||
        std::strftime(buffer.data(), buffer.size(), "%Y-%m-%dT%H:%M:%S", &utc) == 0) {
        throw std::runtime_error("Could not format UTC time");
    }
    std::ostringstream timestamp;
    timestamp.imbue(std::locale::classic());
    timestamp << buffer.data() << '.' << std::setfill('0') << std::setw(3) << fraction << 'Z';
    return timestamp.str();
}

void printScan(std::ostream& out, const Scan& scan) {
    if (!scan.error.empty()) {
        out << (scan.unsupported ? "Unsupported: " : "Fault scan failed: ") << scan.error << '\n';
    } else if (scan.codes.empty()) {
        out << "No faults detected\n";
    } else {
        for (const auto& code : scan.codes) {
            out << "Fault detected: " << code << "  " << describeDtc(code) << '\n';
        }
        out << "Total faults: " << scan.codes.size() << '\n';
    }
    out << scan.details;
}

void printSample(std::ostream& out, const Sample& sample) {
    out << "Live sample " << sample.timestamp << '\n';
    for (std::size_t i = 0; i < sensors.size(); ++i) {
        const auto& sensor = sensors[i];
        const auto& reading = sample.readings[i];
        out << "  " << sensor.label << ": ";
        if (reading.value) {
            out << numeric(*reading.value) << ' ' << sensor.unit;
            if (sensor.query == Query::FuelStatus) {
                switch (static_cast<unsigned>(*reading.value)) {
                case 1: out << " (open loop, insufficient temperature)"; break;
                case 2: out << " (closed loop, oxygen sensor feedback)"; break;
                case 4: out << " (open loop, load or deceleration fuel cut)"; break;
                case 8: out << " (open loop, system fault)"; break;
                case 16: out << " (closed loop, feedback fault)"; break;
                default: out << " (unrecognized status)"; break;
                }
            }
        } else {
            out << "N/A (" << reading.error << ')';
        }
        out << '\n';
    }
}

OutputFile::OutputFile(const std::string& path)
    : path_(path), file_(std::fopen(path.c_str(), "wx")) {
    if (!file_) {
        fileError("Creating", path);
    }
}

void OutputFile::write(const std::string& text) {
    if (std::fwrite(text.data(), 1, text.size(), file_.get()) != text.size() ||
        std::fflush(file_.get()) != 0) {
        fileError("Writing", path_);
    }
}

void OutputFile::finish() {
    if (std::fclose(file_.release()) != 0) {
        fileError("Closing", path_);
    }
}

CsvLog::CsvLog(const std::string& path) : file_(path) {
    std::string header = "timestamp_utc";
    for (const auto& sensor : sensors) {
        header += ',';
        header += sensor.column;
    }
    file_.write(header + '\n');
}

void CsvLog::append(const Sample& sample) {
    std::string row = sample.timestamp;
    for (const auto& reading : sample.readings) {
        row += ',';
        if (reading.value) {
            row += numeric(*reading.value);
        }
    }
    file_.write(row + '\n');
}

void CsvLog::finish() {
    file_.finish();
}

void Session::collect(const Sample& sample) {
    ++samples;
    for (std::size_t i = 0; i < sensors.size(); ++i) {
        const auto& reading = sample.readings[i];
        failures += reading.failed;
        if (reading.value) {
            const auto value = *reading.value;
            auto& stats = statistics[i];
            stats.minimum = stats.count ? std::min(stats.minimum, value) : value;
            stats.maximum = stats.count ? std::max(stats.maximum, value) : value;
            stats.sum += value;
            ++stats.count;
        }
    }
}

void writeReport(OutputFile& file, const Scan& scan, const std::optional<Sample>& sample,
                 const Session& session) {
    std::ostringstream report;
    report << "AutoDiag diagnostic report\n"
           << "Generated " << utcTimestamp() << "\n\n"
           << "Stored OBD-II faults, scanned " << scan.timestamp << '\n';
    printScan(report, scan);
    if (sample) {
        report << '\n';
        printSample(report, *sample);
    }
    report << "\nSession duration: " << numeric(session.seconds) << " s\n"
           << "Samples: " << session.samples << "\n"
           << "Telemetry request failures: " << session.failures << "\n";
    report << "Stored DTC scan failures: " << session.scanFailures << '\n';
    for (const auto& code : session.observedCodes) {
        report << "Observed in repeat scan: " << code << "  " << describeDtc(code) << '\n';
    }
    if (!session.endReason.empty()) {
        report << "Session end: " << session.endReason << '\n';
    }
    for (std::size_t i = 0; i < sensors.size() && session.samples; ++i) {
        const auto& stats = session.statistics[i];
        report << "  " << sensors[i].label << " | missing " << session.samples - stats.count;
        if (stats.count && sensors[i].query != Query::FuelStatus) {
            report << " | min " << numeric(stats.minimum)
                   << " | mean " << numeric(stats.sum / stats.count)
                   << " | max " << numeric(stats.maximum) << ' ' << sensors[i].unit;
        }
        report << '\n';
    }
    report << "Diagnostic observations only. No certified mechanical assessment.\n";
    file.write(report.str());
    file.finish();
}

}  // namespace autodiag
