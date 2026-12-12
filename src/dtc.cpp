#include "autodiag/dtc.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace autodiag {

std::string_view describeDtc(std::string_view code) {
    using Entry = std::pair<std::string_view, std::string_view>;
    // Sorted by code for binary search. Descriptions refer to detected conditions.
    static constexpr Entry catalog[]{
        {"P0010", "Camshaft position actuator circuit, bank 1"},
        {"P0011", "Intake camshaft timing over-advanced or system performance, bank 1"},
        {"P0016", "Crankshaft and intake camshaft position correlation, bank 1"},
        {"P0030", "Upstream oxygen sensor heater control circuit, bank 1"},
        {"P0068", "MAP or MAF and throttle position correlation"},
        {"P0087", "Fuel rail or system pressure too low"},
        {"P0100", "Mass or volume air flow circuit malfunction"},
        {"P0101", "Mass or volume air flow circuit range or performance"},
        {"P0102", "Mass or volume air flow circuit low input"},
        {"P0103", "Mass or volume air flow circuit high input"},
        {"P0106", "Manifold absolute or barometric pressure circuit range or performance"},
        {"P0113", "Intake air temperature sensor circuit high input"},
        {"P0117", "Engine coolant temperature sensor circuit low input"},
        {"P0118", "Engine coolant temperature sensor circuit high input"},
        {"P0128", "Coolant temperature below thermostat regulating temperature"},
        {"P0130", "Oxygen sensor circuit malfunction, bank 1 sensor 1"},
        {"P0133", "Oxygen sensor circuit slow response, bank 1 sensor 1"},
        {"P0135", "Oxygen sensor heater circuit malfunction, bank 1 sensor 1"},
        {"P0141", "Oxygen sensor heater circuit malfunction, bank 1 sensor 2"},
        {"P0171", "System too lean, bank 1"},
        {"P0172", "System too rich, bank 1"},
        {"P0174", "System too lean, bank 2"},
        {"P0175", "System too rich, bank 2"},
        {"P0191", "Fuel rail pressure sensor circuit range or performance"},
        {"P0201", "Injector circuit open, cylinder 1"},
        {"P0234", "Turbocharger or supercharger overboost"},
        {"P0299", "Turbocharger or supercharger underboost"},
        {"P0300", "Random or multiple cylinder misfire detected"},
        {"P0301", "Cylinder 1 misfire detected"},
        {"P0302", "Cylinder 2 misfire detected"},
        {"P0303", "Cylinder 3 misfire detected"},
        {"P0304", "Cylinder 4 misfire detected"},
        {"P0305", "Cylinder 5 misfire detected"},
        {"P0306", "Cylinder 6 misfire detected"},
        {"P0325", "Knock sensor 1 circuit malfunction"},
        {"P0335", "Crankshaft position sensor A circuit malfunction"},
        {"P0340", "Camshaft position sensor A circuit malfunction"},
        {"P0351", "Ignition coil A primary or secondary circuit malfunction"},
        {"P0401", "Exhaust gas recirculation flow insufficient"},
        {"P0402", "Exhaust gas recirculation flow excessive"},
        {"P0420", "Catalyst system efficiency below threshold, bank 1"},
        {"P0430", "Catalyst system efficiency below threshold, bank 2"},
        {"P0440", "Evaporative emission control system malfunction"},
        {"P0442", "Evaporative emission system small leak detected"},
        {"P0455", "Evaporative emission system gross leak detected"},
        {"P0456", "Evaporative emission system very small leak detected"},
        {"P0500", "Vehicle speed sensor A malfunction"},
        {"P0507", "Idle control system RPM higher than expected"},
        {"P0562", "System voltage low"},
        {"P0606", "Control module processor fault"},
        {"P0700", "Transmission control system malfunction"},
        {"P0715", "Input or turbine speed sensor A circuit malfunction"},
        {"P0740", "Torque converter clutch circuit malfunction"},
        {"U0073", "Control module communication bus A off"},
        {"U0100", "Lost communication with ECM or PCM A"},
        {"U0101", "Lost communication with transmission control module"},
        {"U0121", "Lost communication with anti-lock brake system control module"}
    };
    const auto found = std::lower_bound(std::begin(catalog), std::end(catalog), code,
        [](const Entry& entry, std::string_view key) { return entry.first < key; });
    if (found != std::end(catalog) && found->first == code) {
        return found->second;
    }
    return "Description unavailable in the built-in catalog";
}

}  // namespace autodiag

namespace autodiag {
namespace {

// Original editorial content. See docs/dtc-data.md for the license and references.
constexpr FaultGuide guides[]{
    {"P0101", "", "The measured airflow disagreed with the engine's expected airflow.",
     "Air leaks, restricted intake, airflow meter or wiring faults.",
     "Hesitation, rough running or reduced power.", "Prompt inspection",
     "Inspect the air filter, intake ducting and meter connector. Compare airflow with load and engine speed."},
    {"P0118", "", "The coolant temperature input voltage was higher than expected.",
     "Open connector, damaged wiring or faulty temperature sensor.",
     "Cooling fan behavior or cold-start fueling may change.", "Prompt inspection",
     "Compare cold coolant and intake air readings. Inspect the sensor connector and wiring."},
    {"P0128", "", "Coolant did not warm up as expected under the monitor conditions.",
     "Thermostat staying open, biased sensor, or a cooling-system issue.",
     "Slow warm-up or reduced cabin heat.", "Service soon",
     "Check coolant level when cold and review the warm-up trend and sensor plausibility."},
    {"P0171", "", "The bank 1 fuel correction reached the lean-system monitor limit.",
     "Unmetered intake air, weak fuel delivery, incorrect airflow measurement, or an exhaust leak.",
     "Rough idle, hesitation or a warning lamp.", "Prompt inspection",
     "Inspect intake and PCV hoses, then compare warm fuel trims at idle and steady load. Check fuel delivery and exhaust integrity as indicated."},
    {"P0172", "", "The bank 1 fuel correction reached the rich-system monitor limit.",
     "Excess fuel delivery, purge flow, or biased airflow or temperature measurements.",
     "Fuel odor, rough running or excess fuel consumption.", "Prompt inspection",
     "Inspect intake restrictions and compare fuel trims and temperature. Check purge and injector leakage if indicated."},
    {"P0300", "", "The ECU detected misfire activity without identifying only one cylinder.",
     "Ignition faults, incorrect mixture, injector faults, or low compression.",
     "Shaking, hesitation or power loss.", "Urgent if the MIL flashes or the engine runs poorly",
     "Inspect ignition and mixture evidence. Use cylinder-specific codes or service diagnostics to narrow the cause."},
    {"P0420", "", "The bank 1 catalyst monitor measured efficiency below its threshold.",
     "Catalyst degradation, exhaust leaks, sensor faults, or upstream misfire or mixture problems.",
     "Often a warning lamp with few drivability symptoms.", "Service soon",
     "Resolve misfire and fuel-trim faults first. Inspect for exhaust leaks and compare oxygen sensor behavior before condemning the catalyst."},
    {"P0455", "", "The evaporative emissions monitor detected a large loss of sealing.",
     "Loose cap, disconnected vapor hose or valve sealing fault.",
     "A warning lamp or fuel odor.", "Prompt inspection if fuel odor is present",
     "Check the cap and seal and inspect visible vapor hoses. Follow the model-specific leak-test procedure."},
    {"P0562", "", "A module measured system voltage below its expected range.",
     "Weak battery, charging fault, or high resistance in power or ground connections.",
     "Hard starting or intermittent electrical warnings.", "Prompt inspection",
     "Compare control module voltage with a calibrated meter and inspect the battery, terminals and grounds."},
    {"P1133", "GM", "On documented GM calibrations, the upstream bank 1 oxygen sensor changed state too slowly or too infrequently.",
     "Sensor or wiring degradation, exhaust leakage, or mixture problems.",
     "A warning lamp, sometimes with no obvious drivability change.", "Service soon",
     "Verify the code definition for this engine and calibration. Inspect wiring and exhaust integrity and review warm sensor activity."}
};

}  // namespace

const FaultGuide* faultGuide(std::string_view code, VehicleFamily family) {
    for (const auto& entry : guides) {
        if (entry.code == code && (entry.family.empty() || family == VehicleFamily::GM)) {
            return &entry;
        }
    }
    return nullptr;
}

}  // namespace autodiag
