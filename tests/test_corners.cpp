// The sharp corners of a shape, broken by the contour or the finish cut of roughing.
#include "core/region.hpp"
#include "core/simulate.hpp"
#include "core/turning.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <numbers>

using namespace nc;

namespace {
std::string wrong(const OperationResult& r) { std::string all = r.error; for (const Problem& p : r.problems) all += "\n" + p; for (const auto& w : r.path.warnings) all += "\n" + w; return all; }
bool told(const OperationResult& r, const char* text) { return std::ranges::any_of(r.path.notes, [&](const std::string& n) { return n.find(text) != std::string::npos; }); }
// Ø40 and Ø60 with a shoulder at Z-30, and a back end at Z-80.
Job shaft(double left = 1) {
    Job j;
    j.partLength = 80;
    j.work.part = unite(rectangle({-30, 0, 0, 20}), rectangle({-80, -30, 0, 30}));
    j.work.stock = unite(rectangle({-30 + left, 0, 0, 20 + left}), rectangle({-120, -30 + left, 0, 30 + left}));
    Tool t; t.number = 3; t.kind = ToolKind::Outside; t.noseRadius = 0.4; t.tipAngle = 55; t.leadAngle = 93;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.limits.zEnd = -70; o.feed = 0.1;
    j.operations = {o};
    return j;
}
// What is missing of the part after the operation.
Region missing(const Job& j, const OperationResult& r) { return subtract(intersect(j.work.part, rectangle({-69, 1, 0, 100})), r.stockAfter); }
} // namespace

TEST(Corners, GetAChamfer) {
    Job j = shaft();
    Operation& o = j.operations[0];
    auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_LT(area(missing(j, r[0])), 1e-3);
    EXPECT_TRUE(r[0].path.broken.empty());
    o.corners = Corners::Chamfer;
    o.cornerSize = 0.5;
    r = calculate(j);
    EXPECT_EQ(wrong(r[0]), ""); // they are not a cut into the finished part
    EXPECT_TRUE(r[0].path.notes.empty()) << r[0].path.notes[0];
    // The one at the front and the one on the shoulder, and not the corner at its foot.
    const Region gone = missing(j, r[0]);
    EXPECT_NEAR(area(gone), 2 * 0.125, 0.004);
    EXPECT_NEAR(bounds(gone)->zMax, 0, 1e-3);
    EXPECT_NEAR(bounds(gone)->zMin, -30.5, 0.03);
    EXPECT_NEAR(area(r[0].path.broken), 2 * 0.125, 1e-6);
    // They are straight lines of 45 degrees in the program.
    int slopes = 0;
    const auto& m = r[0].path.moves;
    for (std::size_t i = 1; i < m.size(); ++i) slopes += m[i].kind == MoveKind::Feed && m[i].to.x > m[i - 1].to.x + 0.1 && std::abs(m[i].to.x - m[i - 1].to.x + m[i].to.z - m[i - 1].to.z) < 1e-4;
    EXPECT_EQ(slopes, 2);
    o.cornerSize = 0;
    EXPECT_NE(calculate(j)[0].error, "");
}
TEST(Corners, GetARadius) {
    Job j = shaft();
    Operation& o = j.operations[0];
    o.corners = Corners::Round;
    o.cornerSize = 1;
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_NEAR(area(missing(j, r[0])), 2 * (1 - std::numbers::pi / 4), 0.005);
    EXPECT_NEAR(area(r[0].path.broken), 2 * (1 - std::numbers::pi / 4), 0.005);
    // One arc for each, with the radius and the nose together.
    int arcs = 0;
    Point from{};
    for (const Move& m : r[0].path.moves) { if (m.kind == MoveKind::Arc && std::abs(distance(from, *m.center) - 1.4) < 1e-3) ++arcs; from = m.to; }
    EXPECT_EQ(arcs, 2);
}
TEST(Corners, OnlyWhereTheOperationComes) {
    Job j = shaft();
    Operation& o = j.operations[0];
    o.corners = Corners::Chamfer;
    o.cornerSize = 0.5;
    o.limits.zStart = -5; // behind the front corner
    auto r = calculate(j);
    EXPECT_EQ(r[0].error, "");
    EXPECT_NEAR(area(r[0].path.broken), 0.125, 1e-6);
    EXPECT_LT(bounds(r[0].path.broken)->zMax, -29);
    o.limits.zEnd = -20;
    r = calculate(j);
    EXPECT_TRUE(r[0].path.broken.empty());
    EXPECT_TRUE(told(r[0], "no sharp corner"));
    // A collar that is too narrow, and one where there is room.
    o.limits = {}; o.limits.zEnd = -70;
    for (const double wide : {0.4, 0.8}) {
        j.work.part = unite(rectangle({-80, 0, 0, 20}), unite(rectangle({-30 - wide, -30, 0, 21}), rectangle({-80, -30 - wide, 0, 22})));
        j.work.stock = inflate(j.work.part, 0.5);
        r = calculate(j);
        EXPECT_EQ(told(r[0], "no room"), wide < 0.5);
        EXPECT_NEAR(area(r[0].path.broken), (wide < 0.5 ? 2 : 3) * 0.125, 1e-6) << wide;
    }
}
TEST(Corners, InsideFromTheFront) {
    Job j;
    j.partLength = 60;
    j.work.part = subtract(rectangle({-60, 0, 10, 30}), rectangle({-25, 0, 10, 15}));
    j.work.stock = subtract(rectangle({-60, 0, 9, 30}), rectangle({-24.5, 0, 9, 14.5}));
    Tool t; t.number = 5; t.kind = ToolKind::Inside; t.noseRadius = 0.4; t.tipAngle = 55; t.leadAngle = 93;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.approach = Approach::Inside; o.limits.zEnd = -50; o.corners = Corners::Chamfer; o.cornerSize = 0.5;
    j.operations = {o};
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_NEAR(area(subtract(j.work.part, r[0].stockAfter)), 2 * 0.125, 0.004); // the mouth, and the step down to Ø20
    EXPECT_NEAR(area(r[0].path.broken), 2 * 0.125, 1e-6);
}
TEST(Corners, ByTheFinishCutOfRoughing) {
    Job j = shaft(5);
    Operation& o = j.operations[0];
    o.process = Process::Rough; o.depthOfCut = 2; o.feed = 0.25;
    o.corners = Corners::Chamfer; o.cornerSize = 1;
    auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_NEAR(area(missing(j, r[0])), 2 * 0.5, 0.01);
    // Without the finish cut the corners are left for the one that makes it.
    o.finishPass = false;
    r = calculate(j);
    EXPECT_LT(area(missing(j, r[0])), 1e-3);
    EXPECT_TRUE(r[0].path.broken.empty());
}
TEST(Corners, InEveryCutAndWithTheStopToMeasure) {
    Job j = shaft();
    Operation a = j.operations[0];
    a.corners = Corners::Round; a.cornerSize = 1; a.cuts = 2; a.cutStep = 0.3; a.part = 1; a.tile = 1;
    Operation b = a;
    b.part = 2; b.tile = 2;
    j.operations = {a, b};
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]) + wrong(r[1]), "");
    EXPECT_NEAR(area(missing(j, r[1])), 2 * (1 - std::numbers::pi / 4), 0.005);
    // The last cut takes the same everywhere, also on the corners.
    const Region took = subtract(r[0].stockAfter, r[1].stockAfter);
    for (const Box& at : {Box{-33, -29, 27, 31}, Box{-3, 1, 17, 21}}) {
        EXPECT_LT(area(inflate(intersect(took, rectangle(at)), -0.153)), 1e-3);
        EXPECT_GT(area(intersect(took, rectangle(at))), 0.9);
    }
}
TEST(Corners, AChamferThatIsDrawnStaysAsItIs) {
    for (const Point c : {Point{0.5, 0.5}, Point{0.5, 0.289}, Point{0.289, 0.5}}) {
        Job j = shaft();
        j.work.part = subtract(j.work.part, {{{1, 20 - c.x * (1 + 1 / c.z)}, {-c.z, 20}, {1, 20}}});
        Operation& o = j.operations[0];
        for (const double size : {0.1, 0.3, 0.5}) {
            o.corners = Corners::Chamfer; o.cornerSize = size;
            const auto r = calculate(j);
            EXPECT_EQ(wrong(r[0]), "");
            EXPECT_TRUE(r[0].path.notes.empty()) << r[0].path.notes[0];
            EXPECT_NEAR(area(r[0].path.broken), size * size / 2, 1e-6) << size; // only the shoulder
        }
    }
}
TEST(Corners, StaySharpAtAnArc) {
    for (const double radius : {8.0, 20.0, 50.0}) {
        Job j = shaft();
        // A crowned end: from a sharp corner at the front it goes out to the cylinder at Ø40.
        const double deep = 3, in = radius - std::sqrt(radius * radius - deep * deep);
        const Segment crown{{0, 20 - in}, {-deep, 20}, Point{-deep, 20 - radius}, true};
        Polyline way{{0, 0}, {0, 20 - in}};
        appendPoints(crown, 0.001, way);
        for (const Point p : {Point{-30, 20}, Point{-30, 30}, Point{-80, 30}, Point{-80, 0}}) way.push_back(p);
        j.work.part = {way};
        j.work.arcs = {crown};
        Operation& o = j.operations[0];
        for (const double size : {0.2, 0.3, 1.0}) {
            o.corners = Corners::Chamfer; o.cornerSize = size;
            const auto r = calculate(j);
            EXPECT_EQ(wrong(r[0]), "");
            EXPECT_TRUE(r[0].path.notes.empty()) << radius << ": " << r[0].path.notes[0];
            EXPECT_NEAR(area(r[0].path.broken), size * size / 2, 1e-6) << radius;
        }
    }
}
TEST(Corners, NotWhereTheShapeIsMadeLonger) {
    // The start marker is 2 mm in front of the face, and the shape goes on to there.
    Job j = shaft();
    j.work.part = unite(j.work.part, rectangle({0, 2, 0, 20}));
    Operation& o = j.operations[0];
    o.markerA = {0, 20}; o.markerB = {-70, 30}; o.beyondA = 2;
    o.corners = Corners::Chamfer; o.cornerSize = 0.5;
    auto r = calculate(j);
    EXPECT_NEAR(area(r[0].path.broken), 0.125, 1e-6);
    EXPECT_LT(bounds(r[0].path.broken)->zMax, -29);
    // Past a shoulder that the line ends with, and a real corner that is just as far from the marker the other way.
    j = shaft();
    Operation& p = j.operations[0];
    p.corners = Corners::Chamfer; p.cornerSize = 0.5;
    p.markerA = {0, 20}; p.markerB = {-30, 28}; p.beyondB = 2;
    r = calculate(j);
    EXPECT_NEAR(area(r[0].path.broken), 0.125, 1e-6);
    EXPECT_GT(bounds(r[0].path.broken)->zMin, -1);
    p.markerB = {-34, 30}; p.beyondB = 4; p.limits.zEnd = -38;
    r = calculate(j);
    EXPECT_NEAR(area(r[0].path.broken), 0.25, 1e-6);
}
TEST(Corners, OnANarrowFlangeWithACutPastTheEnd) {
    Job j;
    j.partLength = 80;
    j.work.part = unite(rectangle({-30, 0, 0, 20}), rectangle({-34, -30, 0, 30}));
    j.work.stock = unite(rectangle({-29, 0, 0, 21}), rectangle({-80, -29, 0, 31}));
    Tool t; t.number = 3; t.kind = ToolKind::Outside; t.noseRadius = 0.4; t.tipAngle = 55; t.leadAngle = 93;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.feed = 0.1; o.limits.zEnd = -39;
    o.markerA = {0, 20}; o.markerB = {-34, 30}; o.beyondB = 5;
    o.shape = unite(rectangle({-30, 0, 0, 20}), rectangle({-39, -30, 0, 30}));
    o.corners = Corners::Chamfer; o.cornerSize = 1;
    j.operations = {o};
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_NEAR(area(r[0].path.broken), 2 * 0.5, 1e-6);
}
TEST(Corners, NeedRoomWhereTheCutStarts) {
    Job j = shaft();
    Operation& o = j.operations[0];
    o.corners = Corners::Chamfer; o.cornerSize = 0.5;
    o.limits.zStart = -30;
    o.markerA = {-30, 26}; o.markerB = {-70, 30};
    auto r = calculate(j);
    EXPECT_TRUE(r[0].path.broken.empty());
    EXPECT_TRUE(told(r[0], "too close"));
    EXPECT_EQ(r[0].path.notes.size(), 1u);
    o.markerA = {-30, 30}; // on the corner itself it is meant to stay sharp
    r = calculate(j);
    EXPECT_FALSE(told(r[0], "too close"));
    o.limits.zStart = -29.5;
    r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_NEAR(area(r[0].path.broken), 0.125, 1e-6);
}
TEST(Corners, InAGrooveThatTheInsertOnlyReachesPartOf) {
    Job j = shaft();
    j.tools[0].tipAngle = 80; j.tools[0].leadAngle = 95; j.tools[0].noseRadius = 0.8;
    j.work.part = subtract(rectangle({-80, 0, 0, 30}), rectangle({-13, -10, 25, 40}));
    j.work.stock = inflate(j.work.part, 0.3);
    Operation& o = j.operations[0];
    o.corners = Corners::Chamfer; o.cornerSize = 0.3;
    auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), ""); // it was asked for
    EXPECT_NEAR(area(r[0].path.broken), 2 * 0.045, 1e-6);
    EXPECT_TRUE(told(r[0], "not come to all"));
    EXPECT_FALSE(told(r[0], "no sharp corner"));
    // Where there is room for all of it nothing is said.
    j.work.part = subtract(rectangle({-80, 0, 0, 30}), rectangle({-60, -10, 27, 40}));
    j.work.stock = inflate(j.work.part, 0.3);
    r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_FALSE(told(r[0], "not come to all"));
}
TEST(Corners, NotInTheGroovesOfARoughing) {
    Job j = shaft();
    j.work.part = subtract(rectangle({-80, 0, 0, 30}), rectangle({-40, -20, 25, 40}));
    j.work.stock = rectangle({-120, 0, 0, 34});
    Operation& o = j.operations[0];
    o.process = Process::Rough; o.undercuts = true; o.corners = Corners::Chamfer;
    for (const double depth : {1.0, 2.0}) for (const double size : {0.3, 1.0}) {
        o.depthOfCut = depth; o.cornerSize = size;
        const auto r = calculate(j);
        EXPECT_EQ(wrong(r[0]), "") << depth << ' ' << size;
        EXPECT_NEAR(area(r[0].path.broken), size * size / 2, 1e-6);
        EXPECT_GT(bounds(r[0].path.broken)->zMin, -2);
        EXPECT_TRUE(told(r[0], "in roughing"));
    }
}
TEST(Corners, OnAFaceAndOnTheSecondSpindle) {
    // The edge of a boss on the face, and not the one at the outside, where the cut starts.
    Job j = shaft();
    j.work.part = unite(rectangle({-80, -5, 0, 20}), rectangle({-5, 0, 0, 10}));
    j.work.stock = unite(rectangle({-120, -4, 0, 21}), rectangle({-4, 1, 0, 11}));
    Operation& o = j.operations[0];
    o.approach = Approach::Face; o.limits = {}; o.corners = Corners::Chamfer; o.cornerSize = 0.5;
    auto r = calculate(j);
    EXPECT_TRUE(r[0].path.broken.empty()); // only the front, without an end Z
    o.limits.zEnd = -5;
    r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    ASSERT_NEAR(area(r[0].path.broken), 0.125, 1e-6);
    const Box at = *bounds(r[0].path.broken);
    EXPECT_NEAR(at.zMax, 0, 1e-6); EXPECT_NEAR(at.xMax, 10, 1e-6); EXPECT_NEAR(at.zMin, -0.5, 1e-6);
    EXPECT_LT(area(intersect(r[0].stockAfter, r[0].path.broken)), 1e-3);
    // The second spindle sees its part in the same way.
    const Job first = shaft();
    Job k = first;
    k.operations[0].side = Side::Sub;
    k.second = k.work; k.secondLength = k.partLength;
    for (Job* x : {&k}) { x->operations[0].corners = Corners::Round; x->operations[0].cornerSize = 0.5; }
    r = calculate(k);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_NEAR(area(r[0].path.broken), 2 * 0.25 * (1 - std::numbers::pi / 4), 1e-3);
}
TEST(Corners, OnlyWithATurningInsertBesideTheShape) {
    Job j = shaft();
    Operation& o = j.operations[0];
    o.corners = Corners::Chamfer; o.cornerSize = 0.5; o.onLine = true;
    o.line = {{{0, 20}, {-30, 20}, {}, false}};
    auto r = calculate(j);
    EXPECT_TRUE(r[0].path.broken.empty());
    EXPECT_TRUE(told(r[0], "beside the shape"));
    o.onLine = false;
    Tool& t = j.tools[0];
    t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2;
    r = calculate(j);
    EXPECT_TRUE(r[0].path.broken.empty());
    EXPECT_FALSE(told(r[0], "corner"));
}
