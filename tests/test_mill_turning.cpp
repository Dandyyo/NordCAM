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
Tool mill(double d) {
    Tool t;
    t.number = 8;
    t.name = "END MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(MillForm::End);
    t.fitHolder();
    return t;
}
Operation along(Profile line, double depth, MillPlane plane) { // the centre follows the line
    Operation o;
    o.process = Process::MillContour;
    o.line = std::move(line);
    o.onLine = true;
    o.depth = o.depthOfCut = depth;
    o.clearance = 3;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.mill.overlap = 0;
    o.mill.plane = plane;
    o.mill.turning = true;
    o.mill.top = plane == MillPlane::Around ? 50 : 0;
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
std::string post(const Job& j, const std::string& from = {}, const std::string& to = {}) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/mazak-integrex-i450hs.lua", std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    std::string source = s.str();
    if (!from.empty()) source.replace(source.find(from), from.size(), to);
    const auto r = runPost(source, "post.lua", j, calculate(j));
    if (!r) return "ERROR " + r.error();
    std::string t = r->text;
    std::erase(t, '\r');
    return t;
}
std::string all(const auto& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
// Everything the program does in the cut, as places on the part. It reads the lines between the codes that turn the C axis on and off.
struct Read { double low{1e9}, high{-1e9}, longest{0}; int lines{0}; };
double word(const std::string& line, char letter, double old) { const auto i = line.find(letter); return i == std::string::npos ? old : std::stod(line.substr(i + 1)); }
} // namespace

TEST(MillTurning, AGrooveAllTheWayRound) {
    const double around = 2 * kPi * 50;
    Operation o = along({{{30, 0}, {30, around}, {}, false}}, 5, MillPlane::Around);
    const auto r = calculate(bar({mill(10)}, {o}));
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    EXPECT_TRUE(r[0].problems.empty()) << all(r[0].problems);
    EXPECT_NEAR(r[0].path.rolled, 50, 1e-9);
    // A ring of 10 x 5 mm, and a little less at the bottom, where the flat tool only touches the cylinder in the middle.
    const double gone = r[0].solidBefore->volume() - r[0].solidAfter->volume();
    EXPECT_NEAR(gone, 10 * kPi * (50 * 50 - 45 * 45), 0.02 * gone);
    for (const double a : {10., 100., 200., 350.}) {
        const Point3 out{std::cos(radians(a)), std::sin(radians(a)), 0};
        EXPECT_FALSE(r[0].solidAfter->contains(out * 46 + Point3{0, 0, -30}));
        EXPECT_TRUE(r[0].solidAfter->contains(out * 44 + Point3{0, 0, -30}));
        EXPECT_TRUE(r[0].solidAfter->contains(out * 48 + Point3{0, 0, -23.5}));
        EXPECT_TRUE(r[0].solidAfter->contains(out * 48 + Point3{0, 0, -36.5}));
    }
}
TEST(MillTurning, NoBlockTurnsHalfWayRound) {
    const double around = 2 * kPi * 50;
    Operation o = along({{{30, 0}, {60, 2 * around}, {}, false}}, 5, MillPlane::Around); // two turns
    const Job j = bar({mill(10)}, {o});
    const std::string t = post(j);
    EXPECT_NE(t.find("G68X0.Y0.Z0.I0J1K0R90."), std::string::npos) << t;
    EXPECT_NE(t.find("M211\nG17G91X0.C0.\nG90\nG07.1C50.\n"), std::string::npos) << t;
    EXPECT_NE(t.find("G07.1C0.\nM212\nG69"), std::string::npos) << t;
    std::istringstream in(t.substr(t.find("G07.1C50.")));
    double c = 0, last = 0;
    for (std::string line; std::getline(in, line) && line != "G07.1C0.";) { if (line[0] != 'G' || line.starts_with("G1") || line.starts_with("G3") || line.starts_with("G2")) { last = word(line, 'C', c); EXPECT_LE(std::abs(last - c), 90.01) << line; c = last; } EXPECT_EQ(line.find('Y'), std::string::npos); EXPECT_FALSE(line.starts_with("G0Z")); }
    EXPECT_NEAR(last, 720, 1e-3);
}
// The edge of a pocket is further out than the centre of the cutter. It is the edge that is written with G41.
TEST(MillTurning, TheEdgeIsNotBelowZeroEither) {
    Operation o = along({}, 3, MillPlane::Around);
    o.onLine = false; o.within = true;
    o.line = rectangleOf(20, -15, 60, 15);
    o.mill.shapeAngle = 15;
    o.mill.compensation = true;
    const std::string t = post(bar({mill(10)}, {o}));
    EXPECT_NE(t.find("G41"), std::string::npos) << t;
    EXPECT_EQ(t.find("C-"), std::string::npos) << t;
    o.mill.compensation = false;
    const std::string centre = post(bar({mill(10)}, {o}));
    EXPECT_EQ(centre.find("C-"), std::string::npos) << centre;
}
TEST(MillTurning, AShapeOnTheSideKeepsItsMeasures) {
    // A pocket of 40 x 60 mm on the surface, over 68.75 degrees, with the C axis at 100 degrees.
    Operation o = along({}, 4, MillPlane::Around);
    o.process = Process::MillRough;
    o.onLine = false;
    o.finishStock = 0;
    o.mill.sideStep = 4;
    o.mill.shapes = {rectangleOf(20, -30, 60, 30)};
    o.mill.shapeAngle = 100;
    const auto r = calculate(bar({mill(10)}, {o}));
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    EXPECT_TRUE(r[0].problems.empty()) << all(r[0].problems);
    const auto there = [&](double along_, double arc, double radius) { const double a = radians(100) + arc / 50; return r[0].solidAfter->contains({radius * std::cos(a), radius * std::sin(a), -along_}); };
    for (const double y : {-29.0, 0.0, 29.0}) { EXPECT_FALSE(there(40, y, 47.5)) << y; EXPECT_FALSE(there(21, y * 0.8, 47.5)); EXPECT_FALSE(there(59, y * 0.8, 47.5)); }
    for (const double y : {-31.0, 31.0}) EXPECT_TRUE(there(40, y, 47.5)) << y;
    EXPECT_TRUE(there(19, 0, 47.5));
    EXPECT_TRUE(there(61, 0, 47.5));
    EXPECT_TRUE(there(40, 0, 45.5));
}
TEST(MillTurning, TheFrontWithXAndC) {
    // The same contour with the C axis locked and turning leaves the same part.
    Operation o = along(rectangleOf(-35, -35, 35, 35), 5, MillPlane::Front);
    o.onLine = false;
    o.mill.compensation = true;
    Operation locked = o;
    locked.mill.turning = false;
    const auto a = calculate(bar({mill(20)}, {o})), b = calculate(bar({mill(20)}, {locked}));
    ASSERT_TRUE(a[0].error.empty()) << a[0].error;
    EXPECT_TRUE(a[0].problems.empty()) << all(a[0].problems);
    EXPECT_TRUE(a[0].path.polar);
    EXPECT_NEAR(a[0].solidAfter->volume(), b[0].solidAfter->volume(), 1);
    // The tool stands at the centre line on the whole way, and X is never on the other side.
    for (double n = 0; n < millMoves(a[0].path); n += 0.37) { const MillPlaceNow p = millPosition(a[0].path, n); EXPECT_EQ(p.at.y, 0); EXPECT_GT(p.at.x, 30); }
}
TEST(MillTurning, PolarInterpolationStartsAtTheAngleOfThePlace) {
    Operation o = along(startingAt(rectangleOf(15, -17, 47, 17), {31, -17}), 5, MillPlane::Front);
    o.onLine = false;
    o.within = true;
    o.mill.count = 3;
    o.mill.compensation = true;
    const std::string t = post(bar({mill(8)}, {o}));
    EXPECT_NE(t.find("Y0.Z3.C0.\n"), std::string::npos) << t;
    EXPECT_NE(t.find("M211\nM98H1001\nM212\nG0X"), std::string::npos) << t; // the same lines at every place
    EXPECT_NE(t.find("C120.\nM211\nM98H1001"), std::string::npos) << t;
    const std::string sub = t.substr(t.find("N1001\n"));
    EXPECT_TRUE(sub.starts_with("N1001\nG17G91X0.C0.\nG90\nG12.1\n")) << sub;
    EXPECT_NE(sub.find("\nG13.1\nM99"), std::string::npos) << sub;
    EXPECT_NE(sub.find("G41"), std::string::npos) << sub;
    EXPECT_EQ(sub.find('Y'), std::string::npos) << sub;
    EXPECT_EQ(sub.find("G0"), std::string::npos) << sub;
    EXPECT_NE(sub.find("G1Z-5.F200."), std::string::npos) << sub;
}
TEST(MillTurning, TheSecondSpindleIsAMirrorImage) {
    Operation o = along(startingAt(rectangleOf(15, -17, 47, 20), {31, -17}), 5, MillPlane::Front);
    o.onLine = false;
    o.within = true;
    o.mill.compensation = true;
    Job j = bar({mill(8)}, {o});
    const std::string main = post(j);
    j.second = j.work;
    j.secondLength = 100;
    j.operations[0].side = Side::Sub;
    const std::string sub = post(j);
    EXPECT_NE(sub.find("G17G91X0.U0.\nG90\nG12.1\n"), std::string::npos) << sub;
    EXPECT_NE(main.find("G41"), std::string::npos) << main;
    EXPECT_NE(sub.find("G42"), std::string::npos) << sub;
    EXPECT_EQ(sub.find("G41G"), std::string::npos) << sub;
    // The upper side of the pocket on the main spindle is the lower one here.
    EXPECT_NE(main.find("C20."), std::string::npos) << main;
    EXPECT_NE(sub.find("U-20."), std::string::npos) << sub;
    // From the side it is turned half way round in the plane, so the arcs keep their direction.
    Operation s = along({{{30, 0}, {30, 30}, {}, false}, {{30, 30}, {40, 40}, Point{40, 30}, false}}, 2, MillPlane::Around);
    Job k = bar({mill(6)}, {s});
    const std::string m2 = post(k);
    k.second = k.work;
    k.secondLength = 100;
    k.operations[0].side = Side::Sub;
    const std::string s2 = post(k);
    EXPECT_NE(m2.find("\nC34.3775F600."), std::string::npos) << m2; // 30 mm on a radius of 50
    EXPECT_NE(s2.find("U360.\nZ53.\nM311\n"), std::string::npos) << s2;
    EXPECT_EQ(m2.find("G2X40.C45.8366R10.") != std::string::npos, s2.find("G2X-40.U314.1634R10.") != std::string::npos) << m2 << s2;
}
TEST(MillTurning, ShortLinesWithoutPolarInterpolation) {
    Operation o = along(rectangleOf(-30, -30, 30, 30), 5, MillPlane::Front);
    o.onLine = false;
    const std::string t = post(bar({mill(20)}, {o}), "polar = true", "polar = false");
    EXPECT_EQ(t.find("G12.1"), std::string::npos);
    const auto from = t.find("G93\n"), to = t.find("G94\n", from);
    ASSERT_NE(from, std::string::npos) << t.substr(0, 1500);
    ASSERT_NE(to, std::string::npos);
    std::istringstream in(t.substr(from + 4, to - from - 4));
    // Followed back to the part: the tool never comes nearer to the square than its radius, and the feed is the one of the operation.
    double x = word(t.substr(t.rfind("\nX", from)), 'X', 0), c = 0, z = 3, low = 1e9, high = 0;
    int lines = 0;
    for (std::string l; std::getline(in, l); ++lines) {
        const double x0 = x, c0 = c, z0 = z;
        x = word(l, 'X', x); c = word(l, 'C', c); z = word(l, 'Z', z);
        const Point a{x0 * std::cos(radians(c0)), x0 * std::sin(radians(c0))}, b{x * std::cos(radians(c)), x * std::sin(radians(c))};
        const Point half{(x + x0) / 2 * std::cos(radians((c + c0) / 2)), (x + x0) / 2 * std::sin(radians((c + c0) / 2))};
        EXPECT_LT(std::abs(c - c0), 121);
        if (z > -4.99 || z0 > -4.99) continue;
        const double side = std::max(std::abs(half.z), std::abs(half.x));
        const Point corner{std::max(0.0, std::abs(half.z) - 30), std::max(0.0, std::abs(half.x) - 30)};
        EXPECT_GT(length(corner), 9.98) << l << " " << side;
        const double feed = distance(a, b) * word(l, 'F', 0);
        if (distance(a, b) > 0.05) low = std::min(low, feed), high = std::max(high, feed);
    }
    EXPECT_GT(lines, 50);
    EXPECT_NEAR(low, 600, 25);
    EXPECT_NEAR(high, 600, 25);
}
TEST(MillTurning, SaysWhenItDoesNotFit) {
    Operation o = along({{{-30, 0.05}, {30, 0.05}, {}, false}}, 2, MillPlane::Front); // almost through the centre
    auto r = calculate(bar({mill(6)}, {o}));
    EXPECT_GT(r[0].path.turnSpeed, 1000);
    EXPECT_FALSE(r[0].path.warnings.empty());
    o.line = {{{-30, 20}, {30, 20}, {}, false}};
    r = calculate(bar({mill(6)}, {o}));
    EXPECT_TRUE(r[0].path.warnings.empty()) << all(r[0].path.warnings);
    EXPECT_NEAR(r[0].path.turnSpeed, 600 / 20.0 / (2 * kPi), 0.1);
    // Wider than Y can go: a warning with a locked C axis, and none when it turns.
    o.line = {{{20, -160}, {20, 160}, {}, false}};
    EXPECT_TRUE(calculate(bar({mill(6)}, {o}))[0].path.warnings.empty());
    o.mill.turning = false;
    EXPECT_FALSE(calculate(bar({mill(6)}, {o}))[0].path.warnings.empty());
    o.mill.turning = true;
    o.mill.plane = MillPlane::Tilted;
    EXPECT_FALSE(calculate(bar({mill(6)}, {o}))[0].error.empty());
    Job j = bar({mill(6)}, {o});
    j.operations[0].mill.plane = MillPlane::Front;
    j.machine = fanucMill();
    EXPECT_FALSE(calculate(j)[0].error.empty());
}
