// The machine definition (MDD): what this machine has, and the codes for it.
#pragma once
#include <array>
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
    double maxRpm{0};                       // what it is made for; 0 = not known
    [[nodiscard]] bool fits(int spindle) const { return spindle == 0 ? main : second; }
    friend bool operator==(const ChuckType&, const ChuckType&) = default;
};
// The sensor that the milling tools are measured against, to find a broken one. The program has `before`, the line with `code` and
// E, which is how much the tool may differ, and then `after`.
struct ToolCheck {
    bool on{false};             // the machine has one
    std::string before, code, after;
    double tolerance{0.5};      // what a new process starts with, mm
    friend bool operator==(const ToolCheck&, const ToolCheck&) = default;
};
// What makes the control round corners and keep the feed in milling, such as G61.1, G5.1 or G187. Every control has its own, so the
// codes are here. A # in `code` is the number that is chosen in the operation.
struct Smoothing {
    bool on{false};             // the machine has it
    std::string code, off;
    int first{1}, last{10}, usual{1}; // the numbers there are, and what a new process starts with
    [[nodiscard]] bool numbered() const { return code.find('#') != std::string::npos; }
    [[nodiscard]] std::string word() const; // the letter before the number
    [[nodiscard]] std::string name() const; // without the number: "G61.1"
    [[nodiscard]] std::string with(int number) const;
    friend bool operator==(const Smoothing&, const Smoothing&) = default;
};
enum class MachineKind { MillTurn, Lathe, Mill };
struct Machine {
    std::string name;
    std::string coolantOff{"M9"};
    std::vector<CoolantType> coolants; // written in this order
    int spindles{2};
    double spindleDistance{1500};      // between the spindle noses, with the second spindle in its home position
    std::vector<ChuckType> chucks;
    double toolChange{10};             // seconds, for the total time; a guess until it is measured
    MachineKind kind{MachineKind::MillTurn};
    std::array<double, 3> travel{};    // X, Y and Z; 0 = not known
    double rapid{20};                  // m/min, for the time; an average over short and long moves
    double millRpm{0};                 // the fastest the milling spindle turns; 0 = not known
    std::array<double, 2> turnRpm{};   // and the main and the second spindle
    std::string taper{};               // of the milling spindle: "BT40"
    int toolPlaces{0};
    double tableX{0}, tableY{0};       // of a milling machine
    std::string post{};                 // chosen together with this machine; a file in the folder posts
    ToolCheck toolCheck{};
    Smoothing smoothing{};
    [[nodiscard]] bool turns() const { return kind != MachineKind::Mill; }
    [[nodiscard]] bool mills() const { return kind != MachineKind::Lathe; }
    [[nodiscard]] const ChuckType* chuck(const std::string& id) const;
    [[nodiscard]] const ChuckType* standardChuck(int spindle) const; // the first one that fits
    [[nodiscard]] Machine forPaths() const { Machine m = *this; m.name.clear(); m.coolantOff.clear(); m.coolants.clear(); m.toolChange = 0; m.post.clear(); return m; } // without what only the program and the total time need
    friend bool operator==(const Machine&, const Machine&) = default;
};
struct CoolantUse { // a choice in one operation
    std::string id, level;      // the level is empty when no pressure code is wanted
    friend bool operator==(const CoolantUse&, const CoolantUse&) = default;
};
std::vector<ChuckType> standardChucks(); // 8" to 15"
Machine integrexMachine();
Machine latheMachine();   // one spindle and no milling
Machine fanucMill();      // an ordinary vertical machining centre with three axes
std::vector<Machine> machineTemplates();

} // namespace nc
