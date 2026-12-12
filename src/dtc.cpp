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
