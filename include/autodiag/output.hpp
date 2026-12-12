#pragma once

#include "autodiag/obd.hpp"
#include "autodiag/dtc.hpp"

#include <cstdio>
#include <iosfwd>
#include <memory>

namespace autodiag {

struct Scan {
    std::string timestamp;
    std::vector<std::string> codes;
    std::string error;
    std::string details;
    bool unsupported = false;
};

struct DiagnosticSnapshot {
    Scan confirmed;
    Scan pending;
    Scan permanent;
    FreezeFrame freeze;
    std::string readiness;
};

DiagnosticSnapshot inspect(Diagnostics& diagnostics, bool details);
Scan summarize(const DiagnosticSnapshot& snapshot);
std::string diagnosticGuidance(const DiagnosticSnapshot& snapshot,
                               const std::optional<Sample>& sample = {},
                               VehicleFamily family = VehicleFamily::Unspecified);
std::string utcTimestamp();
void printScan(std::ostream& out, const Scan& scan);
void printSample(std::ostream& out, const Sample& sample);

class OutputFile {
public:
    explicit OutputFile(const std::string& path);
    void write(const std::string& text);
    void finish();

private:
    struct CloseFile {
        void operator()(std::FILE* file) const noexcept { std::fclose(file); }
    };
    std::string path_;
    std::unique_ptr<std::FILE, CloseFile> file_;
};

class CsvLog {
public:
    explicit CsvLog(const std::string& path);
    void append(const Sample& sample);
    void finish();

private:
    OutputFile file_;
};

struct Session {
    struct Statistics {
        std::size_t count = 0;
        double sum = 0;
        double minimum = 0;
        double maximum = 0;
    };
    std::array<Statistics, sensors.size()> statistics{};
    std::size_t samples = 0;
    std::size_t failures = 0;
    std::size_t scanFailures = 0;
    std::vector<std::string> observedCodes;
    double seconds = 0;
    std::string endReason;
    void collect(const Sample& sample);
};

void writeReport(OutputFile& file, const Scan& scan, const std::optional<Sample>& sample,
                 const Session& session);

}  // namespace autodiag
