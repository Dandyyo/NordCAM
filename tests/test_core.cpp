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
