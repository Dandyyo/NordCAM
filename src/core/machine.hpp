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
struct ChuckType {
    std::string id;             // never changes, so parts keep their choice when it is renamed
    std::string name;
    double diameter{0}, height{0}, bore{0}; // the body, without the jaws
    bool main{true}, second{true};          // the spindles it can be mounted on
    [[nodiscard]] bool fits(int spindle) const { return spindle == 0 ? main : second; }
    friend bool operator==(const ChuckType&, const ChuckType&) = default;
};
struct Machine {
    std::string name;
    std::string coolantOff{"M9"};
    std::vector<CoolantType> coolants; // written in this order
    int spindles{2};
    double spindleDistance{1500};      // between the spindle noses, with the second spindle in its home position
    std::vector<ChuckType> chucks;
    double toolChange{10};             // seconds, for the total time; a guess until it is measured
    [[nodiscard]] const ChuckType* chuck(const std::string& id) const;
    [[nodiscard]] const ChuckType* standardChuck(int spindle) const; // the first one that fits
    friend bool operator==(const Machine&, const Machine&) = default;
};
struct CoolantUse { // a choice in one operation
    std::string id, level;      // the level is empty when no pressure code is wanted
    friend bool operator==(const CoolantUse&, const CoolantUse&) = default;
};
std::vector<ChuckType> standardChucks(); // 8" to 15"
Machine integrexMachine();

} // namespace nc
