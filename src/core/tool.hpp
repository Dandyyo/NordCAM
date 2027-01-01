#pragma once
#include "core/catalog.hpp"
#include "core/region.hpp"
#include <string>
#include <vector>

namespace nc {

enum class ToolKind { Outside, Inside, Groove, GrooveInside, Thread, ThreadInside, Drill, GrooveFace, Mill };
enum class Rotation { Cw, Ccw };

// Tools that turn in the milling spindle. The last four before the drawn profile are for finishing holes.
enum class MillForm { End, Bull, Ball, Shoulder, Face, HighFeed, Chamfer, Lollipop, ThreadSingle, ThreadMulti, Slot, Dovetail, CornerRound, Taper, Tap, Reamer, BoringHead, Own };
inline constexpr int kMillForms = 18;
struct Mill {
    MillForm form{MillForm::End};
    int teeth{4};
    double cut{22};             // length of the cutting edges along the axis; the largest depth of an insert cutter
    double corner{0};           // corner radius; high feed: the radius to program; taper: at the tip; corner rounding: the radius it makes
    double angle{45};           // chamfer: the whole tip angle; face: approach angle; dovetail: from the bottom; taper: each side
    double tip{0};              // diameter at the tip: chamfer and corner rounding
    double neck{0}, neckLength{0}; // behind the cutting edges; 0 = no neck
    double shank{10};
    int rows{1};                // teeth along the axis of a thread mill
    bool outside{false};        // the profile of a thread mill is for an outside thread
    bool centre{true};          // cuts over the centre, so it can go straight down
    double ramp{3};             // largest ramp angle, degrees
    double speed{0}, feed{0};   // m/min and mm per tooth (per turn for a tap); 0 = not given
    std::vector<Point> drawn;   // a profile of one's own, from the tip and back: z and radius
    friend bool operator==(const Mill&, const Mill&) = default;
};

// Cutting data of a tool for one material: from its maker, or what was used before.
struct CutData {
    int material{-1};           // the place in the list of materials; -1 = all of them
    int process{-1};            // the Process it is for; -1 = all of them
    double speed{0};            // m/min
    double feed{0};             // mm for each turn, or for each tooth of a milling tool; 0 = not given
    double depth{0}, side{0};   // the cut it was used in: how deep, and how far sideways when milling; 0 = not given
    bool tried{false};          // on the machine
    std::string note{};
    friend bool operator==(const CutData&, const CutData&) = default;
};

struct Tool {
    int number{1};
    int suffix{1};              // Mazak tool ID suffix, e.g. T001.02
    std::string name{"CNMG 120408"};
    ToolKind kind{ToolKind::Outside};
    double noseRadius{0.8};
    double tipAngle{80.0};      // insert corner angle, degrees
    double leadAngle{95.0};     // approach angle, degrees
    double edgeLength{12.0};    // cutting edge length
    double width{3.0};          // grooving width
    // The corner that is measured: the one towards the chuck, or towards the centre for a face groove. Otherwise the other one.
    bool otherCorner{false};
    // Turning: measured to where the measuring lines in X and Z cross, not to the nose. They are the same point unless
    // another part of the insert reaches further than the nose, as it does when the tool is held at an angle.
    bool crossing{false};
    bool inch{false};           // its measures are shown in inches; they are always kept in millimetres
    double faceMin{0}, faceMax{0}; // outer diameter of the first cut a face grooving blade has room for; 0 = not known
    double diameter{20.0};      // drills
    double pointAngle{140.0};   // drills
    // Centre drills, ISO 866 (A), 2540 (B) and 2541 (R). `diameter` is the pilot, and the tip is a 120 degree point.
    std::string centre;         // the form, or empty for another drill
    double pilotLength{0};      // from the tip to the 60 degree cone; R: to the end of the radius
    double bodyDiameter{0};
    double chamferDiameter{0};  // B: where the 60 degree cone ends and the protecting 120 degree chamfer starts
    double flareRadius{0};      // R
    double bAxis{0.0};          // milling head angle for the main spindle side
    Rotation rotation{Rotation::Cw};
    int tile{0};                // place in the tool list
    std::string comment, holder, material;
    // Standard insert; without a shape letter the angles above are used as they are.
    std::string insert;         // ISO shape letter
    std::string insertType{"NMG"}; // clearance, tolerance and type letters
    std::string style;          // ISO letter of the holder
    double inscribed{12.7};     // diameter of the inscribed circle
    double thickness{4.76};
    double clearanceAngle{0};
    // Threading inserts
    ThreadForm threadForm{ThreadForm::Metric};
    bool fullProfile{false};
    double pitchMin{0}, pitchMax{0}; // 0 = any pitch
    double tipFlat{0};          // width of a flat tip
    double toothHeight{0};      // 0 = no body behind the tooth is known
    double edgeOffset{0};       // from the middle of the tooth to the side of the insert
    // The holder in the lathe plane: a shank or bar along the B axis, and what it is mounted in.
    double holderWidth{0};      // shank width or bar diameter; 0 = not known, and then not checked
    double holderOffset{0};     // from the tip to the centre line, away from the work
    double holderLength{0};     // from the tip to the mount; drills: from the end of the drill
    double mountDiameter{0};    // 0 = not known
    double life{0};             // minutes in the cut for one edge; 0 = not known
    double minHole{0};          // the smallest hole diameter a bar can work in, by its maker; 0 = worked out from its measures
    std::vector<CutData> data;
    Mill mill;                  // `diameter` is the cutting one, and `edgeLength` is how far the tool reaches out of the holder
    friend bool operator==(const Tool&, const Tool&) = default;

    [[nodiscard]] bool milling() const { return kind == ToolKind::Mill; }
    [[nodiscard]] const CutData* dataFor(int of, int process) const; // for a material: the row that says the most about it, or none
    [[nodiscard]] bool onAxis() const { return kind == ToolKind::Drill || milling(); } // turns around its own axis
    [[nodiscard]] bool threadMill() const { return milling() && (mill.form == MillForm::ThreadSingle || mill.form == MillForm::ThreadMulti); }
    // Half of the cutting part of a milling tool, from the middle of the tip and back; it may be narrower further back.
    [[nodiscard]] Polyline millProfile() const;
    [[nodiscard]] Polyline millShank() const;     // the neck and the shank behind it, up to the holder; they must not touch the work
    [[nodiscard]] double largest() const;         // the widest diameter that cuts
    void setMillForm(MillForm f);                 // with common measures for this diameter
    void fitMill();                               // lengths, teeth and shank that are common for this form and diameter
    void fitThreadMill();                         // the tooth that follows from the thread form and the pitches
    [[nodiscard]] double millRpm(double limit) const;   // from the cutting speed; 0 when that is not given
    [[nodiscard]] double millFeed(double limit) const;  // mm/min

    [[nodiscard]] bool inside() const {
        return kind == ToolKind::Inside || kind == ToolKind::GrooveInside || kind == ToolKind::ThreadInside;
    }
    [[nodiscard]] bool groove() const { return kind == ToolKind::Groove || kind == ToolKind::GrooveInside || facing(); }
    [[nodiscard]] bool facing() const { return kind == ToolKind::GrooveFace; } // grooves into the front face
    [[nodiscard]] bool threading() const { return kind == ToolKind::Thread || kind == ToolKind::ThreadInside; }
    [[nodiscard]] double cornerLength() const; // cutting edge length of the standard insert
    // The insert behind the tooth of a threading tool, around the nose centre; empty when unknown.
    [[nodiscard]] Polyline body() const;
    // The parts of the cutting shape, each of them convex; all of them together are the tool.
    [[nodiscard]] Region pieces() const;
    [[nodiscard]] Polyline centreProfile() const; // half of a centre drill, from the tip and back
    [[nodiscard]] double centreDepth(double mouth) const; // to the tip, for a hole with this diameter at the front
    [[nodiscard]] double centreMouth(double depth) const; // and the other way
    [[nodiscard]] Region outline() const;      // everything there is to draw of the insert
    // Convex pieces of the holder around the nose centre; empty when the measures are unknown.
    [[nodiscard]] Region holderShape() const;
    [[nodiscard]] double smallestHole() const; // 0 when it is not known
    void fitHolder();                          // typical measures for this kind, insert and B axis
    // Programmed tip relative to the nose centre.
    [[nodiscard]] Point tipOffset() const;
    // Convex cutting shape around the nose centre, grown by `extra`.
    [[nodiscard]] Polyline shape(double extra = 0.0) const;
    // Empty when the tool can be used, otherwise an error text.
    [[nodiscard]] std::string problem() const;
};

// The same number and suffix on tools that cut in different ways. Two that only are held at different angles are one tool.
[[nodiscard]] bool mixedUp(const Tool& a, const Tool& b);

inline constexpr double kTolerance = 0.001;
Polyline circle(double radius, double tolerance = kTolerance);

} // namespace nc
