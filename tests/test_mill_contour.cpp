#include "core/milling.hpp"
#include "core/offset.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <set>
#include <sstream>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
Segment line(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y1}, {}, false}; }
Profile rectangleOf(double x0, double y0, double x1, double y1) {
    const Polyline c{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
    Profile p;
    for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
    return p;
}
Profile ring(double r) { return {{{r, 0}, {-r, 0}, Point{0, 0}, true}, {{-r, 0}, {r, 0}, Point{0, 0}, true}}; }
// A rectangle with rounded corners, against the clock from the middle of the lower side.
Profile rounded(double a, double b, double r) {
    return {line(0, -b, a - r, -b), {{a - r, -b}, {a, r - b}, Point{a - r, r - b}, true}, line(a, r - b, a, b - r), {{a, b - r}, {a - r, b}, Point{a - r, b - r}, true}, line(a - r, b, r - a, b),
            {{r - a, b}, {-a, b - r}, Point{r - a, b - r}, true}, line(-a, b - r, -a, r - b), {{-a, r - b}, {r - a, -b}, Point{r - a, r - b}, true}, line(r - a, -b, 0, -b)};
}
Tool endMill(double d, MillForm form = MillForm::End) {
    Tool t;
    t.number = 8;
    t.name = "END MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(form);
    t.fitHolder();
    return t;
}
Operation contour(Profile shape, double depth) {
    Operation o;
    o.process = Process::MillContour;
    o.depth = depth;
    o.depthOfCut = 4;
    o.clearance = 3;
    o.finishStock = 0;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.line = std::move(shape);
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
std::string all(const auto& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
double removed(const OperationResult& r) { return r.solidBefore->volume() - r.solidAfter->volume(); }
double deepest(const OperationResult& r) { double z = 0; for (const auto& s : r.path.stations) for (const auto& m : s.moves) z = std::min(z, m.to.z); return z; }
} // namespace

TEST(Offset, KeepsLinesAndArcs) {
    const Profile box = rectangleOf(-20, -10, 20, 10);
    const auto in = offsetProfile(box, 3), out = offsetProfile(box, -3), sharp = offsetProfile(box, -3, false);
    ASSERT_EQ(in.size(), 1u);
    EXPECT_EQ(in[0].size(), 4u);
    EXPECT_NEAR(signedArea(in[0]), 34 * 14, 1e-6);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].size(), 8u);
    EXPECT_NEAR(lengthOf(out[0]), 120 + 2 * kPi * 3, 1e-6);
    ASSERT_EQ(sharp.size(), 1u);
    EXPECT_NEAR(signedArea(sharp[0]), 46 * 26, 1e-6);
    // The radius in a corner goes away when the tool is larger, and the lines meet.
    const auto r = offsetProfile(rounded(20, 10, 2), 5);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_NEAR(signedArea(r[0]), 30 * 10, 1e-6);
    EXPECT_TRUE(offsetProfile(rounded(20, 10, 2), 10.5).empty());
}
TEST(Offset, SplitsWhereItIsNarrow) {
    // Two rooms with a passage of 4 between them.
    const Profile p{line(-30, -10, -5, -10), line(-5, -10, -5, -2), line(-5, -2, 5, -2), line(5, -2, 5, -10), line(5, -10, 30, -10), line(30, -10, 30, 10),
                    line(30, 10, 5, 10), line(5, 10, 5, 2), line(5, 2, -5, 2), line(-5, 2, -5, 10), line(-5, 10, -30, 10), line(-30, 10, -30, -10)};
    EXPECT_EQ(offsetProfile(p, 1.5).size(), 1u);
    const auto two = offsetProfile(p, 3);
    ASSERT_EQ(two.size(), 2u);
    // Each room is 25 x 20, and only the mouth of the passage lets the tool a little further out.
    for (const Profile& q : two) { EXPECT_GT(signedArea(q), 19 * 14); EXPECT_LT(signedArea(q), 19 * 14 + 8); }
    // An open hook: nothing comes nearer than the distance, also around its ends.
    const Profile hook{line(0, 0, 40, 0), line(40, 0, 40, 10), line(40, 10, 5, 10)};
    for (const double d : {4.0, -4.0, 7.0}) for (const Profile& q : offsetProfile(hook, d)) for (const Segment& s : q) for (int i = 0; i <= 10; ++i) EXPECT_GT(distanceTo(hook, pointAt(s, i / 10.0)), std::abs(d) - 1e-4);
}
TEST(Offset, StretchesAndStarts) {
    const Profile box = rectangleOf(0, 0, 10, 10);
    EXPECT_NEAR(lengthOf(stretch(box, 5, 55)), 50, 1e-9);
    const Profile p = startingAt(box, {10, 4});
    EXPECT_NEAR(p.front().a.x, 4, 1e-9);
    EXPECT_NEAR(lengthOf(p), 40, 1e-9);
    EXPECT_TRUE(isClosed(p));
}

TEST(MillContour, AroundAnIslandInDepths) {
    Operation o = contour(rounded(30, 20, 5), 10);
    o.mill.nullCuts = 1;
    const auto r = calculate(plate({endMill(12)}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_EQ(millLevels(o, endMill(12)).size(), 3u);
    EXPECT_NEAR(deepest(r[0]), -10, 1e-9);
    // A frame of 12 mm around it, 10 deep. The entry takes a little more.
    const double around = 2 * (50 + 30) + 2 * kPi * 5, frame = (around * 12 + kPi * 144) * 10;
    EXPECT_NEAR(removed(r[0]), frame, frame * 0.06);
    // Climb milling with the clock on the outside goes with the clock, and the centre stays 6 mm away.
    const auto& moves = r[0].path.stations[0].moves;
    Point3 at = moves[0].to;
    double turned = 0;
    for (const auto& m : moves) { if (m.kind != MoveKind::Rapid && at.z < -0.1) turned += (at.x * m.to.y - at.y * m.to.x); at = m.to; }
    EXPECT_LT(turned, 0);
    for (const auto& m : moves) { if (m.kind != MoveKind::Rapid && m.to.z < 0) { EXPECT_GT(distanceTo(o.line, {m.to.x, m.to.y}), 6 - 1e-6); } }
}
TEST(MillContour, SpiralAndOverlapInAPocket) {
    Operation o = contour(ring(20), 9);
    o.within = true;
    o.mill.spiral = true;
    o.depthOfCut = 2;
    const auto r = calculate(plate({endMill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    const auto& moves = r[0].path.stations[0].moves;
    // Five times down and once at the bottom, without stops on the way.
    double down = 0, flat = 0;
    Point3 at = moves[0].to;
    int plunges = 0;
    for (const auto& m : moves) {
        if (m.kind == MoveKind::Arc && std::abs(std::hypot(m.to.x, m.to.y) - 15) < 1e-6 && std::abs(std::hypot(at.x, at.y) - 15) < 1e-6) {
            const double a = std::abs(sweepAngle({{at.x, at.y}, {m.to.x, m.to.y}, Point{m.centre->x, m.centre->y}, m.ccw}));
            (m.to.z < at.z - 1e-9 ? down : flat) += a / (2 * kPi);
        }
        plunges += m.kind == MoveKind::Feed && m.to.z < at.z - 1e-9 && std::hypot(m.to.x - at.x, m.to.y - at.y) < 1e-9;
        at = m.to;
    }
    EXPECT_NEAR(down, 5, 1e-6);
    EXPECT_NEAR(flat, 1 + 1 / (2 * kPi * 15), 1e-6);
    EXPECT_EQ(plunges, 1);
    // The edge moves faster than the centre in a hollow arc.
    for (const auto& m : moves) { if (m.kind == MoveKind::Arc && std::abs(std::hypot(m.to.x, m.to.y) - 15) < 1e-6 && std::hypot(m.centre->x, m.centre->y) < 1e-9) { EXPECT_NEAR(m.feed, 450, 1e-6); } }
}
TEST(MillContour, CutsSidewaysAndDepthsOfOnesOwn) {
    Operation o = contour({line(-60, -30, 60, -30)}, 8);
    o.mill.sideCuts = 3;
    o.mill.sideStep = 2;
    o.mill.depths = {3, 5, 8};
    o.within = true; // on the left of the line, which is the side of the plate
    o.finishStock = 0.5;
    const auto r = calculate(plate({endMill(10)}, {o}));
    ASSERT_EQ(r[0].error, "");
    std::set<double> ys, zs;
    for (const auto& m : r[0].path.stations[0].moves) if (m.kind == MoveKind::Feed) { zs.insert(std::round(m.to.z * 1e6) / 1e6); if (std::abs(m.to.x) > 59.9 && std::abs(m.to.x) < 60.1) ys.insert(std::round(m.to.y * 1e6) / 1e6); }
    EXPECT_TRUE(ys.contains(-24.5) && ys.contains(-22.5) && ys.contains(-20.5)) << ys.size();
    EXPECT_TRUE(zs.contains(-3) && zs.contains(-5) && zs.contains(-8));
}
TEST(MillContour, RampsDownWhereThereIsNoRoomBeside) {
    Operation o = contour({line(-20, 0, 20, 0)}, 5);
    o.onLine = true;
    o.depthOfCut = 5;
    o.mill.ramp = true;
    o.mill.rampAngle = 3;
    Tool t = endMill(10);
    t.mill.centre = false;
    const auto r = calculate(plate({t}, {o}));
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    const double slot = (40 * 10 + kPi * 25) * 5;
    EXPECT_NEAR(removed(r[0]), slot, slot * 0.02);
    Point3 at = r[0].path.stations[0].moves[0].to;
    for (const auto& m : r[0].path.stations[0].moves) { if (m.kind == MoveKind::Feed && at.z < 1e-6 && m.to.z < at.z - 1e-9) { EXPECT_LE((at.z - m.to.z) / std::hypot(m.to.x - at.x, m.to.y - at.y), std::tan(radians(3)) + 1e-9); } at = m.to; }
    // Straight down is only for a tool that cuts over its centre.
    o.mill.ramp = false;
    EXPECT_NE(all(calculate(plate({t}, {o}))[0].problems).find("cut over its centre"), std::string::npos);
}
TEST(MillContour, RampsOnFromTheDepthBefore) { // and does not go straight down beside the shape
    Tool t = endMill(10);
    t.mill.centre = false;
    for (const bool open : {false, true}) {
        Operation o = contour(open ? Profile{line(-20, 0, 20, 0)} : rounded(30, 20, 5), 12);
        o.depthOfCut = 3;
        o.mill.ramp = true;
        o.mill.rampAngle = 5;
        if (open) o.mill.nullCuts = 1;
        const auto r = calculate(plate({t}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "") << open;
    }
    // G41 needs the entry at each depth. What stands where it starts is taken from the side, at the depth before.
    for (const bool within : {false, true}) for (const int cuts : {1, 2}) {
        Operation o = contour(rounded(30, 20, 5), 12);
        o.depthOfCut = 3;
        o.within = within;
        o.mill.ramp = true;
        o.mill.rampAngle = 5;
        o.mill.compensation = true;
        o.mill.sideCuts = cuts;
        o.mill.sideStep = 2;
        const auto r = calculate(plate({t}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "") << within << cuts;
        EXPECT_EQ(all(r[0].path.notes).find("straight down"), std::string::npos) << within << cuts;
        int starts = 0, ends = 0;
        for (const auto& m : r[0].path.stations[0].moves) { starts += m.compensation == 1 || m.compensation == 2; ends += m.compensation == 3; }
        EXPECT_EQ(starts, 4 * cuts);
        EXPECT_EQ(ends, 4 * cuts);
    }
}
TEST(MillContour, SaysWhenItDoesNotComeIntoANarrowPlace) {
    // A pocket of 40 x 40 with a slot out of one side.
    const auto with = [](double w) { Profile p; const Polyline c{{-20, -20}, {20, -20}, {20, -w / 2}, {40, -w / 2}, {40, w / 2}, {20, w / 2}, {20, 20}, {-20, 20}, {-20, -20}}; for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false}); return p; };
    const auto notes = [](Profile p, bool within) { Operation o = contour(std::move(p), 3); o.within = within; return all(calculate(plate({endMill(10)}, {o}))[0].path.notes); };
    EXPECT_NE(notes(with(6), true).find("too large for a part"), std::string::npos);
    EXPECT_EQ(notes(rectangleOf(-30, -20, 30, 20), true), "");
    EXPECT_EQ(notes(rounded(30, 20, 5), false), "");
}
TEST(MillContour, TheTravelHoldsForAnArcToo) { // and not only for where it ends
    Job j;
    j.machine = integrexMachine();
    j.partLength = 60;
    j.work.part = rectangle({-60, 0, 0, 170});
    j.work.stock = cylinderStock(60, 340, 0, 0, 0);
    j.tools = {endMill(10)};
    for (const double radius : {155.0, 140.0}) {
        Operation o = contour({{{radius, 0}, {radius, 0}, Point{0, 0}, true}}, 3);
        j.operations = {o};
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems).find("Y is outside the travel") != std::string::npos, radius > 150) << radius;
    }
}
TEST(MillContour, ChamferFollowsTheEdge) {
    Tool t = endMill(12, MillForm::Chamfer);
    t.mill.angle = 90;
    t.mill.tip = 0;
    Operation o = contour(rounded(50, 40, 5), 1);
    o.mill.chamfer = 2;
    o.mill.chamferBelow = 1;
    Job j = plate({t}, {o});
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    EXPECT_NEAR(deepest(r[0]), -3, 1e-9);
    for (const auto& m : r[0].path.stations[0].moves) { if (m.kind != MoveKind::Rapid && m.to.z < 0) { EXPECT_GT(distanceTo(o.line, {m.to.x, m.to.y}), 1 - 1e-6); } }
    // The stock has sharp corners, so it is measured on the straight sides.
    EXPECT_FALSE(r[0].solidAfter->contains({49, 0, -0.5}));
    EXPECT_TRUE(r[0].solidAfter->contains({47.5, 0, -0.5}));
    EXPECT_TRUE(r[0].solidAfter->contains({49, 0, -1.5}));
    j.operations[0].mill.chamfer = 6;
    EXPECT_NE(all(calculate(j)[0].problems).find("wider than the cutting edge"), std::string::npos);
}
TEST(MillContour, CompensationForTheEdgeOrTheCentre) {
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 4);
    o.line = {line(0, -20, 30, -20), line(30, -20, 30, 20), line(30, 20, -30, 20), line(-30, 20, -30, -20), line(-30, -20, 0, -20)};
    o.mill.compensation = true;
    o.mill.overlap = 0;
    o.entry = o.exit = {true, 4, 90, 5};
    Job j = plate({endMill(10)}, {o});
    const std::string edge = post(j, "fanuc-3-axis.lua");
    // The program has the drawn shape, and the arcs around the corners are left to the control.
    EXPECT_NE(edge.find("CUTTER RADIUS 5. IN THE TOOL TABLE"), std::string::npos) << edge;
    EXPECT_NE(edge.find("\nG41D8X9.Y-29."), std::string::npos) << edge;
    EXPECT_NE(edge.find("X-30.\nY20.\nX30.\nY-20.\nX0.\n"), std::string::npos) << edge;
    EXPECT_NE(edge.find("R9."), std::string::npos) << edge; // the arc in and out, 4 + 5
    EXPECT_NE(edge.find("G40G1"), std::string::npos) << edge;
    j.cutterCentre = true;
    const std::string centre = post(j, "fanuc-3-axis.lua");
    EXPECT_NE(centre.find("ONLY THE DIFFERENCE"), std::string::npos) << centre;
    EXPECT_NE(centre.find("X-35.Y-20.R5."), std::string::npos) << centre;
    EXPECT_NE(centre.find("R4."), std::string::npos) << centre;
    // Inside, the lines meet in the corner of the drawing also when it is sharp.
    j.cutterCentre = false;
    j.operations[0].within = true;
    const std::string inside = post(j, "fanuc-3-axis.lua");
    EXPECT_NE(inside.find("X30.\nY20.\nX-30.\nY-20.\nX0.\n"), std::string::npos) << inside;
    // Without a line there is nowhere to turn it on.
    j.operations[0].entry.length = 0;
    EXPECT_NE(calculate(j)[0].error.find("straight line"), std::string::npos);
    j.operations[0].mill.compensation = false;
    EXPECT_EQ(post(j, "fanuc-3-axis.lua").find("G41"), std::string::npos);
}
TEST(MillContour, AroundThePartAtSeveralAngles) {
    Job j;
    j.machine = integrexMachine();
    j.partLength = 60;
    j.work.part = rectangle({-60, 0, 0, 40});
    j.work.stock = cylinderStock(60, 80, 0, 0, 30);
    j.tools = {endMill(10)};
    // A pocket of 24 x 16 from the side, at four places.
    Operation o = contour(rounded(12, 8, 6), 6);
    for (Segment& s : o.line) { s.a.z += 25; s.b.z += 25; if (s.center) s.center->z += 25; }
    o.within = true;
    o.mill.plane = MillPlane::Around;
    o.mill.top = 40;
    o.mill.count = 4;
    o.mill.compensation = true;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_EQ(all(r[0].problems), "");
    ASSERT_EQ(r[0].path.stations.size(), 4u);
    for (const Point3 p : {Point3{38, 0, -31.}, Point3{0, 38, -31.}, Point3{-38, 0, -31.}}) EXPECT_FALSE(r[0].solidAfter->contains(p));
    const std::string text = post(j, "mazak-integrex-i450hs.lua");
    EXPECT_NE(text.find("M98H1001"), std::string::npos) << text;
    EXPECT_NE(text.find("G41X17.5Y-.5"), std::string::npos) << text;
    EXPECT_NE(text.find("G68X0.Y0.Z0.I0J1K0R90."), std::string::npos) << text;
}
TEST(MillContour, GoesDownInRapidWhereItHasBeen) {
    // Every way in and down, with more than one depth. What a feed straight down has opened is not fed through again.
    struct Case { const char* name; std::function<void(Operation&)> set; };
    const std::vector<Case> cases{
        {"plain", [](Operation&) {}},
        {"sideways", [](Operation& o) { o.mill.sideCuts = 3; o.mill.sideStep = 2; }},
        {"compensation", [](Operation& o) { o.mill.compensation = true; }},
        {"arc", [](Operation& o) { o.entry = o.exit = {true, 4, 90, 2}; }},
        {"null cuts", [](Operation& o) { o.mill.nullCuts = 2; }},
        {"ramp", [](Operation& o) { o.mill.ramp = true; o.mill.rampAngle = 5; }},
        {"open", [](Operation& o) { o.line = {line(-30, 0, 30, 0)}; o.onLine = true; }},
        {"open ramp", [](Operation& o) { o.line = {line(-30, 0, 30, 0)}; o.onLine = true; o.mill.ramp = true; o.mill.nullCuts = 1; }},
        {"typed depths", [](Operation& o) { o.mill.depths = {1, 1.2, 9, 12}; }},
        {"over the surface", [](Operation& o) { o.mill.above = 1; }},
    };
    for (const Case& c : cases) {
        SCOPED_TRACE(c.name);
        Operation o = contour(rounded(30, 20, 5), 12);
        o.depthOfCut = 3;
        c.set(o);
        const auto r = calculate(plate({endMill(10)}, {o}));
        ASSERT_EQ(r[0].error, "");
        EXPECT_EQ(all(r[0].problems), "");
        const auto& moves = r[0].path.stations[0].moves;
        struct Plunge { Point3 at; double to; };
        std::vector<Plunge> plunges;
        int quick = 0;
        Point3 at = moves[0].to;
        for (const MillMove& m : moves) {
            if (std::hypot(m.to.x - at.x, m.to.y - at.y) < 1e-9 && m.to.z < at.z - 1e-9) {
                double open = 1e9;
                for (const Plunge& p : plunges) if (std::hypot(p.at.x - at.x, p.at.y - at.y) < 1e-6) open = std::min(open, p.to);
                if (m.kind == MoveKind::Rapid) { if (m.to.z < 1) { ++quick; EXPECT_GT(m.to.z, open + 0.5 - 1e-9); } }
                else {
                    if (open < 1e8) { EXPECT_LT(at.z, std::max(open, m.to.z) + 0.5 + 1e-9); }
                    plunges.push_back({at, m.to.z});
                }
            }
            at = m.to;
        }
        EXPECT_GE(quick, 2);
    }
}
TEST(MillContour, SaysWhatIsWrong) {
    const auto error = [](Operation o, Tool t = endMill(10)) { return calculate(plate({t}, {o}))[0].error; };
    Operation o = contour({}, 5);
    EXPECT_EQ(error(o), "Select the shape to machine.");
    o = contour(ring(4), 5);
    o.within = true;
    EXPECT_EQ(error(o), "There is no room for the tool along this shape.");
    o = contour({line(0, 0, 10, 0)}, 5);
    o.mill.spiral = true;
    EXPECT_EQ(error(o), "A spiral needs a closed shape.");
    o.mill.spiral = false;
    o.mill.depths = {3, 2};
    EXPECT_NE(error(o).find("deeper"), std::string::npos);
    EXPECT_NE(error(contour(ring(20), 5), endMill(10, MillForm::Tap)), "");
    o = contour(rounded(20, 15, 3), 5);
    o.within = true;
    EXPECT_NE(all(calculate(plate({endMill(10)}, {o}))[0].problems).find("hollow radius"), std::string::npos);
}

// ---- The finishing cut, the order, both ways, longer, corners, thin walls and walls that lean
namespace {
struct Cut { double z, feed, x, y; bool lead; };
std::vector<std::vector<MillMove>> passesOf(const Toolpath& p) { // the moves between two quick ones
    std::vector<std::vector<MillMove>> out(1);
    for (const MillMove& m : p.stations[0].moves) { if (m.kind == MoveKind::Rapid) { if (!out.back().empty()) out.emplace_back(); } else out.back().push_back(m); }
    if (out.back().empty()) out.pop_back();
    return out;
}
std::string good(const OperationResult& r) { std::string t = r.error; for (const auto& p : r.problems) t += "\n" + p; for (const auto& p : r.path.warnings) t += "\n" + p; return t; }
}
TEST(MillContour, FinishingCutOfItsOwn) {
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 12);
    o.mill.finishCut = true; o.mill.finishStep = 0.3; o.mill.finishFeed = 400;
    for (const bool whole : {true, false}) {
        o.mill.finishWhole = whole;
        const auto r = calculate(plate({endMill(10)}, {o}))[0];
        EXPECT_EQ(good(r), "");
        const auto p = passesOf(r.path);
        ASSERT_EQ(p.size(), whole ? 4u : 6u);
        int fine = 0;
        for (const auto& q : p) {
            double y = 0;
            for (const auto& m : q) y = std::max(y, m.to.y);
            const bool last = q[q.size() / 2].feed == 400;
            fine += last;
            EXPECT_NEAR(y, last ? 25 : 25.3, 1e-6);
            if (whole && last) { EXPECT_NEAR(q.back().to.z, -12, 1e-9); EXPECT_EQ(&q, &p.back()); }
        }
        EXPECT_EQ(fine, whole ? 1 : 3);
    }
    o.mill.finishStep = 0;
    EXPECT_NE(calculate(plate({endMill(10)}, {o}))[0].error, "");
}
TEST(MillContour, AWallStockBelowZeroCutsDeeper) { // the correction is set in the operation
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 4);
    o.finishStock = -0.02;
    const auto r = calculate(plate({endMill(10)}, {o}))[0];
    EXPECT_EQ(good(r), "");
    double y = 0;
    for (const auto& m : r.path.stations[0].moves) if (m.kind != MoveKind::Rapid && std::abs(std::abs(m.to.x) - 30) < 0.1) y = std::max(y, m.to.y);
    EXPECT_NEAR(y, 24.98, 1e-6);
}
TEST(MillContour, DepthsFirst) {
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 12);
    o.mill.sideCuts = 2; o.mill.sideStep = 2;
    const auto order = [&] { std::vector<double> z; for (const auto& q : passesOf(calculate(plate({endMill(10)}, {o}))[0].path)) z.push_back(std::round(q.back().to.z)); return z; };
    EXPECT_EQ(order(), (std::vector<double>{-4, -4, -8, -8, -12, -12}));
    o.mill.depthFirst = true;
    EXPECT_EQ(order(), (std::vector<double>{-4, -8, -12, -4, -8, -12}));
}
TEST(MillContour, BothWaysOnAnOpenShape) {
    Operation o = contour({line(-30, 0, 30, 0)}, 12);
    const auto ends = [&](const OperationResult& r) { // which way each of the long cuts goes
        std::vector<bool> right;
        const auto& v = r.path.stations[0].moves;
        for (std::size_t i = 1; i < v.size(); ++i) if (v[i].kind == MoveKind::Feed && std::abs(v[i].to.x - v[i - 1].to.x) > 50) right.push_back(v[i].to.x > v[i - 1].to.x);
        return right;
    };
    const auto one = calculate(plate({endMill(10)}, {o}))[0];
    o.mill.bothWays = true;
    const auto r = calculate(plate({endMill(10)}, {o}))[0];
    EXPECT_EQ(good(r), "");
    const auto a = ends(one), b = ends(r);
    ASSERT_EQ(b.size(), 3u);
    EXPECT_TRUE(a[0] == a[1] && a[1] == a[2]);
    EXPECT_TRUE(b[0] == a[0] && b[1] != b[0] && b[2] == b[0]);
    EXPECT_LT(r.rapidTime, one.rapidTime);
    EXPECT_NEAR(removed(r), removed(one), 30); // on the same side of the line
}
TEST(MillContour, LongerAtTheEndsAndOwnFeedInAndOut) {
    Operation o = contour({line(-30, 0, 30, 0)}, 4);
    o.mill.startMore = 3; o.mill.endMore = 5; o.mill.entryFeed = 250; o.mill.exitFeed = 900;
    const auto r = calculate(plate({endMill(10)}, {o}))[0];
    EXPECT_EQ(good(r), "");
    std::set<double> feeds;
    double low = 0, high = 0;
    for (const auto& m : passesOf(r.path)[0]) { feeds.insert(m.feed); if (m.feed == 600) { low = std::min(low, m.to.x); high = std::max(high, m.to.x); } }
    EXPECT_EQ(feeds, (std::set<double>{200, 250, 600, 900}));
    EXPECT_TRUE(std::abs(high - 35) < 1e-6 || std::abs(low + 33) < 1e-6);
}
// The tool never rolls around the corner, so that stays sharp.
TEST(MillContour, LoopsAroundSharpCorners) {
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 4);
    const auto round = calculate(plate({endMill(10)}, {o}))[0];
    o.mill.loopCorners = true;
    const auto r = calculate(plate({endMill(10)}, {o}))[0];
    EXPECT_EQ(good(r), "");
    int loops = 0, rolls = 0;
    double far = 0;
    for (const auto& m : r.path.stations[0].moves) {
        if (m.kind == MoveKind::Arc && std::abs(std::hypot(m.to.x - m.centre->x, m.to.y - m.centre->y) - 2.5) < 1e-6) ++loops;
        if (m.kind == MoveKind::Arc && std::abs(std::hypot(m.to.x - m.centre->x, m.to.y - m.centre->y) - 5) < 1e-6) ++rolls;
        far = std::max(far, std::max(std::abs(m.to.x) - 35, std::abs(m.to.y) - 25));
    }
    EXPECT_GE(loops, 6);
    EXPECT_EQ(rolls, 0);
    EXPECT_GT(far, 2.4);
    EXPECT_LT(far, 6.1);
    // The part is not touched, and as much is left.
    Region part{{{-30, -20}, {30, -20}, {30, 20}, {-30, 20}}};
    for (const auto& m : r.path.stations[0].moves) if (m.to.z < -0.1) EXPECT_FALSE(strictlyInside(grown(part, 4.99), {m.to.x, m.to.y})) << m.to.x << " " << m.to.y;
    EXPECT_GT(removed(r), removed(round));
}
TEST(MillContour, OnlyTheCornersThatALargerToolLeft) {
    Operation o = contour(rounded(30, 20, 4), 4);
    o.within = true;
    o.mill.before = 20;
    const auto r = calculate(plate({endMill(6)}, {o}))[0];
    EXPECT_EQ(good(r), "");
    const auto p = passesOf(r.path);
    EXPECT_EQ(p.size(), 4u);
    for (const auto& q : p) for (const auto& m : q) EXPECT_TRUE(std::abs(m.to.x) > 12 && std::abs(m.to.y) > 4) << m.to.x << " " << m.to.y;
    o.mill.before = 7;
    EXPECT_NE(calculate(plate({endMill(6)}, {o}))[0].error, "");
}
TEST(MillContour, AThinWallFromBothSides) {
    Operation o = contour({line(-30, 1, 30, 1)}, 12);
    o.mill.thickness = 2;
    const auto r = calculate(plate({endMill(10)}, {o}))[0];
    EXPECT_EQ(good(r), "");
    const auto p = passesOf(r.path);
    ASSERT_EQ(p.size(), 6u);
    std::vector<double> y;
    for (const auto& q : p) { double most = 0; for (const auto& m : q) if (std::abs(m.to.x) < 29.9 || m.kind == MoveKind::Feed) most = m.to.y; y.push_back(most); }
    for (std::size_t i = 0; i < 6; ++i) EXPECT_NEAR(p[i].back().to.z, -4.0 * static_cast<double>(i / 2 + 1), 1e-9);
    // The wall between them is 2 mm.
    double above = 1e9, below = -1e9;
    for (const auto& q : p) for (const auto& m : q) if (m.to.z < -1) (m.to.y > 0 ? above = std::min(above, m.to.y) : below = std::max(below, m.to.y));
    EXPECT_NEAR(above - below, 12, 1e-6);
}
// The wall leans 20 degrees: at every depth the corner of the tool is on it.
TEST(MillContour, AWallThatLeans) {
    for (const auto& [form, corner] : {std::pair{MillForm::End, 0.0}, {MillForm::Bull, 2.0}, {MillForm::Ball, 5.0}}) for (const bool within : {false, true}) {
        Tool t = endMill(10, form);
        t.mill.corner = form == MillForm::Bull ? corner : t.mill.corner;
        Operation o = contour(rectangleOf(-30, -20, 30, 20), 10);
        o.within = within; o.depthOfCut = 2; o.mill.wallAngle = 20;
        const auto r = calculate(plate({t}, {o}))[0];
        EXPECT_EQ(good(r), "");
        const double slope = std::tan(radians(20));
        int seen = 0;
        for (const auto& q : passesOf(r.path)) {
            double y = 0;
            for (std::size_t i = 1; i < q.size(); ++i) if (std::abs(q[i].to.y - q[i - 1].to.y) < 1e-6 && std::abs(q[i].to.x - q[i - 1].to.x) > 30) y = std::abs(q[i].to.y);
            const double deep = -q.back().to.z;
            // The corner touches the line from (20, 0) that leans out, or in when it is a pocket.
            const double edge = (within ? 20 - y : y - 20) - (5 - corner), gap = (edge - (deep - corner) * slope) * std::cos(radians(20));
            EXPECT_NEAR(gap, corner, 1e-3) << "depth " << deep;
            ++seen;
        }
        EXPECT_EQ(seen, 5);
    }
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 10);
    o.mill.wallAngle = 20; o.mill.spiral = true;
    EXPECT_NE(calculate(plate({endMill(10)}, {o}))[0].error, "");
}
TEST(MillContour, TellsWhenTheToolTouchesTheWallTooHigh) {
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 20);
    o.depthOfCut = 20;
    EXPECT_TRUE(doubts(o, endMill(8)).empty());
    EXPECT_EQ(doubts(o, endMill(6)).size(), 1u);
    o.depthOfCut = 5;
    EXPECT_TRUE(doubts(o, endMill(6)).empty());
    o.mill.finishCut = true;
    EXPECT_EQ(doubts(o, endMill(6)).size(), 1u);
}
// G61.1 with the number of the strategy: after the approach, and off before the tool goes home.
TEST(MillContour, SmoothingInTheProgram) {
    Operation o = contour(rectangleOf(-30, -20, 30, 20), 4);
    Job j = plate({endMill(10)}, {o, o});
    j.machine = integrexMachine();
    EXPECT_EQ(post(j, "mazak-integrex-i450hs.lua").find("G61.1"), std::string::npos);
    j.operations[0].mill.smooth = true; j.operations[0].mill.smoothLevel = 3;
    const std::string t = post(j, "mazak-integrex-i450hs.lua");
    const auto on = t.find("\nG61.1P3\n"), off = t.find("\nG64\n"), start = t.find("M6"), second = t.find("( OPERATION 2");
    ASSERT_NE(on, std::string::npos) << t;
    ASSERT_NE(off, std::string::npos) << t;
    EXPECT_TRUE(start < on && on < off && off < second);
    EXPECT_EQ(t.find("G61.1", on + 3), std::string::npos);
    // Every control has its own codes, from the machine definition.
    Job f = plate({endMill(10)}, {j.operations[0]});
    EXPECT_NE(post(f, "fanuc-3-axis.lua").find("no smoothing"), std::string::npos);
    f.machine.smoothing = {true, "G5.1Q1R#", "G5.1Q0", 1, 10, 5};
    const std::string u = post(f, "fanuc-3-axis.lua");
    EXPECT_LT(u.find("\nG5.1Q1R3\n"), u.find("\nG5.1Q0\n")) << u;
    f.machine.smoothing = {true, "G8P1", "", 1, 10, 5};
    EXPECT_NE(post(f, "fanuc-3-axis.lua").find("\nG8P1\n"), std::string::npos);
    EXPECT_EQ(Smoothing({true, "G8P1", ""}).name(), "G8P1");
    EXPECT_EQ(j.machine.smoothing.name() + " " + j.machine.smoothing.word(), "G61.1 P");
}
