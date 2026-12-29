// The machine definition (MDD): what this machine has, and the codes for it.
#pragma once
#include <string>
#include <vector>

namespace nc {

struct CoolantLevel {
    std::string name, code;     // "10 bar", "M100"
    friend bool operator==(const CoolantLevel&, const CoolantLevel&) = default;
};
struct CoolantType {
    std::string id;             // never changes, so operations keep their choice when it is renamed
    std::string name, code;
    std::vector<CoolantLevel> levels;
    bool standard{false};       // on for new processes
    std::string standardLevel;
    friend bool operator==(const CoolantType&, const CoolantType&) = default;
};
struct Machine {
    std::string name;
    std::string coolantOff{"M9"};
    std::vector<CoolantType> coolants; // written in this order
    friend bool operator==(const Machine&, const Machine&) = default;
};
struct CoolantUse { // a choice in one operation
    std::string id, level;      // the level is empty when no pressure code is wanted
    friend bool operator==(const CoolantUse&, const CoolantUse&) = default;
};
Machine integrexMachine();

} // namespace nc
