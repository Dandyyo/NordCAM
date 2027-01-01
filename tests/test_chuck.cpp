// Chucks and jaws, two spindles, the home position and the transfer between the spindles.
#include "core/post.hpp"
#include "core/turning.hpp"
#include <gtest/gtest.h>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

using namespace nc;

namespace {
std::string read(const std::string& name) {
    std::ifstream f(std::string(SOURCE_DIR) + "/" + name, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
// A 100 mm long part, turned from 60 to 50 on the front end; 30 mm of stock behind it is for the jaws.
Job job(double zEnd = -60) {
    Job j;
    j.machine = integrexMachine();
    j.partLength = 100;
    j.work.stock = cylinderStock(100, 60, 0, 0, 30);
    j.work.part = cylinderStock(100, 50, 0, 0, 0);
    Tool t;
    applyInsertCode(t, "CNMG 120408");
    t.fitHolder();
    j.tools = {t};
    Operation o;
    o.process = Process::Contour;
    o.tile = 1;
    o.limits.zEnd = zEnd;
    j.operations = {o};
    for (std::size_t i = 0; i < 2; ++i) {
        Chucking& c = j.chucking[i];
        const ChuckType* type = j.machine.standardChuck(static_cast<int>(i));
        c.on = true;
        c.chuck = type->id;
        c.fitJaws(type->diameter);
    }
    return j;
}
Operation transfer(Side from, double w) {
    Operation o;
    o.process = Process::Transfer;
    o.side = from;
    o.transferW = w;
    return o;
}
std::string program(const Job& j) {
    const auto out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, calculate(j));
    EXPECT_TRUE(out) << (out ? "" : out.error());
    return out ? std::regex_replace(out->text, std::regex("\r"), "") : "";
}
std::vector<std::string> all(const std::string& text, const std::string& pattern) { // the first group of every match
    const std::regex r(pattern);
    std::vector<std::string> out;
    for (std::sregex_iterator i(text.begin(), text.end(), r), end; i != end; ++i) out.push_back((*i)[1]);
    return out;
}
bool has(const OperationResult& r, const std::string& problem) { return std::ranges::find(r.problems, problem) != r.problems.end(); }
} // namespace

TEST(Machine, IntegrexHasTwoSpindlesAndChucksFrom8To15) {
    const Machine m = integrexMachine();
    EXPECT_EQ(m.spindles, 2);
    EXPECT_DOUBLE_EQ(m.spindleDistance, 1500);
    ASSERT_EQ(m.chucks.size(), 4u);
    EXPECT_EQ(m.chucks.front().id, "8");
    EXPECT_EQ(m.chucks.back().id, "15");
    EXPECT_EQ(m.standardChuck(0)->id, "12");
    EXPECT_EQ(m.standardChuck(1)->id, "10");
}
TEST(Chuck, StandsOnTheWork) {
    const Job j = job();
    const Held h = hold(j.chucking[0], j.machine.chuck("12"), j.work.stock);
    ASSERT_TRUE(h.on);
    EXPECT_DOUBLE_EQ(h.front, -110); // 20 mm of the stock is in the jaws
    EXPECT_DOUBLE_EQ(h.back(), -110 - 50 - 110);
    ASSERT_EQ(h.jaws.size(), 3u);
    EXPECT_NEAR(h.jaws[0].grip, 30, 1e-6);
    EXPECT_NEAR(h.jaws[0].inner, 15, 1e-6);
    EXPECT_NEAR(h.jaws[0].outer, 145, 1e-6);
    // The corners of a jaw reach further out than its end.
    const auto b = bounds(h.swept());
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xMax, 152, 1e-3); // the 12" body
    EXPECT_NEAR(bounds(h.jaw(h.jaws[0], true))->xMax, std::hypot(145, 25), 1e-3);
}
TEST(Chuck, OwnPlacesAndSegments) {
    Job j = job();
    Chucking& c = j.chucking[0];
    c.front = -95;
    c.diameter = 58;
    c.each = true;
    c.places = {{40.0, {}}, {{}, 100.0}};
    Held h = hold(c, j.machine.chuck(c.chuck), j.work.stock);
    EXPECT_DOUBLE_EQ(h.front, -95);
    EXPECT_DOUBLE_EQ(h.jaws[0].grip, 40); // further out than the work, so there is no step
    EXPECT_DOUBLE_EQ(h.jaws[1].grip, 29);
    EXPECT_DOUBLE_EQ(h.jaws[1].angle, 100);
    EXPECT_DOUBLE_EQ(h.jaws[2].angle, 240);
    c = {};
    c.on = true;
    c.jaws = JawKind::Segment;
    c.fitJaws(304);
    c.count = 6;
    h = hold(c, j.machine.chuck("12"), j.work.stock);
    EXPECT_DOUBLE_EQ(h.jaws[0].left, 30);
    EXPECT_DOUBLE_EQ(h.jaws[0].right, 30);
    EXPECT_NEAR(bounds(h.jaw(h.jaws[0], true))->xMax, 152, 1e-6);
    // The outer end is flat, or round so that its corners reach less far out; the inner end follows the work.
    c = {};
    c.on = true;
    c.jawWidth = 60;
    const auto reach = [&](double radius) { c.endRadius = radius; h = hold(c, j.machine.chuck("12"), j.work.stock); return bounds(h.jaw(h.jaws[0], true))->xMax; };
    const double flat = reach(0), outer = h.jaws[0].outer;
    EXPECT_NEAR(flat, std::hypot(outer, 30), 1e-6);
    EXPECT_NEAR(reach(outer), outer, 1e-6); // round the spindle
    EXPECT_NEAR(bounds(h.jaw(h.jaws[0], false))->xMax, outer, 1e-6);
    EXPECT_NEAR(reach(5), outer, 1e-6);     // not rounder than half round
    for (const Point p : h.across(h.jaws[0], h.jaws[0].grip)) EXPECT_GE(length(p), h.jaws[0].grip - 1e-6);
    EXPECT_NEAR(length(h.across(h.jaws[0], h.jaws[0].grip)[6]), h.jaws[0].grip, 1e-6);
}
TEST(Chuck, DrawnJaws) {
    JawShape a;
    a.length = 100; a.width = 40; a.height = 60; a.inner = 30; a.chamfer = 4;
    a.steps = {{10, 100, 0, 0}, {25, 60, 2, 1}, {40, 40, 0, 0}};
    ASSERT_EQ(a.problem(), "");
    const auto s = a.slices();
    EXPECT_DOUBLE_EQ(s.front().from, 0);
    EXPECT_DOUBLE_EQ(s.back().to, 60);
    for (std::size_t i = 1; i < s.size(); ++i) { EXPECT_DOUBLE_EQ(s[i].from, s[i - 1].to); EXPECT_GE(s[i - 1].wallTo, s[i].wallFrom - 1e-9); EXPECT_GE(s[i].wallFrom, s[i].wallTo - 1e-9); }
    EXPECT_NEAR(s.front().wallFrom, 50, 1e-9);
    EXPECT_NEAR(s.front().offFrom, 4, 1e-9);
    for (const auto& x : s) if (std::abs(x.from - 10) < 1e-9) { EXPECT_NEAR(x.wallFrom, 30 + 15 * std::tan(radians(2.0)), 1e-9); }
    for (const auto& x : s) if (std::abs(x.to - 25) < 1e-9) { EXPECT_NEAR(x.wallTo, 29, 1e-9); } // the corner radius
    // The step that is chosen stands on the work, whatever size it was bored for.
    Job j = job();
    Chucking& c = j.chucking[0];
    c.useJaw(a, 1);
    EXPECT_EQ(c.grip, 25);
    Held h = hold(c, j.machine.chuck(c.chuck), j.work.stock);
    ASSERT_TRUE(h.drawn);
    EXPECT_NEAR(h.jaws[0].grip, 30, 1e-6); // the work is 60 in diameter
    EXPECT_NEAR(h.jaws[0].shift, 0, 1e-6);
    c.useJaw(a, 2);
    h = hold(c, j.machine.chuck(c.chuck), j.work.stock);
    EXPECT_NEAR(h.jaws[0].grip, 30, 1e-6);
    EXPECT_NEAR(h.jaws[0].shift, 10, 1e-6);
    EXPECT_NEAR(h.jaws[0].inner, 25, 1e-6);
    EXPECT_NEAR(h.jaws[0].outer, 125, 1e-6);
    // Only the section of the jaw itself, and the outermost place it reaches when it turns.
    const auto section = bounds(h.jaw(h.jaws[0], false));
    EXPECT_NEAR(section->xMin, 25, 1e-6);
    EXPECT_NEAR(section->xMax, 125, 1e-6);
    EXPECT_NEAR(section->zMax, h.front, 1e-6);
    EXPECT_NEAR(section->zMin, h.front - 60, 1e-6);
    // A pointed end.
    a.noseWidth = 10; a.noseAngle = 45;
    c.useJaw(a, 1);
    h = hold(c, j.machine.chuck(c.chuck), j.work.stock);
    const Polyline round = h.across(h.jaws[0], h.jaws[0].inner);
    EXPECT_NEAR(round[12].x, 15, 1e-6);
    EXPECT_NEAR(round[0].x, 15 + 15, 1e-6);
    // Measures that cannot be made.
    const auto bad = [&](auto f) { JawShape b = a; f(b); return !b.problem().empty(); };
    EXPECT_TRUE(bad([](JawShape& b) { b.steps.clear(); }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[1].depth = 10; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[2].depth = 61; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[2].diameter = 20; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[1].diameter = 110; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[0].diameter = 230; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[1].radius = 20; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.steps[0].angle = 80; }));
    EXPECT_TRUE(bad([](JawShape& b) { b.width = 0; }));
}
TEST(Chuck, ToolInTheJawsIsReported) {
    const std::string insert = "The tool hits the chuck or the jaws.", holder = "The tool holder hits the chuck or the jaws.";
    auto r = calculate(job(-60));
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    EXPECT_FALSE(has(r[0], insert) || has(r[0], holder));
    Job j = job(-100);
    j.chucking[0].front = -95; // the shape ends 5 mm behind the front of the jaws
    EXPECT_TRUE(has(calculate(j)[0], insert));
    j.chucking[0].on = false;
    r = calculate(j);
    EXPECT_FALSE(has(r[0], insert) || has(r[0], holder));
    // A way in that is chosen, from behind the front of the jaws.
    j = job();
    j.chucking[0].front = -90;
    j.operations[0].wayIn = {WayKind::Points, {{-100, 35}, {5, 35}}};
    EXPECT_TRUE(has(calculate(j)[0], "The way in that is chosen goes through the workpiece or the chuck. Choose Automatic, or another way."));
    j.chucking[0].on = false;
    EXPECT_FALSE(has(calculate(j)[0], "The way in that is chosen goes through the workpiece or the chuck. Choose Automatic, or another way."));
    j = job();
    j.chucking[0].chuck = "gone";
    EXPECT_TRUE(has(calculate(j)[0], "The chuck is not in the machine definition (MDD)."));
}
// The insert behind the tooth of a threading tool is wider than the tooth.
TEST(Chuck, TheBodyOfAThreadingInsert) {
    Tool t;
    t.kind = ToolKind::Thread; t.pitchMin = t.pitchMax = 3; t.fullProfile = true; t.inscribed = 9.525; t.bAxis = 90;
    fitThreadInsert(t);
    t.fitHolder();
    ASSERT_FALSE(t.body().empty());
    Toolpath p;
    p.moves = {{MoveKind::Rapid, {5, 13.16}, {}, false, 0}, {MoveKind::Feed, {-30, 13.16}, {}, false, 3}};
    const auto jaws = [](double front) { return rectangle({-60, front, 20, 100}); };
    const ChuckHit hit = chuckHit(t, p, jaws(-31));
    EXPECT_TRUE(hit.insert);
    EXPECT_FALSE(hit.holder);
    EXPECT_FALSE(chuckHit(t, p, jaws(-31.7)).insert);
}
TEST(Chuck, TheLowestLargestSpeedCounts) {
    Job j = job();
    const auto by = [&] { return rpmLimit(j.machine, j.chucking, 0).by; };
    EXPECT_EQ(by(), RpmLimit::By::Nothing);
    EXPECT_FALSE(rpmLimit(j.machine, j.chucking, 0).over(1e6));
    EXPECT_EQ(rpmLimit(j.machine, j.chucking, 0).held(3000), 3000);
    EXPECT_TRUE(calculate(j)[0].problems.empty()); // nothing is known, so nothing is said
    j.machine.turnRpm = {3300, 4000};
    EXPECT_EQ(by(), RpmLimit::By::Spindle);
    std::ranges::find(j.machine.chucks, "12", &ChuckType::id)->maxRpm = 2500;
    EXPECT_EQ(by(), RpmLimit::By::Chuck);
    j.chucking[0].maxRpm = 900;
    EXPECT_EQ(by(), RpmLimit::By::Clamping);
    EXPECT_EQ(rpmLimit(j.machine, j.chucking, 0).held(3000), 900);
    EXPECT_EQ(rpmLimit(j.machine, j.chucking, 1).rpm, 4000); // each spindle has its own
    // G96 is held by the limit in the program, and G97 by the speed itself.
    const std::string clamping = "The spindle speed is higher than the largest one for this clamping.";
    Operation& o = j.operations[0];
    o.css = true;
    o.maxRpm = 1200; o.rpm = 100;
    EXPECT_TRUE(has(calculate(j)[0], clamping));
    o.maxRpm = 900; o.rpm = 5000;
    EXPECT_TRUE(calculate(j)[0].problems.empty());
    o.css = false;
    EXPECT_TRUE(has(calculate(j)[0], clamping));
    // The chuck counts only when it is used, and the clamping always.
    o.rpm = 1000;
    j.chucking[0].on = false;
    EXPECT_TRUE(has(calculate(j)[0], clamping));
    j.chucking[0].maxRpm = 0;
    o.rpm = 3000;
    EXPECT_TRUE(calculate(j)[0].problems.empty());
    j.chucking[0].on = true;
    EXPECT_TRUE(has(calculate(j)[0], "The spindle speed is higher than the chuck is made for (MDD)."));
    o.rpm = 3500;
    std::ranges::find(j.machine.chucks, "12", &ChuckType::id)->maxRpm = 0;
    EXPECT_TRUE(has(calculate(j)[0], "The spindle speed is higher than the spindle can turn (MDD)."));
}
TEST(Chuck, TheOtherSpindleIsAtItsDistance) {
    Job j = job();
    const auto r = calculate(j);
    const Held &a = r[0].held[0], &b = r[0].held[1];
    ASSERT_TRUE(a.on && b.on);
    // Seen from the main spindle, a point at the second one is at secondOrigin - z.
    EXPECT_NEAR(secondOrigin(j) - b.back() - a.back(), 1500, 1e-6);
    j.machine.spindleDistance = 400;
    EXPECT_TRUE(has(calculate(j)[0], "The workpiece does not fit between the spindles."));
}
TEST(Transfer, PositionFollowsTheChucks) {
    Job j = job();
    // Main: nose at -270. Second: the front end goes 20 mm in, so its nose is at -20 + 42 + 100 = 122.
    const auto w = transferPosition(j, j.work.stock, Side::Main, j.partLength);
    ASSERT_TRUE(w) << w.error();
    EXPECT_NEAR(*w, 122 + 270 - 1500 + kTransferClearance, 1e-6);
    j.chucking[1].on = false;
    EXPECT_FALSE(transferPosition(j, j.work.stock, Side::Main, j.partLength));
    j = job();
    j.chucking[0].front = -10; // nothing is left for the second spindle
    EXPECT_FALSE(transferPosition(j, j.work.stock, Side::Main, j.partLength));
}
TEST(Transfer, ProgramBothWays) {
    Job j = job();
    Operation back = j.operations[0];
    back.side = Side::Sub;
    back.limits.zEnd = -20;
    Operation home = transfer(Side::Sub, -1100);
    home.orient = true;
    home.mainAngle = 30;
    home.secondAngle = -15;
    home.thrust = 70;
    home.pressDistance = 12;
    j.operations = {j.operations[0], transfer(Side::Main, -1100.5), back, home};
    const auto r = calculate(j);
    for (const auto& x : r) { EXPECT_TRUE(x.error.empty()) << x.error; EXPECT_FALSE(has(x, "The part is not in this spindle here.")); }
    const std::string t = program(j);
    EXPECT_NE(t.find("( MAIN SPINDLE TO 2ND SPINDLE )\nG90G94G97G40G80\nG0G53X0.Y0.\nG53Z0.\nM901\nM302\nM306\nM540\nG0G53W-1100.5\nM508\nG91G31W-2.F50.\nG90\n"
                     "M202\nM509\nM541\nM307\nM206\nM902\nM302\nG0G53W0.\nM1\n"), std::string::npos) << t;
    EXPECT_NE(t.find("( 2ND SPINDLE TO MAIN SPINDLE )\nG90G94G97G40G80\nG0G53X0.Y0.\nG53Z0.\nM902\nM302\nM200\nG0C30.\nM300\nG0U-15.\nM206\nM540\nG0G53W-1100.\n"
                     "#3030=70\nM508\nG91G31W-12.F50.\nG90\nM302\nM509\nM541\nM207\nM306\nM901\nM202\nG0G53W0.\nM1\n"), std::string::npos) << t;
    EXPECT_NE(t.find("( MAIN SPINDLE: 12 INCH CHUCK, SOFT JAWS )\n( 2ND SPINDLE: 10 INCH CHUCK, SOFT JAWS )\n"), std::string::npos) << t;
    // The spindle stops before the chuck opens.
    EXPECT_LT(t.find("M205"), t.find("M306"));
}
// Both chucks stay closed, and the piece is parted off with the spindles in step.
TEST(Transfer, CutOffWithBothChucks) {
    for (const Side from : {Side::Main, Side::Sub}) {
        Job j = job();
        j.work.stock = cylinderStock(100, 60, 0, 0, 60);
        if (from == Side::Sub) { j.second = j.work; j.secondLength = j.partLength; j.work.stock.clear(); j.work.part.clear(); }
        Tool blade;
        blade.kind = ToolKind::Groove;
        blade.width = 4;
        blade.number = 7;
        blade.noseRadius = 0.2;
        j.tools.push_back(blade);
        Operation give = transfer(from, -1100), cut;
        give.keepHold = true;
        cut.process = Process::CutOff;
        cut.side = from;
        cut.toolId = 1;
        cut.limits.zEnd = -100;
        cut.cutOffX = -0.3;
        Operation next = j.operations[0];
        next.side = from == Side::Main ? Side::Sub : Side::Main;
        next.limits.zEnd = -20;
        j.operations = {give, cut, next};
        const auto r = calculate(j);
        for (const auto& x : r) { EXPECT_TRUE(x.error.empty()) << x.error; EXPECT_FALSE(has(x, "The part is not in this spindle here.")); EXPECT_FALSE(has(x, "The tool hits the chuck or the jaws.")); }
        const std::size_t a = from == Side::Main ? 0 : 1, b = 1 - a;
        EXPECT_TRUE(r[1].together);
        EXPECT_FALSE(r[2].together);
        EXPECT_TRUE(r[0].stocks[b].empty());
        ASSERT_FALSE(r[1].stocks[b].empty());
        EXPECT_NEAR(bounds(r[1].stocks[b])->zMax, 0, 1e-3);     // the face that was cut is Z0 there
        EXPECT_NEAR(bounds(r[1].stocks[b])->zMin, -100, 1e-3);
        EXPECT_NEAR(bounds(r[1].stocks[a])->zMax, -104, 1e-3);  // the bar that is left
        const std::string t = program(j);
        const std::string on = from == Side::Main ? "M901\nG54\nM202\nM302\nM511\nG97" : "M902\nG55\nM302\nM202\nM512\nG97";
        const std::string off = from == Side::Main ? "M205\nG53X0.Y0.\nG53Z0.\nM513\nM902\nM302\nG0G53W0.\n" : "M305\nG53X0.Y0.\nG53Z0.\nM513\nM901\nM202\nG0G53W0.\n";
        EXPECT_NE(t.find(on), std::string::npos) << t;
        EXPECT_NE(t.find(off), std::string::npos) << t;
        EXPECT_EQ(t.find(from == Side::Main ? "M206" : "M306"), std::string::npos) << t; // the giver never lets go
        EXPECT_LT(t.find(on), t.find(off));
        EXPECT_EQ(all(t, "(G0G53W0\\.)").size(), 1u);
        // Anything else in between, a cut that is not deep enough, and nothing at all are mistakes.
        Job bad = j;
        bad.operations = {give, next};
        EXPECT_FALSE(calculate(bad)[1].error.empty());
        EXPECT_FALSE(calculate(bad)[0].error.empty());
        bad = j;
        bad.operations[1].cutOffX = 3;
        EXPECT_FALSE(calculate(bad)[1].error.empty());
        // A post without the codes must not run them apart.
        const auto old = runPost("return { transfer = 'X', tool_change = 'T', spindles = {{open='a',close='b'},{open='a',close='b'}} }", "old", j, r);
        ASSERT_FALSE(old);
        EXPECT_NE(old.error().find("together"), std::string::npos);
    }
}
// Without the transfer the part is moved by hand, and a cut-off that is off is missing after a transfer that needs it.
TEST(Transfer, DeactivatedIsTheSameAsNotThere) {
    Job j = job();
    Operation back = j.operations[0];
    back.side = Side::Sub;
    back.limits.zEnd = -20;
    j.operations = {j.operations[0], transfer(Side::Main, -1100), back};
    Job gone = j;
    j.operations[1].off = true;
    gone.operations.erase(gone.operations.begin() + 1);
    const auto a = calculate(j), b = calculate(gone);
    ASSERT_EQ(a.size(), 3u);
    EXPECT_FALSE(a[1].stocks[0].empty()); // still in the main spindle
    EXPECT_EQ(a[2].stockAfter, b[1].stockAfter);
    EXPECT_EQ(a[2].problems, b[1].problems);
    EXPECT_FALSE(has(a[2], "The part is not in this spindle here."));
    EXPECT_EQ(program(j), program(gone));

    // The first one is off: what is checked on the first one is checked on the next.
    j.operations[0].off = true;
    gone.operations.erase(gone.operations.begin());
    EXPECT_EQ(calculate(j)[2].problems, calculate(gone)[0].problems);
    EXPECT_EQ(program(j), program(gone));

    Tool blade;
    blade.kind = ToolKind::Groove;
    blade.width = 4;
    blade.number = 7;
    j.tools.push_back(blade);
    Operation give = transfer(Side::Main, -1100), cut;
    give.keepHold = true;
    cut.process = Process::CutOff;
    cut.toolId = 1;
    cut.limits.zEnd = -100;
    cut.cutOffX = -0.3;
    cut.off = true;
    j.operations = {give, cut};
    EXPECT_EQ(calculate(j)[0].error, "Both chucks hold the part after this transfer, so a cut-off has to come next.");
}
// The whole part goes over, with what is left of the stock, and is the stock there.
TEST(Transfer, TheWholePartIsTheStockOnTheOtherSpindle) {
    Job j = job();
    Operation back = j.operations[0];
    back.side = Side::Sub;
    back.limits.zEnd = -20;
    j.operations = {j.operations[0], transfer(Side::Main, -1100), back, transfer(Side::Sub, -1100)};
    const auto r = calculate(j);
    for (const auto& x : r) ASSERT_TRUE(x.error.empty()) << x.error;
    EXPECT_FALSE(r[0].stocks[0].empty());
    EXPECT_TRUE(r[0].stocks[1].empty());
    EXPECT_TRUE(r[1].stocks[0].empty());
    EXPECT_NEAR(area(r[1].stocks[1]), area(r[0].stocks[0]), 1e-6);
    EXPECT_NEAR(bounds(r[1].stocks[1])->zMax, 30, 1e-6); // what was in the main chuck stands out in front
    EXPECT_NEAR(area(r[2].before.stock), area(r[0].stocks[0]), 1e-6);
    EXPECT_LT(area(r[2].stocks[1]), area(r[1].stocks[1]) - 1);
    EXPECT_NEAR(area(r[3].stocks[0]), area(r[2].stocks[1]), 1e-6);
    EXPECT_TRUE(r[3].stocks[1].empty());
}
// With a stock of its own the second spindle has nothing to do with the main one.
TEST(Spindles, WorkOnTheirOwn) {
    Job j = job();
    j.second.stock = cylinderStock(60, 80, 0, 2, 20);
    j.secondLength = 60;
    j.second.part = cylinderStock(60, 70, 0, 0, 0);
    Operation other = j.operations[0];
    other.side = Side::Sub;
    other.limits.zEnd = -30;
    j.operations = {other, j.operations[0]};
    const auto r = calculate(j);
    for (const auto& x : r) { ASSERT_TRUE(x.error.empty()) << x.error; EXPECT_FALSE(has(x, "The part is not in this spindle here.")); }
    EXPECT_NEAR(area(r[0].before.stock), 82 * 40, 1e-6);
    EXPECT_NEAR(area(r[1].before.stock), 130 * 30, 1e-6);
    EXPECT_NEAR(area(r[0].stocks[0]), 130 * 30, 1e-6);
    EXPECT_NEAR(area(r[1].stocks[1]), area(r[0].stocks[1]), 1e-6);
    // There is no room for a second part.
    j.operations = {transfer(Side::Main, -1100)};
    EXPECT_FALSE(calculate(j)[0].error.empty());
}
TEST(Transfer, MistakesAreCaught) {
    Job j = job();
    Operation o = transfer(Side::Main, -900);
    o.transferW.reset();
    j.operations.push_back(o);
    EXPECT_FALSE(calculate(j)[1].error.empty());
    j.operations[1].transferW = 50;
    EXPECT_FALSE(calculate(j)[1].error.empty());
    j.operations[1].transferW = -1600; // further than the machine is long
    EXPECT_FALSE(calculate(j)[1].error.empty());
    j.operations[1].transferW = -1100;
    j.operations.push_back(j.operations[0]); // still on the main spindle
    EXPECT_TRUE(has(calculate(j)[2], "The part is not in this spindle here."));
    j.machine.spindles = 1;
    EXPECT_EQ(calculate(j)[1].error, "The machine has only one spindle (MDD).");
    // A post without the code for one of the chucks must not write a transfer.
    j = job();
    j.operations = {transfer(Side::Sub, -900)};
    const std::string post = std::regex_replace(read("posts/mazak-integrex-i450hs.lua"), std::regex("close = \"M207\""), "close = \"\"");
    const auto out = runPost(post, "mazak", j, calculate(j));
    ASSERT_FALSE(out);
    EXPECT_NE(out.error().find("MAIN SPINDLE"), std::string::npos) << out.error();
}
TEST(Post, HomePositionIsChosenPerAxis) {
    Job j = job();
    j.home = {false, false, -150, -300}; // the values are kept while they are off
    EXPECT_EQ(program(j).find("X-150"), std::string::npos);
    j.home.xOn = true;
    std::string t = program(j);
    EXPECT_NE(t.find("\nG0G53X-150.Y0.\nG53Z0.\n"), std::string::npos) << t;
    j.home.xOn = false;
    j.home.zOn = true;
    t = program(j);
    EXPECT_NE(t.find("\nG0G53X0.Y0.\nG53Z-300.\n"), std::string::npos) << t;
    j.home.xOn = true;
    t = program(j);
    std::size_t count = 0;
    for (std::size_t at = t.find("X-150.Y0.\nG53Z-300.\n"); at != std::string::npos; at = t.find("X-150.Y0.\nG53Z-300.\n", at + 1)) ++count;
    EXPECT_EQ(count, 2u) << t; // at the start, and after the tool
    // The second spindle needs the whole way free, whatever the home position is.
    j.operations = {transfer(Side::Main, -900)};
    EXPECT_NE(program(j).find("G40G80\nG0G53X0.Y0.\nG53Z0.\nM901"), std::string::npos);
}
TEST(Machine, AMillCannotTurn) {
    Job j = job();
    j.machine = fanucMill();
    const auto r = calculate(j);
    ASSERT_FALSE(r.empty());
    EXPECT_EQ(r[0].error, "This machine cannot turn.");
    // Its post works by itself, and never writes G28 without G91.
    j.operations = {Operation{}};
    j.operations[0].process = Process::Code;
    j.operations[0].code = "M0";
    const auto out = runPost(read("posts/fanuc-3-axis.lua"), "fanuc", j, calculate(j));
    ASSERT_TRUE(out) << out.error();
    EXPECT_NE(out->text.find("G21\r\nG17G40G49G80G90G94\r\nG91G28Z0.\r\nG90\r\n"), std::string::npos) << out->text;
    EXPECT_NE(out->text.find("M30\r\n%\r\n"), std::string::npos) << out->text;
    EXPECT_EQ(out->extension, "nc");
}
TEST(Machine, ARectangularStockHasItsZeroPointWhereItIsPut) {
    const Block b{true, 100, 60, 10, 60, false};
    EXPECT_EQ(b.box(30, 1, 4), (Box3{-10, 90, -60, 0, -34, 1}));
    Block below = b;
    below.zeroBelow = true;
    EXPECT_EQ(below.box(30, 1, 4), (Box3{-10, 90, -60, 0, -4, 31}));
    EXPECT_NEAR((Block{true, 80, 80, 0, 0, false}).corners(), 113.137, 1e-3);
}
// docs/postprosessor.md is the manual of the post. Whatever a post can use has to be in it.
TEST(Post, EverythingIsInTheManual) {
    const std::string manual = read("docs/postprosessor.md"), post = read("posts/mazak-integrex-i450hs.lua"), prelude = read("src/core/post_prelude.inc");
    ASSERT_FALSE(manual.empty());
    std::set<std::string> names;
    // Every value that is given to the post, found by asking for it from inside.
    Job j = job();
    Operation thread = j.operations[0];
    thread.process = Process::Thread;
    thread.toolId = 1;
    thread.limits = {0.0, -20.0, {}, {}};
    Tool t;
    applyInsertCode(t, "16ER AG60");
    t.kind = ToolKind::Thread;
    j.tools.push_back(t);
    Operation holes;
    holes.process = Process::Holes;
    holes.toolId = static_cast<int>(j.tools.size());
    holes.mill.holes = {{20, 0}};
    holes.mill.count = 2;
    Tool drill;
    drill.kind = ToolKind::Drill;
    drill.diameter = 8;
    j.tools.push_back(drill);
    Operation wall;
    wall.process = Process::MillContour;
    wall.toolId = static_cast<int>(j.tools.size()) + 1;
    wall.line = {{{10, -10}, {10, 10}, {}, false}};
    wall.depth = 2;
    wall.mill.compensation = true;
    wall.mill.toolCheck = true;
    Tool end;
    end.kind = ToolKind::Mill;
    end.diameter = 8;
    j.tools.push_back(end);
    j.operations = {j.operations[0], thread, holes, wall, transfer(Side::Main, -900)};
    std::vector<OperationResult> r = calculate(j);
    for (auto& x : r) x.error.clear();
    r[0].path.moves.push_back({MoveKind::Arc, {-5, 30}, Point{-5, 25}, true, 0.1});
    const std::string probe = R"(local seen = {}
        local function walk(t, path) for k, v in pairs(t) do
          if type(k) == 'string' and not (path == '' and k == 'job') and k ~= 'job' and k ~= 'operations' then
            seen[path .. k] = true
            if type(v) == 'table' and k ~= 'moves' and k ~= 'stations' and k ~= 'spindle' and k ~= 'from' and k ~= 'to' and k ~= 'chucks' then walk(v, path .. k .. '.') end
          end end end
        local function op(o) walk(o, '') for _, m in ipairs(o.mill and {} or o.moves) do walk(m, 'move.') end for _, s in ipairs(o.mill and o.mill.stations or {}) do for _, m in ipairs(s.moves) do walk(m, 'mill_move.') end end for _, c in ipairs(o.job.chucks) do walk(c, 'chuck.') end return '' end
        return { tool_change = op, same_tool = op, transfer = op, cycles = { drill = 'G81' }, hole_cycle = op, mill_start = op, mill_position = op, mill_check = op, spindles = {{open='a',close='b',sync='c',sync_off='d'},{open='a',close='b',sync='c',sync_off='d'}},
          program_end = function(job) walk(job, '') local l = {} for k in pairs(seen) do l[#l+1] = k end return table.concat(l, '\n') end })";
    const auto out = runPost(probe, "probe", j, r);
    ASSERT_TRUE(out) << out.error();
    std::istringstream lines(out->text);
    for (std::string l; std::getline(lines, l);) if (std::regex_match(l, std::regex("[a-z_0-9.]+"))) names.insert(l);
    EXPECT_GT(names.size(), 60u);
    // The blocks and settings of the post, and the functions of the api.
    for (const std::string& n : all(post, "\n  ([a-z_]+) = ")) names.insert(n);
    for (const std::string& n : all(prelude, "post\\.([a-z_]+)")) names.insert(n);
    for (const std::string& n : all(prelude, "\n(?:function )?M\\.([a-z_]+)")) names.insert("api." + n);
    for (const std::string& n : all(post, "[ {]([a-z_]+) = \"[MGR]\\d+")) if (manual.find("`" + n + "`") == std::string::npos) names.insert("spindle." + n);
    for (const std::string& n : names) EXPECT_NE(manual.find("`" + n + "`"), std::string::npos) << n << " is not in docs/postprosessor.md";
    // Every M and G code of the posts is explained too.
    for (const std::string& code : all(post + read("posts/fanuc-3-axis.lua"), "(?:^|[^A-Z0-9a-z])?((?:M|G)\\d+(?:\\.\\d)?)")) EXPECT_NE(manual.find(code), std::string::npos) << code << " is not in docs/postprosessor.md";
}
