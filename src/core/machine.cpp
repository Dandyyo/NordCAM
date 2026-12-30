#include "core/machine.hpp"

#include <algorithm>

namespace nc {

// Typical measures of through-hole power chucks (Kitagawa B-200), the same as in ChipHappens.
// The main spindle comes with 12" or 15" and the second with 10" or 12", according to the brochure from Mazak.
std::vector<ChuckType> standardChucks() {
    return {{"8", "8\"", 210, 91, 52, false, false}, {"10", "10\"", 254, 100, 75, false, true},
            {"12", "12\"", 304, 110, 91, true, true}, {"15", "15\"", 381, 147, 100, true, false}};
}
const ChuckType* Machine::chuck(const std::string& id) const {
    const auto i = std::ranges::find(chucks, id, &ChuckType::id);
    return i == chucks.end() ? nullptr : &*i;
}
const ChuckType* Machine::standardChuck(int spindle) const {
    const auto i = std::ranges::find_if(chucks, [spindle](const ChuckType& c) { return c.fits(spindle); });
    return i == chucks.end() ? nullptr : &*i;
}

Machine integrexMachine() {
    CoolantType high{"high", "High-pressure pump", "M131", {}, true, "10 bar"};
    for (int i = 0; i <= 6; ++i) high.levels.push_back({std::to_string(10 * (i + 1)) + " bar", "M" + std::to_string(100 + i)});
    return {"Mazak Integrex i-450H S", "M9", {high, {"flood", "Flood, outside", "M8", {}, false, {}}, {"low", "Low pressure, through the tool", "M51", {}, false, {}}},
            2, 1500, standardChucks()};
}

} // namespace nc
