#include "core/machine.hpp"

namespace nc {

Machine integrexMachine() {
    CoolantType high{"high", "High-pressure pump", "M131", {}, true, "10 bar"};
    for (int i = 0; i <= 6; ++i) high.levels.push_back({std::to_string(10 * (i + 1)) + " bar", "M" + std::to_string(100 + i)});
    return {"Mazak Integrex i-450H S", "M9", {high, {"flood", "Flood, outside", "M8", {}, false, {}}, {"low", "Low pressure, through the tool", "M51", {}, false, {}}}};
}

} // namespace nc
