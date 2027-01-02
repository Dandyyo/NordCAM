#include "core/milling.hpp"
#include "core/offset.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
Profile polygon(std::vector<Point> c) { Profile p; for (std::size_t i = 0; i < c.size(); ++i) p.push_back({c[i], c[(i + 1) % c.size()], {}, false}); return p; }
Profile rectangleOf(double x0, double y0, double x1, double y1) { return polygon({{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}); }
Profile ring(double r, Point c = {}) { return {{{c.z + r, c.x}, {c.z - r, c.x}, c, true}, {{c.z - r, c.x}, {c.z + r, c.x}, c, true}}; }
Tool mill(double d, MillForm form = MillForm::End) {
    Tool t;
    t.number = 8;
    t.name = "END MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(form);
    t.fitHolder();
    return t;
}
Operation rough(std::vector<Profile> shapes, double depth) {
    Operation o;
    o.process = Process::MillRough;
    o.depth = depth;
    o.depthOfCut = 5;
    o.clearance = 3;
    o.finishStock = 0;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.mill.sideStep = 5;
    o.mill.shapes = std::move(shapes);
    return o;
}
Job plate(std::vector<Tool> tools, std::vector<Operation> ops) { // 100 x 80 x 20 with the zero in the middle of the top
    Job j;
    j.machine = fanucMill();
    j.partLength = 20;
    j.blocks[0] = Box3{-50, 50, -40, 40, -20, 0};
    j.work.part = rectangle({-20, 0, 0, 50});
    j.work.stock = cylinderStock(20, 130, 0, 0, 0);
    j.tools = std::move(tools);
    j.operations = std::move(ops);
    return j;
}
Job bar(std::vector<Tool> tools, std::vector<Operation> ops) { // 100 across and 100 long
    Job j;
    j.machine = integrexMachine();
    j.partLength = 100;
    j.work.part = j.work.stock = cylinderStock(100, 100, 0, 0, 0);
    j.tools = std::move(tools);
    j.operations = std::move(ops);
    return j;
}
std::string post(const Job& j, const char* file) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/" + file, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    const auto r = runPost(s.str(), file, j, calculate(j));
    return r ? r->text : "ERROR " + r.error();
}
std::string all(const auto& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
double removed(const OperationResult& r) { return r.solidBefore->volume() - r.solidAfter->volume(); }
// How near the centre of the tool comes to a wall while it cuts.
double nearest(const OperationResult& r, const std::vector<Profile>& walls) {
    double d = 1e9;
    for (const auto& s : r.path.stations) { Point3 at = s.moves[0].to; for (const auto& m : s.moves) { if (m.kind != MoveKind::Rapid && m.to.z < 0) for (const Point3 p : millPoints(at, m)) for (const Profile& w : walls) d = std::min(d, distanceTo(w, {p.x, p.y})); at = m.to; } }
    return d;
}
double corners(double r, int n) { return n * (1 - kPi / 4) * r * r; }
} // namespace

TEST(MillRough, PocketInRings) {
    const std::vector<Profile> shape{rectangleOf(-30, -20, 30, 20)};
    for (const RoughWay way : {RoughWay::Rings, RoughWay::Inwards, RoughWay::Rows}) {
        Operation o = rough(shape, 10);
        o.mill.way = way;
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "") << static_cast<int>(way);
        const double want = (60 * 40 - corners(5, 4)) * 10;
        EXPECT_NEAR(removed(r[0]), want, want * 0.01) << static_cast<int>(way);
        EXPECT_NEAR(nearest(r[0], shape), 5, 0.01);
        // Down in a spiral, once for each depth.
        int rapids = 0, straight = 0;
        Point3 at = r[0].path.stations[0].moves[0].to;
        for (const auto& m : r[0].path.stations[0].moves) { rapids += m.kind == MoveKind::Rapid; straight += m.kind == MoveKind::Feed && m.to.z < at.z - 0.1; at = m.to; }
        EXPECT_LE(rapids, 8) << static_cast<int>(way);
        EXPECT_EQ(straight, 0) << static_cast<int>(way);
    }
}
TEST(MillRough, ClimbsTowardsTheWall) {
    Operation o = rough({ring(25)}, 5);
    for (const bool climb : {true, false}) {
        o.mill.climb = climb;
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        const auto& moves = r[0].path.stations[0].moves;
        // The last round lies along the wall, and with the clock-wise tool it climbs against the clock.
        double turned = 0;
        Point3 at = moves[0].to;
        for (const auto& m : moves) { if (m.centre && std::hypot(m.to.x, m.to.y) > 19.9) for (const Point3 p : millPoints(at, m)) { turned += at.x * p.y - at.y * p.x; at = p; } at = m.to; }
        EXPECT_GT(climb ? turned : -turned, 100);
        // Arcs come back as arcs.
        EXPECT_LT(moves.size(), 60u);
    }
}
TEST(MillRough, IslandsAndNarrowPlaces) {
    const std::vector<Profile> shape{rectangleOf(-40, -25, 40, 25), ring(8, {-12, 3}), rectangleOf(10, -8, 22, 12)};
    Operation o = rough(shape, 5);
    o.finishStock = 0.3;
    const auto r = calculate(plate({mill(8)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_NEAR(nearest(r[0], shape), 4.3, 0.01);
    const double want = (80 * 50 - kPi * 64 - 12 * 20 - 0.3 * (260 + 2 * kPi * 8 + 64)) * 5;
    EXPECT_NEAR(removed(r[0]), want, want * 0.015);
    // Two rooms with a passage that is too narrow: both are cleared, and it says so.
    o = rough({polygon({{-40, -15}, {-5, -15}, {-5, -3}, {5, -3}, {5, -15}, {40, -15}, {40, 15}, {5, 15}, {5, 3}, {-5, 3}, {-5, 15}, {-40, 15}})}, 5);
    const auto two = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(two[0].error, "");
    EXPECT_EQ(all(two[0].problems), "");
    EXPECT_NE(all(two[0].path.notes).find("too large for a part"), std::string::npos);
    EXPECT_GT(removed(two[0]), (2 * 35 * 30 - corners(5, 8)) * 5 * 0.99);
}
TEST(MillRough, WideStepsLeaveNothing) {
    for (const double step : {6.0, 8.0, 9.5}) {
        Operation o = rough({rectangleOf(-31, -20, 30, 20)}, 4);
        o.mill.sideStep = step;
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        const double want = (61 * 40 - corners(5, 4)) * 4;
        EXPECT_NEAR(removed(r[0]), want, want * 0.01) << step;
    }
}
TEST(MillRough, TheRidgesOfACornerRadiusAreTaken) {
    // The rings end with one that is nearer to the next than the tool is wide, but not as near as its flat bottom.
    Tool t = mill(20, MillForm::Bull);
    t.mill.corner = 3;
    for (const RoughWay way : {RoughWay::Rings, RoughWay::Inwards, RoughWay::Rows}) {
        Operation o = rough({rectangleOf(-40, -29.9, 40, 29.9)}, 4);
        o.mill.way = way;
        o.mill.sideStep = 10;
        const auto r = calculate(plate({t}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        for (double x = -25; x <= 25; x += 2.5) for (double y = -19; y <= 19; y += 0.5) EXPECT_FALSE(r[0].solidAfter->contains({x, y, -3.8})) << x << " " << y << " " << static_cast<int>(way);
    }
}
TEST(MillRough, WithoutAWallTheRingsFollowTheEdge) {
    // A round flat with its edge open, on stock of the same size, a little larger and a lot larger.
    for (const double radius : {30.0, 38.0, 50.0}) {
        Operation o = rough({ring(30)}, 1);
        o.mill.open = o.mill.shapes[0];
        o.mill.sideStep = 4;
        Job j = bar({mill(16)}, {o});
        j.work.part = j.work.stock = cylinderStock(100, 2 * radius, 0, 0, 0);
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "") << radius;
        EXPECT_LT(millMoves(r[0].path), 400) << radius;
        for (double x = 0; x < 29.5; x += 0.5) EXPECT_FALSE(r[0].solidAfter->contains({x, 0, -0.5})) << x << " " << radius;
        // Each ring as far from the one before as the stepover, and never a whole radius.
        std::vector<double> rings;
        Point3 at{};
        for (const auto& m : r[0].path.stations[0].moves) { if (m.kind == MoveKind::Arc && m.to.z < 0) rings.push_back(std::hypot(m.to.x, m.to.y)); at = m.to; }
        std::ranges::sort(rings);
        for (std::size_t i = 1; i < rings.size(); ++i) EXPECT_LT(rings[i] - rings[i - 1], 4.2) << radius;
        EXPECT_GT(rings.size(), 6u);
    }
}
TEST(MillRough, NarrowPlacesWithoutAWallAreCutToo) {
    // An arm that is narrower than the rings leave room for, on a flat with all its sides open.
    Tool t = mill(25, MillForm::Shoulder);
    t.mill.corner = 0.8;
    Operation o = rough({polygon({{-45, -25}, {5, -25}, {5, -5}, {45, -5}, {45, 5}, {5, 5}, {5, 25}, {-45, 25}})}, 1);
    o.mill.open = o.mill.shapes[0];
    o.mill.sideStep = 17.5;
    for (const RoughWay way : {RoughWay::Rings, RoughWay::Inwards}) {
        o.mill.way = way;
        const auto r = calculate(plate({t}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        for (double x = -44; x <= 44; x += 2) for (const double y : {-4.0, 0.0, 4.0}) EXPECT_FALSE(r[0].solidAfter->contains({x, y, -0.5})) << x << " " << y << " " << static_cast<int>(way);
    }
}
TEST(MillRough, OpenSideIsEnteredFromOutside) {
    // Drawn to the edge of the plate: that side is open when it is asked for.
    Operation o = rough({rectangleOf(10, -15, 50, 15)}, 5);
    o.mill.openEdges = true;
    const auto r = calculate(plate({mill(12)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const double want = (40 * 30 - corners(6, 2)) * 5;
    EXPECT_NEAR(removed(r[0]), want, want * 0.01);
    for (const auto& m : r[0].path.stations[0].moves) EXPECT_LT(m.to.x, 50 + 6 + 2.1);
    Point3 at{0, 0, 100};
    for (const auto& m : r[0].path.stations[0].moves) { if (m.to.z < -1 && at.z > -1) { EXPECT_GT(m.to.x, 55.9); } at = m.to; }
    // A side that is said to be open, in the middle of the stock.
    Operation own = rough({rectangleOf(-20, -15, 20, 15)}, 5);
    own.mill.open = {{{20, -15}, {20, 15}, {}, false}};
    const auto k = calculate(plate({mill(10)}, {own}));
    ASSERT_EQ(k[0].error, "");
    EXPECT_GT(removed(k[0]), (40 * 30 - corners(5, 2)) * 5);
}
TEST(MillRough, ClosedShapeKeepsTheToolInside) {
    // A shape without open sides is closed, also where it lies at the edge of the stock or a little past it.
    for (const Process p : {Process::MillRough, Process::MillDynamic}) for (const double x : {50.0, 53.0}) {
        Operation o = rough({rectangleOf(0, -15, x, 15)}, 5);
        o.process = p;
        if (p == Process::MillDynamic) o.mill.sideStep = 1.5;
        const auto r = calculate(plate({mill(12)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        for (const auto& m : r[0].path.stations[0].moves) { EXPECT_LT(m.to.x, x - 5.99); EXPECT_GT(m.to.x, 5.99); EXPECT_LT(std::abs(m.to.y), 9.01); }
        if (x == 50) { EXPECT_NEAR(removed(r[0]), (50 * 30 - corners(6, 4)) * 5, 60); }
    }
}
TEST(MillRough, ThreeSidesOfAir) {
    // Only the side at the back has a wall. The three others are open whichever way they are drawn, in the middle of the
    // stock and at its edge, and the tool goes past them and past the corners between them.
    const Point a{-20, -15}, b{20, -15}, c{20, 15}, d{-20, 15};
    for (const Process p : {Process::MillRough, Process::MillDynamic}) for (const bool turned : {false, true}) for (const bool edge : {false, true}) {
        Operation o = rough({polygon({a, b, c, d})}, 5);
        o.process = p;
        if (p == Process::MillDynamic) o.mill.sideStep = 1.5;
        const auto side = [&](Point from, Point to) { o.mill.open.push_back(turned ? Segment{to, from, {}, false} : Segment{from, to, {}, false}); };
        side(a, b); side(b, c); side(c, d);
        Job j = plate({mill(10)}, {o});
        if (edge) j.blocks[0] = Box3{-50, 20, -40, 40, -20, 0};
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        const std::string at = std::string(p == Process::MillDynamic ? "dynamic" : "rough") + (turned ? " turned" : "") + (edge ? " edge" : "");
        // All of it, and nothing behind the wall.
        double x = -1e9, y0 = 1e9, y1 = -1e9, back = 1e9;
        Point3 was{};
        for (const auto& m : r[0].path.stations[0].moves) { if (m.kind != MoveKind::Rapid && m.to.z < 0) for (const Point3 q : millPoints(was, m)) { x = std::max(x, q.x); back = std::min(back, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); } was = m.to; }
        EXPECT_GT(x, 19.9) << at;
        EXPECT_GT(y1, 14.9) << at;
        EXPECT_LT(y0, -14.9) << at;
        EXPECT_NEAR(back, -15, 0.02) << at;
        const Solid& left = *r[0].solidAfter;
        for (const Point q : {Point{-19, -14}, Point{-19, 14}, Point{19, -14}, Point{19, 14}, Point{0, 0}}) { EXPECT_FALSE(left.contains({q.z, q.x, -4.5})) << at << " " << q.z << " " << q.x; EXPECT_TRUE(left.contains({q.z, q.x, -5.5})) << at; }
        EXPECT_TRUE(left.contains({-21, 0, -0.5})) << at;
    }
}
TEST(MillRough, HexagonOnTheEndOfABar) {
    std::vector<Point> c;
    for (int i = 0; i < 6; ++i) c.push_back({40 * std::cos(i * kPi / 3), 40 * std::sin(i * kPi / 3)});
    Operation o = rough({polygon(c)}, 12);
    o.mill.area = RoughArea::Outside;
    o.mill.sideStep = 8;
    const auto r = calculate(bar({mill(16)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const double want = (kPi * 2500 - 1.5 * std::sqrt(3.0) * 1600) * 12;
    EXPECT_NEAR(removed(r[0]), want, want * 0.01);
    EXPECT_NEAR(nearest(r[0], o.mill.shapes), 8, 0.01);
}
TEST(MillRough, FacesTheWholeStock) {
    for (const RoughWay way : {RoughWay::Rings, RoughWay::Rows, RoughWay::OneWay}) {
        Operation o = rough({}, 2);
        o.mill.area = RoughArea::Face;
        o.mill.way = way;
        o.mill.sideStep = 14;
        const auto r = calculate(plate({mill(20)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "") << static_cast<int>(way);
        EXPECT_NEAR(removed(r[0]), 100 * 80 * 2, 100 * 80 * 2 * 0.01) << static_cast<int>(way);
        const auto b = calculate(bar({mill(20)}, {o}));
        ASSERT_EQ(b[0].error, "");
        EXPECT_NEAR(removed(b[0]), kPi * 2500 * 2, kPi * 2500 * 2 * 0.01) << static_cast<int>(way);
    }
}
TEST(MillRough, AFaceMillIsAsWideAsItsFlatBottom) { // not as its teeth, which lean
    Operation o = rough({}, 1);
    o.depthOfCut = 1;
    o.mill.area = RoughArea::Face;
    o.mill.way = RoughWay::Rows;
    o.mill.sideStep = 42;
    for (const Job& j : {plate({mill(50, MillForm::Face)}, {o}), bar({mill(50, MillForm::Face)}, {o})}) {
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        const double want = j.blocks.empty() || !j.blocks[0] ? kPi * 2500 : 100 * 80;
        EXPECT_NEAR(removed(r[0]), want, want * 0.01);
    }
    o.mill.sideStep = 55;
    EXPECT_NE(all(calculate(plate({mill(50, MillForm::Face)}, {o}))[0].problems).find("leaves ridges"), std::string::npos);
}
TEST(MillRough, FlatOnTheSideInDepths) {
    // 60 long from the front, down to 40 from the centre. The chord is wider the deeper it goes.
    Operation o = rough({rectangleOf(0, -40, 60, 40)}, 10);
    o.mill.plane = MillPlane::Around;
    o.mill.top = 50;
    o.mill.count = 2;
    o.mill.sideStep = 10;
    const auto r = calculate(bar({mill(16)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const double half = std::acos(40.0 / 50), segment = 2500 * (half - std::sin(half) * std::cos(half));
    // The wall at the end has the corners of the tool where it meets the open sides outside the bar, so all of it goes.
    EXPECT_NEAR(removed(r[0]), 2 * segment * 60, 2 * segment * 60 * 0.015);
}
TEST(MillRough, RestOfALargerTool) {
    const std::vector<Profile> shape{rectangleOf(-30, -20, 30, 20)};
    Operation first = rough(shape, 5), rest = first;
    first.mill.sideStep = 10;
    rest.toolId = 1;
    rest.mill.before = 20;
    rest.mill.sideStep = 3;
    Tool other = mill(6);
    other.number = 9;
    const auto r = calculate(plate({mill(20), other}, {first, rest}));
    ASSERT_EQ(r[0].error, "");
    ASSERT_EQ(r[1].error, "");
    EXPECT_EQ(all(r[1].problems), "");
    EXPECT_NEAR(removed(r[1]), (corners(10, 4) - corners(3, 4)) * 5, corners(10, 4) * 5 * 0.06);
    // It only works in the corners.
    for (const auto& m : r[1].path.stations[0].moves) if (m.to.z < 0) { EXPECT_GT(std::abs(m.to.x), 15); EXPECT_GT(std::abs(m.to.y), 5); }
    rest.mill.before = 0;
    EXPECT_LT(r[1].cuttingTime, 0.5 * calculate(plate({mill(20), other}, {first, rest}))[1].cuttingTime);
}
TEST(MillRough, WaysDown) {
    Operation o = rough({rectangleOf(-30, -6, 30, 6)}, 6);
    o.mill.sideStep = 3;
    const auto down = [&](RoughEntry e, bool centre = true) {
        o.mill.entry = e;
        Tool t = mill(10);
        t.mill.centre = centre;
        return calculate(plate({t}, {o}))[0];
    };
    // Too narrow for a spiral, so it ramps along the slot.
    const OperationResult a = down(RoughEntry::Auto, false);
    ASSERT_EQ(a.error, "");
    EXPECT_EQ(all(a.problems), "");
    Point3 at = a.path.stations[0].moves[0].to;
    for (const auto& m : a.path.stations[0].moves) { if (m.kind != MoveKind::Rapid && m.to.z < -0.01 && at.z > m.to.z + 1e-6) { EXPECT_LT((at.z - m.to.z) / std::hypot(m.to.x - at.x, m.to.y - at.y), std::tan(radians(o.mill.rampAngle)) + 1e-3); } at = m.to; }
    EXPECT_NE(all(down(RoughEntry::Straight, false).problems).find("cannot go straight down"), std::string::npos);
    // In a hole that is there already.
    Operation hole;
    hole.process = Process::Holes;
    hole.depth = 6;
    hole.clearance = 3;
    hole.rpm = 1000;
    hole.mill.holes = {{20, 0}};
    Tool drill;
    drill.kind = ToolKind::Drill;
    drill.diameter = 11;
    drill.fitHolder();
    o.toolId = 1;
    o.mill.entry = RoughEntry::Hole;
    o.mill.holeX = 20;
    Tool t = mill(10);
    t.mill.centre = false;
    const auto r = calculate(plate({drill, t}, {hole, o}));
    ASSERT_EQ(r[1].error, "");
    EXPECT_EQ(all(r[1].problems), "");
}
TEST(MillRough, IsWrittenForBothMachines) {
    Operation o = rough({rectangleOf(-20, -10, 20, 10)}, 5);
    const std::string f = post(plate({mill(10)}, {o}), "fanuc-3-axis.lua");
    EXPECT_NE(f.find("ROUGHING"), std::string::npos) << f;
    o.mill.count = 3;
    const std::string m = post(bar({mill(10)}, {o}), "mazak-integrex-i450hs.lua");
    EXPECT_NE(m.find("MILL ROUGH"), std::string::npos) << m;
    EXPECT_NE(m.find("M98H"), std::string::npos) << m;
    EXPECT_NE(m.find("G3"), std::string::npos) << m;
}
TEST(MillRough, SaysWhatIsMissing) {
    const auto error = [](Operation o, double d = 10) { return calculate(plate({mill(d)}, {o}))[0].error; };
    EXPECT_NE(error(rough({}, 5)), "");
    EXPECT_NE(error(rough({{{{0, 0}, {10, 0}, {}, false}}}, 5)).find("closed"), std::string::npos);
    EXPECT_NE(error(rough({rectangleOf(0, 0, 8, 8)}, 5)).find("no room"), std::string::npos);
    Operation o = rough({rectangleOf(0, 0, 30, 30)}, 5);
    o.mill.sideStep = 11;
    EXPECT_NE(error(o), "");
    o.mill.sideStep = 5;
    o.mill.before = 8;
    EXPECT_NE(error(o), "");
}
TEST(MillRough, StartsAboveTheSurface) {
    // The surface is 4 mm down in the stock, so the first cuts are over it.
    Operation o = rough({rectangleOf(-30, -20, 30, 20)}, 6);
    o.mill.top = -4;
    const auto low = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(low[0].error, "");
    o.mill.above = 4;
    EXPECT_EQ(millLevels(o, mill(10)), (std::vector<double>{1, 6})); // 10 mm in two cuts
    for (const Process p : {Process::MillRough, Process::MillDynamic, Process::MillContour}) {
        Operation n = o;
        n.process = p;
        if (p == Process::MillDynamic) n.mill.sideStep = 1;
        if (p == Process::MillContour) { n.line = n.mill.shapes[0]; n.within = true; n.depthOfCut = 3; }
        const auto r = calculate(plate({mill(10)}, {n}));
        ASSERT_EQ(r[0].error, "") << static_cast<int>(p);
        EXPECT_EQ(all(r[0].problems), "") << static_cast<int>(p);
        EXPECT_NEAR(r[0].path.retract, 3, 1e-9);
        EXPECT_NEAR(r[0].path.bottom, -10, 1e-9);
        double first = 1e9; // the height of the first move across at cutting depth
        Point3 at = r[0].path.stations[0].moves[0].to;
        for (const auto& m : r[0].path.stations[0].moves) { if (m.kind != MoveKind::Rapid && std::abs(m.to.z - at.z) < 1e-9) { first = m.to.z; break; } at = m.to; }
        EXPECT_LT(first, 0);
        EXPECT_GT(first, -6) << static_cast<int>(p);
        if (p != Process::MillContour) { EXPECT_NEAR(removed(r[0]), (60 * 40 - corners(5, 4)) * 10, 260) << static_cast<int>(p); }
    }
    Operation spiral = o;
    spiral.process = Process::MillContour;
    spiral.line = o.mill.shapes[0];
    spiral.within = spiral.mill.spiral = true;
    const auto r = calculate(plate({mill(10)}, {spiral}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_NEAR(r[0].path.bottom, -10, 1e-9);
    // Own depths can lie over the surface too, but not over the start.
    o.mill.depths = {-2, 3, 6};
    EXPECT_EQ(calculate(plate({mill(10)}, {o}))[0].error, "");
    o.mill.depths = {-5, 6};
    EXPECT_NE(calculate(plate({mill(10)}, {o}))[0].error, "");
}
TEST(MillRough, EntryAndExitAlongTheWall) {
    const std::vector<Profile> pocket{rectangleOf(-30, -20, 30, 20)}, round{ring(25)}, boss{rectangleOf(-20, -15, 20, 15)};
    struct Case { std::vector<Profile> shape; RoughArea area; RoughWay way; bool climb; };
    for (const Case& c : {Case{pocket, RoughArea::Inside, RoughWay::Rings, true}, Case{pocket, RoughArea::Inside, RoughWay::Rings, false}, Case{pocket, RoughArea::Inside, RoughWay::Rows, true}, Case{pocket, RoughArea::Inside, RoughWay::OneWay, true}, Case{pocket, RoughArea::Inside, RoughWay::Inwards, true},
                          Case{round, RoughArea::Inside, RoughWay::Rings, true}, Case{boss, RoughArea::Outside, RoughWay::Rings, true}, Case{boss, RoughArea::Outside, RoughWay::Rings, false}}) {
        const std::string name = std::to_string(static_cast<int>(c.area)) + " " + std::to_string(static_cast<int>(c.way)) + " " + std::to_string(c.climb) + " " + std::to_string(c.shape[0].size());
        Operation o = rough(c.shape, 5);
        o.mill.area = c.area;
        o.mill.way = c.way;
        o.mill.climb = c.climb;
        const auto without = calculate(plate({mill(10)}, {o}));
        o.entry = {true, 3, 90, 2};
        o.exit = {true, 4, 60, 1};
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "") << name;
        EXPECT_EQ(all(r[0].problems), "") << name;
        EXPECT_EQ(r[0].path.notes, without[0].path.notes) << name;
        EXPECT_NEAR(removed(r[0]), removed(without[0]), 0.005 * removed(without[0])) << name;
        EXPECT_NEAR(nearest(r[0], c.shape), 5, 0.01) << name;
        // One arc onto the wall and one off it. They touch it, and their other end is clear of it.
        int in = 0, out = 0;
        const auto& moves = r[0].path.stations[0].moves;
        for (std::size_t i = 1; i < moves.size(); ++i) {
            if (!moves[i].centre) continue;
            const Point3 a = moves[i - 1].to, b = moves[i].to, k = *moves[i].centre;
            const double radius = std::hypot(b.x - k.x, b.y - k.y), da = distanceTo(c.shape[0], {a.x, a.y}), db = distanceTo(c.shape[0], {b.x, b.y});
            const double turn = degrees(std::acos(std::clamp(((a.x - k.x) * (b.x - k.x) + (a.y - k.y) * (b.y - k.y)) / (radius * radius), -1.0, 1.0)));
            if (std::abs(radius - 3) < 1e-3 && std::abs(turn - 90) < 0.1 && std::abs(db - 5) < 0.01 && da > 6.5) ++in;
            if (std::abs(radius - 4) < 1e-3 && std::abs(turn - 60) < 0.1 && std::abs(da - 5) < 0.01 && db > 6) ++out;
        }
        EXPECT_EQ(in, 1) << name;
        EXPECT_EQ(out, 1) << name;
    }
    // Where there is no room for them they are smaller, and it says so.
    Operation o = rough({rectangleOf(-30, -8, 30, 8)}, 5);
    o.entry = o.exit = {true, 10, 90, 5};
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_NEAR(nearest(r[0], o.mill.shapes), 5, 0.01);
    EXPECT_NE(all(r[0].path.notes).find("room for the whole entry"), std::string::npos);
    // An open side: the ends of the wall are in the air, so nothing is added there.
    Operation open = rough({rectangleOf(20, -15, 50, 15)}, 5);
    open.mill.openEdges = true;
    const auto before = calculate(plate({mill(10)}, {open}));
    open.entry = open.exit = {true, 3, 90, 1};
    const auto after = calculate(plate({mill(10)}, {open}));
    ASSERT_EQ(after[0].error, "");
    EXPECT_EQ(all(after[0].problems), "");
    EXPECT_EQ(after[0].path.stations[0].moves.size(), before[0].path.stations[0].moves.size());
}

namespace {
double lowest(const OperationResult& r, double from) { double f = 1e9; for (const auto& m : r.path.stations[0].moves) if (m.kind != MoveKind::Rapid && m.to.z < from) f = std::min(f, m.feed); return f; }
int rapids(const OperationResult& r) { int n = 0; for (const auto& m : r.path.stations[0].moves) n += m.kind == MoveKind::Rapid; return n; }
} // namespace
// The first cut in the middle takes the whole width, and the corners of the rings more than the sides.
TEST(MillRough, SlowerInAFullCutAndInCorners) {
    Operation o = rough({rectangleOf(-30, -20, 30, 20)}, 5);
    o.mill.sideStep = 4;
    const auto before = calculate(plate({mill(10)}, {o}));
    EXPECT_EQ(lowest(before[0], -4.9), 600);
    o.mill.slotFeed = 50;
    o.mill.cornerFeed = 70;
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    double slow = 0, corner = 0, full = 0;
    Point3 at{};
    for (const auto& m : r[0].path.stations[0].moves) { if (m.to.z < -4.9 && m.kind != MoveKind::Rapid) { const double l = distance(at, m.to); (m.feed == 300 ? slow : m.feed == 420 ? corner : full) += l; } at = m.to; }
    EXPECT_GT(slow, 15);
    EXPECT_GT(corner, 15);
    EXPECT_GT(full, 300);
    EXPECT_NEAR(removed(r[0]), removed(before[0]), 20);
}
TEST(MillRough, SoftCornersInRingsAndRows) {
    for (const RoughWay way : {RoughWay::Rings, RoughWay::Rows}) {
        Operation o = rough({rectangleOf(-30, -20, 30, 20)}, 5);
        o.mill.way = way;
        o.mill.sideStep = 4;
        const auto sharp = calculate(plate({mill(10)}, {o}));
        o.mill.ringRadius = 2;
        const auto r = calculate(plate({mill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        EXPECT_NEAR(removed(r[0]), removed(sharp[0]), 15) << static_cast<int>(way);
        EXPECT_NEAR(nearest(r[0], {rectangleOf(-30, -20, 30, 20)}), 5, 0.01);
        const auto arcs = [](const OperationResult& k) { int n = 0; for (const auto& m : k.path.stations[0].moves) n += m.centre && m.to.z < -4.9; return n; };
        EXPECT_GT(arcs(r[0]), arcs(sharp[0]) + 8) << static_cast<int>(way);
    }
}
TEST(MillRough, PocketInOneSpiral) {
    Operation o = rough({rectangleOf(-30, -20, 30, 20)}, 5);
    o.mill.way = RoughWay::Spiral;
    o.mill.sideStep = 4;
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems) + all(r[0].path.notes) + all(r[0].path.warnings), "");
    const double want = (60 * 40 - corners(5, 4)) * 5;
    EXPECT_NEAR(removed(r[0]), want, want * 0.01);
    EXPECT_NEAR(nearest(r[0], {rectangleOf(-30, -20, 30, 20)}), 5, 0.01);
    EXPECT_LE(rapids(r[0]), 4);
    // One ring inside the cut along the wall is nothing to say anything about.
    o.mill.sideStep = 9;
    EXPECT_EQ(all(calculate(plate({mill(10)}, {o}))[0].path.notes).find("one spiral"), std::string::npos);
    o.mill.sideStep = 4;
    // An island splits it, and then it goes in rings as before.
    o.mill.shapes.push_back(ring(6));
    const auto two = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(two[0].error, "");
    EXPECT_NE(all(two[0].path.notes).find("one spiral"), std::string::npos);
    // A whole face goes from the outside and in.
    Operation f = rough({}, 2);
    f.mill.area = RoughArea::Face;
    f.mill.way = RoughWay::Spiral;
    f.mill.sideStep = 14;
    const auto face = calculate(plate({mill(20)}, {f}));
    ASSERT_EQ(face[0].error, "");
    EXPECT_EQ(all(face[0].problems) + all(face[0].path.notes), "");
    EXPECT_NEAR(removed(face[0]), 100 * 80 * 2, 60);
    EXPECT_LE(rapids(face[0]), 4);
}
TEST(MillRough, RollsInToAFace) {
    Operation o = rough({}, 2);
    o.mill.area = RoughArea::Face;
    o.mill.sideStep = 14;
    for (const RoughWay way : {RoughWay::Rows, RoughWay::OneWay}) {
        o.mill.way = way;
        o.mill.rollIn = false;
        const auto plain = calculate(plate({mill(20)}, {o}));
        o.mill.rollIn = true;
        const auto r = calculate(plate({mill(20)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        EXPECT_NEAR(removed(r[0]), removed(plain[0]), 40) << static_cast<int>(way);
        int arcs = 0;
        for (const auto& m : r[0].path.stations[0].moves) if (m.centre) { ++arcs; EXPECT_FALSE(m.ccw); }
        EXPECT_EQ(arcs, way == RoughWay::Rows ? 1 : 6);
    }
}
TEST(MillRough, PlungesBesideEachOther) {
    Operation o = rough({rectangleOf(-30, -20, 30, 20)}, 15);
    o.mill.way = RoughWay::Plunge;
    o.mill.sideStep = 3;
    const auto r = calculate(plate({mill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const double want = (60 * 40 - corners(5, 4)) * 15;
    EXPECT_NEAR(removed(r[0]), want, want * 0.02);
    EXPECT_LT(removed(r[0]), want + 1);
    for (const auto& m : r[0].path.stations[0].moves) if (m.kind != MoveKind::Rapid && m.to.z > -14.9) ADD_FAILURE() << m.to.z;
    Tool insert = mill(10);
    insert.mill.centre = false;
    const auto warned = calculate(plate({insert}, {o}));
    EXPECT_NE(all(warned[0].path.warnings).find("over its centre"), std::string::npos);
}
// A short tool in a deep pocket: the holder is wider, so the tool keeps away from the walls where it is deep.
TEST(MillRough, KeepsTheHolderClear) {
    Operation o = rough({rectangleOf(-35, -28, 35, 28)}, 18);
    Tool t = mill(10);
    t.mill.cut = 12;
    t.edgeLength = 14; // out of the holder
    t.fitHolder();
    const auto hits = calculate(plate({t}, {o}));
    ASSERT_NE(all(hits[0].problems).find("holder"), std::string::npos) << all(hits[0].problems);
    o.mill.holderClear = true;
    for (const Process k : {Process::MillRough, Process::MillDynamic}) {
        o.process = k;
        o.mill.sideStep = k == Process::MillRough ? 5 : 1.5;
        const auto r = calculate(plate({t}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        EXPECT_NE(all(r[0].path.notes).find("stays away"), std::string::npos);
        EXPECT_GT(removed(r[0]), 0.7 * removed(hits[0]));
    }
}
