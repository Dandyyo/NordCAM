#pragma once
#include "core/chuck.hpp"
#include "core/machine.hpp"
#include "core/tool.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>

namespace nc {

enum class Process { Rough, Contour, Groove, Thread, Drill, CutOff, Code, Transfer, Holes, MillContour, MillRough, MillThread, MillDynamic, Mill3D };
inline constexpr int kProcesses = 14;
inline bool mills(Process p) { return p >= Process::Holes; } // with a tool that turns in the milling spindle
// Add G-code and the utilities work without a tool.
inline bool followsShape(Process p) { return p == Process::MillContour; } // milling along what is drawn or picked
inline bool clearsArea(Process p) { return p == Process::MillRough || p == Process::MillDynamic; }    // milling away everything inside or beside the shapes
inline bool followsModel(Process p) { return p == Process::Mill3D; } // milling over the surfaces of a model
inline bool atPlaces(Process p) { return p == Process::Holes || p == Process::MillThread; } // milling at points, not along a shape
inline bool usesTool(Process p) { return p != Process::Code && p != Process::Transfer; }
inline bool canRun(const Machine& m, Process p) { return p == Process::Code || (mills(p) ? m.mills() : m.turns()); }
enum class Approach { Outside, Inside, Face };
enum class Side { Main, Sub };
// How a groove is opened: plunges from one side, from the middle and outwards, every other one with the ribs afterwards,
// the full width one layer at a time, or a plunge and a cut sideways in every layer. None leaves only the finishing.
// Dynamic opens the middle in thin layers that roll down from one wall and up at the other one without touching them, and
// then cuts the walls and the corners downwards, one at a time.
enum class GrooveRough { Side, Centre, Alternate, Layers, Turn, None, Dynamic };
inline constexpr int kGrooveRoughs = 7;
// How turning takes the stock away: straight layers, thin layers that roll in and out of the work on arcs (for round inserts), or
// layers that follow the shape, for a casting or a forging that has the shape already.
enum class RoughStyle { Layers, Dynamic, Follow };
inline constexpr int kRoughStyles = 3;
// When the insert is changed in the middle of a roughing operation: never, after so many metres of cut, or after so many minutes.
enum class InsertChange { Never, Length, Time };
inline constexpr int kInsertChanges = 3;
// From both walls to the middle, all in one cut, or the far corner first and then the rest.
enum class GrooveFinish { BothWalls, OneCut, CornerFirst };

// Where a drill starts to feed: at the surface, where a hole that is there already ends, or at `startDepth`.
enum class DrillStart { Surface, Hole, Depth };
inline constexpr int kDrillStarts = 3;
inline constexpr const char* kStartsTooDeep = "The drill must start over the bottom of the hole.";
inline constexpr const char* kNoHoleToStartIn = "There is no hole to start in here, so the drill starts at the surface.";

// The way of a turning tool between the tool change and the cut. Automatic finds one that is free. The others are gone as they
// are, from a place outside the workpiece, and the operation tells when something is in the way.
enum class WayKind { Auto, XFirst, ZFirst, Both, Points }; // `Both`: straight there, X and Z together
inline constexpr int kWayKinds = 5;
struct Way {
    WayKind kind{WayKind::Auto};
    std::vector<Point> points;  // of the programmed tip, in the order they are run; Z is in place before X at the first one
    friend bool operator==(const Way&, const Way&) = default;
};
inline bool choosesWay(Process p) { return p == Process::Rough || p == Process::Contour || p == Process::Groove; }

struct Limits { // the machining markers; radius values
    std::optional<double> zStart, zEnd, xMin, xMax;
    friend bool operator==(const Limits&, const Limits&) = default;
};

// Where a milling tool comes from: against the front face, or from the side of the part.
// Front: X and Y as they are in the CS of the spindle. Around: X from Z0 and into the part, Y to the side, and Z out from the centre line.
// Tilted: between them, with the tool leaning from the front towards the side. The zero point stays where it is.
enum class MillPlane { Front, Around, Tilted };
inline constexpr int kMillPlanes = 3;
enum class HoleWork { Drill, ChipBreak, Peck, Tap, Ream, Spiral };
inline constexpr int kHoleWorks = 6;
inline bool startsInHole(HoleWork w) { return w == HoleWork::Drill || w == HoleWork::ChipBreak || w == HoleWork::Peck; } // `drillStart` counts
struct Hole {
    double x{0}, y{0};
    double angle{0};            // the C axis for this one, on top of the start angle
    friend bool operator==(const Hole&, const Hole&) = default;
};
// Where the drawn shape lies: on the surface, at the bottom of the cut, or somewhere that has nothing to do with it.
// Auto takes a face on a model as the bottom, up to the surface of the stock, and geometry as the surface.
enum class MillTop { Shape, Below, Own, Auto };
enum class RoughArea { Inside, Outside, Face, Model }; // a pocket, everything around the shape, a flat over all of it, or down to a model
enum class RoughWay { Rings, Inwards, Rows, OneWay, Spiral, Plunge }; // from the middle and out, from the outside and in, both ways, one way, rings in one line, straight down beside each other
enum class RoughEntry { Auto, Spiral, Ramp, Straight, Hole };
enum class SurfaceWork { Both, Pattern, Levels };     // levels where it is steep and a pattern on the rest, or one of them all over
enum class BorderAt { Inside, On, Past };             // the tool stays inside the shape, or its centre does, or it goes past it
// Something on a model that a shape or a place was taken from, so that it shows when the model is changed.
struct ModelPart {
    enum Kind { Face, Edge, Corner, Hole };
    int model{0};
    Kind kind{Face};
    double size{0}, depth{0};   // area, length or diameter
    Point3 at{};                // the middle of it, or the mouth of a hole
    bool through{false};        // a hole that comes out on the other side
    friend bool operator==(const ModelPart&, const ModelPart&) = default;
};
struct Milling {
    MillPlane plane{MillPlane::Front};
    double tilt{45};            // the B axis when it is tilted, from the front: more than 0 and less than 90
    double angle{0};            // C where the work starts
    int count{1};               // places in all
    bool even{true};            // the places are spread over a full turn, otherwise `step` degrees apart
    double step{0};
    // The C axis turns in the cut, along a shape or over an area: X and C together in the front (G12.1), or the length of the
    // part and C on the side (G7.1). There the shape is drawn flat and rolled around the part, on this radius; 0 = `top`.
    bool turning{false};
    double rolled{0};
    bool onCylinder{false};     // the shape was taken from a cylinder on a model, so it is rolled out already and C has to turn
    double centreX{0}, centreY{0}; // the places are turned around this point on a machine without a C axis
    double top{0};              // height of the surface: Z in front, the radius on the side
    double above{0};            // along a shape and over an area: the first cut starts this far over the surface
    double feed{300};           // mm/min
    double dwell{0};            // seconds at the bottom
    bool climb{true};
    HoleWork work{HoleWork::Drill};
    std::vector<Hole> holes;
    double holeDiameter{0};     // for the spiral
    bool depthOfHole{false};    // the depth is that of the hole in the model when it is taken from there
    double pastHole{1};         // and this much more when the hole goes through
    bool toTip{false};          // the depth is to the tip, otherwise to the full diameter
    double plungeFeed{100};     // mm/min, straight down
    // Along a shape. `line` of the operation is what is cut, in the plane; closed shapes run against the clock.
    MillTop height{MillTop::Shape};
    double shapeHeight{0}, shapeAngle{0}; // where it is drawn: along the tool, and the C axis for a shape on the side
    Profile outline;            // taken from a model; empty when it is geometry
    double floorStock{0};
    double lastCut{0};          // depth of the last one; 0 = as the others
    std::vector<double> depths; // typed: from the surface; empty = shared evenly
    bool spiral{false};         // down all the way round, and once more at the bottom
    int sideCuts{1};
    double sideStep{1};
    int nullCuts{0};            // the finished measure again, without a new infeed
    double overlap{1};          // past the start of a closed shape
    bool roundCorners{true};
    bool compensation{false};   // G41 and G42
    bool ramp{false};           // down along the shape
    double rampAngle{2};
    bool innerFeed{true};       // slower in hollow arcs, where the edge goes faster than the centre
    double chamfer{0}, chamferBelow{0.5}; // width, and how far the tip is under it
    // Clearing an area. The stepover is `sideStep`, and how far the tool goes past an open side is `overlap`.
    RoughArea area{RoughArea::Inside};
    RoughWay way{RoughWay::Rings};
    double rowAngle{0};
    std::vector<Profile> shapes; // all of them closed; one inside another is an island
    Profile open;               // the sides of them without a wall
    bool openEdges{false};      // sides at the edge of the stock are open too, without being drawn as air
    RoughEntry entry{RoughEntry::Auto};
    double spiralDiameter{0};   // of the centre of the tool; 0 = from the tool
    double holeX{0}, holeY{0};  // where there is a hole to go down in
    double before{0}, beforeStock{0}; // only what a tool of this diameter left, and what it left on the wall; 0 = everything
    double slotFeed{100}, cornerFeed{100}; // percent of the feed where the whole width of the tool cuts, and where more of it cuts than on a straight line
    double ringRadius{0};       // rings and turns between rows are rounded with this; 0 = sharp
    bool rollIn{false};         // rows that come in from the open start on an arc, so that the chip is thin when an edge leaves the work
    bool holderClear{false};    // the tool stays so far from the walls that the holder does not touch them
    // Dynamic: thin cuts at the full depth, and quick moves back with the tool lifted a little.
    double minRadius{0};        // of the way of the tool in corners; 0 = from the tool
    double lift{0.5}, linkFeed{5000};
    bool circles{false};        // a slot less than twice as wide as the tool is opened in circles that move along its middle
    double backFeed{0};         // mm/min in the cuts that go the other way, with `bothWays`; 0 = as the others
    bool evenFeed{false};       // the feed follows the thickness of the chip in small steps, otherwise in three
    double entryRpm{0}, entryDwell{0}; // the speed in the spiral down, and seconds to wait for the right one after it; 0 = not
    double firstMore{0};        // the first cut starts to feed this much higher up, where the stock can be uneven
    double stayDown{0};         // longer ways back than this go over the work; 0 = always down
    // Directly on the model of the operation: the faces of it that are milled, by their numbers, and how many it had when they
    // were picked. Empty = all of it. The shapes above are then the border around the work.
    std::vector<int> faces;
    int faceCount{0};
    std::vector<ModelPart> from; // what the shape, the faces or the places were taken from; one for each place, without a model when it was typed or drawn
    bool modelChanged{false};   // and that is no longer on the model
    // Over the surfaces: `way` is the pattern, with `sideStep` between the lines, and the levels are `depthOfCut` apart.
    // On the steep parts and the others they go over each other by `overlap`.
    SurfaceWork surface{SurfaceWork::Both};
    BorderAt border{BorderAt::Inside};
    double steep{45};           // degrees from level
    double slopeFrom{0}, slopeTo{90}; // only the surfaces that lean this much
    // Locked to a plane: the tool comes straight at it, whatever is picked. Otherwise the direction comes from what is picked.
    // With a name it is a coordinate system, and follows it. On the side of the part, a drawn plane can be milled from both sides.
    bool ownAim{false};
    MillPlane aimPlane{MillPlane::Front};
    double aimAngle{0}, aimTilt{45};
    std::string aimName;
    bool typedPlaces{false};    // the places of holes and threads were typed in that plane, so they go along when it is turned
    bool onlyLeft{false};       // only where the stock stands more than `leftOver` over the finished surface
    double leftOver{0.1};
    // Clearing down to a model goes up again in steps of this height after each deep cut, on what leans; 0 = not.
    double stepUp{0};
    double stepFeed{100}, leastStep{0}; // percent of the feed on those steps, and steps lower than this are not cut
    // A thread at every hole, or around every boss, with the measures of a thread from the operation: the diameter is
    // the hole inside and the major one outside, and the depth is in radius. The length of the full thread is `depth`.
    bool threadOutside{false}, threadLeft{false};
    bool threadUp{true};        // from the bottom and out, otherwise down from the surface
    bool evenChip{true};        // several cuts take the same amount each, otherwise the same depth
    // The tool is measured before the next one comes, to see if it is broken. Operations after each other with one tool share the check.
    bool toolCheck{false};
    double checkTolerance{0.5}; // how much it may differ, mm
    // How the control rounds corners and keeps the feed: G61.1 with the number of a strategy that is set up there.
    bool smooth{false};
    int smoothLevel{5};
    // Along a shape: the finished measure as a cut of its own, for the tool that is fed down the whole wall at once or at each depth.
    bool finishCut{false};
    double finishStep{0.2};     // what the cuts before it leave for it
    double finishFeed{0};       // mm/min; 0 = as the others
    bool finishWhole{true};     // once at the full depth, otherwise at every depth
    bool depthFirst{false};     // all the depths of one cut sideways before the next one
    bool bothWays{false};       // an open shape: every other cut goes back, so half of them climb
    double entryFeed{0}, exitFeed{0}; // mm/min on the way in and out; 0 = as in the cut
    double startMore{0}, endMore{0};  // an open shape is that much longer, straight on
    bool loopCorners{false};    // outside corners: on past them, and round in the air to the next side
    double thickness{0};        // a thin wall: an open shape is one side of it, and the other side is this far away; 0 = not one
    double wallAngle{0};        // the wall leans this many degrees from the tool, out at the bottom
    [[nodiscard]] double stepAngle() const { return even ? 360.0 / std::max(1, count) : step; }
    friend bool operator==(const Milling&, const Milling&) = default;
};

// What is done with the sharp corners of the shape.
enum class Corners { Sharp, Chamfer, Round };
inline constexpr int kCorners = 3;

struct Operation {
    int id{0};
    Process process{Process::Rough};
    Approach approach{Approach::Outside};
    Side side{Side::Main};
    int toolId{0};              // index key of the tool in the job
    std::string comment;
    Limits limits;
    double depthOfCut{2.0};
    double finishStock{0.0};
    double xStock{0.0};         // extra, radius
    double zStock{0.0};
    double clearance{2.0};
    double pullOff{0.5};
    bool finishPass{true};
    bool undercuts{false};
    RoughStyle roughStyle{RoughStyle::Layers};
    bool bothWays{false};       // roughing: every other cut goes back towards the start
    bool rampLayers{false};     // every other layer slopes, so that the edge does not wear in one place
    bool roundFeed{false};      // a round insert makes a thin chip when the cut is shallow, and is fed faster
    InsertChange insertChange{InsertChange::Never};
    double insertLength{500};   // metres along the work
    double insertTime{10};      // minutes in the cut
    bool chipBreak{false};      // rough and contour: the insert lets go of the work so often that no chip gets longer than ..
    double chipLength{5.0};     // .. this, in metres
    double chipRetract{0.5};
    // Contour in several cuts
    int cuts{1};                // from the outermost to the finished size
    double cutStep{0.1};        // how far apart they are, measured straight out from the surface
    int springCuts{0};          // the last one once more
    bool measure{false};        // stop before the last one; Do It makes two operations of it
    int part{0};                // 1: the cuts before that stop, 2: the last one
    Corners corners{Corners::Sharp}; // contour, and the finish cut of roughing: the sharp corners of the shape are broken
    double cornerSize{0.3};     // the sides of the chamfer, or the radius
    bool css{true};
    double cuttingSpeed{200.0}; // m/min
    double rpm{1000.0};
    double maxRpm{1200.0};
    double feed{0.25};          // mm/rev
    std::vector<CoolantUse> coolants;
    // Thread
    double threadDiameter{30.0};
    double pitch{1.5};
    double threadDepth{0.92};
    double firstCut{0.25};
    double threadAllowance{0.05};
    int springPasses{1};
    bool threadCycle{true};
    ThreadForm threadForm{ThreadForm::Metric};
    bool threadFromShape{true}; // the diameter follows the selected shape
    bool flankInfeed{true};     // in along the back flank, otherwise straight in
    int threadStarts{1};
    double threadRunOut{0};     // length of the run-out, as a part of the lead
    double threadRunIn{0};      // how far in front of the thread it starts; 0 = the clearance, and at least two leads
    double smallestCut{0};      // without the cycle of the machine: no roughing cut is thinner than this
    double flankFree{0};        // the same: the way in is this many degrees steeper than the back flank
    // Drill / cut-off
    double depth{30.0};
    double peck{0.0};
    bool peckShort{false};      // drill: only peckRetract back between the pecks, to break the chip
    DrillStart drillStart{DrillStart::Surface};
    double startDepth{0};       // of the tip, from the surface; the feed starts `clearance` over it
    double cutOffX{0.0};
    double slowLast{4.0};       // cut-off: the last part of the way in, in radius, goes with slowFeed percent of the feed ..
    double slowFeed{50};
    double slowRpm{0};          // .. and no faster than this; 0 = as before
    double edgeBreak{0};        // cut-off: a chamfer on the edge of the finished part, before it comes loose
    // Groove; depthOfCut is the height of a layer
    GrooveRough grooveRough{GrooveRough::Side};
    GrooveFinish grooveFinish{GrooveFinish::BothWalls};
    double grooveStock{0};      // left for the finish pass, of this operation or another one
    double stepover{0};         // between plunges; 0 = from the insert
    bool grooveReverse{false};  // starts at the chuck, or at the centre on a face
    bool zigzag{true};          // layers: cut both ways
    bool peckFull{false};       // out of the groove for every peck
    bool peckFirst{false};      // only the plunges into solid material
    double peckRetract{0.2};
    double firstFeed{100};      // percent, for plunges into solid material; dynamic: for the arcs into the cut
    double rollRadius{0};       // dynamic: radius of those arcs, which the corners start from; 0 = from the insert
    bool thinChips{true};       // dynamic: the feed is the thickness of the chip, and a thin cut is fed faster
    // Code
    std::string code;
    Lead entry, exit;           // the way onto the shape, and off it: a contour, and the finish cut of roughing and grooving
    Way wayIn, wayOut;          // from the tool change to there, and back
    // Transfer: the spindle of the operation gives the part to the other one
    std::optional<double> transferW; // machine position of the second spindle where the pressing starts
    double pressDistance{2.0};
    double pressFeed{50.0};     // mm/min
    double thrust{0};           // percent; 0 = not written
    bool keepHold{false};       // both chucks stay closed, and the cut-off that follows parts the piece with the spindles in step
    bool orient{false};         // turn both spindles to an angle first
    double mainAngle{0}, secondAngle{0};
    Milling mill;               // with depth, peck, clearance, rpm and depthOfCut from above
    // The shape this operation cuts, in the frame of its spindle; empty = the whole part.
    Region shape;
    std::vector<Segment> shapeArcs;
    std::vector<int> features;  // the geometry it came from
    int model{0};               // or the model it came from
    Point markerA, markerB;     // machining markers on that geometry
    double beyondA{0}, beyondB{0}; // how far the cut goes past them, outside the shape
    bool onLine{false};         // the nose centre follows the shape itself, without an offset to either side
    bool within{false};         // facing: the nose runs on the other side of the shape, where the material is
    // How far past the shape the nose may go, for the side that was chosen.
    [[nodiscard]] double past(double noseRadius) const { return onLine ? noseRadius : within && approach == Approach::Face ? 2 * noseRadius : 0.0; }
    bool reverse{false};        // the cut runs from the end of the shape to its start; a grooving insert has grooveReverse
    Profile line;               // that line, in the frame of the spindle
    bool endByMarker{false};    // the end Z is a marker: the shape is cut all the way to it
    bool offShape{false};       // the shape was changed, so that a marker no longer is on it
    // List and output
    int tile{0};
    int link{0};                // operations made by the same Do It
    int step{0};                // the process of that Do It; the same one can cut several shapes
    bool off{false};            // deactivated: it stays in the list, and nothing else sees it
    bool simulationStop{false}; // the simulation waits before this one; the program is not changed
    bool lockData{false};       // Redo keeps speed, feed, coolant and comment
    bool mayCutPart{false};     // milling and drilling: what it takes of the finished part is meant
    int stop{0};                // 0 none, 1 optional stop, 2 program stop, after the operation
    std::string textBefore, textAfter;
    friend bool operator==(const Operation&, const Operation&) = default;
};
inline bool onModel(const Operation& o) { return followsModel(o.process) || (clearsArea(o.process) && o.mill.area == RoughArea::Model); } // made on a model or its faces, with shapes as the border around them

enum class MoveKind { Rapid, Feed, Arc, Thread };
struct Move {
    MoveKind kind{MoveKind::Rapid};
    Point to;                   // programmed tip, local setup frame
    std::optional<Point> center;
    bool ccw{};
    double feed{};
    double rpm{};               // the spindle turns with this speed from here on; 0 = as the operation says
    bool newInsert{false};      // the program stops after this move, for a new insert
};
struct MillMove {               // in the plane of the operation
    MoveKind kind{MoveKind::Rapid};
    Point3 to;
    std::optional<Point3> centre; // an arc in X and Y; with another Z it is a spiral
    bool ccw{};
    double feed{};              // mm/min
    // With G41 and G42, the place on the edge of the cutter that is programmed instead of the centre.
    std::optional<Point3> edge{}, edgeCentre{};
    int compensation{0};        // turned on in this move: 1 = the tool is on the left, 2 = on the right; 3 = off
    double rpm{0}, dwell{0};    // the spindle turns with this speed from here on, and seconds to wait first; 0 = as before, and not
    bool heavy{false};          // more of the tool is in the cut than on a straight wall, and the feed is lower
};
struct MillStation {            // everything that is done with the C axis at one angle
    double angle{0};
    std::vector<MillMove> moves; // the first one is a rapid move to above the first place
    std::vector<Hole> holes;    // when a drilling cycle of the machine can do it
};
struct Toolpath {
    std::vector<Move> moves;
    std::vector<std::string> warnings;
    std::vector<std::string> notes;   // good to know, but nothing is wrong
    Region broken{};                  // what it takes of the finished part on purpose, where an edge is broken
    std::vector<double> measure{};    // the cut before a stop: the radii that are there then ..
    double lastCut{0};                // .. and how much the last cut takes, straight out from the surface
    bool around{false};               // some of the quick moves go around the work or the chuck
    std::vector<Polyline> shown{};    // one line for each move, where the insert touches the work; empty = draw the programmed point
    std::vector<MillStation> stations{}; // milling, instead of `moves`
    double safe{0};                   // milling: a height over everything, where the C axis can turn
    double retract{0}, bottom{0};     // the heights of a drilling cycle
    double engagement{0}, engagementLimit{0}; // dynamic milling: how much of the tool is in the cut, degrees
    bool polar{false};                // milling in the front with X and C
    double rolled{0};                 // milling on the side with C: Y of the moves is the length around the part at this radius
    double turnSpeed{0};              // the fastest the C axis turns in the cut, rpm
    [[nodiscard]] bool turning() const { return polar || rolled > 0; }
    double tableRadius{0};            // milling with G41 and G42: the radius of the cutter there
    [[nodiscard]] bool empty() const { return moves.empty() && stations.empty(); }
};

// The workpiece as seen in one setup. The chucked end is at negative z and the
// machined face at z = 0, for both spindles; the post mirrors Z for the sub side.
struct Workpiece {
    Region part;
    std::vector<Segment> arcs;  // exact arcs of the part, for G2/G3 recovery
    Region stock;
    [[nodiscard]] Workpiece flipped(double length) const;
    friend bool operator==(const Workpiece&, const Workpiece&) = default;
};

// A model in triangles, for milling directly on it. The nodes are shared by the triangles that meet there, and each one
// runs against the clock seen from outside.
struct ModelMesh {
    std::vector<Point3> nodes;
    std::vector<std::array<int, 3>> triangles;
    std::vector<int> faces;     // for every triangle, the number of the face of the model it is a part of
    int faceCount{0};
    // Out of loose triangles: nodes that are closer than `close` become one, and triangles without an area go away.
    static ModelMesh joined(const std::vector<std::array<Point3, 3>>& loose, const std::vector<int>& faces, double close = 1e-5);
};
struct ModelAt {                // seen from the spindle that has the part
    int id{0};
    Side side{Side::Main};
    std::shared_ptr<const ModelMesh> mesh;
    friend bool operator==(const ModelAt&, const ModelAt&) = default;
};

struct Box3 {
    double x0{0}, x1{0}, y0{0}, y1{0}, z0{0}, z1{0};
    friend bool operator==(const Box3&, const Box3&) = default;
};
// A rectangular stock, seen along the spindle or from above. Z comes from the same measures as for a round one.
struct Block {
    bool on{false};
    double x{100}, y{60};
    double zeroX{50}, zeroY{30}; // from the left and from the front side to the zero point; a lathe always has it in the middle
    bool zeroBelow{false};       // Z0 is the underside of the finished part, not the top
    [[nodiscard]] double corners() const { return std::hypot(x, y); } // diameter of the circle through the corners
    [[nodiscard]] Block centred() const { Block b = *this; b.zeroX = x / 2; b.zeroY = y / 2; b.zeroBelow = false; return b; }
    [[nodiscard]] Box3 box(double length, double front, double back) const {
        const double up = zeroBelow ? length : 0;
        return {-zeroX, x - zeroX, -zeroY, y - zeroY, up - length - back, up + front};
    }
    friend bool operator==(const Block&, const Block&) = default;
};

// Where the tool goes for a tool change. An axis that is off uses the normal home position of the post.
struct Home {
    bool xOn{false}, zOn{false};
    double x{0}, z{0};          // machine coordinates, written as they are
    friend bool operator==(const Home&, const Home&) = default;
};

class FinishedModel;

struct Job {
    std::string name{"PART"};
    std::string comment;
    bool comments{true};        // write operation comments
    int programNumber{1};
    // Where the program comes from, for the comments at its top. What is empty is not written.
    std::string file, revision, date, version;
    std::string excerpt;        // the operations that are in it, when it is not all of them
    bool inch{false};           // the program is written in inches; everything here is in millimetres
    double partLength{100.0};
    Machine machine;
    std::array<Chucking, 2> chucking; // main and second spindle
    Home home;
    Workpiece work;             // on the main spindle
    // What is on the second spindle from the start, seen from there. Without a stock it gets the part from the main spindle.
    Workpiece second;
    double secondLength{100.0};
    std::array<std::optional<Box3>, 2> blocks; // rectangular stock, each seen from its own spindle; the outline in the lathe plane goes around its corners
    bool cutterCentre{false};   // milling with cutter compensation: the program has the path of the centre, and otherwise the shape itself
    std::vector<Tool> tools;
    std::vector<Operation> operations;
    std::vector<ModelAt> models; // the ones that the operations mill directly
    std::array<std::shared_ptr<const FinishedModel>, 2> finished; // the finished part when it is a model, seen from each spindle
    friend bool operator==(const Job&, const Job&) = default;
};

} // namespace nc
