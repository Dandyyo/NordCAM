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

std::string Smoothing::word() const {
    const auto i = code.find('#');
    return i == std::string::npos || i == 0 ? std::string() : code.substr(i - 1, 1);
}
std::string Smoothing::name() const {
    const auto i = code.find('#');
    return i == std::string::npos ? code : code.substr(0, i ? i - 1 : 0);
}
std::string Smoothing::with(int number) const {
    std::string out = code;
    if (const auto i = out.find('#'); i != std::string::npos) out.replace(i, 1, std::to_string(number));
    return out;
}

Machine integrexMachine() {
    CoolantType high{"high", "High-pressure pump", "M131", {}, true, "10 bar"};
    for (int i = 0; i <= 6; ++i) high.levels.push_back({std::to_string(10 * (i + 1)) + " bar", "M" + std::to_string(100 + i)});
    Machine m{"Mazak Integrex i-450H S", "M9", {high, {"flood", "Flood, outside", "M8", {}, false, {}}, {"low", "Low pressure, through the tool", "M51", {}, false, {}}},
              2, 1500, standardChucks()};
    // Travel and speed from the brochure for the 1500U; the tool holders and the magazine are options.
    m.travel = {695, 300, 1585};
    m.millRpm = 12000;
    m.toolCheck = {true, "M283", "G136B1J9M1Q52", "M284", 0.5}; // as in a program that runs on the machine
    m.smoothing = {true, "G61.1P#", "G64", 0, 99, 5};
    m.post = "mazak-integrex-i450hs.lua";
    return m;
}
Machine latheMachine() {
    Machine m{"Lathe with one spindle", "M9", {{"flood", "Flood, outside", "M8", {}, true, {}}}, 1, 1500, standardChucks()};
    for (ChuckType& c : m.chucks) { c.main = true; c.second = false; }
    m.kind = MachineKind::Lathe;
    m.post = "mazak-integrex-i450hs.lua";
    return m;
}
Machine fanucMill() {
    Machine m{"3-axis mill, Fanuc", "M9", {{"flood", "Flood, outside", "M8", {}, true, {}}}, 1, 1500, {}};
    m.kind = MachineKind::Mill;
    m.travel = {800, 500, 550}; // starting values close to common machines of this size
    m.rapid = 30;
    m.millRpm = 10000;
    m.taper = "BT40";
    m.toolPlaces = 24;
    m.tableX = 1000;
    m.tableY = 500;
    m.post = "fanuc-3-axis.lua";
    return m;
}
std::vector<Machine> machineTemplates() { return {integrexMachine(), latheMachine(), fanucMill()}; }

} // namespace nc
