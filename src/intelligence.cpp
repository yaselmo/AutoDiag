#include "autodiag/output.hpp"

#include <algorithm>
#include <sstream>

namespace autodiag {
namespace {

Scan readCodes(Diagnostics& diagnostics, Query query) {
    Scan scan{};
    scan.timestamp = utcTimestamp();
    try {
        scan.codes = diagnostics.scan(query);
    } catch (const Unsupported& error) {
        scan.error = error.what();
        scan.unsupported = true;
    } catch (const ResponseError& error) {
        scan.error = error.what();
    }
    return scan;
}

}  // namespace

DiagnosticSnapshot inspect(Diagnostics& diagnostics, bool details) {
    DiagnosticSnapshot snapshot;
    snapshot.confirmed = readCodes(diagnostics, Query::StoredDtc);
    snapshot.confirmed.details = "ELM protocol ID: " + std::string(1, diagnostics.protocol()) +
        '\n' + diagnostics.discovery() + '\n';
    if (!details) {
        return snapshot;
    }
    snapshot.pending = readCodes(diagnostics, Query::PendingDtc);
    snapshot.permanent = readCodes(diagnostics, Query::PermanentDtc);
    const auto readOptional = [](std::string& status, auto read) {
        try {
            read();
        } catch (const Unsupported& error) {
            status = "Unsupported: " + std::string(error.what());
        } catch (const ResponseError& error) {
            status = "Unavailable: " + std::string(error.what());
        }
    };
    readOptional(snapshot.readiness, [&] { snapshot.readiness = diagnostics.readiness(); });
    readOptional(snapshot.freeze.text, [&] { snapshot.freeze = diagnostics.freezeFrame(); });
    return snapshot;
}

Scan summarize(const DiagnosticSnapshot& snapshot) {
    auto scan = snapshot.confirmed;
    if (snapshot.pending.timestamp.empty()) {
        return scan;
    }
    std::ostringstream out;
    out << "\nPending DTCs\n";
    printScan(out, snapshot.pending);
    out << "\nPermanent DTCs\n";
    printScan(out, snapshot.permanent);
    out << "\nMIL and readiness since clearing\n" << snapshot.readiness
        << "\n\nFreeze frame 0\n" << snapshot.freeze.text << '\n';
    scan.details += out.str();
    return scan;
}

std::string diagnosticGuidance(const DiagnosticSnapshot& snapshot, const std::optional<Sample>& sample,
                               VehicleFamily family) {
    std::ostringstream out;
    std::vector<std::string> mentioned;
    for (const auto* section : {&snapshot.confirmed, &snapshot.pending, &snapshot.permanent}) {
        for (const auto& code : section->codes) {
            if (std::find(mentioned.begin(), mentioned.end(), code) != mentioned.end()) {
                continue;
            }
            mentioned.push_back(code);
            out << "\n" << code << " inspection guidance\n";
            if (const auto* guide = faultGuide(code, family)) {
                out << guide->explanation << "\nPossible causes: " << guide->causes
                    << "\nPossible symptoms: " << guide->symptoms << "\nPriority: " << guide->severity
                    << "\nSuggested inspection: " << guide->inspection << '\n';
            } else {
                out << describeDtc(code) << ". Check service information for the vehicle and calibration.\n";
            }
            if (std::find(snapshot.freeze.codes.begin(), snapshot.freeze.codes.end(), code) !=
                    snapshot.freeze.codes.end()) {
                out << "Evidence: frame 0 identifies this code.";
                if (snapshot.freeze.rpm) {
                    out << " Recorded engine speed: " << *snapshot.freeze.rpm << " rpm.";
                }
                if (snapshot.freeze.coolant) {
                    out << " Recorded coolant: " << *snapshot.freeze.coolant << " C.";
                }
                out << '\n';
            }
            if (code == "P0171" && sample && sample->transportError.empty()) {
                const auto& trim = sample->readings[10].value;
                const auto& status = sample->readings[21].value;
                if (trim && status && *status == 2 && *trim >= 10) {
                    out << "Evidence: latest closed-loop bank 1 long-term trim was +" << *trim
                        << "%. Fuel correction is consistent with the code. Compare idle and steady-load trims.\n";
                }
            }
        }
    }
    if (!mentioned.empty()) {
        out << "\nECU codes and recorded readings are observations. Listed causes are hypotheses.\n";
    }
    return out.str();
}

}  // namespace autodiag
