#pragma once

#include "autodiag/elm327.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace autodiag {

class ResponseError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Sensor {
    Query query;
    std::string_view label;
    std::string_view unit;
    std::string_view column;
};

inline constexpr std::array<Sensor, 25> sensors{{
    {Query::Rpm, "Engine speed", "rpm", "rpm"},
    {Query::Speed, "Vehicle speed", "km/h", "speed_kmh"},
    {Query::Coolant, "Coolant temperature", "C", "coolant_c"},
    {Query::Load, "Calculated engine load", "%", "load_pct"},
    {Query::Throttle, "Throttle position", "%", "throttle_pct"},
    {Query::Intake, "Intake air temperature", "C", "intake_c"},
    {Query::Map, "Intake manifold absolute pressure", "kPa", "map_kpa"},
    {Query::Maf, "Mass airflow", "g/s", "maf_g_s"},
    {Query::FuelLevel, "Fuel level", "%", "fuel_level_pct"},
    {Query::ShortTrim1, "Short-term fuel trim bank 1", "%", "stft_b1_pct"},
    {Query::LongTrim1, "Long-term fuel trim bank 1", "%", "ltft_b1_pct"},
    {Query::ShortTrim2, "Short-term fuel trim bank 2", "%", "stft_b2_pct"},
    {Query::LongTrim2, "Long-term fuel trim bank 2", "%", "ltft_b2_pct"},
    {Query::Oxygen1, "Narrowband oxygen sensor 1", "V", "o2_1_v"},
    {Query::Oxygen2, "Narrowband oxygen sensor 2", "V", "o2_2_v"},
    {Query::Oxygen3, "Narrowband oxygen sensor 3", "V", "o2_3_v"},
    {Query::Oxygen4, "Narrowband oxygen sensor 4", "V", "o2_4_v"},
    {Query::Oxygen5, "Narrowband oxygen sensor 5", "V", "o2_5_v"},
    {Query::Oxygen6, "Narrowband oxygen sensor 6", "V", "o2_6_v"},
    {Query::Oxygen7, "Narrowband oxygen sensor 7", "V", "o2_7_v"},
    {Query::Oxygen8, "Narrowband oxygen sensor 8", "V", "o2_8_v"},
    {Query::FuelStatus, "Fuel system 1 status", "bitmask", "fuel_system_1_mask"},
    {Query::FuelStatus, "Fuel system 2 status", "bitmask", "fuel_system_2_mask"},
    {Query::Voltage, "Control module voltage", "V", "module_v"},
    {Query::Runtime, "Engine runtime", "s", "engine_runtime_s"}
}};

class Unsupported : public ResponseError {
    using ResponseError::ResponseError;
};

struct Reading {
    std::optional<double> value;
    std::string error;
    bool failed = false;
    bool unsupported = false;
};

struct Sample {
    std::string timestamp;
    std::array<Reading, sensors.size()> readings;
    std::string transportError;
};

std::string decodeDtc(std::uint8_t first, std::uint8_t second);
enum class DtcLayout { Counted, Legacy, Emulator };
std::vector<std::string> parseStoredDtcs(std::string_view reply, DtcLayout layout, Query query = Query::StoredDtc);
double parseSensor(std::string_view reply, Query query, unsigned channel = 0);

struct FreezeFrame {
    std::string text;
    std::vector<std::string> codes;
    std::optional<double> rpm;
    std::optional<double> speed;
    std::optional<double> coolant;
};

class Diagnostics {
public:
    Diagnostics(Elm327& adapter, bool legacyDtc);
    std::vector<std::string> scan(Query query = Query::StoredDtc);
    std::string readiness();
    FreezeFrame freezeFrame();
    std::string discovery() const;
    char protocol() const { return protocol_; }
    Sample sample(std::string timestamp);

private:
    Elm327& adapter_;
    DtcLayout dtcLayout_;
    char protocol_;
    std::array<bool, 97> supported_{};
    std::string discoveryWarning_;
};

}  // namespace autodiag
