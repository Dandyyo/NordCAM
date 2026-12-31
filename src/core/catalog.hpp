// The standard geometries: turning inserts (ISO 1832), tool holders (ISO 5608),
// threading inserts and thread forms. Only facts; the tool decides what it uses.
#pragma once
#include "core/geometry.hpp"
#include <span>
#include <string>
#include <string_view>

namespace nc {

struct Tool;

struct InsertShape { char letter; double angle; const char* name; bool longSided; }; // corner angle, degrees; 0 = round
std::span<const InsertShape> insertShapes();
const InsertShape* insertShape(std::string_view letter);

struct LetterValue { char letter; double value; };
std::span<const LetterValue> clearanceAngles();                  // insert normal clearance, degrees
struct CodeValue { const char* code; double value; };
std::span<const CodeValue> insertThicknesses();
std::span<const CodeValue> noseRadii();
// Sizes of one shape: code and diameter of the inscribed circle.
std::vector<CodeValue> insertSizes(char shape);

struct HolderStyle { char letter; double angle; bool endCutting; bool straight; };
std::span<const HolderStyle> holderStyles();
double leadAngleOf(const HolderStyle& h, double tipAngle);
// The corner of a standard insert that cuts in this holder: a 75 degree holder uses the 100 degree corner of a C insert
// (DCRN, DCKN and DCBN), every other one the corner the shape is named after.
double cornerOf(const HolderStyle& h, const InsertShape& s);
void setHolderStyle(Tool& t, char letter);

enum class ThreadForm { Metric, Unified, MetricJ, Whitworth, PipeTaper, Npt, Trapezoidal, Acme, StubAcme, Round, ButtressMetric, ButtressAmerican, ButtressBritish };
inline constexpr int kThreadForms = 13;
struct ThreadShape {
    const char* name;
    const char* code;            // as written on a full profile insert
    double lead, trail;          // flank angles from the normal: towards the chuck and away from it
    double taper;                // radius per length
    bool inch;
    int cycleAngle;              // tool angle word of the machine's cycle; 0 = plunge straight in
};
const ThreadShape& threadShape(ThreadForm f);
struct ThreadTooth { double depth, radius, flat; }; // of the insert that cuts the full profile
ThreadTooth threadTooth(ThreadForm f, double pitch, bool inside);
// Depth in radius for the insert that is used; a smaller nose has to go deeper.
double threadDepthFor(ThreadForm f, double pitch, bool inside, const Tool& tool);
double firstCutFor(double pitch, double depth, double allowance);

struct ThreadSize { std::string name; ThreadForm form; double major; double pitch; };
const std::vector<ThreadSize>& threadSizes();
// Diameter to type for a thread: the major diameter outside, the hole inside.
double threadDiameterOf(const ThreadSize& s, bool inside);

struct ThreadInsertSize { const char* code; double inscribed; };
std::span<const ThreadInsertSize> threadInsertSizes();
struct PartialProfile { const char* letters; double pitchMin, pitchMax, edge; double r60out, r60in, r55; };
std::span<const PartialProfile> partialProfiles();

// Centre drills: form A (ISO 866), B with a protecting chamfer (ISO 2540) and R with a radius (ISO 2541).
struct CentreDrillSize { char form; double pilot, body, length, chamfer, radius, mouth; }; // mouth: diameter of the hole at the front
std::vector<CentreDrillSize> centreDrillSizes(char form);
bool setCentreDrill(Tool& t, char form, double pilot); // false when there is no such size
double centreMouthOf(const Tool& t);                   // the standard one, or one worked out from the measures

// Fills in everything that follows from a code such as "CNMG 120408" or "16ER 1.5 ISO".
// False when the code is not recognised; the tool is then unchanged.
bool applyInsertCode(Tool& t, std::string_view code);
std::string insertCode(const Tool& t);
void fitThreadInsert(Tool& t);    // the measures that follow from form, pitch range and size

} // namespace nc
