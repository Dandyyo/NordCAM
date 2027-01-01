// How far a milling tool or a drill has to reach out of its holder, and what the simulation shows while it plays.
#include "core/milling.hpp"
#include "core/post.hpp"
#include "core/region.hpp"
#include "core/solid.hpp"
#include "core/stickout.hpp"
#include <gtest/gtest.h>
#include <numbers>

using namespace nc;

namespace {
Segment line(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y1}, {}, false}; }
Profile rectangleOf(double x0, double y0, double x1, double y1) { return {line(x0, y0, x1, y0), line(x1, y0, x1, y1), line(x1, y1, x0, y1), line(x0, y1, x0, y0)}; }
Tool mill(double d, double reach, double holder = 40, double length = 60, double mount = 0, double cut = 10) {
    Tool t;
    t.number = 8;
    t.name = "MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(MillForm::End);
    t.mill.cut = cut;
    t.edgeLength = reach;
    t.holderWidth = holder;
    t.holderLength = length;
    t.mountDiameter = mount;
    return t;
}
Operation pocket(double a, double b, double depth, double each) {
    Operation o;
    o.process = Process::MillRough;
    o.depth = depth;
    o.depthOfCut = each;
    o.clearance = 3;
    o.finishStock = 0;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.mill.sideStep = 5;
    o.mill.shapes = {rectangleOf(-a, -b, a, b)};
    return o;
}
Job block(const Tool& t, const Operation& op) {
    Job j;
    j.machine = fanucMill();
    j.partLength = 60;
    j.blocks[0] = Box3{-50, 50, -40, 40, -60, 0};
    j.work.stock = rectangle({-60, 0, 0, 65});
    j.tools = {t};
    j.operations = {op};
    return j;
}
Job bar(const Tool& t, const Operation& op, double radius = 50) {
    Job j;
    j.partLength = 100;
    j.work.stock = rectangle({-100, 0, 0, radius});
    j.tools = {t};
    j.operations = {op};
    return j;
}
const Problem* holderProblem(const OperationResult& r) {
    for (const Problem& p : r.problems) if (p.contains("holder")) return &p;
    return nullptr;
}
} // namespace

TEST(StickOut, IsTheDepthOfThePocketAndAir) {
    const OperationResult r = calculate(block(mill(10, 50), pocket(30, 20, 30, 10)))[0];
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(holderProblem(r), nullptr);
    EXPECT_NEAR(r.stickOut, 31, 0.1);
    // A thin holder goes down into the wide pocket, and the thick part behind it does not.
    const OperationResult thin = calculate(block(mill(10, 50, 12, 20, 50), pocket(30, 20, 30, 10)))[0];
    EXPECT_NEAR(thin.stickOut, 31, 0.1); // in the corners there is no room for it
    EXPECT_NEAR(calculate(block(mill(10, 50, 10, 20, 50), pocket(30, 20, 30, 10)))[0].stickOut, 11, 0.1); // as thin as the edges: only the thick part counts
    EXPECT_NEAR(calculate(block(mill(10, 50, 10), pocket(30, 20, 30, 10)))[0].stickOut, 10, 1e-9);        // the edges themselves have to be free
    EXPECT_EQ(calculate(block(mill(10, 50, 0), pocket(30, 20, 30, 10)))[0].stickOut, 0); // the holder is not known
}
TEST(StickOut, IsToldWhenTheHolderHits) {
    const Operation op = pocket(30, 20, 30, 10);
    const OperationResult r = calculate(block(mill(10, 25), op))[0];
    const Problem* p = holderProblem(r);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(*p, "The holder hits the workpiece. The tool has to reach at least %1 further out.");
    EXPECT_EQ(p->length, 6);
    EXPECT_GT(p->move, 0);
    EXPECT_EQ(holderProblem(calculate(block(mill(10, 25 + p->length), op))[0]), nullptr);
}
TEST(StickOut, IsShorterInLayers) {
    // Everything is taken away. In one deep cut the holder is over what is not cut yet, and in layers that is gone.
    EXPECT_NEAR(calculate(block(mill(20, 32, 50, 60, 0, 20), pocket(60, 50, 20, 20)))[0].stickOut, 21, 0.1);
    EXPECT_NEAR(calculate(block(mill(20, 32, 50, 60, 0, 5), pocket(60, 50, 20, 5)))[0].stickOut, 6, 0.1);
}
TEST(StickOut, OnTheSideAndInTheFrontOfABar) {
    Operation op = pocket(12, 10, 15, 5);
    op.mill.plane = MillPlane::Around;
    op.mill.top = 50;
    op.mill.shapes = {rectangleOf(30, -10, 54, 10)};
    const OperationResult side = calculate(bar(mill(10, 40), op))[0];
    ASSERT_EQ(side.error, "");
    EXPECT_NEAR(side.stickOut, 16, 0.3);
    op = pocket(12, 10, 15, 5);
    const OperationResult front = calculate(bar(mill(10, 40), op))[0];
    ASSERT_EQ(front.error, "");
    EXPECT_NEAR(front.stickOut, 16, 0.1);
    op.side = Side::Sub;
    Job j = bar(mill(10, 40), op);
    j.second.stock = j.work.stock;
    EXPECT_NEAR(calculate(j)[0].stickOut, 16, 0.1);
}
// A disc cutter leaves material standing over its edges, and then also a holder that is thinner than the cutter can hit it.
TEST(StickOut, CountsWhatStandsOverTheEdges) {
    Tool disc = mill(40, 60, 30, 60, 0, 4);
    disc.setMillForm(MillForm::Slot);
    disc.mill.cut = 4;
    disc.mill.neck = disc.mill.neckLength = 0;
    disc.mill.shank = 16;
    Operation op;
    op.process = Process::MillContour;
    op.depth = 30;
    op.depthOfCut = 30;
    op.finishStock = 0;
    op.clearance = 3;
    op.rpm = 500;
    op.mill.feed = 100;
    op.mill.plungeFeed = 100;
    op.line = {line(-70, 52, 70, 52)}; // 8 mm into the side of the block
    op.onLine = true; // the centre of the cutter goes there
    OperationResult r = calculate(block(disc, op))[0];
    ASSERT_EQ(r.error, "");
    EXPECT_GT(r.stickOut, 30); // and not the 4 mm of the edges
    EXPECT_LT(r.stickOut, 32.5);
}
// The shank is not the holder: a longer reach does not help against it.
TEST(StickOut, TheShankIsToldByItself) {
    Tool t = mill(6, 40, 30, 60, 0, 10);
    t.mill.shank = 10;
    const OperationResult shank = calculate(block(t, pocket(30, 20, 20, 5)))[0];
    ASSERT_EQ(shank.error, "");
    ASSERT_EQ(shank.problems.size(), 1u);
    EXPECT_TRUE(shank.problems[0].contains("shank"));
    t.edgeLength = 15; // now the holder hits too
    const OperationResult both = calculate(block(t, pocket(30, 20, 20, 5)))[0];
    ASSERT_EQ(both.problems.size(), 2u);
    EXPECT_TRUE(both.problems[0].contains("shank"));
    EXPECT_TRUE(both.problems[1].contains("The holder hits the workpiece."));
    EXPECT_EQ(both.problems[1].length, 6);
    EXPECT_GT(both.problems[1].move, both.problems[0].move);
}
// Rows that are far apart, on a large block: what is gone is gone, also between them.
TEST(StickOut, SeesThatTheLayerBeforeIsGone) {
    Tool t = mill(6, 30, 30, 60, 0, 8);
    Operation op = pocket(60, 50, 12, 3);
    op.mill.sideStep = 4.8;
    EXPECT_NEAR(calculate(block(t, op))[0].stickOut, 8, 0.1); // the edges, and not 13
}
TEST(StickOut, OfADrill) {
    Tool t;
    t.kind = ToolKind::Drill;
    t.diameter = 20;
    t.edgeLength = 80;
    t.holderWidth = 20; // a sleeve as wide as the drill does not go down in the hole
    t.holderLength = 50;
    Operation op;
    op.process = Process::Holes;
    op.depth = 30;
    op.rpm = 1000;
    op.mill.feed = 100;
    op.mill.holes = {{10, 0}};
    OperationResult r = calculate(block(t, op))[0];
    ASSERT_EQ(r.error, "");
    EXPECT_NEAR(r.stickOut, 31 + tipLength(t), 0.1);
    Operation centre;
    centre.process = Process::Drill;
    centre.depth = 30;
    centre.feed = 0.1;
    centre.css = false;
    r = calculate(bar(t, centre))[0];
    ASSERT_EQ(r.error, "");
    EXPECT_NEAR(r.stickOut, 31 + tipLength(t), 1e-6);
    // The holder never goes on the cone of a centre drill.
    Tool small;
    small.kind = ToolKind::Drill;
    setCentreDrill(small, 'A', 4);
    small.holderWidth = 30;
    small.holderLength = 50;
    centre.depth = 3;
    r = calculate(bar(small, centre))[0];
    ASSERT_EQ(r.error, "");
    EXPECT_NEAR(r.stickOut, small.centreProfile().back().z, 1e-9);
}
TEST(StickOut, OfADrillOnTheCentreLine) {
    Tool t;
    t.kind = ToolKind::Drill;
    t.diameter = 10;
    t.edgeLength = 80;
    t.holderWidth = 30;
    t.holderLength = 50;
    Operation op;
    op.process = Process::Drill;
    op.depth = 50;
    op.rpm = 1000;
    op.feed = 0.1;
    op.css = false;
    Job j = bar(t, op);
    const OperationResult r = calculate(j)[0];
    ASSERT_EQ(r.error, "");
    double deepest = 0;
    for (const Move& m : r.path.moves) deepest = std::min(deepest, m.to.z);
    EXPECT_NEAR(r.stickOut, 1 - deepest, 1e-6);
    // The holder goes into a wide bore, and not into a narrow one.
    j.work.stock = subtract(j.work.stock, rectangle({-20, 1, 0, 17}));
    EXPECT_NEAR(calculate(j)[0].stickOut, 1 - deepest - 20, 1e-6);
    j.work.stock = subtract(bar(t, op).work.stock, rectangle({-20, 1, 0, 15.5}));
    EXPECT_NEAR(calculate(j)[0].stickOut, 1 - deepest, 1e-6);
    j = bar(t, op);
    j.tools[0].edgeLength = 40;
    const OperationResult hit = calculate(j)[0];
    const Problem* p = holderProblem(hit);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->length, std::ceil(1 - deepest - 40));
}

// With G41 the program has the shape and not the centre of the cutter, and quick moves with the C axis have a feed.
TEST(Readout, FollowsWhatTheProgramHas) {
    Operation op;
    op.process = Process::MillContour;
    Toolpath path;
    MillMove on{MoveKind::Feed, {0, 15, -5}, {}, false, 300}, round{MoveKind::Arc, {15, 0, -5}, Point3{0, 0, -5}, false, 300}, off{MoveKind::Feed, {30, 0, -5}, {}, false, 300};
    on.edge = Point3{0, 10, 0};
    on.compensation = 1;
    round.edge = Point3{10, 0, 0};
    round.edgeCentre = Point3{0, 0, 0};
    path.stations = {{0, {{MoveKind::Rapid, {-20, 15, -5}, {}, false, 0}, on, round, off}, {}}};
    EXPECT_EQ(readout(op, path, 2, true).at.y, 10);
    EXPECT_EQ(readout(op, path, 2, true, true).at.y, 15);
    EXPECT_EQ(readout(op, path, 2, true).at.z, -5);
    const Readout half = readout(op, path, 2.5, true);
    EXPECT_NEAR(std::hypot(half.at.x, half.at.y), 10, 0.01);
    EXPECT_NEAR(half.at.x, half.at.y, 0.05);
    EXPECT_EQ(readout(op, path, 3, true).at.x, 10);
    EXPECT_EQ(readout(op, path, 4, true).at.x, 30);

    path.stations = {{0, {{MoveKind::Rapid, {20, 0, 2}, {}, false, 0}, {MoveKind::Rapid, {0, 20, 2}, Point3{0, 0, 2}, true, 0}, {MoveKind::Rapid, {0, 10, 2}, {}, false, 0}, {MoveKind::Feed, {0, 10, -2}, {}, false, 100}}, {}}};
    path.polar = true;
    EXPECT_EQ(readout(op, path, 1, true).kind, MoveKind::Rapid);
    EXPECT_EQ(readout(op, path, 2, true).kind, MoveKind::Arc);
    EXPECT_EQ(readout(op, path, 2, true).feed, 5000);
    EXPECT_NEAR(readout(op, path, 2, true).at.x, 20, 1e-9);
    EXPECT_NEAR(*readout(op, path, 2, true).c, 90, 1e-9);
    EXPECT_EQ(readout(op, path, 3, true).kind, MoveKind::Feed);
    EXPECT_EQ(readout(op, path, 4, true).feed, 100);
}

// ---- What the simulation shows ---------------------------------------------------------------
TEST(Readout, TheTimesAreThoseOfTheOperation) {
    Operation holes;
    holes.process = Process::Holes;
    holes.depth = 10;
    holes.rpm = 2000;
    holes.mill.feed = 200;
    holes.mill.dwell = 2;
    holes.mill.holes = {{10, 0}, {-10, 0}};
    for (const Operation& op : {pocket(30, 20, 30, 10), holes}) {
        const Job j = block(mill(10, 50), op);
        const OperationResult r = calculate(j)[0];
        ASSERT_EQ(r.error, "");
        const std::vector<double> t = moveTimes(op, r.path, j.machine.rapid);
        ASSERT_EQ(static_cast<double>(t.size()), millMoves(r.path));
        EXPECT_TRUE(std::ranges::is_sorted(t));
        EXPECT_NEAR(t.back(), r.cuttingTime, 1e-9);
    }
    Tool t;
    t.diameter = 10;
    t.kind = ToolKind::Drill;
    Operation op;
    op.process = Process::Drill;
    op.depth = 30;
    op.feed = 0.1;
    op.css = false;
    op.rpm = 1000;
    const Job j = bar(t, op);
    const OperationResult r = calculate(j)[0];
    const std::vector<double> times = moveTimes(op, r.path, j.machine.rapid);
    ASSERT_EQ(times.size(), r.path.moves.size());
    EXPECT_NEAR(times.back(), r.cuttingTime, 1e-9);
}
TEST(Readout, HasTheSignsOfTheProgram) {
    Operation op;
    op.css = true;
    op.cuttingSpeed = 200;
    op.maxRpm = 1500;
    Toolpath path;
    path.moves = {{MoveKind::Rapid, {2, 40}, {}, false, 0}, {MoveKind::Feed, {-10, 40}, {}, false, 0.25}, {MoveKind::Arc, {-15, 45}, Point{-10, 45}, true, 0.2}, {MoveKind::Feed, {-15, 5}, {}, false, 0.1}};
    Readout at = readout(op, path, 1.5, true);
    EXPECT_EQ(at.at.x, 80);
    EXPECT_EQ(at.at.z, -4);
    EXPECT_EQ(at.kind, MoveKind::Feed);
    EXPECT_EQ(at.feed, 0.25);
    EXPECT_NEAR(at.rpm, 200'000 / (80 * std::numbers::pi), 1e-9);
    EXPECT_FALSE(at.c);
    EXPECT_EQ(readout(op, path, 1, true).kind, MoveKind::Rapid); // it has just stopped there
    EXPECT_EQ(readout(op, path, 1, true).feed, 0);
    EXPECT_EQ(readout(op, path, 0, true).at.x, 80);
    EXPECT_TRUE(readout(op, path, 3, true).ccw);
    EXPECT_EQ(readout(op, path, 4, true).rpm, 1500); // the limit
    op.side = Side::Sub;
    at = readout(op, path, 3, true);
    EXPECT_EQ(at.at.z, 15);
    EXPECT_FALSE(at.ccw);

    op = {};
    op.process = Process::MillContour;
    op.rpm = 4000;
    op.mill.plane = MillPlane::Around;
    path = {};
    path.stations = {{30, {{MoveKind::Rapid, {5, 6, 60}, {}, false, 0}, {MoveKind::Feed, {5, 6, 40}, {}, false, 300}}, {}}, {120, {{MoveKind::Rapid, {7, 0, 60}, {}, false, 0}, {MoveKind::Feed, {9, 0, 60}, {}, false, 500}}, {}}};
    at = readout(op, path, 1.5, true);
    EXPECT_TRUE(at.milling);
    EXPECT_EQ(at.at.x, 5);
    EXPECT_EQ(at.at.y, 6);
    EXPECT_EQ(at.at.z, 50);
    EXPECT_NEAR(*at.c, 30, 1e-9);
    EXPECT_EQ(at.feed, 300);
    EXPECT_EQ(at.rpm, 4000);
    EXPECT_NEAR(*readout(op, path, 3.5, true).c, 120, 1e-9);
    EXPECT_EQ(readout(op, path, 3.5, true).feed, 500);
    EXPECT_EQ(readout(op, path, 4, true).feed, 500);
    EXPECT_FALSE(readout(op, path, 4, false).c); // no C axis
    op.side = Side::Sub;
    at = readout(op, path, 1.5, true);
    EXPECT_EQ(at.at.x, -5);
    EXPECT_EQ(at.at.y, -6);
    EXPECT_NEAR(*at.c, 330, 1e-9);
}
