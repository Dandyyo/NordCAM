#include <algorithm>
#include "core/milling.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
std::string read(const char* name) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/" + name, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
Tool drill(double d) {
    Tool t;
    t.number = 7;
    t.name = "DRILL";
    t.kind = ToolKind::Drill;
    t.diameter = d;
    t.edgeLength = 60;
    return t;
}
Tool endMill(double d) {
    Tool t;
    t.number = 8;
    t.name = "END MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(MillForm::End);
    t.fitHolder();
    return t;
}
Operation holes(std::vector<Hole> at, double depth) {
    Operation o;
    o.process = Process::Holes;
    o.depth = depth;
    o.clearance = 5;
    o.rpm = 2000;
    o.mill.feed = 200;
    o.mill.holes = std::move(at);
    return o;
}
Job job(const Machine& m = integrexMachine()) {
    Job j;
    j.machine = m;
    j.partLength = 60;
    j.work.part = rectangle({-60, 0, 0, 40});
    j.work.stock = cylinderStock(60, 80, 0, 0, 30);
    j.tools = {drill(8), endMill(10)};
    return j;
}
std::string post(const Job& j, const char* file = "mazak-integrex-i450hs.lua") {
    const auto r = runPost(read(file), file, j, calculate(j));
    if (!r) return "ERROR " + r.error();
    std::string t = r->text;
    std::erase(t, '\r');
    return t;
}
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
} // namespace

TEST(Milling, SixHolesInTheFront) {
    Job j = job();
    Operation o = holes({{25, 0}}, 20);
    o.mill.count = 6;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_TRUE(r[0].problems.empty()) << r[0].problems[0];
    ASSERT_EQ(r[0].path.stations.size(), 6u);
    EXPECT_NEAR(r[0].path.stations[2].angle, 120, 1e-9);
    const double tip = 4 / std::tan(radians(70));
    EXPECT_NEAR(r[0].path.bottom, -20 - tip, 1e-9);
    ASSERT_TRUE(r[0].solidAfter);
    EXPECT_NEAR(r[0].solidBefore->volume() - r[0].solidAfter->volume(), 6 * kPi * 16 * (20 + tip / 3), 120);
    // The hole at 60 degrees, and nothing between two of them.
    EXPECT_FALSE(r[0].solidAfter->contains({25 * std::cos(radians(60)), 25 * std::sin(radians(60)), -10}));
    EXPECT_TRUE(r[0].solidAfter->contains({25 * std::cos(radians(30)), 25 * std::sin(radians(30)), -10}));
    const std::string t = post(j);
    EXPECT_TRUE(has(t, "M200\nM212\nG97S2000M3\nG10.9X0.\nG68X0.Y0.Z0.I0J1K0R0.\nG17\nG0G94Y0.Z5.C0.")) << t;
    EXPECT_TRUE(has(t, "X25.\nM210\nG99G81X25.Y0.Z-21.4559R5.F200.\nG80G0Z5.\nM212\nG0X25.Y0.C60.\nM210\n")) << t;
    EXPECT_TRUE(has(t, "M212\nG69\nG10.9X1.\nM5\nG0G53X0.Y0.\nG53Z0.\n")) << t;
}
TEST(Milling, HolesAroundThePart) {
    Job j = job();
    Operation o = holes({{20, 0}, {40, 5}}, 12);
    o.mill.plane = MillPlane::Around;
    o.mill.top = 40;
    o.mill.angle = 90;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_FALSE(r[0].solidAfter->contains({0, 32, -20}));
    EXPECT_FALSE(r[0].solidAfter->contains({-5, 32, -40}));
    EXPECT_TRUE(r[0].solidAfter->contains({5, 32, -40}));
    std::string t = post(j);
    EXPECT_TRUE(has(t, "G0B90.\n")) << t;
    EXPECT_TRUE(has(t, "R90.\nG17\nG0G94X20.Y0.C90.")) << t;
    EXPECT_TRUE(has(t, "Z45.\nM210\nG99G81X20.Y0.Z26.5441R45.F200.\nX40.Y5.\nG80G0Z45.\n")) << t;
    // The second spindle has the part the other way round, and its axis is called U and turns the other way.
    j.operations[0].side = Side::Sub;
    t = post(j);
    EXPECT_TRUE(has(t, "M902\nG55\nM300\nM312\n")) << t;
    EXPECT_TRUE(has(t, "R90.\nG17\nG0G94X-20.Y0.U270.")) << t;
    EXPECT_TRUE(has(t, "X-40.Y-5.\n")) << t;
}
TEST(Milling, TheFrontOfTheSecondSpindle) {
    Job j = job();
    j.operations = {holes({{20, 10}}, 10)};
    j.operations[0].side = Side::Sub;
    j.operations[0].mill.angle = 30;
    const std::string t = post(j);
    EXPECT_TRUE(has(t, "G0B180.\n")) << t;
    EXPECT_TRUE(has(t, "G68X0.Y0.Z0.I0J1K0R180.\nG68X0.Y0.Z0.I0J0K1R180.\nG17\nG0G94Y10.Z35.U330.")) << t;
}
TEST(Milling, TheSameLinesAreWrittenOnce) {
    Job j = job();
    Operation o = holes({{20, 0}}, 6);
    o.toolId = 1;
    o.mill.work = HoleWork::Spiral;
    o.mill.holeDiameter = 16;
    o.depthOfCut = 2;
    o.mill.count = 3;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_TRUE(r[0].problems.empty()) << r[0].problems[0];
    EXPECT_NEAR(r[0].solidBefore->volume() - r[0].solidAfter->volume(), 3 * kPi * 64 * 6, 100);
    const std::string t = post(j);
    const auto first = t.find("M98H1001");
    ASSERT_NE(first, std::string::npos) << t;
    EXPECT_TRUE(has(t, "C120.\nM210\nM98H1001\nM212\nG0X20.Y0.C240.")) << t;
    EXPECT_TRUE(t.find("N1001\n") > t.find("M30\n")) << t;
    EXPECT_TRUE(has(t, "G3X18.5Y2.5981Z4.3889R3.")) << t;
    EXPECT_EQ(t.substr(t.size() - 4), "M99\n");
}
TEST(Milling, AHoleThatIsMoreThanTwiceAsWideAsTheTool) {
    Job j = job();
    Operation o = holes({{0, 0}}, 6);
    o.toolId = 1;
    o.mill.work = HoleWork::Spiral;
    o.mill.holeDiameter = 30;
    o.depthOfCut = 2;
    j.operations = {o};
    const auto middle = [](const OperationResult& r) { // is it fed to the middle at the bottom?
        for (const auto& m : r.path.stations[0].moves) if (m.kind == MoveKind::Feed && m.to.z < 0 && std::hypot(m.to.x, m.to.y) < 1e-6) return true;
        return false;
    };
    auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    ASSERT_EQ(r[0].problems.size(), 1u);
    EXPECT_NE(r[0].problems[0].find("a core is left in the middle"), std::string::npos);
    EXPECT_FALSE(middle(r[0]));
    EXPECT_TRUE(r[0].solidAfter->contains({0, 0, -31}));
    // With a hole there from before there is no core.
    Operation first = o;
    first.mill.holeDiameter = 18;
    j.operations = {first, o};
    r = calculate(j);
    EXPECT_TRUE(r[0].problems.empty());
    EXPECT_TRUE(r[1].problems.empty()) << r[1].problems[0];
    EXPECT_TRUE(middle(r[1]));
    EXPECT_NEAR(r[1].solidBefore->volume() - r[1].solidAfter->volume(), kPi * (225 - 81) * 6, 100);
}
TEST(Milling, TheMachineWithThreeAxes) {
    Job j = job(fanucMill());
    j.work.stock = cylinderStock(20, 100, 0, 0, 0);
    j.blocks[0] = Box3{-50, 50, -30, 30, -20, 0};
    Operation o = holes({{20, 0}}, 15);
    o.mill.count = 4;
    o.mill.work = HoleWork::Peck;
    o.peck = 4;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    ASSERT_EQ(r[0].path.stations.size(), 1u);
    EXPECT_NEAR(r[0].solidBefore->volume(), 100 * 60 * 20, 1500);
    EXPECT_FALSE(r[0].solidAfter->contains({0, 20, -5}));
    const std::string t = post(j, "fanuc-3-axis.lua");
    EXPECT_TRUE(has(t, "N1T7M6\nG90G54G0X20.Y0.S2000M3\nG43Z5.H7")) << t;
    EXPECT_TRUE(has(t, "G99G83X20.Y0.Z-16.456R5.Q4.F200.\nX0.Y20.\nX-20.Y0.\nX0.Y-20.\nG80G0Z5.\n")) << t;
    j.operations[0].mill.plane = MillPlane::Around;
    EXPECT_EQ(calculate(j)[0].error, "This machine has no C axis, so it cannot mill around the part.");
}
TEST(Milling, ADrillStartsInTheHoleOfAnother) {
    Job j = job();
    j.tools = {drill(8), drill(8), drill(6)};
    j.tools[1].number = 9;
    const std::vector<Hole> at{{20, 0}, {-20, 5}};
    Operation first = holes(at, 15), second = holes(at, 40);
    second.toolId = 1;
    second.clearance = 2;
    second.drillStart = DrillStart::Hole;
    j.operations = {first, second};
    const double tip = 4 / std::tan(radians(70));
    auto r = calculate(j);
    for (const auto& x : r) { ASSERT_EQ(x.error, ""); EXPECT_TRUE(x.problems.empty()) << x.problems[0]; }
    EXPECT_GE(r[1].path.retract, -15 - tip + 2);
    EXPECT_LT(r[1].path.retract, -15 - tip + 2.5);
    EXPECT_NEAR(r[1].path.safe, 2, 1e-9);
    // Between the holes it is over the part.
    Point3 was = r[1].path.stations[0].moves[0].to;
    for (const MillMove& m : r[1].path.stations[0].moves) {
        if (std::hypot(m.to.x - was.x, m.to.y - was.y) > 1e-9) { EXPECT_NEAR(was.z, 2, 1e-9); EXPECT_NEAR(m.to.z, 2, 1e-9); }
        was = m.to;
    }
    const double left = r[1].solidAfter->volume();
    j.operations[1].drillStart = DrillStart::Surface;
    EXPECT_NEAR(calculate(j)[1].solidAfter->volume(), left, 1);
    // The cycle starts down there, and goes back to where it came from.
    j.operations[1].drillStart = DrillStart::Depth;
    j.operations[1].startDepth = 15;
    std::string t = post(j);
    EXPECT_TRUE(has(t, "G98G81X20.Y0.Z-41.4559R-13.F200.\nX-20.Y5.\nG80G0Z2.\n")) << t;
    j.operations[1].mill.work = HoleWork::ChipBreak;
    j.operations[1].peck = 10;
    EXPECT_TRUE(has(post(j), "G98G73X20.Y0.Z-41.4559R-13.Q10.F200.\n")) << post(j);
    // The cycle for deep holes would only go back to the start, so this one is written out: all the way out for every peck.
    j.operations[1].mill.work = HoleWork::Peck;
    r = calculate(j);
    EXPECT_TRUE(r[1].problems.empty());
    EXPECT_NEAR(r[1].solidAfter->volume(), left, 1);
    t = post(j);
    EXPECT_FALSE(has(t, "G83")) << t;
    EXPECT_TRUE(has(t, "Z-13.\nG1Z-23.F200.\nG0Z2.\nZ-22.\nG1Z-33.\nG0Z2.\nZ-32.\nG1Z-41.4559\nG0Z2.\nX-20.Y5.\nZ-13.\n")) << t;
    // Too deep for the hole, and a hole that is too small for the drill.
    j.operations[1].startDepth = 25;
    EXPECT_FALSE(calculate(j)[1].problems.empty());
    j.operations[1].startDepth = 10;
    j.operations[0].toolId = 2;
    EXPECT_FALSE(calculate(j)[1].problems.empty());
    j.operations[1].startDepth = 45;
    EXPECT_EQ(calculate(j)[1].error, kStartsTooDeep);
    // One of the places has no hole yet.
    j.operations[0].toolId = 0;
    j.operations[0].mill.holes = {at[0]};
    j.operations[1].drillStart = DrillStart::Hole;
    j.operations[1].mill.work = HoleWork::Drill;
    r = calculate(j);
    EXPECT_TRUE(r[1].problems.empty());
    EXPECT_NEAR(r[1].path.retract, 2, 1e-9);
    EXPECT_TRUE(std::ranges::contains(r[1].path.notes, kNoHoleToStartIn));
}
// The rays of a large workpiece are far apart. The drill must not take the gaps between them for a hole.
TEST(Milling, ADrillFindsTheHoleOnALargePart) {
    Job j = job();
    j.work.stock = cylinderStock(500, 300, 0, 0, 0);
    j.partLength = 500;
    j.work.part = {};
    j.tools = {drill(8.5), drill(8.5), drill(2)};
    j.tools[0].pointAngle = j.tools[1].pointAngle = 118;
    j.tools[1].number = 9; j.tools[2].number = 10;
    std::vector<Hole> at;
    for (int i = 0; i < 12; ++i) at.push_back({30 + 8.137 * i, 61.3 - 11.719 * i});
    Operation first = holes(at, 15), second = holes(at, 40);
    second.toolId = 1;
    second.clearance = 0.5;
    second.peck = 10;
    second.drillStart = DrillStart::Hole;
    const double tip = 4.25 / std::tan(radians(59));
    for (const HoleWork w : {HoleWork::Drill, HoleWork::Peck}) {
        second.mill.work = w;
        for (const Hole& h : at) { // one by one, for the shallowest one decides
            first.mill.holes = second.mill.holes = {h};
            j.operations = {first, second};
            auto r = calculate(j);
            EXPECT_TRUE(r[1].error.empty() && r[1].problems.empty() && r[1].path.notes.empty()) << h.x;
            EXPECT_GE(r[1].path.retract, -15 - tip + 0.5) << h.x;
            EXPECT_LT(r[1].path.retract, -15 - tip + 1.6) << h.x;
            j.operations = {second};
            r = calculate(j);
            EXPECT_EQ(r[0].path.notes, std::vector<std::string>{kNoHoleToStartIn}) << h.x;
            EXPECT_NEAR(r[0].path.retract, 0.5, 1e-9) << h.x;
            EXPECT_EQ(r[0].path.stations[0].holes.size(), 1u) << h.x; // still a cycle
        }
    }
    // This one could go between the rays without being seen.
    second.toolId = 2;
    second.mill.work = HoleWork::Drill;
    j.operations = {second};
    auto r = calculate(j);
    EXPECT_NEAR(r[0].path.retract, 0.5, 1e-9);
    ASSERT_EQ(r[0].path.notes.size(), 1u);
    EXPECT_TRUE(has(r[0].path.notes[0], "cannot see where the hole ends"));
    j.operations[0].drillStart = DrillStart::Depth;
    j.operations[0].startDepth = 10;
    r = calculate(j);
    EXPECT_NEAR(r[0].path.retract, -9.5, 1e-9);
    ASSERT_EQ(r[0].path.notes.size(), 1u);
    EXPECT_TRUE(has(r[0].path.notes[0], "Check the start depth yourself"));
}
TEST(Milling, Tapping) {
    Job j = job();
    Tool tap = endMill(8);
    tap.setMillForm(MillForm::Tap);
    tap.pitchMax = tap.pitchMin = 1.25;
    j.tools.push_back(tap);
    Operation o = holes({{20, 0}}, 12);
    o.toolId = 2;
    o.rpm = 500;
    o.mill.work = HoleWork::Tap;
    j.operations = {o};
    EXPECT_TRUE(has(post(j), "G99G84.2X20.Y0.")) << post(j);
    EXPECT_TRUE(has(post(j), "F1.25\n"));
    j.machine = fanucMill();
    EXPECT_TRUE(has(post(j, "fanuc-3-axis.lua"), "M29S500\nG99G84X20.Y0.")) << post(j, "fanuc-3-axis.lua");
    EXPECT_TRUE(has(post(j, "fanuc-3-axis.lua"), "F625.\n"));
    j.operations[0].toolId = 0;
    EXPECT_EQ(calculate(j)[0].error, "Choose a tap for tapping.");
}
TEST(Milling, ATapNeedsItsHole) {
    Job j = job();
    Tool tap = endMill(8);
    tap.setMillForm(MillForm::Tap);
    tap.pitchMax = tap.pitchMin = 1.25;
    Tool drill = j.tools[0];
    drill.kind = ToolKind::Drill; drill.diameter = 6.8; drill.pointAngle = 140; drill.edgeLength = 60;
    j.tools = {drill, tap};
    Operation o = holes({{20, 0}}, 20), t = holes({{20, 0}}, 12);
    t.toolId = 1;
    t.rpm = 500;
    t.mill.work = HoleWork::Tap;
    const auto told = [&] { const auto r = calculate(j); return std::ranges::any_of(r.back().problems, [](const std::string& p) { return p.starts_with("The hole for the thread is missing"); }); };
    j.operations = {o, t};
    EXPECT_FALSE(told());
    j.operations[0].depth = 11;
    EXPECT_TRUE(told()); // the tip goes into the bottom
    j.operations = {t};
    EXPECT_TRUE(told());
    j.operations = {o, t};
    j.operations[1].mill.holes = {{20, 0}, {-20, 0}};
    EXPECT_TRUE(told()); // one of them
}
TEST(Milling, WarnsAboutWhatGoesWrong) {
    Job j = job();
    // Straight down with a tool that does not cut over its centre.
    j.tools[1].mill.centre = false;
    Operation o = holes({{20, 0}}, 5);
    o.toolId = 1;
    j.operations = {o};
    auto r = calculate(j);
    ASSERT_EQ(r[0].problems.size(), 1u);
    EXPECT_TRUE(has(r[0].problems[0], "straight down"));
    // Deeper than the tool is long: the holder comes along.
    j.tools[1].mill.centre = true;
    j.operations[0].depth = j.tools[1].edgeLength + 3;
    r = calculate(j);
    ASSERT_FALSE(r[0].problems.empty());
    EXPECT_EQ(r[0].problems[0], "The holder hits the workpiece. The tool has to reach at least %1 further out.");
    // From the side, right beside the jaws.
    j.chucking[0].on = true;
    j.chucking[0].chuck = j.machine.standardChuck(0)->id;
    Operation side = holes({{88, 0}}, 5);
    side.mill.plane = MillPlane::Around;
    side.mill.top = 40;
    j.operations = {side};
    r = calculate(j);
    EXPECT_TRUE(std::ranges::find(r[0].problems, "The tool hits the chuck or the jaws.") != r[0].problems.end());
}
TEST(Milling, TurningGoesOnAfterwards) {
    Job j = job();
    j.tools.push_back(Tool{});
    j.tools[2].bAxis = 90;
    Operation o = holes({{20, 0}}, 12);
    o.mill.plane = MillPlane::Around;
    o.mill.top = 40;
    Operation turn;
    turn.process = Process::Rough;
    turn.toolId = 2;
    turn.shape = rectangle({-40, 0, 0, 35});
    turn.limits.zEnd = -40;
    j.operations = {o, turn, o};
    j.operations[2].mill.angle = 180;
    const auto r = calculate(j);
    ASSERT_EQ(r[1].error, "");
    ASSERT_TRUE(r[1].solidAfter);
    EXPECT_FALSE(r[1].solidAfter->contains({37, 0, -30}));
    EXPECT_TRUE(r[1].solidBefore->contains({37, 0, -30}));
    EXPECT_FALSE(r[2].solidAfter->contains({30, 0, -20}));
    EXPECT_FALSE(r[2].solidAfter->contains({-30, 0, -20}));
    const std::string t = post(j);
    EXPECT_TRUE(has(t, "M202\n")) << t;
    // The tools are the same, but the machine is in turning mode in between.
    EXPECT_NE(t.find("T007.01", t.find("M202")), std::string::npos) << t;
}
TEST(Milling, PlaybackStopsInsideAMove) {
    Job j = job();
    j.operations = {holes({{25, 0}, {-25, 0}}, 20)};
    const auto r = calculate(j);
    const Toolpath& p = r[0].path;
    EXPECT_EQ(millMoves(p), 6);
    EXPECT_NEAR(millPosition(p, 1.5).at.z, (5 + p.bottom) / 2, 1e-9);
    const MillRun half = mill(j.operations[0], j.tools[0], p, r[0].solidBefore, 0, 1.5, 20, false);
    const MillRun rest = mill(j.operations[0], j.tools[0], p, half.stock, 1.5, 1e12, 20, false);
    EXPECT_GT(half.stock->volume(), rest.stock->volume());
    EXPECT_NEAR(rest.stock->volume(), r[0].solidAfter->volume(), 1);
}

TEST(Milling, TheCommentOfADrillHasThePointAngle) {
    Job j = job();
    j.tools[0].pointAngle = 140;
    j.operations = {holes({{25, 0}}, 20)};
    EXPECT_TRUE(has(post(j), "DRILL 140 DEG.")) << post(j);
    j.tools[0].name = "DRILL 118 DEG";
    EXPECT_FALSE(has(post(j), "140 DEG"));
}
namespace {
struct HighStock {
    Tool end, drill, thread;
    Operation base;
    static Profile square(double x0, double y0, double x1, double y1) { const std::array<Point, 4> c{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}}; Profile p; for (std::size_t i = 0; i < 4; ++i) p.push_back({c[i], c[(i + 1) % 4], {}, false}); return p; }
    HighStock() {
        end.number = 1; end.kind = ToolKind::Mill; end.diameter = 10; end.setMillForm(MillForm::End); end.fitHolder();
        drill.number = 2; drill.kind = ToolKind::Drill; drill.diameter = 8; drill.fitHolder();
        thread.number = 3; thread.kind = ToolKind::Mill; thread.diameter = 8; thread.setMillForm(MillForm::ThreadMulti); thread.pitchMin = thread.pitchMax = 1.5; thread.toothHeight = 0.92; thread.fitHolder();
        base.depth = 6; base.depthOfCut = 3; base.clearance = 2; base.rpm = 3000;
        base.mill.feed = 600; base.mill.plungeFeed = 200; base.mill.sideStep = 4;
    }
    // The stock stands further out than the surface that was typed, and further than the clearance.
    void neverRapidIntoIt(bool turns, MillPlane plane) {
        Job job;
        job.machine = turns ? integrexMachine() : fanucMill();
        job.partLength = 100;
        job.work.part = job.work.stock = cylinderStock(100, 100, 0, 5, 0); // 5 mm in front of Z0
        if (!turns) job.blocks[0] = Box3{-50, 50, -40, 40, -40, 5};
        job.tools = {end, drill, thread};
        base.mill.plane = plane;
        base.mill.top = plane == MillPlane::Front ? 0 : plane == MillPlane::Around ? 45 : 5 * std::cos(radians(45.0)) + 50 * std::sin(radians(45.0)) - 14;
        const double x = plane == MillPlane::Around ? 30 : plane == MillPlane::Tilted ? 32 : 0; // the corner of the bar is at 32
        std::vector<Operation> all;
        for (const Process p : {Process::MillRough, Process::MillDynamic, Process::MillContour, Process::Holes}) for (const bool c : {false, true}) {
            if (p == Process::MillDynamic && plane != MillPlane::Front && !c) continue; // it takes a while
            Operation o = base;
            o.process = p;
            o.mill.count = turns ? 1 : 2; // turned half way round on the machine without a C axis
            if (p == Process::MillDynamic) o.mill.sideStep = 1;
            if (p == Process::MillRough && c) o.mill.area = RoughArea::Face;
            o.mill.shapes = {square(x - 12, -8, x + 12, 8)};
            o.line = o.mill.shapes[0];
            o.within = true;
            o.mill.spiral = p == Process::MillContour && c;
            o.mill.holes = {{x, 0, 0}, {x + 15, 5, 0}};
            if (p == Process::Holes) { o.toolId = c ? 0 : 1; if (c) { o.mill.work = HoleWork::Spiral; o.mill.holeDiameter = 14; } }
            if (c && plane != MillPlane::Tilted && turns && p != Process::Holes) o.mill.turning = true;
            all.push_back(o);
        }
        for (const Operation& o : all) {
            const std::string name = std::to_string(turns) + " " + std::to_string(static_cast<int>(plane)) + " " + std::to_string(static_cast<int>(o.process)) + " " + std::to_string(o.mill.turning);
            job.operations = {o};
            const auto r = calculate(job);
            ASSERT_EQ(r[0].error, "") << name;
            for (const auto& p : r[0].problems) EXPECT_EQ(p.find("Rapid"), std::string::npos) << name;
            EXPECT_EQ(std::ranges::count(r[0].path.notes, std::string(kStartsHigher)), 1) << name;
            EXPECT_GT(r[0].path.retract, o.mill.top + 4) << name;
            if (o.process != Process::Holes && !o.mill.spiral) {
                // No cut is deeper than the depth of cut, from the stock and down.
                Point3 at = r[0].path.stations[0].moves[0].to;
                double before = r[0].path.retract - o.clearance;
                for (const auto& k : r[0].path.stations[0].moves) { if (k.kind != MoveKind::Rapid && std::abs(k.to.z - at.z) < 1e-6 && k.to.z < before - 1e-6) { EXPECT_LE(before - k.to.z, 3 + (o.process == Process::MillDynamic ? 0.51 : 0) + 1e-6) << name; before = k.to.z; } at = k.to; }
            }
        }
    }
};
} // namespace
TEST(MillStart, OverTheStockInTheFront) { HighStock().neverRapidIntoIt(true, MillPlane::Front); }
TEST(MillStart, OverTheStockFromTheSide) { HighStock().neverRapidIntoIt(true, MillPlane::Around); }
TEST(MillStart, OverTheStockWhenItIsTilted) { HighStock().neverRapidIntoIt(true, MillPlane::Tilted); }
TEST(MillStart, OverTheStockWithoutACAxis) { HighStock().neverRapidIntoIt(false, MillPlane::Front); }
TEST(MillStart, AtTheSurfaceWhenItIsGone) {
    HighStock h;
    const auto& [end, drill, thread, base] = h;
    const auto square = HighStock::square;
    // Once it is gone, the next operation in the same place starts at the surface again, also when corners are left.
    Job job;
    job.machine = integrexMachine();
    job.partLength = 100;
    job.work.part = job.work.stock = cylinderStock(100, 100, 0, 5, 0);
    job.tools = {end, drill, thread};
    Operation first = base;
    first.mill.plane = MillPlane::Front; first.mill.top = 0;
    first.process = Process::MillDynamic; first.mill.sideStep = 1; first.finishStock = 0.1; first.mill.floorStock = 0.1;
    first.mill.shapes = {square(-12, -8, 12, 8)};
    Operation second = first;
    second.process = Process::MillRough; second.mill.sideStep = 4;
    Operation third = second;
    third.finishStock = third.mill.floorStock = 0;
    Operation hole = first;
    hole.process = Process::Holes; hole.toolId = 1; hole.depth = 20; hole.mill.holes = {{30, 0, 0}};
    Operation threads = hole;
    threads.process = Process::MillThread; threads.toolId = 2; threads.depth = 8; threads.pitch = 1.5; threads.threadDepth = 0.812; threads.threadDiameter = 12.376;
    job.operations = {first, second, third, threads};
    const auto r = calculate(job);
    EXPECT_EQ(r[1].path.retract, 2);
    EXPECT_NEAR(r[2].path.retract, 7, 0.01); // the stock on the walls stands all the way up
    ASSERT_FALSE(r[1].problems.empty());
    EXPECT_NE(r[1].problems[0].find("nothing left"), std::string::npos);
    EXPECT_TRUE(r[2].problems.empty());
    ASSERT_EQ(r[3].error, "");
    ASSERT_FALSE(r[3].problems.empty());
    EXPECT_NE(r[3].problems[0].find("hole for the thread is missing"), std::string::npos);
    EXPECT_NEAR(r[3].path.retract, 7, 0.01);
}
TEST(MillStart, AHigherWallBesideTheCutDoesNotCount) {
    HighStock h;
    Job job;
    job.machine = integrexMachine();
    job.partLength = 100;
    job.work.part = job.work.stock = unite(rectangle({-100, -20, 0, 50}), rectangle({-20, 0, 0, 20})); // a boss of 40 that stands 20 up
    job.tools = {h.end, h.drill, h.thread};
    Operation o = h.base;
    o.mill.top = -20;
    o.line = {{{20, 0}, {-20, 0}, Point{0, 0}, true}, {{-20, 0}, {20, 0}, Point{0, 0}, true}};
    o.mill.shapes = {o.line};
    o.mill.area = RoughArea::Outside;
    for (const Process p : {Process::MillContour, Process::MillRough}) {
        o.process = p;
        job.operations = {o};
        const auto r = calculate(job);
        ASSERT_EQ(r[0].error, "");
        EXPECT_TRUE(r[0].problems.empty()) << static_cast<int>(p);
        EXPECT_NEAR(r[0].path.retract, -18, 1e-9) << static_cast<int>(p);
    }
}

TEST(Milling, TheLockHoldsForEveryKindOfHole) {
    Job j = job();
    Tool tap = endMill(6), cutter = endMill(7);
    tap.setMillForm(MillForm::Tap); tap.pitchMin = tap.pitchMax = 1; tap.fitMill(); tap.fitHolder();
    cutter.setMillForm(MillForm::ThreadSingle); cutter.pitchMin = 1; cutter.pitchMax = 2; cutter.fitThreadMill(); cutter.fitMill(); cutter.fitHolder();
    j.tools = {drill(8), endMill(10), tap, cutter};
    const auto run = [&](const Operation& o) { j.operations = {o}; return calculate(j)[0].error; };
    std::vector<Operation> all;
    for (int k = 0; k < kHoleWorks; ++k) {
        Operation o = holes({{20, 0, 180}, {40, 0, 180}}, 8);
        o.mill.work = static_cast<HoleWork>(k);
        o.toolId = o.mill.work == HoleWork::Spiral ? 1 : o.mill.work == HoleWork::Tap ? 2 : 0;
        o.mill.holeDiameter = 14; o.depthOfCut = 1; o.peck = 3;
        all.push_back(o);
    }
    Tool centre = drill(3.15);
    ASSERT_TRUE(setCentreDrill(centre, 'A', 2.5));
    j.tools.push_back(centre);
    all.push_back(holes({{20, 0, 180}, {40, 0, 180}}, 4));
    all.back().toolId = 4;
    Operation thread = holes({{20, 0, 180}}, 8);
    thread.process = Process::MillThread; thread.toolId = 3; thread.pitch = 1.5; thread.threadDiameter = 14; thread.threadDepth = 0.9;
    all.push_back(thread);
    for (Operation& o : all) {
        const std::string which = std::to_string(static_cast<int>(o.process)) + " " + std::to_string(static_cast<int>(o.mill.work));
        o.mill.plane = MillPlane::Around; o.mill.top = 40;
        EXPECT_EQ(run(o), "") << which;
        o.mill.ownAim = true;
        o.mill.aimPlane = MillPlane::Around; o.mill.aimAngle = 180;
        EXPECT_EQ(run(o), "") << which;
        o.mill.aimAngle = 0; // the same plane, seen from the other side
        EXPECT_EQ(run(o), "") << which;
        for (const auto& [plane, angle] : {std::pair{MillPlane::Around, 90.0}, {MillPlane::Around, 179.0}, {MillPlane::Front, 180.0}, {MillPlane::Tilted, 180.0}}) {
            o.mill.aimPlane = plane; o.mill.aimAngle = angle; o.mill.aimTilt = 45;
            EXPECT_NE(run(o).find("another plane"), std::string::npos) << which << " " << angle;
        }
        o.mill.aimPlane = MillPlane::Around; o.mill.aimAngle = 180;
        o.mill.holes.push_back({30, 0, 90}); // only one of them
        EXPECT_NE(run(o).find("another plane"), std::string::npos) << which;
    }
}

namespace {
int count(const std::string& text, const std::string& part) {
    int n = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) ++n;
    return n;
}
Operation checked(int tool, double tolerance) { // 0 = without
    Operation o = holes({{20, 0}}, 5);
    o.toolId = tool;
    if (tool == 1) { o.mill.work = HoleWork::Spiral; o.mill.holeDiameter = 16; }
    o.mill.toolCheck = tolerance > 0;
    if (tolerance > 0) o.mill.checkTolerance = tolerance;
    return o;
}
} // namespace
TEST(Milling, TheToolIsCheckedForBreakage) {
    Job j = job();
    j.operations = {checked(0, 0.3)};
    const std::string all = "M212\nG69\nG10.9X1.\n( TOOL BREAKAGE DETECTION )\nM5\nM9\nG30P3G91X0.Y0.\nG30P3G91Z0.\nG90G0B0.\nG0G43\nG98G0\nM283\nG136B1J9M1Q52E.3\nM284\nM5\nG0G53X0.Y0.\nG53Z0.\nM9\nM1\n";
    EXPECT_TRUE(has(post(j), all)) << post(j);
    // The home position of the document counts afterwards. E follows the unit of the program.
    j.home = {true, true, -100, -200};
    EXPECT_TRUE(has(post(j), "M284\nM5\nG0G53X-100.Y0.\nG53Z-200.\nM9\nM1\n")) << post(j);
    j.inch = true;
    j.operations[0].mill.checkTolerance = 0.508;
    EXPECT_TRUE(has(post(j), "Q52E.02\n")) << post(j);
    j = job();
    j.operations = {checked(0, 0)};
    EXPECT_FALSE(has(post(j), "G136"));
}
TEST(Milling, TheCheckComesAfterTheLastOperationWithTheTool) {
    Job j = job();
    // Ticked in the first of three: once, after the third one, also when the head turns between them and the tool goes home.
    j.operations = {checked(0, 0.5), checked(0, 0), checked(0, 0), checked(1, 0)};
    j.operations[1].mill.plane = MillPlane::Around;
    j.operations[1].mill.top = 40;
    std::string t = post(j);
    EXPECT_EQ(count(t, "G136"), 1) << t;
    EXPECT_GT(t.find("G136"), t.find("OPERATION 3:")) << t;
    EXPECT_LT(t.find("G136"), t.find("OPERATION 4:")) << t;
    EXPECT_EQ(count(t, "G53Z0."), 5) << t; // at the start, and after every time the tool goes home
    // The smallest difference counts.
    j.operations[2] = checked(0, 0.2);
    EXPECT_TRUE(has(post(j), "Q52E.2\n"));
    // A tool that comes back is checked every time it is used, where it is ticked.
    j.operations = {checked(0, 0.5), checked(1, 0), checked(0, 0.4)};
    t = post(j);
    EXPECT_EQ(count(t, "G136"), 2) << t;
    EXPECT_LT(t.find("E.5\n"), t.find("OPERATION 2:")) << t;
    EXPECT_GT(t.find("E.4\n"), t.find("OPERATION 3:")) << t;
    // An operation that is off is not the last one.
    j.operations = {checked(0, 0.5), checked(0, 0.1)};
    j.operations[1].off = true;
    EXPECT_TRUE(has(post(j), "Q52E.5\n"));
}
TEST(Milling, ACheckIsNeverLeftOutInSilence) {
    Job j = job();
    j.operations = {checked(0, 0.5)};
    j.machine.toolCheck.on = false;
    EXPECT_EQ(post(j), "ERROR The machine has no tool check (MDD).");
    j.machine.toolCheck = {true, "", "", "", 0.5};
    EXPECT_EQ(post(j), "ERROR The code for the tool check is missing (MDD).");
    // Without codes before and after there are no empty lines, and a post without the block says so.
    j.machine.toolCheck.code = "G65P9000";
    EXPECT_TRUE(has(post(j), "G98G0\nG65P9000E.5\nM5\n")) << post(j);
    Job f = job(fanucMill());
    f.operations = j.operations;
    f.machine.toolCheck = j.machine.toolCheck;
    EXPECT_TRUE(has(post(f, "fanuc-3-axis.lua"), "the post processor has no mill_check block")) << post(f, "fanuc-3-axis.lua");
}
