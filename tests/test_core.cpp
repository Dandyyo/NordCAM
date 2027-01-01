#include "core/post.hpp"
#include "core/turning.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <regex>
#include <sstream>

using namespace nc;

namespace {
std::string read(const std::string& name) {
    std::ifstream in(std::string(SOURCE_DIR) + "/" + name, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
std::string stripCr(std::string s) { std::erase(s, '\r'); return s; }
Segment line(double z0, double d0, double z1, double d1) { return {{z0, d0 / 2}, {z1, d1 / 2}, {}, false}; }

// Stepped shaft with a chamfer, a fillet and a groove. Diameters.
std::vector<Profile> shaft() {
    return {{line(0, 0, 0, 36), line(0, 36, -2, 40), line(-2, 40, -28, 40),
             Segment{{-28, 20}, {-30, 22}, Point{-28, 22}, false},
             line(-30, 44, -30, 56), Segment{{-30, 28}, {-32, 30}, Point{-32, 28}, true},
             line(-32, 60, -45, 60), line(-45, 60, -45, 50), line(-45, 50, -52, 50), line(-52, 50, -52, 60),
             line(-52, 60, -70, 60), line(-70, 60, -70, 0), line(-70, 0, 0, 0)}};
}
std::vector<Profile> bush() {
    return {{line(0, 44, 0, 80), line(0, 80, -40, 80), line(-40, 80, -40, 30), line(-40, 30, -20, 30), line(-20, 30, -20, 40),
             line(-20, 40, -2, 40), line(-2, 40, 0, 44)}};
}
Job shaftJob() {
    Job j;
    j.partLength = 70;
    j.work = makeWorkpiece(shaft(), cylinderStock(70, 65, 0, 2, 20));
    Tool rough; rough.number = 1; rough.noseRadius = 0.8;
    Tool finish; finish.number = 7; finish.noseRadius = 0.4; finish.tipAngle = 35; finish.leadAngle = 93; finish.name = "VNMG 160404";
    Tool groove; groove.number = 12; groove.kind = ToolKind::Groove; groove.width = 3; groove.noseRadius = 0.2; groove.edgeLength = 15; groove.name = "GROOVE 3MM";
    j.tools = {rough, finish, groove};
    Operation face; face.approach = Approach::Face; face.toolId = 0; face.limits.zEnd = 0;
    Operation od; od.toolId = 0; od.finishStock = 0.3; od.limits.zEnd = -70;
    Operation fin; fin.process = Process::Contour; fin.toolId = 1; fin.feed = 0.12; fin.limits.zEnd = -70;
    Operation gr; gr.process = Process::Groove; gr.toolId = 2; gr.feed = 0.1; gr.limits.zStart = -44.0; gr.limits.zEnd = -53.0;
    j.operations = {face, od, gr, fin};
    j.machine = integrexMachine();
    for (Operation& o : j.operations) o.coolants = {{"high", "10 bar"}};
    return j;
}
void expectClean(const std::vector<OperationResult>& r) {
    for (std::size_t i = 0; i < r.size(); ++i) {
        EXPECT_EQ(r[i].error, "") << "operation " << i;
        for (const auto& p : r[i].problems) ADD_FAILURE() << "operation " << i << ": " << p;
    }
}
double excess(const Region& stock, const Region& part, double zMin) { // material left outside the part
    return area(subtract(intersect(stock, rectangle({zMin, 100, 0, 500})), part));
}
} // namespace

TEST(Region, SweepMatchesRoundedOffset) {
    const Region square = rectangle({0, 10, 0, 10});
    EXPECT_NEAR(area(sweep(square, circle(2))), 100 + 4 * 10 * 2 + std::numbers::pi * 4, 0.01);
}
TEST(Region, OffsetWithAHoleAtTheVeryEdge) { // the hole reaches as far as the outline, and used to turn the offset round
    const Region r{{{10, 20}, {10.2, 19.7}, {9.8, 19.7}}, {{0, 10}, {10, 0}, {20, 10}, {10, 20}}};
    ASSERT_LT(area({r[0]}), 0);
    EXPECT_NEAR(area(grown(r, -0.1)), 194.3, 0.3);
    EXPECT_NEAR(area(grown(r, 0.1)), 205.7, 0.3);
    EXPECT_GT(area(inflate(r, 0.1)), 205);
    EXPECT_NEAR(area(grown({{{0, 10}, {10, 20}, {20, 10}, {10, 0}}}, -0.1)), area(grown({{{0, 10}, {10, 0}, {20, 10}, {10, 20}}}, -0.1)) * -1, 0.01); // drawn the other way
}
TEST(Region, Scan) {
    const Region r = subtract(rectangle({0, 10, 0, 10}), rectangle({4, 6, -1, 11}));
    const auto s = scan(r, 5);
    ASSERT_EQ(s.size(), 2u);
    EXPECT_NEAR(s[0].second, 4, 1e-6);
    EXPECT_NEAR(s[1].first, 6, 1e-6);
}
TEST(Simulation, RevolvedVolume) {
    EXPECT_NEAR(revolvedVolume(cylinderStock(100, 50, 20, 0, 0)), std::numbers::pi * (625 - 100) * 100, 1e-3);
}

TEST(Turning, ShaftIsFinishedWithoutCollision) {
    const Job j = shaftJob();
    const auto r = calculate(j);
    expectClean(r);
    // Everything in front of z = -70 is within a hair of the finished part.
    EXPECT_LT(excess(r.back().stockAfter, j.work.part, -70), 0.25);
}
TEST(Turning, FinishUsesExactArcs) {
    const auto r = calculate(shaftJob());
    std::vector<double> radii;
    for (const Move& m : r[3].path.moves) if (m.kind == MoveKind::Arc) radii.push_back(distance(m.to, *m.center));
    // Convex R2 becomes 2.4 and concave R2 becomes 1.6 for a 0.4 nose.
    EXPECT_TRUE(std::ranges::any_of(radii, [](double x) { return std::abs(x - 2.4) < 0.003; }));
    EXPECT_TRUE(std::ranges::any_of(radii, [](double x) { return std::abs(x - 1.6) < 0.003; }));
}
TEST(Turning, BoringAfterDrilling) {
    Job j;
    j.partLength = 40;
    j.work = makeWorkpiece(bush(), cylinderStock(40, 85, 0, 1, 10));
    Tool drill; drill.number = 66; drill.kind = ToolKind::Drill; drill.diameter = 25;
    Tool bar; bar.number = 17; bar.kind = ToolKind::Inside; bar.tipAngle = 55; bar.leadAngle = 93; bar.noseRadius = 0.4;
    j.tools = {drill, bar};
    Operation d; d.process = Process::Drill; d.toolId = 0; d.depth = 45; d.css = false;
    Operation b; b.approach = Approach::Inside; b.toolId = 1; b.finishStock = 0.2; b.depthOfCut = 1.5; b.limits.zEnd = -40.5;
    Operation f; f.process = Process::Contour; f.approach = Approach::Inside; f.toolId = 1; f.limits.zEnd = -40.5;
    j.operations = {d, b, f};
    const auto r = calculate(j);
    expectClean(r);
    const Region bore = rectangle({-39.9, -0.1, 0, 25});
    EXPECT_LT(area(subtract(intersect(r.back().stockAfter, bore), j.work.part)), 0.25);
}
// The stock stands at the centre of a blind hole, and there is a little left on the bottom by the point of the drill.
TEST(Turning, BoringABlindHole) {
    Job j;
    j.partLength = 60;
    j.work.part = subtract(rectangle({-60, 0, 0, 40}), rectangle({-30, 1, -1, 25}));
    Tool drill; drill.number = 66; drill.kind = ToolKind::Drill; drill.diameter = 40;
    Tool bar; bar.number = 17; bar.kind = ToolKind::Inside; bar.tipAngle = 55; bar.leadAngle = 93; bar.noseRadius = 0.4;
    bar.inscribed = 6.35;
    bar.fitHolder(); // it has room in the hole of the drill, but not where the point ends
    ASSERT_NEAR(bar.smallestHole(), 19, 1e-9);
    j.tools = {drill, bar};
    Operation d; d.process = Process::Drill; d.depth = 22; d.css = false; // its point is then 29.3 down
    Operation b; b.approach = Approach::Inside; b.toolId = 1; b.finishStock = 0.2; b.depthOfCut = 1.5; b.limits.zEnd = -30; b.endByMarker = true; b.markerA = {0, 25}; b.markerB = {-30, 0};
    Operation f = b; f.process = Process::Contour; f.finishStock = 0;
    const Region hole = rectangle({-29.95, -0.1, 0.5, 24.95}), open = rectangle({0, 50, 0, 100});
    for (const double flat : {0.0, 30.0}) { // after a drill, and a hole with a flat bottom
        j.work.stock = flat > 0 ? subtract(rectangle({-60, 0, 0, 42}), rectangle({-flat, 1, -1, 20})) : rectangle({-60, 0, 0, 42});
        j.operations = flat > 0 ? std::vector{b, f} : std::vector{d, b, f};
        const auto r = calculate(j);
        // While the cone of the drill is cut at the centre, the back of the bar is in the cone on the other side. That is said, and nothing else.
        for (const auto& k : r) { EXPECT_EQ(k.error, "") << flat; for (const auto& p : k.problems) EXPECT_TRUE(flat == 0 && &k == &r[1] && p == "The tool holder hits the workpiece.") << flat << " " << p; }
        if (flat == 0) EXPECT_EQ(r[1].problems.size(), 1u);
        EXPECT_LT(area(intersect(r.back().stockAfter, hole)), 0.3) << flat;
        EXPECT_LT(area(subtract(j.work.part, unite(r.back().stockAfter, open))), 0.05) << flat;
        for (const Move& m : r.back().path.moves) { EXPECT_GT(m.to.z, -30.001) << flat; EXPECT_GT(m.to.x, -0.65) << flat; } // no dimple in the bottom, and hardly past the centre
    }
    d.depth = 15; // the hole is not deep enough for the bar
    j.operations = {d, b};
    j.work.stock = rectangle({-60, 0, 0, 42});
    EXPECT_NE(calculate(j)[1].error, "");
}
TEST(Turning, BoringSolidStockIsRefused) {
    Job j;
    j.work = makeWorkpiece(bush(), cylinderStock(40, 85, 0, 1, 10));
    Tool bar; bar.kind = ToolKind::Inside; bar.tipAngle = 55; bar.leadAngle = 93;
    j.tools = {bar};
    Operation b; b.approach = Approach::Inside;
    j.operations = {b};
    EXPECT_NE(calculate(j)[0].error, "");
}
TEST(Turning, SubSpindleMachinesTheBack) {
    Job j = shaftJob();
    Operation back; back.approach = Approach::Face; back.side = Side::Sub; back.toolId = 0; back.limits.zEnd = 0;
    j.operations.push_back(back);
    const auto r = calculate(j);
    expectClean(r);
    EXPECT_NEAR(bounds(r.back().stockAfter)->zMax, 0, 0.002);
}
TEST(Turning, UndercutsAreRoughedInPockets) {
    Job j = shaftJob();
    Tool v; v.number = 9; v.tipAngle = 35; v.leadAngle = 107.5; v.noseRadius = 0.4;
    std::vector<Profile> p{{line(0, 0, 0, 50), line(0, 50, -20, 50), line(-20, 50, -35, 40), line(-35, 40, -50, 50), line(-50, 50, -70, 50),
                            line(-70, 50, -70, 0), line(-70, 0, 0, 0)}};
    j.work = makeWorkpiece(p, cylinderStock(70, 52, 0, 0, 20));
    j.tools = {v};
    Operation o; o.toolId = 0; o.undercuts = true; o.depthOfCut = 1; o.limits.zEnd = -70; o.limits.xMin = 20;
    j.operations = {o};
    const auto r = calculate(j);
    expectClean(r);
    EXPECT_LT(bounds(intersect(r[0].stockAfter, rectangle({-36, -34, 0, 100})))->xMax, 21.2);
}
namespace {
// How far up its front edge the insert cuts at any time while it feeds.
double engagement(const Operation& op, const Tool& tool, const OperationResult& r) {
    double most = 0;
    const Region insert{tool.shape()};
    for (std::size_t k = 1; k < r.path.moves.size(); ++k) {
        if (r.path.moves[k].kind == MoveKind::Rapid) continue;
        const Region stock = simulate(op, tool, r.path, {}, r.before.stock, {}, 0, static_cast<double>(k)).stock;
        for (const double part : {0.25, 0.5, 0.75, 1.0}) {
            const Point at = positionAt(r.path, static_cast<double>(k) + part) - tool.tipOffset();
            Region here = insert;
            for (auto& path : here) for (Point& p : path) p = p + at;
            // A little inside the insert, so that an edge that only touches does not count.
            for (const auto& piece : intersect(inflate(here, -0.02), stock)) {
                const Box b = *bounds({piece});
                most = std::max(most, op.approach == Approach::Face ? b.zMax - b.zMin : b.xMax - b.xMin);
            }
        }
    }
    return most;
}
} // namespace
// An edge that leans forward must not cut with its whole length at the foot of a shoulder.
TEST(Turning, LeaningEdgeDoesNotDigIn) {
    const auto arc = [](Point a, Point b, Point c, bool ccw) { return Segment{a, b, c, ccw}; };
    for (const Approach way : {Approach::Outside, Approach::Inside, Approach::Face})
        for (const double lead : {45.0, 60.0, 75.0, 95.0}) {
            SCOPED_TRACE(testing::Message() << "approach " << static_cast<int>(way) << " lead " << lead);
            Job j;
            Tool t;
            t.insert = "C"; t.edgeLength = 12.9; t.leadAngle = lead; t.noseRadius = 0.8;
            Operation o;
            o.approach = way; o.depthOfCut = 2; o.finishStock = 0.2;
            if (way == Approach::Outside) { // a shoulder of 20 mm behind a diameter of 50
                j.work = makeWorkpiece({{line(0, 0, 0, 40), arc({0, 20}, {-5, 25}, {-5, 20}, true), line(-5, 50, -25, 50), line(-25, 50, -25, 90), line(-25, 90, -60, 90), line(-60, 90, -60, 0), line(-60, 0, 0, 0)}}, cylinderStock(60, 92, 0, 0, 20));
                o.limits.zEnd = -25; o.endByMarker = true;
            } else if (way == Approach::Inside) {
                t.kind = ToolKind::Inside;
                j.work = makeWorkpiece({{line(0, 100, 0, 140), line(0, 140, -60, 140), line(-60, 140, -60, 60), line(-60, 60, -25, 60), line(-25, 60, -25, 100), line(-25, 100, 0, 100)}}, cylinderStock(60, 142, 58, 0, 20));
                o.limits.zEnd = -25; o.endByMarker = true;
            } else { // a boss of 20 mm in the middle of the face
                t.leadAngle = 180 - lead - t.tipAngle + 90; // the front edge is this one here
                if (t.leadAngle + t.tipAngle > 215) continue;
                j.work = makeWorkpiece({{line(0, 0, 0, 40), line(0, 40, -20, 40), line(-20, 40, -20, 100), line(-20, 100, -60, 100), line(-60, 100, -60, 0), line(-60, 0, 0, 0)}}, cylinderStock(60, 100, 0, 1, 20));
                o.limits.zEnd = -20; o.limits.xMin = 20; o.endByMarker = true;
            }
            o.markerB = way == Approach::Outside ? Point{-25, 45} : way == Approach::Inside ? Point{-25, 30} : Point{0, 20};
            j.tools = {t};
            Operation f = o;
            f.process = Process::Contour; f.finishStock = 0;
            j.operations = {o, f};
            const auto r = calculate(j);
            expectClean(r);
            for (const std::size_t k : {0u, 1u}) EXPECT_LT(engagement(j.operations[k], t, r[k]), 3.0) << "operation " << k;
            // The tool still reaches the diameter and most of the length.
            if (way == Approach::Outside && lead > 50) { EXPECT_LT(bounds(intersect(r[1].stockAfter, rectangle({-10, -6, 0, 100})))->xMax, 25.01); }
        }
}
TEST(Turning, LeaningEdgeInAnOpenEnd) {
    Workpiece w;
    w.part = rectangle({-60, 0, 0, 25});
    w.stock = cylinderStock(60, 70, 0, 0, 20);
    Tool t;
    Operation o; o.limits.zEnd = -30;
    for (const double lead : {75.0, 95.0}) {
        t.leadAngle = lead;
        const auto r = makeToolpath(o, t, w);
        ASSERT_TRUE(r) << r.error();
        EXPECT_EQ(r->notes.size(), lead < 90 ? 1u : 0u); // the tip still goes to the end Z, but it is said what happens there
        double z = 1e9;
        for (const Move& m : r->moves) z = std::min(z, m.to.z);
        EXPECT_NEAR(z, -30, 1e-3);
    }
}
// The other way along the shape: the same surface, nothing cut into the part, and the opposite order.
TEST(Turning, TheOtherWay) {
    Job j;
    Tool t; t.insert = "V"; t.tipAngle = 35; t.leadAngle = 107.5; t.noseRadius = 0.4; t.edgeLength = 16;
    t.fitHolder();
    j.tools = {t};
    const Profile outline{{{0, 0}, {0, 18}, {}, false}, {{0, 18}, {-2, 20}, {}, false}, {{-2, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-34, 24}, Point{-30, 24}, false}, {{-34, 24}, {-60, 24}, {}, false}, {{-60, 24}, {-60, 0}, {}, false}, {{-60, 0}, {0, 0}, {}, false}};
    j.work = makeWorkpiece({outline}, cylinderStock(60, 60, 0, 0, 40));
    Operation rough; rough.finishStock = 0.4; rough.limits.zEnd = -55;
    Operation fine = rough; fine.process = Process::Contour; fine.finishStock = 0;
    for (const bool back : {false, true}) {
        rough.reverse = fine.reverse = back;
        j.operations = {rough, fine};
        const auto r = calculate(j);
        for (const auto& o : r) EXPECT_EQ(o.error, "");
        // Nothing of the part is cut, and next to nothing is left on it.
        EXPECT_LT(area(subtract(j.work.part, r[1].stockAfter)), 0.05);
        EXPECT_LT(area(intersect(subtract(r[1].stockAfter, j.work.part), rectangle({-54, 1, 0, 40}))), 0.3);
        double first = 0, last = 0;
        bool any = false;
        for (const Move& m : r[1].path.moves) if (m.kind != MoveKind::Rapid) { if (!any) first = m.to.z; any = true; last = m.to.z; }
        EXPECT_EQ(first < last, back);
        for (const auto& o : r) for (const auto& w : o.path.warnings) ADD_FAILURE() << back << w;
    }
}
TEST(Tool, MeasuredToTheCrossing) {
    Tool t;
    Tool crossed = t;
    crossed.crossing = true;
    EXPECT_NEAR(distance(t.tipOffset(), crossed.tipOffset()), 0, 1e-9); // 95 degrees: the nose is outermost both ways
    for (const ToolKind kind : {ToolKind::Outside, ToolKind::Inside}) {
        t.kind = kind; t.insert = "S"; t.tipAngle = 90; t.leadAngle = 45; t.edgeLength = 12.7;
        t.fitHolder();
        crossed = t;
        crossed.crossing = true;
        const Box b = *bounds({t.shape()});
        EXPECT_NEAR(crossed.tipOffset().z, b.zMin, 1e-9);
        EXPECT_LT(crossed.tipOffset().z, t.tipOffset().z - 5); // the next corner is in front of the nose
        EXPECT_NEAR(crossed.tipOffset().x, t.tipOffset().x, 1e-9);
        EXPECT_EQ(crossed.holderShape(), t.holderShape());
        // The tool goes the same way; only the programmed point is another.
        const bool in = kind == ToolKind::Inside;
        Workpiece w;
        w.part = in ? rectangle({-60, 0, 30, 50}) : rectangle({-60, 0, 0, 25});
        w.stock = cylinderStock(60, in ? 100 : 60, in ? 50 : 0, 0, 0);
        Operation o;
        o.approach = in ? Approach::Inside : Approach::Outside;
        const auto one = makeToolpath(o, t, w), two = makeToolpath(o, crossed, w);
        ASSERT_TRUE(one && two);
        ASSERT_EQ(one->moves.size(), two->moves.size());
        const Point by = crossed.tipOffset() - t.tipOffset();
        for (std::size_t i = 0; i < one->moves.size(); ++i) EXPECT_NEAR(distance(one->moves[i].to + by, two->moves[i].to), 0, 1e-6) << i;
    }
}
TEST(Turning, PathsAreDrawnOnTheShape) {
    // An arc, a slope, a shoulder and a face: the programmed point goes inside all but the straight ones.
    const Profile outside{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-5, 25}, Point{-5, 20}, true}, {{-5, 25}, {-20, 28}, {}, false}, {{-20, 28}, {-20, 40}, {}, false},
                          {{-20, 40}, {-60, 40}, {}, false}, {{-60, 40}, {-60, 0}, {}, false}, {{-60, 0}, {0, 0}, {}, false}};
    const Profile hole{{{0, 30}, {-5, 25}, Point{-5, 30}, false}, {{-5, 25}, {-60, 25}, {}, false}, {{-60, 25}, {-60, 50}, {}, false}, {{-60, 50}, {0, 50}, {}, false}, {{0, 50}, {0, 30}, {}, false}};
    for (const Approach a : {Approach::Outside, Approach::Inside, Approach::Face}) for (const bool crossing : {false, true}) for (const bool reverse : {false, true}) for (const Process process : {Process::Rough, Process::Contour}) {
        const bool in = a == Approach::Inside;
        Tool t;
        if (in) t.kind = ToolKind::Inside;
        t.noseRadius = 1.2;
        t.crossing = crossing;
        if (crossing) { t.insert = "C"; t.tipAngle = 100; t.leadAngle = a == Approach::Face ? 95 : 75; }
        t.fitHolder();
        Workpiece w = makeWorkpiece({in ? hole : outside}, cylinderStock(60, 100, in ? 40 : 0, 3, 0));
        if (process == Process::Contour) w.stock = intersect(inflate(w.part, 0.5), rectangle({-60, 1, 0, 60}));
        Operation o;
        o.process = process; o.approach = a; o.reverse = reverse; o.finishStock = 0;
        if (a == Approach::Face) { o.limits.zEnd = -20; o.limits.xMax = 40; }
        const auto path = makeToolpath(o, t, w);
        const std::string what = std::to_string(static_cast<int>(a)) + (crossing ? " crossing" : "") + (reverse ? " reverse" : "") + (process == Process::Rough ? " rough" : "");
        ASSERT_TRUE(path) << what << ": " << path.error();
        ASSERT_EQ(path->shown.size(), path->moves.size());
        double inside = 0, on = 0;
        for (std::size_t i = 0; i < path->moves.size(); ++i) {
            const Polyline& line = path->shown[i];
            ASSERT_GE(line.size(), 2u);
            if (i > 0) { EXPECT_LT(distance(path->shown[i - 1].back(), line.front()), 1e-6) << what << " " << i; } // in one piece
            if (path->moves[i].kind == MoveKind::Rapid) continue;
            for (std::size_t k = 1; k < line.size(); ++k) {
                const double l = distance(line[k - 1], line[k]), left = leftOver(w.part, lerp(line[k - 1], line[k], 0.5));
                if (std::abs(left) < 0.01) on += l;
                for (const Point p : {line[k], lerp(line[k - 1], line[k], 0.5)}) inside = std::min(inside, leftOver(w.part, p));
            }
        }
        EXPECT_GT(inside, -0.01) << what;
        if (process == Process::Contour && a != Approach::Face && !crossing) { EXPECT_NEAR(on, in ? 62.85 : 75.15, 0.3) << what; } // the whole length of the shape
    }
}
TEST(Turning, GrooveFinishIsDrawnOnTheWalls) {
    const Profile p{{{0, 0}, {0, 30}, {}, false}, {{0, 30}, {-20, 30}, {}, false}, {{-20, 30}, {-20, 25}, {}, false}, {{-20, 25}, {-30, 25}, {}, false}, {{-30, 25}, {-30, 30}, {}, false},
                    {{-30, 30}, {-60, 30}, {}, false}, {{-60, 30}, {-60, 0}, {}, false}, {{-60, 0}, {0, 0}, {}, false}};
    const Workpiece w = makeWorkpiece({p}, cylinderStock(60, 60, 0, 0, 0));
    Tool t;
    t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 20;
    t.fitHolder();
    for (const GrooveFinish f : {GrooveFinish::OneCut, GrooveFinish::CornerFirst, GrooveFinish{}}) {
        Operation o;
        o.process = Process::Groove; o.grooveRough = GrooveRough::None; o.grooveFinish = f; o.finishStock = 0;
        const auto path = makeToolpath(o, t, w);
        ASSERT_TRUE(path) << path.error();
        double right = 0, left = 0, inside = 0;
        for (std::size_t i = 0; i < path->moves.size(); ++i) if (path->moves[i].kind != MoveKind::Rapid) {
            const Polyline& line = path->shown[i];
            for (std::size_t k = 1; k < line.size(); ++k) {
                const Point a = line[k - 1], b = line[k];
                for (const Point q : {a, b}) inside = std::min(inside, leftOver(w.part, q));
                const double wall = std::abs(std::clamp(a.x, 25.0, 30.0) - std::clamp(b.x, 25.0, 30.0));
                if (std::abs(a.z + 20) < 0.01 && std::abs(b.z + 20) < 0.01) right += wall;
                if (std::abs(a.z + 30) < 0.01 && std::abs(b.z + 30) < 0.01) left += wall;
            }
        }
        EXPECT_GT(inside, -0.01);
        EXPECT_NEAR(right, 5, 0.12); // the nose rolls a little over the corner
        EXPECT_NEAR(left, 5, 0.12);
    }
}
TEST(Simulation, DrillingInThePartIsNoProblem) {
    Tool t;
    t.kind = ToolKind::Drill; t.diameter = 10; t.noseRadius = 0; t.edgeLength = 60;
    t.fitHolder();
    Job j;
    j.partLength = 50;
    j.work.part = cylinderStock(50, 40, 0, 0, 0); // without the hole
    j.work.stock = cylinderStock(50, 50, 0, 2, 20);
    j.tools = {t};
    Operation o;
    o.process = Process::Drill; o.depth = 30;
    j.operations = {o};
    const auto r = calculate(j)[0];
    EXPECT_EQ(r.error, "");
    EXPECT_TRUE(r.problems.empty()) << r.problems.front();
}
TEST(Turning, ADrillStartsInTheHoleOfAnother) {
    Job j;
    j.partLength = 80;
    j.work.part = subtract(cylinderStock(80, 60, 0, 0, 0), rectangle({-80, 0, 0, 12}));
    j.work.stock = cylinderStock(80, 60, 0, 1, 20);
    const auto drill = [](double d, double angle) { Tool t; t.kind = ToolKind::Drill; t.number = static_cast<int>(d + angle); t.diameter = d; t.pointAngle = angle; t.edgeLength = 90; t.noseRadius = 0; t.fitHolder(); return t; };
    j.tools = {drill(20, 118), drill(20, 140), drill(24, 140)};
    const auto hole = [](int tool, double depth, DrillStart start) { Operation o; o.process = Process::Drill; o.toolId = tool; o.depth = depth; o.css = false; o.clearance = 2; o.drillStart = start; return o; };
    j.operations = {hole(0, 30, DrillStart::Surface), hole(1, 60, DrillStart::Hole)};
    auto r = calculate(j);
    expectClean(r);
    // The point is flatter than the bottom it comes to, so the corners meet it first: at the full diameter of the first one.
    const double tip = 10 / std::tan(radians(70));
    const auto& m = r[1].path.moves;
    ASSERT_EQ(m.size(), 4u);
    EXPECT_EQ(m[0].to.z, 3);
    EXPECT_EQ(m[1].kind, MoveKind::Rapid);
    EXPECT_NEAR(m[1].to.z, 1 - 30 - tip + 2, 0.06);
    EXPECT_EQ(m[2].kind, MoveKind::Feed);
    EXPECT_NEAR(m[2].to.z, 1 - 60 - tip, 1e-6);
    EXPECT_EQ(m[3].to.z, 3);
    const double whole = area(r[1].stockAfter);
    j.operations[1].drillStart = DrillStart::Surface;
    r = calculate(j);
    EXPECT_EQ(r[1].path.moves.size(), 3u);
    EXPECT_NEAR(area(r[1].stockAfter), whole, 1e-6);
    // A typed depth is the tip, and every peck goes all the way out.
    j.operations[1].drillStart = DrillStart::Depth;
    j.operations[1].startDepth = 30;
    j.operations[1].peck = 20;
    r = calculate(j);
    expectClean(r);
    EXPECT_NEAR(r[1].path.moves[1].to.z, 1 - 30 + 2, 1e-9);
    EXPECT_NEAR(r[1].path.moves[2].to.z, 1 - 30 - 20, 1e-9);
    EXPECT_EQ(r[1].path.moves[3].to.z, 3);
    // Deeper than the hole that is there, a drill that is too wide for it, and a start under the bottom.
    j.operations[1].startDepth = 50;
    EXPECT_FALSE(calculate(j)[1].problems.empty());
    j.operations[1].startDepth = 20;
    j.operations[1].toolId = 2;
    EXPECT_FALSE(calculate(j)[1].problems.empty());
    j.operations[1].drillStart = DrillStart::Hole; // it goes in as far as its point
    r = calculate(j);
    expectClean(r);
    EXPECT_NEAR(r[1].path.moves[1].to.z, 1 - 10 / std::tan(radians(70)) + 2, 0.06);
    j.operations[1].drillStart = DrillStart::Depth;
    j.operations[1].startDepth = 70;
    EXPECT_EQ(calculate(j)[1].error, kStartsTooDeep);
    // Without a hole it starts at the surface, and says so.
    j.operations = {hole(1, 60, DrillStart::Hole)};
    r = calculate(j);
    expectClean(r);
    EXPECT_EQ(r[0].path.moves.size(), 3u);
    ASSERT_EQ(r[0].path.notes.size(), 1u);
    EXPECT_EQ(r[0].path.notes[0], kNoHoleToStartIn);
    // The depth is counted from a shoulder down in the stock, or from a place in front of it. Solid stock is not a hole.
    for (const double start : {-20.0, -5.0, 4.0}) {
        j.operations[0].limits.zStart = start;
        r = calculate(j);
        EXPECT_EQ(r[0].path.moves.size(), 3u) << start;
        EXPECT_EQ(r[0].path.notes, std::vector<std::string>{kNoHoleToStartIn}) << start;
    }
    j.work.stock = subtract(cylinderStock(80, 60, 0, 1, 20), rectangle({-20, 5, 0, 20})); // a bore down to Z-20
    j.operations[0].depth = 30;
    for (const double start : {-20.0, -30.0, 1.0}) {
        j.operations[0].limits.zStart = start;
        r = calculate(j);
        expectClean(r);
        ASSERT_EQ(r[0].path.moves.size(), 4u) << start;
        EXPECT_NEAR(r[0].path.moves[1].to.z, -18, 0.1) << start;
    }
}
TEST(Turning, NumbersThatLookMistyped) {
    Tool t; // a nose radius of 0.8 and an edge of 12
    t.noseRadius = 0.8; t.edgeLength = 12;
    Operation o;
    o.feed = 0.3; o.depthOfCut = 3;
    EXPECT_TRUE(doubts(o, t).empty());
    o.feed = 3;
    EXPECT_EQ(doubts(o, t).size(), 1u);
    o.depthOfCut = 30;
    EXPECT_EQ(doubts(o, t).size(), 2u);
    o.process = Process::Contour; // has no depth of cut
    EXPECT_EQ(doubts(o, t).size(), 1u);
    t.noseRadius = 6; // a round insert is all nose, and this is still too much
    EXPECT_EQ(doubts(o, t).size(), 1u);
    o.feed = 0.5;
    EXPECT_TRUE(doubts(o, t).empty());
    t.noseRadius = 0; // sharp, but with a feed all the same
    o.feed = 0.1;
    EXPECT_TRUE(doubts(o, t).empty());
    o.feed = 1;
    EXPECT_EQ(doubts(o, t).size(), 1u);
    Tool d; d.kind = ToolKind::Drill; d.diameter = 20;
    o.process = Process::Drill;
    o.feed = 0.3;
    EXPECT_TRUE(doubts(o, d).empty());
    o.feed = 2.5;
    EXPECT_EQ(doubts(o, d).size(), 1u);
    o.process = Process::Holes; // the same drill in the milling spindle, where the feed is in mm/min
    o.rpm = 1000; o.mill.feed = 300;
    EXPECT_TRUE(doubts(o, d).empty());
    o.mill.feed = 3000;
    EXPECT_EQ(doubts(o, d).size(), 1u);
    Tool g; g.kind = ToolKind::Groove; g.width = 4;
    for (const Process p : {Process::Groove, Process::CutOff, Process::Contour, Process::Rough}) { // the width counts in all it does
        o.process = p;
        o.feed = 2.5;
        EXPECT_EQ(doubts(o, g).size(), 1u);
        o.feed = 0.15;
        EXPECT_TRUE(doubts(o, g).empty());
    }
    o.process = Process::Thread; // the feed is the pitch
    o.feed = 6;
    EXPECT_TRUE(doubts(o, t).empty());
}
TEST(Simulation, RapidThroughStockIsReported) {
    Tool t; Operation o; Toolpath p;
    p.moves = {{MoveKind::Rapid, {5, 40}, {}, false, 0}, {MoveKind::Rapid, {-20, 10}, {}, false, 0}};
    EXPECT_FALSE(simulate(o, t, p, {}, cylinderStock(50, 50, 0, 0, 0)).problems.empty());
}
TEST(Simulation, GougeIsReported) {
    Tool t; Operation o; Toolpath p;
    p.moves = {{MoveKind::Rapid, {5, 14.9}, {}, false, 0}, {MoveKind::Feed, {-20, 14.9}, {}, false, 0.2}};
    EXPECT_FALSE(simulate(o, t, p, cylinderStock(50, 30, 0, 0, 0), cylinderStock(50, 50, 0, 0, 0)).problems.empty());
}

namespace {
// Rebuild moves from known good code, so only the post is compared.
std::vector<Move> movesFrom(const std::string& nc, double zSign) {
    std::vector<Move> out;
    double x = 0, z = 0, f = 0;
    std::string mode = "0";
    std::istringstream in(nc);
    bool started = false;
    for (std::string l; std::getline(in, l);) {
        if (l.starts_with("G0G95")) started = true;
        if (!started || l == "G97" || l.starts_with("M") || l.find("G53") != std::string::npos) continue;
        std::smatch m;
        const std::string full = l;
        if (std::regex_search(full, m, std::regex("G([0123])(?![0-9])"))) mode = m[1];
        const auto word = [&](const char* c, double& v) {
            std::smatch w;
            if (std::regex_search(full, w, std::regex(std::string(c) + "(-?[0-9]*\\.?[0-9]+|-?[0-9]+\\.)"))) v = std::stod(w[1]);
        };
        double r = 0;
        const Point from{z, x / 2};
        word("X", x); word("Z", z); word("F", f); word("R", r);
        const Point to{z, x / 2};
        Move mv{mode == "0" ? MoveKind::Rapid : mode == "1" ? MoveKind::Feed : MoveKind::Arc, {to.z * zSign, to.x}, {}, false, mode == "0" ? 0 : f};
        if (mv.kind == MoveKind::Arc) {
            const bool ccw = mode == "3";
            const Point mid = (from + to) * 0.5, d = to - from;
            const double h = std::sqrt(std::max(0.0, r * r - length(d) * length(d) / 4)) / length(d);
            const Point c = ccw ? Point{mid.z - d.x * h, mid.x + d.z * h} : Point{mid.z + d.x * h, mid.x - d.z * h};
            mv.center = Point{c.z * zSign, c.x};
            mv.ccw = zSign > 0 ? ccw : !ccw;
        }
        out.push_back(mv);
    }
    return out;
}
void compareWithMachineCode(const std::string& file, int number, int suffix, int next, double b, Rotation rot, double speed, double maxRpm, Side side,
                            int skipOperations, bool stops) {
    const std::string expected = read("testdata/privat/" + file);
    if (expected.empty()) GTEST_SKIP() << "private test data is not present";
    Job j;
    Tool t; t.number = number; t.suffix = suffix; t.bAxis = b; t.rotation = rot;
    Tool n; n.number = next;
    j.tools = {t, n};
    Operation op; op.side = side; op.cuttingSpeed = speed; op.maxRpm = maxRpm;
    Operation dummy; dummy.toolId = 1; dummy.side = side;
    for (int i = 0; i < skipOperations; ++i) { Operation c = dummy; c.toolId = 0; }
    j.operations = {op, dummy};
    j.machine = integrexMachine();
    for (Operation& o : j.operations) o.coolants = {{"high", "10 bar"}};
    j.tools[1].rotation = stops ? (rot == Rotation::Cw ? Rotation::Ccw : Rotation::Cw) : rot;
    std::vector<OperationResult> r(2);
    r[0].path.moves = movesFrom(expected, side == Side::Sub ? -1 : 1);
    r[1].path.moves = {{MoveKind::Rapid, {1, 10}, {}, false, 0}};
    const auto out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, r);
    ASSERT_TRUE(out) << out.error();
    std::string text = stripCr(out->text);
    const auto a = text.find("N1T");
    const auto e = text.find("\nM1\n", a);
    ASSERT_NE(a, std::string::npos);
    std::string want = std::regex_replace(expected, std::regex("^N[0-9]+"), "N1", std::regex_constants::format_first_only);
    want = want.substr(0, want.find("\nM1\n"));
    while (want.ends_with('\n')) want.pop_back();
    EXPECT_EQ(text.substr(a, e - a), want);
}
} // namespace

TEST(Post, MatchesMachineCodeMainFacing) { compareWithMachineCode("main_face.nc", 2, 2, 67, 0, Rotation::Cw, 210, 1200, Side::Main, 0, false); }
TEST(Post, MatchesMachineCodeMainB45) { compareWithMachineCode("main_rough.nc", 1, 1, 17, 45, Rotation::Ccw, 230, 1200, Side::Main, 0, true); }
TEST(Post, MatchesMachineCodeSubSpindle) { compareWithMachineCode("sub_face.nc", 17, 2, 13, 0, Rotation::Ccw, 195, 1000, Side::Sub, 0, false); }

TEST(Post, Coolant) {
    Job j = shaftJob(); // facing and roughing share a tool
    j.operations[0].coolants = {{"flood", ""}, {"high", "70 bar"}};
    j.operations[1].coolants = {{"low", ""}};
    j.operations[2].coolants.clear();
    const auto r = calculate(j);
    const std::string post = read("posts/mazak-integrex-i450hs.lua");
    auto out = runPost(post, "mazak", j, r);
    ASSERT_TRUE(out) << out.error();
    const std::string t = stripCr(out->text);
    // In the order of the machine definition, the first one on the approach line.
    EXPECT_TRUE(std::regex_search(t, std::regex("Z[-0-9.]+M131M106\nX[-0-9.]+\nM8\nM250\n")));
    EXPECT_NE(t.find("\nM9\nM51\nG0G95"), std::string::npos) << t;
    // Every tool ends with the coolant off, and a tool without coolant has none.
    const auto groove = t.find("TURN GROOVE"), next = t.find("TURN CONTOUR");
    EXPECT_EQ(t.substr(groove, next - groove).find("M131"), std::string::npos);
    j.operations[0].coolants = {{"high", "80 bar"}};
    out = runPost(post, "mazak", j, r);
    ASSERT_FALSE(out);
    EXPECT_NE(out.error().find("80 bar"), std::string::npos);
    // G-code has none to choose, so a level that is gone from the machine does not stop it.
    j.operations[0].coolants = {{"high", "70 bar"}};
    Operation stop;
    stop.process = Process::Code; stop.code = "M0"; stop.coolants = {{"nothing", ""}};
    j.operations.push_back(stop);
    out = runPost(post, "mazak", j, calculate(j));
    EXPECT_TRUE(out) << out.error();
}
// A part can have been saved with a constant cutting speed in an operation that never has one.
TEST(Post, ADrillHasAFixedSpeed) {
    Job j = shaftJob();
    Tool t = j.tools[0];
    t.number = 77; t.kind = ToolKind::Drill; t.diameter = 20;
    j.tools.push_back(t);
    Operation o;
    o.process = Process::Drill; o.toolId = static_cast<int>(j.tools.size()) - 1; o.css = true; o.rpm = 500; o.depth = 20;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    const auto out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, r);
    ASSERT_TRUE(out) << out.error();
    EXPECT_EQ(out->text.find("G96"), std::string::npos) << out->text;
    EXPECT_NE(out->text.find("G97S500"), std::string::npos) << out->text;
}

// An operation that is off is the same as one that was never made, for the stock, the warnings and the program.
TEST(Operations, DeactivatedOnesAreLeftOut) {
    const std::string post = read("posts/mazak-integrex-i450hs.lua");
    const auto text = [&](const Job& j, const std::vector<OperationResult>& r) { const auto out = runPost(post, "mazak", j, r); EXPECT_TRUE(out) << (out ? "" : out.error()); return out ? out->text : std::string(); };
    const Job all = shaftJob();
    for (std::size_t n = 0; n < all.operations.size(); ++n) {
        Job off = all, gone = all;
        off.operations[n].off = true;
        gone.operations.erase(gone.operations.begin() + static_cast<std::ptrdiff_t>(n));
        const auto a = calculate(off), b = calculate(gone);
        ASSERT_EQ(a.size(), all.operations.size()); // it keeps its place
        EXPECT_TRUE(a[n].path.empty() && a[n].error.empty() && a[n].problems.empty());
        EXPECT_EQ(a[n].cuttingTime, 0);
        EXPECT_EQ(a[n].before.stock, a[n].stockAfter);
        EXPECT_EQ(a[n].before.stock, n ? a[n - 1].stockAfter : all.work.stock);
        for (std::size_t i = 0, k = 0; i < a.size(); ++i) {
            if (i == n) continue;
            EXPECT_EQ(a[i].stockAfter, b[k].stockAfter) << n << " " << i;
            EXPECT_EQ(a[i].problems, b[k].problems) << n << " " << i;
            EXPECT_EQ(a[i].path.moves.size(), b[k].path.moves.size()) << n << " " << i;
            ++k;
        }
        EXPECT_EQ(text(off, a), text(gone, b)) << n;
        off.operations[n].off = false; // and back again
        EXPECT_EQ(text(off, calculate(off)), text(all, calculate(all))) << n;
    }
    // What is wrong with it does not stop the others.
    Job bad = all;
    bad.operations[2].toolId = 99;
    bad.operations[2].coolants = {{"nothing", ""}};
    EXPECT_FALSE(calculate(bad)[2].error.empty());
    EXPECT_FALSE(runPost(post, "mazak", bad, calculate(bad)));
    bad.operations[2].off = true;
    EXPECT_TRUE(runPost(post, "mazak", bad, calculate(bad)));
}

TEST(Turning, ZLimitIsWhereTheTipStops) {
    Workpiece w;
    w.part = rectangle({-60, 0, 0, 35});
    w.stock = rectangle({-90, 3, 0, 50}); // 15 mm of stock outside the part
    Tool t; t.noseRadius = 1.2; t.number = 1;
    const auto lowest = [&](const Operation& o) {
        const auto r = makeToolpath(o, t, w);
        EXPECT_TRUE(r) << r.error();
        double z = 1e9;
        if (r) for (const Move& m : r->moves) z = std::min(z, m.to.z);
        return z;
    };
    for (const Process p : {Process::Rough, Process::Contour}) {
        Operation o; o.process = p; o.approach = Approach::Face;
        EXPECT_NEAR(lowest(o), 0, 1e-3);          // facing stops at the front face by itself
        o.limits.zEnd = 0;
        EXPECT_NEAR(lowest(o), 0, 1e-3);
        o.finishStock = 0.3;
        EXPECT_NEAR(lowest(o), 0.3, 1e-3);        // and never cuts a step beside the part
        o.finishStock = 0;
        o.endByMarker = true;
        EXPECT_NEAR(lowest(o), 0, 1e-3);
        Operation od; od.process = p; od.limits.zEnd = -20;
        EXPECT_NEAR(lowest(od), -20, 1e-3);
    }
    Operation deep; deep.approach = Approach::Face; deep.limits.zEnd = -10;
    EXPECT_NEAR(lowest(deep), -10, 1e-3);
}

TEST(Post, FunctionsAndErrors) {
    const Job j = shaftJob();
    const auto r = calculate(j);
    const auto ok = runPost("return { tool_change = function(op, api) return 'T' .. op.tool .. api.force('X', op.x) end }", "t", j, r);
    ASSERT_TRUE(ok) << ok.error();
    EXPECT_NE(ok->text.find("T1X"), std::string::npos);
    EXPECT_FALSE(runPost("return { tool_change = '{nonsense}' }", "t", j, r));
    EXPECT_FALSE(runPost("return {", "t", j, r));
    EXPECT_FALSE(runPost("while true do end", "t", j, r));
    EXPECT_FALSE(runPost("local s = 'x' while true do s = s .. s end", "t", j, r));
    EXPECT_FALSE(runPost("os.execute('true') return {}", "t", j, r));
}
TEST(Post, WhatIsSet) {
    Job j = shaftJob();
    const std::string post = "return { tool_change = 'A{comment?( }{comment}{comment? )}B{peck?P}C' }";
    for (Operation& o : j.operations) { o.comment.clear(); o.peck = 0; }
    auto out = runPost(post, "t", j, calculate(j));
    ASSERT_TRUE(out) << out.error();
    EXPECT_NE(out->text.find("ABC"), std::string::npos) << out->text; // 0 and no text are not set
    for (Operation& o : j.operations) { o.comment = "GROV"; o.peck = 2; }
    out = runPost(post, "t", j, calculate(j));
    ASSERT_TRUE(out) << out.error();
    EXPECT_NE(out->text.find("A( GROV )BPC"), std::string::npos) << out->text;
}
// The comments at the top say where the program comes from, and only the plain letters are written.
TEST(Post, SaysWhereTheProgramComesFrom) {
    Job j = shaftJob();
    const auto r = calculate(j);
    const std::string post = read("posts/mazak-integrex-i450hs.lua");
    const auto head = [&] { const auto out = runPost(post, "mazak", j, r); EXPECT_TRUE(out); return out ? out->text.substr(0, out->text.find("G21")) : std::string(); };
    j.name = "SHAFT"; j.programNumber = 7;
    EXPECT_EQ(head(), "O7( SHAFT )\r\n");
    j.name = "Spindelhylse (\u00e6\u00f8\u00e5) \u230050 \u00d7 2\u00b0 \u2192";
    j.file = "hylse.ncam"; j.revision = "B"; j.date = "2027-01-01 14:32"; j.version = "1.2.3"; j.excerpt = "1-2";
    EXPECT_EQ(head(), "O7( SPINDELHYLSE  AEOEAA  D50 X 2 DEG )\r\n( FILE HYLSE.NCAM )\r\n( REVISION B )\r\n( MADE 2027-01-01 14:32 WITH NORDCAM 1.2.3 )\r\n( ONLY OPERATION 1-2 )\r\n");
    // A number must not become another one.
    j = shaftJob();
    for (const auto& [typed, written] : {std::pair{"1\u00bd BSP", "1 1/2 BSP"}, {"\u00bd\u2033", "1/2\""}, {"\u00d850 \u00b10,02", "D50 +-0,02"}, {"\u00f8 30", "D 30"}, {"\u22645", "MAX 5"}, {"B\u00f8r 2", "BOER 2"}}) {
        j.name = typed;
        EXPECT_EQ(head(), "O1( " + std::string(written) + " )\r\n");
    }
    // Lines of one's own are left alone, but for the letters.
    j.operations[0].textBefore = "(M\u00e5l \u00d850)";
    EXPECT_NE(runPost(post, "mazak", j, r)->text.find("(MAAl D50)"), std::string::npos);
}
// The parts are the whole program, one for each operation, so that it can be seen which one has changed.
TEST(Post, ThePartsAreTheWholeProgram) {
    Job j = shaftJob();
    ASSERT_GE(j.operations.size(), 2u);
    j.operations[0].stop = 2;
    for (const char* name : {"mazak-integrex-i450hs.lua", "fanuc-3-axis.lua"}) {
        const std::string post = read(std::string("posts/") + name);
        Job k = j;
        if (std::string(name).starts_with("fanuc")) for (Operation& o : k.operations) { o.process = Process::Code; o.code = "M8"; o.stop = 0; }
        const auto r = calculate(k);
        const auto whole = runPost(post, name, k, r);
        ASSERT_TRUE(whole) << whole.error();
        ASSERT_EQ(whole->parts.size(), k.operations.size() + 2);
        std::string joined;
        for (const std::string& p : whole->parts) if (!p.empty()) joined += p + "\n";
        std::string text = whole->text;
        EXPECT_EQ(text.find_first_of("\1\2"), std::string::npos);
        std::erase_if(text, [](char c) { return c == '\r' || (c >= '0' && c <= '9'); });
        std::erase_if(joined, [](char c) { return c >= '0' && c <= '9'; });
        EXPECT_EQ(joined, text); // without the numbers that follow from the other operations
        k.operations[0].off = true;
        const auto less = runPost(post, name, k, r);
        ASSERT_TRUE(less) << less.error();
        ASSERT_EQ(less->parts.size(), whole->parts.size());
        EXPECT_TRUE(less->parts[1].empty());
        EXPECT_EQ(less->parts[2], whole->parts[2]); // it is the same as before, with another number
        EXPECT_EQ(less->parts.front(), whole->parts.front());
        // The date is in the program, and not in what is compared. Around the subprograms there is something too.
        k = j;
        k.date = "2027-01-01 14:32";
        k.version = "1";
        std::string own = post;
        const std::string change = "\n  tool_change = [[";
        if (const auto at = own.find(change); at != std::string::npos) own.insert(at + change.size(), "\n( {job.date} )\n");
        const auto first = runPost(own, name, k, r);
        k.date = "2028";
        k.version = "2";
        const auto second = runPost(own, name, k, r);
        ASSERT_TRUE(first && second);
        EXPECT_NE(first->text, second->text);
        EXPECT_EQ(first->parts, second->parts);
        EXPECT_EQ(first->frame, second->frame);
    }
}
// No rapid move goes through what is still there, also not with an edge that leans over the stock in front of the nose.
TEST(Turning, RapidMovesKeepClearOfTheStock) {
    const std::vector<Profile> steps{{line(0, 0, 0, 30), line(0, 30, -12, 30), line(-12, 30, -12, 44), line(-12, 44, -20, 36), line(-20, 36, -34, 36), line(-34, 36, -34, 60), line(-34, 60, -60, 60), line(-60, 60, -60, 0), line(-60, 0, 0, 0)}};
    for (const double lead : {45.0, 75.0, 93.0, 107.5}) for (const bool reverse : {false, true}) for (const Approach a : {Approach::Outside, Approach::Face}) for (const double depth : {1.0, 4.0}) {
        Job j;
        Tool t; applyInsertCode(t, "DNMG 150608"); t.leadAngle = lead;
        j.tools = {t};
        j.work = makeWorkpiece(steps, cylinderStock(60, 70, 0, 2, 20));
        Operation rough; rough.approach = a; rough.reverse = reverse; rough.depthOfCut = depth; rough.finishStock = 0.3; rough.undercuts = true; rough.limits.zEnd = -30;
        Operation cut = rough; cut.process = Process::Contour; cut.finishStock = 0;
        j.operations = {rough, cut};
        for (const auto& r : calculate(j)) for (const auto& p : r.problems) EXPECT_TRUE(p.find("Rapid") == std::string::npos && p.find("finished part") == std::string::npos) << p << " " << lead << " " << reverse << " " << depth << " " << static_cast<int>(a);
    }
}
// An arc of more than half a circle cannot be written with R, so it becomes several.
TEST(Turning, LongArcsAreDivided) {
    Job j;
    j.tools = {Tool{}};
    j.work = makeWorkpiece({}, cylinderStock(60, 70, 0, 2, 20));
    Operation o; o.process = Process::Contour; o.onLine = true;
    o.line = {{{-10, 20}, {-20, 10}, Point{-20, 20}, true}};
    o.shape = {{{-10, 0}, {-10, 20}, {-20, 10}}};
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    int arcs = 0;
    for (const Move& m : r[0].path.moves) arcs += m.kind == MoveKind::Arc;
    EXPECT_EQ(arcs, 3);
}
// In inches every length and feed is divided by 25.4 and the speeds are in feet; the rest is the same program.
TEST(Post, InchesAreTheSameProgram) {
    Job j;
    Tool t, thread;
    thread.kind = ToolKind::Thread; thread.number = 2; thread.tile = 2; thread.noseRadius = 0.2;
    j.tools = {t, thread};
    j.work = makeWorkpiece({{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-40, 20}, {}, false}, {{-40, 20}, {-45, 25}, Point{-40, 25}, true}, {{-45, 25}, {-60, 25}, {}, false}, {{-60, 25}, {-60, 0}, {}, false}, {{-60, 0}, {0, 0}, {}, false}}}, cylinderStock(60, 60, 0, 1, 20));
    j.home = {true, true, -100, -254};
    Operation rough; rough.limits.zEnd = -50;
    Operation cut = rough; cut.process = Process::Thread; cut.toolId = 1; cut.threadDiameter = 40; cut.limits.zStart = 0; cut.limits.zEnd = -30; cut.css = false; cut.rpm = 500;
    Operation give; give.process = Process::Transfer; give.transferW = -254;
    j.operations = {rough, cut, give};
    const std::string post = read("posts/mazak-integrex-i450hs.lua");
    const auto r = calculate(j);
    for (const auto& o : r) ASSERT_EQ(o.error, "");
    const auto mm = runPost(post, "post", j, r);
    j.inch = true;
    const auto in = runPost(post, "post", j, r);
    ASSERT_TRUE(mm && in) << (mm ? in.error() : mm.error());
    EXPECT_NE(mm->text.find("G21"), std::string::npos);
    EXPECT_EQ(in->text.find("G21"), std::string::npos);
    EXPECT_NE(in->text.find("G20"), std::string::npos);
    EXPECT_NE(in->text.find("INCHES"), std::string::npos);
    EXPECT_NE(in->text.find("G0G53W-10."), std::string::npos);
    // The G96 speed of 200 m/min is 656 ft/min.
    EXPECT_NE(mm->text.find("G96S200"), std::string::npos);
    EXPECT_NE(in->text.find("G96S656"), std::string::npos);
    std::istringstream a(mm->text), b(in->text);
    std::string p, q;
    const std::regex word("([XZWRPQF])(-?[0-9]*\\.[0-9]*)");
    int compared = 0;
    while (std::getline(a, p) && std::getline(b, q)) {
        if (p.starts_with("(") || p.find("G10.9") != std::string::npos) continue; // X1. there is "diameter"
        std::sregex_iterator u(p.begin(), p.end(), word), v(q.begin(), q.end(), word), end;
        for (; u != end && v != end; ++u, ++v) {
            EXPECT_EQ((*u)[1], (*v)[1]) << p << q;
            EXPECT_NEAR(std::stod((*u)[2]) / 25.4, std::stod((*v)[2]), 1.2e-5) << p << q;
            ++compared;
        }
    }
    EXPECT_GT(compared, 40);
}
TEST(Post, ThreadCycle) {
    Job j;
    j.work = makeWorkpiece(shaft(), cylinderStock(70, 65, 0, 2, 20));
    Tool t; t.number = 5; t.kind = ToolKind::Thread; t.noseRadius = 0.1; t.leadAngle = 60; t.tipAngle = 60;
    j.tools = {t};
    Operation o; o.process = Process::Thread; o.css = false; o.rpm = 500; o.threadDiameter = 68; o.pitch = 6; o.threadDepth = 3.68; o.firstCut = 1.8;
    o.limits.zStart = 0; o.limits.zEnd = -80;
    j.operations = {o};
    auto out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, calculate(j));
    ASSERT_TRUE(out) << out.error();
    EXPECT_NE(out->text.find("G276X60.64Z-80.P3.68Q1.8F6."), std::string::npos) << out->text; // manual, page 13-101
    j.operations[0].threadCycle = false;
    out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, calculate(j));
    ASSERT_TRUE(out);
    EXPECT_NE(out->text.find("G32"), std::string::npos);
}

// ---- Standard inserts and threads ------------------------------------------------------
TEST(Catalog, InsertsFollowTheirCode) {
    const auto edge = [](const char* code) { Tool t; EXPECT_TRUE(applyInsertCode(t, code)) << code; EXPECT_EQ(insertCode(t), code); return t.edgeLength; };
    // Cutting edge lengths from the catalogues.
    EXPECT_NEAR(edge("CNMG 120408"), 12.9, 0.05);
    EXPECT_NEAR(edge("DNMG 150608"), 15.5, 0.05);
    EXPECT_NEAR(edge("VBMT 160404"), 16.6, 0.05);
    EXPECT_NEAR(edge("WNMG 080412"), 8.7, 0.05);
    EXPECT_NEAR(edge("TNMG 160408"), 16.5, 0.05);
    EXPECT_NEAR(edge("SNMG 120412"), 12.7, 0.05);
    EXPECT_NEAR(edge("DCMT 11T304"), 11.6, 0.05);
    EXPECT_NEAR(edge("KNUX 160405"), 16.5, 0.4);
    Tool r;
    ASSERT_TRUE(applyInsertCode(r, "RCMT 1204M0"));
    EXPECT_DOUBLE_EQ(r.noseRadius, 6.0);
    Tool same;
    EXPECT_FALSE(applyInsertCode(same, "MY OWN TOOL 1"));
    // The inch codes name the same inserts, and an inch tool is named by them.
    for (const auto& [inch, metric] : {std::pair{"CNMG 432", "CNMG 120408"}, {"DCMT 32.51", "DCMT 11T304"}, {"VBMT 221", "VBMT 110304"}, {"TNMG 331", "TNMG 160404"}, {"WNMG 433", "WNMG 080412"}, {"CCGT 21.5.5", "CCGT 060202"}}) {
        Tool a, b;
        ASSERT_TRUE(applyInsertCode(a, inch)) << inch;
        ASSERT_TRUE(applyInsertCode(b, metric)) << metric;
        EXPECT_EQ(insertCode(a), metric);
        a.name = b.name;
        EXPECT_EQ(a, b);
        a.inch = true;
        EXPECT_EQ(insertCode(a), inch);
    }
    EXPECT_FALSE(applyInsertCode(same, "CNMG 12"));
    EXPECT_EQ(same, Tool{});
}
TEST(Catalog, EveryShapeHasItsInscribedCircle) {
    for (const InsertShape& s : insertShapes()) {
        Tool t;
        ASSERT_TRUE(applyInsertCode(t, std::string(1, s.letter) + "NMG " + insertSizes(s.letter)[4 % insertSizes(s.letter).size()].code + "0408")) << s.letter;
        t.leadAngle = s.letter == 'R' ? 45 : std::min(95.0, 180 - t.tipAngle);
        EXPECT_EQ(t.problem(), "") << s.letter;
        // Eroding by the inscribed radius leaves nothing; a little less leaves something.
        const Region outline{t.shape()};
        EXPECT_GT(area(inflate(outline, -(t.inscribed / 2 - 0.05))), 0) << s.letter;
        EXPECT_LT(std::abs(area(inflate(outline, -(t.inscribed / 2 + 0.01)))), 1e-6) << s.letter;
        // The nose touches both axes at the programmed tip.
        const auto b = bounds(outline);
        if (s.letter != 'R' && t.leadAngle > 90 && t.leadAngle + t.tipAngle <= 180) { EXPECT_NEAR(b->zMin, -t.noseRadius, 1e-3) << s.letter; EXPECT_NEAR(b->xMin, -t.noseRadius, 1e-3) << s.letter; }
    }
}
// DCKNR for facing and DCRNR outside; the same angle in a boring bar. They cut with the 100 degree corner of a C insert.
TEST(Catalog, SeventyFiveDegreeHoldersForCInserts) {
    const auto edges = [](const Tool& t) { // directions of the two cutting edges at the nose, degrees from +Z and away from the work
        std::vector<double> out;
        const Polyline s = t.shape();
        for (std::size_t i = 0; i < s.size(); ++i) {
            const Point a = s[i], b = s[(i + 1) % s.size()];
            const double long_ = distance(a, b);
            if (long_ < 5) continue;
            const Point close = std::hypot(a.z, a.x) < std::hypot(b.z, b.x) ? a : b, away = close.z == a.z && close.x == a.x ? b : a;
            if (std::hypot(close.z, close.x) > t.noseRadius + 0.01) continue;
            out.push_back(std::atan2((away.x - close.x) * (t.inside() ? -1 : 1), away.z - close.z) * 180 / std::numbers::pi);
        }
        std::ranges::sort(out);
        return out;
    };
    for (const ToolKind kind : {ToolKind::Outside, ToolKind::Inside}) {
        SCOPED_TRACE(static_cast<int>(kind));
        Tool t; t.kind = kind;
        ASSERT_TRUE(applyInsertCode(t, "CNMG 120408"));
        const double edge = t.cornerLength();
        setHolderStyle(t, 'R');
        EXPECT_EQ(t.tipAngle, 100); EXPECT_EQ(t.leadAngle, 75); EXPECT_EQ(t.problem(), "");
        auto e = edges(t);
        ASSERT_EQ(e.size(), 2u);
        EXPECT_NEAR(e[0], 5, 0.1); EXPECT_NEAR(e[1], 105, 0.1); // 5 degrees free behind the nose, 75 degrees to the feed
        EXPECT_NEAR(t.cornerLength(), edge, 1e-9);
        setHolderStyle(t, 'K');
        EXPECT_EQ(t.tipAngle, 100); EXPECT_EQ(t.leadAngle, 95); EXPECT_EQ(t.problem(), "");
        e = edges(t);
        ASSERT_EQ(e.size(), 2u);
        EXPECT_NEAR(e[0], -15, 0.1); EXPECT_NEAR(e[1], 85, 0.1); // 75 degrees to the feed towards the centre
        EXPECT_GT(area(inflate({t.shape()}, -(t.inscribed / 2 - 0.05))), 0); // still the same insert
        EXPECT_LT(std::abs(area(inflate({t.shape()}, -(t.inscribed / 2 + 0.01)))), 1e-6);
        setHolderStyle(t, 'L'); // and back to the ordinary corner
        EXPECT_EQ(t.tipAngle, 80); EXPECT_EQ(t.leadAngle, 95);
        ASSERT_TRUE(applyInsertCode(t, "SNMG 120408")); // other shapes have only one corner to choose
        setHolderStyle(t, 'R');
        EXPECT_EQ(t.tipAngle, 90); EXPECT_EQ(t.leadAngle, 75);
    }
}
TEST(Turning, SeventyFiveDegreeHoldersCutClean) {
    for (const Approach way : {Approach::Face, Approach::Outside, Approach::Inside}) {
        SCOPED_TRACE(static_cast<int>(way));
        const bool in = way == Approach::Inside, face = way == Approach::Face;
        Tool t; t.kind = in ? ToolKind::Inside : ToolKind::Outside;
        ASSERT_TRUE(applyInsertCode(t, "CNMG 120408"));
        setHolderStyle(t, face ? 'K' : 'R');
        t.fitHolder();
        Job j;
        j.tools = {t};
        j.work.part = in ? rectangle({-60, 0, 50, 70}) : rectangle({-60, 0, 0, 40});
        j.work.stock = cylinderStock(60, in ? 140 : face ? 80 : 90, in ? 90 : 0, face ? 4 : 0, 20);
        Operation o; o.approach = way; o.depthOfCut = 2; o.finishStock = 0;
        if (!face) o.limits.zEnd = -30;
        j.operations = {o};
        const auto r = calculate(j);
        expectClean(r);
        EXPECT_LT(area(subtract(j.work.part, r[0].stockAfter)), 0.05);
        const Box done = face ? Box{0.02, 10, 0.5, 39} : in ? Box{-25, 0, 44, 49.98} : Box{-25, 0, 40.02, 50};
        EXPECT_LT(area(intersect(r[0].stockAfter, rectangle(done))), 0.01);
    }
}
TEST(Catalog, ThreadDepthsAgreeWithInsertMakers) {
    using enum ThreadForm;
    const auto depth = [](ThreadForm f, double p, bool in = false) { return threadTooth(f, p, in).depth; };
    EXPECT_NEAR(depth(Metric, 1.5), 0.92, 0.01);
    EXPECT_NEAR(depth(Metric, 3), 1.84, 0.01);
    EXPECT_NEAR(depth(Metric, 1.5, true), 0.87, 0.01);
    EXPECT_NEAR(depth(PipeTaper, 25.4 / 11), 1.48, 0.01);
    EXPECT_NEAR(depth(Trapezoidal, 4), 2.25, 0.01);
    EXPECT_NEAR(depth(Trapezoidal, 6), 3.50, 0.01);
    EXPECT_NEAR(depth(Acme, 25.4 / 8), 1.84, 0.01);
    EXPECT_NEAR(depth(Round, 25.4 / 4), 3.18, 0.01);
    EXPECT_NEAR(depth(ButtressMetric, 3), 2.60, 0.01);
    EXPECT_NEAR(depth(ButtressMetric, 3, true), 2.25, 0.01);
    EXPECT_NEAR(depth(ButtressAmerican, 25.4 / 8), 2.10, 0.01);
    EXPECT_NEAR(depth(ButtressBritish, 25.4 / 8), 1.61, 0.01);
    // The full profile inserts have the nose radius of the thread; a sharper one goes deeper.
    Tool full, part;
    ASSERT_TRUE(applyInsertCode(full, "16ER 1.5 ISO"));
    ASSERT_TRUE(applyInsertCode(part, "16ER AG60"));
    EXPECT_EQ(insertCode(full), "16ER 1.5 ISO");
    EXPECT_EQ(insertCode(part), "16ER AG60");
    EXPECT_NEAR(full.noseRadius, 0.1443 * 1.5, 0.001);
    EXPECT_NEAR(threadDepthFor(Metric, 1.5, false, full), 0.92, 0.01);
    EXPECT_NEAR(threadDepthFor(Metric, 1.5, false, part), 1.0567, 0.01);
    for (int f = 0; f < kThreadForms; ++f) for (const bool in : {false, true}) {
        const ThreadTooth t = threadTooth(static_cast<ThreadForm>(f), 3, in);
        EXPECT_GT(t.depth, 0.5) << f;
        EXPECT_GT(t.radius + t.flat, 0.05) << f;
    }
}
namespace {
Job threadJob(const char* insert, double dia, double pitch, ThreadForm form, double bore = 0) {
    Job j;
    Tool t; t.number = 20;
    EXPECT_TRUE(applyInsertCode(t, insert)) << insert;
    j.tools = {t};
    j.work.stock = cylinderStock(60, bore > 0 ? bore + 30 : dia, bore, 0, 20);
    Operation o; o.process = Process::Thread; o.css = false; o.rpm = 800;
    o.approach = bore > 0 ? Approach::Inside : Approach::Outside;
    o.threadForm = form; o.threadDiameter = bore > 0 ? bore : dia; o.pitch = pitch;
    o.threadDepth = threadDepthFor(form, pitch, bore > 0, t); o.firstCut = firstCutFor(pitch, o.threadDepth, o.threadAllowance);
    o.limits.zStart = 0; o.limits.zEnd = -20;
    j.operations = {o};
    return j;
}
}
TEST(Thread, SimulationCutsTheHelix) {
    for (const auto& [code, form, pitch, bore] : {std::tuple{"16ER 1.5 ISO", ThreadForm::Metric, 1.5, 0.0}, {"16IR 1.5 ISO", ThreadForm::Metric, 1.5, 28.376}, {"16ER AG60", ThreadForm::Metric, 1.5, 0.0}, {"22ER 4 TR", ThreadForm::Trapezoidal, 4.0, 0.0},
             {"27ER 4 SAGE", ThreadForm::ButtressMetric, 4.0, 0.0}, {"16ER 14 NPT", ThreadForm::Npt, 25.4 / 14, 0.0}, {"16ER 11 BSPT", ThreadForm::PipeTaper, 25.4 / 11, 0.0}, {"22IR 5 TR", ThreadForm::Trapezoidal, 5.0, 40.0}}) {
        const Job j = threadJob(code, 30, pitch, form, bore);
        const auto r = calculate(j);
        ASSERT_TRUE(r[0].error.empty()) << code << r[0].error;
        for (const auto& p : r[0].problems) ADD_FAILURE() << code << ": " << p;
        const Operation& o = j.operations[0];
        const bool in = bore > 0;
        // One groove per lead, as deep as asked for, and nothing beyond the end.
        ASSERT_EQ(r[0].threadsAfter.cuts.size(), 1u) << code;
        const auto& cuts = r[0].threadsAfter.cuts;
        double low = 1e9, high = -1e9;
        for (int i = 0; i < 400; ++i) { const double q = threadedRadius(cuts, -10 + pitch * i / 400, 0.3, in ? 0 : 1e9); low = std::min(low, q); high = std::max(high, q); }
        const double taper = threadShape(form).taper * (10 + pitch), crest = o.threadDiameter / 2;
        if (in) EXPECT_NEAR(high, crest + o.threadDepth, 0.01 + taper) << code; else EXPECT_NEAR(low, crest - o.threadDepth, 0.01 + taper) << code;
        // A right-hand thread: a quarter of a turn moves it a quarter of the lead.
        for (const double z : {-5.0, -8.3, -12.1}) EXPECT_NEAR(threadedRadius(cuts, z, 0, 15), threadedRadius(cuts, z + pitch / 4, 0.25, 15), 0.02) << code;
        EXPECT_NEAR(threadedRadius(cuts, -30, 0, 15), 15, 1e-9);
        const double removed = revolvedVolume(r[0].before.stock) - revolvedVolume(r[0].stockAfter);
        EXPECT_GT(removed, 0.25 * 2 * std::numbers::pi * crest * 20 * o.threadDepth) << code;
        EXPECT_LT(removed, 0.85 * 2 * std::numbers::pi * (crest + o.threadDepth) * 22 * o.threadDepth) << code;
    }
}
TEST(Thread, PlaybackStopsInsideACut) {
    const Job j = threadJob("16ER 2 ISO", 40, 2, ThreadForm::Metric);
    const auto r = calculate(j);
    const auto& path = r[0].path;
    std::size_t k = 0;
    while (path.moves[k].kind != MoveKind::Thread) ++k;
    const double n = static_cast<double>(k);
    const Simulation half = simulate(j.operations[0], j.tools[0], path, {}, j.work.stock, {}, 0, n + 0.5);
    ASSERT_EQ(half.threads.cuts.size(), 1u);
    EXPECT_NEAR(half.threads.cuts[0].low.z, positionAt(path, n + 0.5).z, 1e-9);
    // Going on from there is the same as doing it in one go.
    const auto end = static_cast<double>(path.moves.size());
    const Simulation part = simulate(j.operations[0], j.tools[0], path, {}, j.work.stock, {}, 0, n + 1);
    const Simulation rest = simulate(j.operations[0], j.tools[0], path, {}, part.stock, part.threads, n + 1, end);
    EXPECT_NEAR(revolvedVolume(rest.stock), revolvedVolume(r[0].stockAfter), 1e-3);
    EXPECT_EQ(rest.threads.cuts.size(), 1u);
}
TEST(Thread, StopsBeforeAShoulderAndWarnsAboutTheInsert) {
    Job j = threadJob("16ER 1.5 ISO", 30, 1.5, ThreadForm::Metric);
    j.work = makeWorkpiece({{{{0, 0}, {0, 15}, {}, false}, {{0, 15}, {-20, 15}, {}, false}, {{-20, 15}, {-20, 25}, {}, false}, {{-20, 25}, {-40, 25}, {}, false}, {{-40, 25}, {-40, 0}, {}, false}, {{-40, 0}, {0, 0}, {}, false}}}, {});
    j.work.stock = j.work.part;
    auto r = calculate(j); // a typed end is kept, and the insert would hit
    EXPECT_NE(std::ranges::find(r[0].problems, "The threading insert hits the workpiece beside the tooth."), r[0].problems.end());
    j.operations[0].endByMarker = true;
    r = calculate(j);
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    EXPECT_TRUE(r[0].problems.empty());
    EXPECT_EQ(r[0].path.notes.size(), 1u);
    EXPECT_NEAR(r[0].threadsAfter.cuts[0].low.z, -20 + j.tools[0].edgeOffset + 0.1, 1e-6);
    j.operations[0].pitch = 2;
    r = calculate(j);
    EXPECT_NE(std::ranges::find(r[0].problems, "The insert is not made for this pitch."), r[0].problems.end());
    Job miss = threadJob("16ER 1.5 ISO", 30, 1.5, ThreadForm::Metric);
    miss.operations[0].threadDiameter = 40;
    r = calculate(miss);
    EXPECT_NE(std::ranges::find(r[0].problems, "The thread does not touch the workpiece. Check the diameter."), r[0].problems.end());
}
TEST(Thread, CycleStartsClearOfTheMaterial) {
    const auto text = [](const Job& j) { const auto out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, calculate(j)); EXPECT_TRUE(out) << (out ? "" : out.error()); return out ? out->text : std::string(); };
    Job j = threadJob("16ER 1.5 ISO", 30, 1.5, ThreadForm::Metric);
    std::string t = text(j);
    // The cycle returns to the X where it began: that must be outside the major diameter.
    EXPECT_NE(t.find("\nX34."), std::string::npos) << t;
    EXPECT_NE(t.find("Z3."), std::string::npos) << t;
    EXPECT_NE(t.find("G276P010060R.1"), std::string::npos) << t;
    EXPECT_NE(t.find("Z-20.P.9201"), std::string::npos) << t;
    j.operations[0].threadStarts = 2;
    j.operations[0].threadRunOut = 1.0;
    t = text(j);
    EXPECT_NE(t.find("G276P011060"), std::string::npos) << t;
    EXPECT_NE(t.find("F3."), std::string::npos) << t;
    EXPECT_NE(t.find("G0Z7.5"), std::string::npos) << t; // the second start, one pitch further out
    // Taper: smaller at the start than at the end, so R is negative outside and positive inside.
    j = threadJob("16ER 14 NPT", 33.401, 25.4 / 14, ThreadForm::Npt);
    t = text(j);
    EXPECT_NE(t.find("R-.738"), std::string::npos) << t; // 23.6286 mm / 32
    j = threadJob("16IR 1.5 ISO", 30, 1.5, ThreadForm::Metric, 28.376);
    t = text(j);
    EXPECT_NE(t.find("\nX24.376"), std::string::npos) << t;
    j = threadJob("22ER 4 TR", 30, 4, ThreadForm::Trapezoidal);
    EXPECT_NE(text(j).find("G276P010030"), std::string::npos);
}

// ---- The way between the tool change and the work ----------------------------------------------
namespace {
// Follows the rapid moves of a turning program from home and back, and returns the lines where the insert goes through what is left.
std::vector<std::string> rapidsThrough(const std::string& program, const Tool& tool, const Region& stock) {
    const Point home{900, 900};
    Point at = home;
    std::string motion = "0";
    bool threading = false;
    std::vector<std::string> out;
    std::istringstream in(stripCr(program));
    for (std::string l; std::getline(in, l);) {
        if (l.empty() || l.front() == '(' || l.starts_with("O") || l.starts_with("G276") || l.starts_with("G10")) continue;
        std::smatch m;
        if (std::regex_search(l, m, std::regex("G([0123]|32)(?![0-9])"))) motion = m[1];
        Point to = at;
        if (std::regex_search(l, m, std::regex("X(-?[0-9]*\\.[0-9]*)"))) to.x = l.find("G53") != std::string::npos ? home.x : std::stod(m[1]) / 2;
        if (std::regex_search(l, m, std::regex("Z(-?[0-9]*\\.[0-9]*)"))) to.z = l.find("G53") != std::string::npos ? home.z : std::stod(m[1]);
        const bool leaving = std::exchange(threading, motion == "32"); // straight out of the groove it has just cut
        if (motion == "0" && !leaving && distance(at, to) > 1e-9) {
            const Point c = tool.tipOffset() * -1.0;
            const Region hit = intersect(stock, sweepAlong({at + c, to + c}, tool.shape()));
            if (!hit.empty() && area(inflate(hit, -0.01)) > 0.005) out.push_back(l);
        }
        at = to;
    }
    return out;
}
std::string mazak(const Job& j, const std::vector<OperationResult>& r) {
    const auto out = runPost(read("posts/mazak-integrex-i450hs.lua"), "mazak", j, r);
    EXPECT_TRUE(out) << (out ? "" : out.error());
    return out ? stripCr(out->text) : std::string();
}
std::size_t count(const std::string& text, const std::string& what) {
    std::size_t n = 0;
    for (std::size_t i = text.find(what); i != std::string::npos; i = text.find(what, i + 1)) ++n;
    return n;
}
}
// Z is in place before X on the way in, and X goes home before Z on the way out. An inside tool that begins or ends inside the
// hole would go through the wall.
TEST(Approach, AnInsideToolGoesInAndOutInFront) {
    for (const bool cycle : {true, false}) for (const int starts : {1, 2}) {
        Job j = threadJob("16IR 1.5 ISO", 30, 1.5, ThreadForm::Metric, 28.376);
        Operation& o = j.operations[0];
        o.limits.zStart = -15; o.limits.zEnd = -35;
        const double hole = 28.376 / 2; // the thread begins in a relief, behind the same hole
        j.work.stock = unite({{{0, hole}, {0, 30}, {-60, 30}, {-60, hole}, {-15, hole}, {-15, 17}, {-4, 17}, {-4, hole}}}, {});
        o.threadCycle = cycle; o.threadStarts = starts;
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "");
        for (const auto& p : r[0].problems) ADD_FAILURE() << p;
        EXPECT_GT(r[0].path.moves.front().to.z, 0);
        EXPECT_GT(r[0].path.moves.back().to.z, 0);
        const std::string t = mazak(j, r);
        for (const auto& l : rapidsThrough(t, j.tools[0], r[0].stockAfter)) ADD_FAILURE() << l << "\n" << t;
        if (cycle && starts == 1) EXPECT_NE(t.find("G0Z-12.\nG276"), std::string::npos) << t; // in front of the thread, as before
    }
    for (const Process process : {Process::Groove, Process::Contour, Process::Rough}) {
        Job j;
        Tool g; g.kind = ToolKind::GrooveInside; g.noseRadius = 0.2; g.width = 3;
        j.tools = {g};
        j.work.stock = cylinderStock(60, 100, 60, 0, 20);
        j.work.part = {{{0, 30}, {0, 50}, {-60, 50}, {-60, 30}, {-30, 30}, {-30, 35}, {-20, 35}, {-20, 30}}};
        j.work.part = unite(j.work.part, {});
        Operation o; o.process = process; o.approach = Approach::Inside; o.depthOfCut = 1;
        o.limits.zStart = -20; o.limits.zEnd = -30;
        j.operations = {o};
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "") << static_cast<int>(process);
        for (const auto& p : r[0].problems) ADD_FAILURE() << p;
        ASSERT_EQ(r[0].path.shown.size(), r[0].path.moves.size());
        const std::string t = mazak(j, r);
        for (const auto& l : rapidsThrough(t, g, r[0].stockAfter)) ADD_FAILURE() << l << "\n" << t;
        EXPECT_LT(revolvedVolume(r[0].stockAfter), revolvedVolume(j.work.stock) - 1000);
    }
}
// Between two operations with the same tool, Z moves first and then X. A collar between them sends the tool home instead.
TEST(Approach, TheSameToolGoesHomeWhenSomethingIsInTheWay) {
    for (const double collar : {29.0, 60.0}) {
        Job j = threadJob("16ER 1.5 ISO", 30, 1.5, ThreadForm::Metric);
        j.work.stock = {{{0, 0}, {0, 15}, {-28, 15}, {-28, collar / 2}, {-32, collar / 2}, {-32, 13}, {-60, 13}, {-60, 15}, {-100, 15}, {-100, 0}}};
        j.work.stock = unite(j.work.stock, {});
        Operation o = j.operations[0];
        o.limits.zStart = -60; o.limits.zEnd = -80;
        j.operations.push_back(o);
        const auto r = calculate(j);
        for (const auto& op : r) { ASSERT_EQ(op.error, ""); for (const auto& p : op.problems) ADD_FAILURE() << p; }
        const std::string t = mazak(j, r);
        EXPECT_EQ(count(t, "M6\n"), collar > 30 ? 3u : 2u) << t; // T0M6 at the end is one of them
        for (const auto& l : rapidsThrough(t, j.tools[0], r[1].stockAfter)) ADD_FAILURE() << l << "\n" << t;
        // Left out, the first one does not count.
        j.operations[0].off = true;
        EXPECT_EQ(count(mazak(j, calculate(j)), "M6\n"), 2u);
    }
}
TEST(Approach, AWayThroughTheWorkIsAProblem) {
    const std::string problem = "The rapid move between the cut and the tool change goes through the stock.";
    const auto told = [&](const OperationResult& r) { return std::ranges::find(r.problems, problem) != r.problems.end(); };
    // The start is behind a collar that is right in front of the thread, so the tool comes down on it.
    Job j = threadJob("16ER 1.5 ISO", 30, 1.5, ThreadForm::Metric);
    j.work.stock = {{{0, 0}, {0, 15}, {-20, 15}, {-20, 40}, {-32, 40}, {-32, 15}, {-80, 15}, {-80, 0}}};
    j.work.stock = unite(j.work.stock, {});
    j.operations[0].limits.zStart = -33; j.operations[0].limits.zEnd = -60;
    EXPECT_TRUE(told(calculate(j)[0]));
    j.operations[0].limits.zStart = -40;
    EXPECT_FALSE(told(calculate(j)[0]));
}
// The same tool at another angle needs a turn of the head, and that is only done at home.
TEST(Approach, ANewAngleOfTheSameToolIsWritten) {
    for (const Side side : {Side::Main, Side::Sub}) {
        Job j;
        Tool a, b; a.bAxis = 90; b = a; b.bAxis = 45;
        j.tools = {a, b, a};
        j.work.stock = cylinderStock(60, 80, 0, 0, 20);
        j.second.stock = j.work.stock;
        j.partLength = j.secondLength = 60;
        Operation o; o.limits.zEnd = -20; o.limits.xMin = 37; o.side = side;
        j.operations = {o, o, o};
        j.operations[1].toolId = 1; j.operations[1].limits.xMin = 34;
        j.operations[2].toolId = 2; j.operations[2].limits.xMin = 31;
        const auto r = calculate(j);
        for (const auto& op : r) ASSERT_EQ(op.error, "");
        const std::string t = mazak(j, r);
        const std::string other = side == Side::Main ? "G0B45." : "G0B135.";
        EXPECT_EQ(count(t, "G0B90.\n"), 2u) << t;
        EXPECT_EQ(count(t, other + "\n"), 1u) << t;
        j.tools[1].bAxis = 90;
        EXPECT_EQ(count(mazak(j, calculate(j)), "G0B90.\n"), 1u); // the same angle goes on as before
    }
}
// At a stop the tool is home and the spindle stands still, and the next operation starts it again.
TEST(Approach, AStopSendsTheToolHome) {
    Job j;
    j.tools = {Tool{}};
    j.work.stock = cylinderStock(60, 80, 0, 0, 20);
    Operation o; o.limits.zEnd = -20; o.limits.xMin = 37;
    j.operations = {o, o};
    j.operations[1].limits.xMin = 34;
    EXPECT_EQ(count(mazak(j, calculate(j)), "M203"), 1u);
    j.operations[0].stop = 2;
    std::string t = mazak(j, calculate(j));
    EXPECT_EQ(count(t, "M203"), 2u) << t;
    EXPECT_NE(t.find("G97\nM205\nG53X0.Y0.\nG53Z0.\n"), std::string::npos) << t;
    EXPECT_NE(t.find("\nM0\n\n( OPERATION 2"), std::string::npos) << t;
    EXPECT_EQ(t.find("M1\nM0"), std::string::npos) << t; // one stop, not two
    j.operations[0].stop = 1;
    t = mazak(j, calculate(j));
    EXPECT_EQ(count(t, "M203"), 2u) << t;
    EXPECT_EQ(t.find("M1\nM1"), std::string::npos) << t;
}

// ---- Holders ---------------------------------------------------------------------------
namespace {
const std::string kHolderHit = "The tool holder hits the workpiece.";
bool holderReported(const std::vector<OperationResult>& r) { return std::ranges::any_of(r, [](const auto& o) { return std::ranges::any_of(o.problems, [](const std::string& p) { return p == kHolderHit || p == "The holder hits the workpiece. The tool has to reach at least %1 further out."; }); }); }
Region holderAt(const Tool& t) { // relative to the tip
    Region r = t.holderShape();
    for (auto& p : r) for (Point& q : p) q = q - t.tipOffset();
    return unite(r, {});
}
}
TEST(Holder, LiesWhereTheStandardSaysIt) {
    Tool t; applyInsertCode(t, "CNMG 120408"); t.style = "L"; t.leadAngle = 95;
    EXPECT_TRUE(t.holderShape().empty()); // unknown measures are not checked
    t.bAxis = 90;
    t.fitHolder(); // PCLNL 2525: 25 mm shank, 32 mm from the tip to the far side
    auto b = bounds(intersect(holderAt(t), rectangle({-500, 500, 50, 100})));
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->zMin, 7, 1e-6);
    EXPECT_NEAR(b->zMax, 32, 1e-6);
    t.bAxis = 0; // along the spindle, outside the work
    t.fitHolder();
    b = bounds(intersect(holderAt(t), rectangle({50, 100, -500, 500})));
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xMin, 7, 1e-6);
    EXPECT_NEAR(b->xMax, 32, 1e-6);
    Tool bar; bar.kind = ToolKind::Inside; applyInsertCode(bar, "DCMT 11T304"); bar.leadAngle = 93; bar.fitHolder();
    b = bounds(intersect(holderAt(bar), rectangle({50, 80, -500, 500}))); // 25 mm bar, 17 mm from the tip to the middle
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xMax, -4.5, 1e-6);
    EXPECT_NEAR(b->xMin, -29.5, 1e-6);
    // Nothing of the holder is ever in front of the cutting edges.
    for (const InsertShape& s : insertShapes()) for (const double axis : {0.0, 45.0, 90.0}) {
        Tool u; applyInsertCode(u, std::string(1, s.letter) + "NMG " + insertSizes(s.letter)[4 % insertSizes(s.letter).size()].code + "0408");
        u.leadAngle = s.letter == 'R' ? 45 : std::min(95.0, 180 - u.tipAngle);
        u.bAxis = axis; u.fitHolder();
        const Region h = holderAt(u);
        ASSERT_FALSE(h.empty()) << s.letter;
        const Box w = *bounds(h);
        EXPECT_GT(w.xMin, u.leadAngle + u.tipAngle > 179 ? -1e-3 : 0) << s.letter << axis;
    }
}
TEST(Holder, NormalWorkGivesNoAlarm) {
    for (const double axis : {0.0, 45.0, 90.0}) {
        Job j = shaftJob();
        applyInsertCode(j.tools[1], "VNMG 160404"); // the length of the insert decides how deep the holder can follow
        j.tools[1].style = "J";
        for (Tool& t : j.tools) { t.bAxis = axis; t.fitHolder(); }
        SCOPED_TRACE(axis);
        expectClean(calculate(j));
    }
    for (const char* code : {"16ER 1.5 ISO", "16IR 1.5 ISO"}) {
        const bool in = code[2] == 'I';
        Job j = threadJob(code, 60, 1.5, ThreadForm::Metric, in ? 58.376 : 0);
        j.tools[0].fitHolder();
        SCOPED_TRACE(code);
        expectClean(calculate(j));
    }
}
TEST(Holder, BarTooThickForTheHoleIsReported) {
    const auto bore = [](double hole, double bar) {
        Job j;
        j.work.stock = cylinderStock(60, 100, hole, 0, 0);
        Tool t; t.kind = ToolKind::Inside; applyInsertCode(t, "DCMT 11T304"); t.leadAngle = 93; t.style = "J"; t.fitHolder();
        t.holderWidth = bar;
        j.tools = {t};
        Operation o; o.approach = Approach::Inside; o.limits.zEnd = -50; o.limits.xMax = hole / 2 + 2; o.depthOfCut = 1;
        j.operations = {o};
        const auto r = calculate(j);
        EXPECT_EQ(r[0].error, "");
        return holderReported(r);
    };
    EXPECT_FALSE(bore(40, 25));
    EXPECT_TRUE(bore(24, 25));  // it meets the other side of the hole
    EXPECT_FALSE(bore(32, 20)); // 17 + 10 mm behind the tip
}
TEST(Compare, TellsWhatIsLeft) {
    const Region part = cylinderStock(50, 40, 0, 0, 0);
    EXPECT_NEAR(leftOver(part, {-10, 22}), 2, 1e-9);
    EXPECT_NEAR(leftOver(part, {-10, 19}), -1, 1e-9);
    EXPECT_NEAR(leftOver(part, {-10, 0}), -10, 1e-9); // the centre line is not a surface
    // 1 mm left on the diameter from Z-20, a groove that is 0.5 too deep, and the bar behind the part.
    Region stock = subtract(cylinderStock(50, 42, 0, 0, 30), rectangle({-20, 1, 20, 30}));
    stock = subtract(stock, rectangle({-12, -10, 19.5, 30}));
    const Comparison c = compare(stock, part);
    EXPECT_NEAR(c.most, 1, 1e-6);
    EXPECT_LE(c.mostAt.z, -20 + 1e-6);
    EXPECT_NEAR(c.least, -0.5, 1e-6);
    EXPECT_TRUE(std::ranges::any_of(c.outline[0], [](const auto& at) { return at.behind; }));
    EXPECT_EQ(compare(part, part).most, 0);
    EXPECT_EQ(compare(stock, {}).most, 0);
}
TEST(Tools, LifeInParts) {
    ToolUse use{2.5};
    EXPECT_EQ(use.parts(15), 6);
    EXPECT_EQ(use.parts(2), 0);
    EXPECT_EQ(use.parts(0), 0);
    Job j = shaftJob();
    const auto r = calculate(j);
    double all = 0;
    for (const auto& x : r) all += x.cuttingTime - x.rapidTime;
    double sum = 0;
    for (const Tool& t : j.tools) sum += toolUse(j, r, t).cutting;
    EXPECT_GT(sum, 0);
    EXPECT_NEAR(sum, all, 1e-9);
}
TEST(Tools, SameNumberForTwoTools) {
    Job j = shaftJob();
    ASSERT_GE(j.operations.size(), 2u);
    Tool other = j.tools[static_cast<std::size_t>(j.operations[0].toolId)];
    j.operations.resize(2);
    j.operations[1] = j.operations[0];
    j.operations[1].toolId = static_cast<int>(j.tools.size());
    const auto told = [](const OperationResult& r) { return std::ranges::any_of(r.problems, [](const std::string& p) { return p.starts_with("Another tool in the program has the same number"); }); };
    other.bAxis += 45; // the same tool at another angle
    j.tools.push_back(other);
    EXPECT_FALSE(told(calculate(j)[1]));
    j.tools.back().noseRadius += 0.4;
    EXPECT_TRUE(told(calculate(j)[1]));
    j.tools.back().suffix += 1;
    EXPECT_FALSE(told(calculate(j)[1]));
    // Tools that turn around their own axis
    Tool small;
    small.kind = ToolKind::Mill; small.number = 9; small.diameter = 10; small.setMillForm(MillForm::End); small.fitHolder();
    Operation hole;
    hole.process = Process::Holes; hole.depth = 5; hole.rpm = 1000; hole.mill.feed = 100; hole.mill.holes = {{0, 0}};
    const auto two = [&](Tool a, Tool b) { j.tools = {std::move(a), std::move(b)}; j.operations = {hole, hole}; j.operations[1].toolId = 1; return told(calculate(j)[1]); };
    Tool large = small, tap = small, coarse, drill = small, flat;
    large.diameter = 20; large.setMillForm(MillForm::End); large.fitHolder();
    EXPECT_TRUE(two(small, large));
    EXPECT_FALSE(two(small, small));
    large.suffix = 2;
    EXPECT_FALSE(two(small, large));
    tap.setMillForm(MillForm::Tap); tap.pitchMin = tap.pitchMax = 1.25;
    coarse = tap; coarse.pitchMin = coarse.pitchMax = 1.5;
    EXPECT_TRUE(two(tap, coarse));
    drill.kind = ToolKind::Drill; drill.pointAngle = 140;
    flat = drill; flat.pointAngle = 180;
    EXPECT_TRUE(two(drill, flat));
}
// Faced towards the centre, the spindle turns faster and faster until it may not turn faster.
TEST(Simulation, TheTimeOfAFacingCut) {
    Operation o;
    o.css = true; o.cuttingSpeed = 200; o.maxRpm = 1200;
    const auto minutes = [&](double to) { return moveMinutes(o, {0, 50}, {MoveKind::Feed, {0, to}, {}, false, 0.2}, 30); };
    const auto sum = [&](double to) { double t = 0; const int n = 20000; for (int i = 0; i < n; ++i) { const double x = 50 + (to - 50) * (i + 0.5) / n; t += (50 - to) / n / (0.2 * std::min(1200.0, 200000 / (2 * std::numbers::pi * x))); } return t; };
    EXPECT_NEAR(minutes(0), 0.2516, 1e-4);
    for (const double to : {0., 10., 26.5, 27., 40.}) EXPECT_NEAR(minutes(to), sum(to), 1e-5) << to;
}
TEST(Holder, SmallestHoleForABar) {
    Tool bar;
    bar.kind = ToolKind::Inside;
    applyInsertCode(bar, "CCMT 09T308");
    bar.fitHolder(); // 25 mm, and 17 mm from the tip to its middle
    EXPECT_NEAR(bar.smallestHole(), 29.5, 1e-9);
    Job j;
    j.partLength = 60;
    j.work.stock = cylinderStock(60, 80, 30, 0, 0);
    j.work.part = cylinderStock(60, 80, 36, 0, 0);
    j.tools = {bar};
    Operation o;
    o.process = Process::Contour;
    o.approach = Approach::Inside;
    o.limits.zEnd = -40;
    j.operations = {o};
    const std::string problem = "The hole is smaller than the smallest one this bar can work in.";
    const auto warned = [&] { const auto r = calculate(j); EXPECT_TRUE(r[0].error.empty()) << r[0].error; return std::ranges::find(r[0].problems, problem) != r[0].problems.end(); };
    EXPECT_FALSE(warned());
    j.tools[0].minHole = 40; // what the maker says
    EXPECT_TRUE(warned());
    j.tools[0].minHole = 36;
    EXPECT_FALSE(warned());
    j.tools[0].kind = ToolKind::Outside;
    EXPECT_EQ(j.tools[0].smallestHole(), 0);
    // A groove is cut from the hole that is there.
    Tool g;
    g.kind = ToolKind::GrooveInside;
    g.noseRadius = 0.2;
    g.width = 3;
    g.minHole = 32;
    j.tools[0] = g;
    j.work.part = subtract(j.work.stock, Region{{{-30, 15}, {-20, 15}, {-20, 20}, {-30, 20}}});
    j.operations[0].process = Process::Groove;
    j.operations[0].limits = {-20, -30, 15, 20};
    EXPECT_TRUE(warned());
    j.tools[0].minHole = 30;
    EXPECT_FALSE(warned());
}
TEST(Holder, ReachIsChecked) {
    // Parting: a blade that reaches 20 mm cannot part a 65 mm bar, but it can part a 30 mm one.
    const auto part = [](double dia, double reach) {
        Job j;
        j.work.stock = cylinderStock(50, dia, 0, 0, 40);
        Tool t; t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = reach; t.bAxis = 90; t.fitHolder();
        j.tools = {t};
        Operation o; o.process = Process::CutOff; o.limits.zEnd = -50; o.feed = 0.1;
        j.operations = {o};
        return holderReported(calculate(j));
    };
    EXPECT_FALSE(part(30, 20));
    EXPECT_TRUE(part(65, 20));
    EXPECT_FALSE(part(65, 35));
    const auto drill = [](double depth) {
        Job j;
        j.work.stock = cylinderStock(100, 80, 0, 0, 0);
        Tool t; t.kind = ToolKind::Drill; t.diameter = 20; t.edgeLength = 60; t.noseRadius = 0; t.fitHolder();
        j.tools = {t};
        Operation o; o.process = Process::Drill; o.depth = depth; o.css = false;
        j.operations = {o};
        return holderReported(calculate(j));
    };
    EXPECT_FALSE(drill(50));
    EXPECT_TRUE(drill(70));
}
TEST(Holder, MountHitsAHighCollar) {
    Job j;
    j.work = makeWorkpiece({{line(0, 0, 0, 40), line(0, 40, -40, 40), line(-40, 40, -40, 120), line(-40, 120, -60, 120), line(-60, 120, -60, 0), line(-60, 0, 0, 0)}}, {});
    j.work.stock = unite(rectangle({-60, -40, 0, 60}), rectangle({-41, 0, 0, 22}));
    Tool t; applyInsertCode(t, "CNMG 120408"); t.style = "L"; t.leadAngle = 95; t.bAxis = 90; t.fitHolder(); t.holderLength = 45;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.limits.zEnd = -40; o.limits.xMax = 25;
    j.operations = {o};
    EXPECT_FALSE(holderReported(calculate(j)));
    j.tools[0].holderLength = 30;
    j.tools[0].mountDiameter = 100;
    EXPECT_TRUE(holderReported(calculate(j)));
    j.operations[0].side = Side::Main;
    EXPECT_TRUE(holderHits(j.tools[0], {-39, 21}, j.work.stock));
    EXPECT_FALSE(holderHits(j.tools[0], {20, 21}, j.work.stock));
}

TEST(CentreDrill, StandardSizesMakeTheirHole) {
    for (const char form : {'A', 'B', 'R'}) {
        const auto sizes = centreDrillSizes(form);
        ASSERT_EQ(sizes.size(), form == 'A' ? 14u : 11u);
        for (const CentreDrillSize& c : sizes) {
            SCOPED_TRACE(testing::Message() << form << c.pilot);
            Tool t;
            ASSERT_TRUE(setCentreDrill(t, form, c.pilot));
            EXPECT_EQ(t.problem(), "");
            EXPECT_DOUBLE_EQ(centreMouthOf(t), c.mouth);
            const double depth = t.centreDepth(c.mouth);
            EXPECT_NEAR(t.centreMouth(depth), c.mouth, 1e-6);
            Job j;
            j.work.stock = cylinderStock(60, 40, 0, 0, 0);
            j.tools = {t};
            Operation o;
            o.process = Process::Drill; o.depth = depth; o.css = false;
            j.operations = {o};
            const auto r = calculate(j);
            ASSERT_TRUE(r[0].error.empty()) << r[0].error;
            EXPECT_TRUE(r[0].problems.empty()) << r[0].problems[0];
            const auto hole = [&](double z) { return bounds(intersect(r[0].stockAfter, rectangle({z - 1e-3, z, 0, 40})))->xMin * 2; };
            EXPECT_NEAR(hole(0), c.mouth, 0.01);
            EXPECT_NEAR(hole(-(depth - c.pilot * 0.35)), c.pilot, 0.02); // the pilot behind the cone is still narrow
            EXPECT_NEAR(bounds(subtract(j.work.stock, r[0].stockAfter))->zMin, -depth, 1e-3);
        }
    }
    Tool t;
    EXPECT_FALSE(setCentreDrill(t, 'A', 2.2));
    setCentreDrill(t, 'A', 2.5);
    t.bodyDiameter = 2;
    EXPECT_NE(t.problem(), "");
}

// Beside the shape, with the nose centre on it, and on the other side of it: the face ends one nose radius further in each time.
TEST(Turning, SideOfTheShape) {
    for (const Process process : {Process::Rough, Process::Contour}) {
        double before = 0;
        for (const int side : {0, 1, 2}) {
            SCOPED_TRACE(testing::Message() << int(process) << " side " << side);
            Job j;
            j.work.part = rectangle({-50, 0, 0, 20});
            j.work.stock = rectangle({-50, 2, 0, 25});
            Tool t;
            applyInsertCode(t, "CNMG 120408");
            j.tools = {t};
            Operation o;
            o.process = process; o.approach = Approach::Face; o.onLine = side == 1; o.within = side == 2; o.depthOfCut = 1; o.finishPass = false;
            o.limits.zEnd = 0; o.endByMarker = true; o.markerB = {0, 20};
            o.line = {{{0, 0}, {0, 20}, {}, false}};
            j.operations = {o};
            const auto r = calculate(j);
            ASSERT_TRUE(r[0].error.empty()) << r[0].error;
            EXPECT_TRUE(r[0].problems.empty()) << r[0].problems[0];
            const double front = bounds(intersect(r[0].stockAfter, rectangle({-50, 5, 8, 12})))->zMax;
            EXPECT_NEAR(front, side ? before - 0.8 : 0.0, 0.01);
            before = front;
        }
    }
}

TEST(Tools, TheRowThatSaysTheMostIsUsed) {
    Tool t;
    EXPECT_EQ(t.dataFor(1, 0), nullptr);
    t.data = {{-1, -1, 100}, {-1, 0, 110}, {1, -1, 120}, {1, 0, 130}, {2, 0, 0}};
    EXPECT_EQ(t.dataFor(1, 0)->speed, 130);
    EXPECT_EQ(t.dataFor(1, 1)->speed, 120);
    EXPECT_EQ(t.dataFor(2, 0)->speed, 110); // a row without a speed does not count
    EXPECT_EQ(t.dataFor(2, 1)->speed, 100);
}
