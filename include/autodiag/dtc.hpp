#pragma once

#include <string_view>

namespace autodiag {
std::string_view describeDtc(std::string_view code);
}

namespace autodiag {

enum class VehicleFamily { Unspecified, GM };

struct FaultGuide {
    std::string_view code;
    std::string_view family;
    std::string_view explanation;
    std::string_view causes;
    std::string_view symptoms;
    std::string_view severity;
    std::string_view inspection;
};

const FaultGuide* faultGuide(std::string_view code, VehicleFamily family = VehicleFamily::Unspecified);
}
