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
    if (!r) return "ERROR " + r.error();
    std::string t = r->text;
    std::erase(t, '\r');
    return t;
}
std::string all(const std::vector<std::string>& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
// The part of the bar (100 across, 100 long) that is above a height along the tool, over a rectangle of the plane.
double volumeAbove(double tilt, double height, const Box& over, double step = 0.25) {
    const Frame f = millFrame(MillPlane::Tilted, 0, tilt);
    double sum = 0;
    for (double x = over.zMin + step / 2; x < over.zMax; x += step) for (double y = over.xMin + step / 2; y < over.xMax; y += step) for (double z = height + step / 2; z < height + 40; z += step) {
        const Point3 p = f.at({x, y, z});
        sum += p.z < 0 && p.z > -100 && std::hypot(p.x, p.y) < 50;
    }
    return sum * step * step * step;
}
Operation hole(double tilt) {
    Operation o;
    o.process = Process::Holes;
    o.depth = 15;
    o.clearance = 3;
    o.rpm = 1500;
    o.mill.plane = MillPlane::Tilted;
    o.mill.tilt = tilt;
    o.mill.toTip = true;
    o.mill.holes = {{0, 0}};
    o.mill.top = 30;
    return o;
}
Tool drill(double d) { Tool t; t.number = 5; t.name = "DRILL"; t.kind = ToolKind::Drill; t.diameter = d; t.edgeLength = 60; t.fitHolder(); return t; }
} // namespace

TEST(MillTilted, IsBetweenTheFrontAndTheSide) {
    for (const double c : {0.0, 37.0, 250.0}) for (const auto& [tilt, plane] : {std::pair{0.0, MillPlane::Front}, std::pair{90.0, MillPlane::Around}}) {
        const Frame a = millFrame(MillPlane::Tilted, c, tilt), b = millFrame(plane, c, 0);
        EXPECT_LT(distance(a.x, b.x) + distance(a.y, b.y) + distance(a.z, b.z), 1e-12);
    }
    const Frame f = millFrame(MillPlane::Tilted, 0, 30);
    EXPECT_LT(distance(f.z, {0.5, 0, std::sqrt(0.75)}), 1e-12);
    EXPECT_LT(distance(cross(f.x, f.y), f.z), 1e-12);
}
TEST(MillTilted, TheStockSeenAlongTheTool) {
    Milling m;
    m.plane = MillPlane::Tilted;
    m.tilt = 30;
    const Reach s{0, 50, -100};
    EXPECT_NEAR(highest(s, m), 25, 1e-9);
    // Just under the top there is only the corner of the bar.
    const auto small = bounds(stockOutline(s, m, 24.9, true));
    ASSERT_TRUE(small);
    EXPECT_NEAR(small->zMin, 50 * std::cos(radians(30)), 0.5);
    EXPECT_LT(small->zMax - small->zMin, 1);
    // All of it: an ellipse from the front face with the length of the bar behind it.
    const auto whole = bounds(stockOutline(s, m, -1000, true));
    EXPECT_NEAR(whole->zMin, -50 * std::cos(radians(30)), 0.01);
    EXPECT_NEAR(whole->zMax, 50 * std::cos(radians(30)) + 100 * 0.5, 0.01);
    EXPECT_NEAR(whole->xMax, 50, 0.05);
    // Over the centre line the front face is the highest: 0 along the spindle.
    EXPECT_NEAR(highestOver(s, m, {{{-0.1, -0.1}, {0.1, -0.1}, {0.1, 0.1}, {-0.1, 0.1}}}, true), 0.06, 0.02);
}
TEST(MillTilted, AHoleGoesWhereItShould) {
    // Straight at the corner of the front, 45 degrees: the hole starts 5 mm under the corner, in the direction of the tool.
    Operation o = hole(45);
    const double corner = 50 * std::sin(radians(45));
    o.mill.holes = {{corner, 0}};
    o.mill.top = corner;
    o.mill.count = 2;
    const auto r = calculate(bar({drill(8)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const Point3 end{50 - 14.5 * std::sin(radians(45)), 0, -14.5 * std::cos(radians(45))};
    EXPECT_FALSE(r[0].solidAfter->contains(end));
    EXPECT_FALSE(r[0].solidAfter->contains({-end.x, 0, end.z})); // C180
    EXPECT_TRUE(r[0].solidAfter->contains({end.x - 3, 0, end.z - 3}));
    EXPECT_TRUE(r[0].solidAfter->contains({0, end.x, end.z}));
    EXPECT_NEAR(r[0].path.safe, corner + 3, 1e-9);
}
TEST(MillTilted, AFlatAcrossTheCorner) {
    for (const Process p : {Process::MillRough, Process::MillDynamic}) for (const double tilt : {30.0, 60.0}) {
        Milling m;
        m.plane = MillPlane::Tilted;
        m.tilt = tilt;
        const double top = highest({0, 50, -100}, m), height = top - 8;
        const Box seen = *bounds(stockOutline({0, 50, -100}, m, height, true));
        Operation o = rough({rectangleOf(seen.zMin - 1, seen.xMin - 1, seen.zMax + 1, seen.xMax + 1)}, 8);
        o.process = p;
        o.depthOfCut = p == Process::MillRough ? 4 : 8;
        o.mill.sideStep = p == Process::MillRough ? 8 : 2;
        o.mill.plane = MillPlane::Tilted;
        o.mill.tilt = tilt;
        o.mill.top = top;
        o.mill.area = RoughArea::Face;
        o.mill.open = o.mill.shapes[0];
        const auto r = calculate(bar({mill(16)}, {o}));
        ASSERT_EQ(r[0].error, "") << tilt;
        EXPECT_EQ(all(r[0].problems), "") << tilt;
        const double want = volumeAbove(tilt, height, {seen.zMin, seen.zMax, seen.xMin, seen.xMax});
        EXPECT_NEAR(r[0].solidBefore->volume() - r[0].solidAfter->volume(), want, 0.02 * want) << tilt;
    }
}
TEST(MillTilted, IsWrittenForBothSpindles) {
    Operation o = hole(30);
    Job j = bar({drill(8)}, {o});
    const std::string main = post(j, "mazak-integrex-i450hs.lua");
    EXPECT_NE(main.find("G0B30.\n"), std::string::npos) << main;
    EXPECT_NE(main.find("G68X0.Y0.Z0.I0J1K0R30.\nG17\nG0G94X0.Y0.Z"), std::string::npos) << main; // all of them together
    EXPECT_EQ(main.find("K1R180."), std::string::npos);
    // From the other side the head leans the other way, and the plane is turned round as it is in the front.
    j.operations[0].side = Side::Sub;
    j.second.part = j.second.stock = cylinderStock(100, 100, 0, 0, 0);
    const std::string second = post(j, "mazak-integrex-i450hs.lua");
    EXPECT_NE(second.find("G0B150.\n"), std::string::npos) << second;
    EXPECT_NE(second.find("G68X0.Y0.Z0.I0J1K0R150.\nG68X0.Y0.Z0.I0J0K1R180.\n"), std::string::npos) << second;
    // Another angle is a new start, because G68 has to be written again.
    j = bar({drill(8)}, {hole(30), hole(40), hole(40)});
    const std::string more = post(j, "mazak-integrex-i450hs.lua");
    std::size_t n = 0;
    for (std::size_t i = more.find("G68X0."); i != std::string::npos; i = more.find("G68X0.", i + 1)) ++n;
    EXPECT_EQ(n, 2u);
}
TEST(MillTilted, SaysWhatIsMissing) {
    Job j = bar({drill(8)}, {hole(90)});
    EXPECT_NE(calculate(j)[0].error.find("between 0 and 90"), std::string::npos);
    j.operations[0].mill.tilt = 30;
    j.machine = fanucMill();
    EXPECT_NE(calculate(j)[0].error.find("cannot tilt"), std::string::npos);
}
TEST(MillTilted, StaysClearOfTheChuck) {
    // The same hole far out and close to the chuck, seen from the side of the bar.
    const auto hits = [&](double z) {
        Operation o = hole(45);
        const double s = std::sin(radians(45));
        o.mill.holes = {{(50 - z) * s, 0}};
        o.mill.top = (50 + z) * s;
        const Tool t = drill(8);
        const Machine m = integrexMachine();
        const auto p = makeMillPath(o, t, {0, 50, -100}, m);
        EXPECT_TRUE(p) << p.error();
        return millChuckHit(o, t, *p, {{{-160, 0}, {-90, 0}, {-90, 120}, {-160, 120}}});
    };
    EXPECT_FALSE(hits(-20).insert || hits(-20).holder);
    EXPECT_TRUE(hits(-85).insert);
}
