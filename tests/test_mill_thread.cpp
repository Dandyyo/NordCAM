#include "core/milling.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
using namespace nc;
namespace {
std::string read(const std::string& name) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/" + name, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
Tool threadMill(double d, double pitch, int rows, bool outside = false) {
    Tool t;
    t.number = 9;
    t.name = "THREAD MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(rows > 1 ? MillForm::ThreadMulti : MillForm::ThreadSingle);
    t.pitchMin = t.pitchMax = pitch;
    t.mill.outside = outside;
    t.mill.rows = rows;
    t.fitThreadMill();
    t.fitMill();
    t.fitHolder();
    return t;
}
Operation thread(double major, double pitch, double length, const Tool& t, bool outside = false) {
    Operation o;
    o.process = Process::MillThread;
    o.threadForm = ThreadForm::Metric;
    o.threadDiameter = outside ? major : major - 1.082532 * pitch;
    o.pitch = pitch;
    o.threadDepth = millThreadDepth(o.threadForm, pitch, !outside, t);
    o.depth = length;
    o.clearance = 3;
    o.rpm = 3000;
    o.mill.feed = 400;
    o.mill.threadOutside = outside;
    o.mill.sideCuts = 1;
    o.mill.holes = {{20, 5}};
    return o;
}
const Reach kStock{1, 40, -60};
std::vector<MillMove> path(const Operation& o, const Tool& t) {
    const auto p = makeMillPath(o, t, kStock, integrexMachine());
    EXPECT_TRUE(p) << p.error();
    return p ? p->stations[0].moves : std::vector<MillMove>{};
}
// Every full turn follows the thread: the height goes with the angle around the middle.
void expectHelix(const std::vector<MillMove>& moves, double lead, double x, double y) {
    Point3 at = moves.front().to;
    double angle = 0, z = 0;
    bool on = false;
    for (const MillMove& m : moves) {
        if (m.kind == MoveKind::Rapid) on = false;
        else for (const Point3 p : millPoints(at, m)) {
            const double r = std::hypot(p.x - x, p.y - y);
            if (r > 0.05) {
                const double a = std::atan2(p.y - y, p.x - x);
                if (on) { const double turn = std::remainder(a - angle, 2 * std::numbers::pi); EXPECT_NEAR(p.z - z, turn * lead / (2 * std::numbers::pi), 1e-4); }
                on = true;
                angle = a;
                z = p.z;
            }
        }
        at = m.to;
    }
}
} // namespace

TEST(MillThread, ReachesTheMajorDiameterInAHole) {
    const Tool t = threadMill(7, 1.5, 1);
    const Operation o = thread(10, 1.5, 12, t);
    const auto moves = path(o, t);
    double far = 0;
    for (const MillMove& m : moves) far = std::max(far, std::hypot(m.to.x - 20, m.to.y - 5));
    EXPECT_NEAR(far + 3.5, 5, 1e-4);
    expectHelix(moves, 1.5, 20, 5);
    for (const MillMove& m : moves) if (m.centre) { EXPECT_TRUE(m.ccw); } // up and right-handed
    EXPECT_TRUE(threadClimbs(o.mill, t));
    // The feed is slower in the middle of the tool: (D - d) / D.
    for (const MillMove& m : moves) if (m.centre) EXPECT_NEAR(m.feed, 400 * 0.3, 0.1);
}
TEST(MillThread, HandAndWayDecideTheTurn) {
    const Tool t = threadMill(7, 1.5, 1);
    Operation o = thread(10, 1.5, 12, t);
    for (const bool left : {false, true}) for (const bool up : {false, true}) {
        o.mill.threadLeft = left;
        o.mill.threadUp = up;
        const auto moves = path(o, t);
        expectHelix(moves, left ? -1.5 : 1.5, 20, 5);
        EXPECT_EQ(threadClimbs(o.mill, t), left != up);
        double low = 0, high = -100, first = 1e9;
        Point3 at{};
        for (const MillMove& m : moves) { if (m.centre) { low = std::min(low, m.to.z); high = std::max(high, m.to.z); if (first > 1e8) first = at.z; } at = m.to; }
        EXPECT_EQ(first < (low + high) / 2, up);
    }
}
TEST(MillThread, RowsCutTheWholeLengthInOneTurn) {
    const Tool t = threadMill(7, 1.5, 10);
    Operation o = thread(10, 1.5, 12, t);
    auto turned = [&](const Operation& op) {
        double sum = 0;
        Point3 at{};
        for (const MillMove& m : path(op, t)) { if (m.centre && std::hypot(m.centre->x - 20, m.centre->y - 5) < 1e-6) sum += 90; at = m.to; }
        return sum / 360;
    };
    EXPECT_NEAR(turned(o), 1, 1e-6);
    o.depth = 20; // longer than the teeth
    EXPECT_NEAR(turned(o), 2, 1e-6);
    o.mill.sideCuts = 2;
    o.mill.nullCuts = 1; // at both heights
    EXPECT_NEAR(turned(o), 6, 1e-6);
    o.pitch = 1.25;
    EXPECT_FALSE(makeMillPath(o, t, kStock, integrexMachine()));
}
TEST(MillThread, CutsShareTheChip) {
    const Tool t = threadMill(7, 1.5, 10);
    Operation o = thread(10, 1.5, 12, t);
    o.mill.sideCuts = 4;
    const auto radii = [&] {
        std::vector<double> out;
        for (const MillMove& m : path(o, t)) if (m.centre && std::hypot(m.centre->x - 20, m.centre->y - 5) < 1e-6) { const double r = std::hypot(m.to.x - 20, m.to.y - 5); if (out.empty() || std::abs(out.back() - r) > 1e-6) out.push_back(r); }
        return out;
    };
    auto r = radii();
    ASSERT_EQ(r.size(), 4u);
    EXPECT_NEAR(r[3] - r[0], o.threadDepth / 2, 1e-6); // the first one goes half of the way
    o.mill.evenChip = false;
    r = radii();
    ASSERT_EQ(r.size(), 4u);
    EXPECT_NEAR(r[3] - r[0], o.threadDepth * 3 / 4, 1e-6);
}
TEST(MillThread, GoesToTheTipWhenThatIsAsked) {
    for (const int rows : {1, 8}) for (const bool comp : {false, true}) for (const bool outside : {false, true}) for (const bool up : {false, true}) {
        const Tool t = threadMill(7, 1.5, rows, outside);
        Operation o = thread(outside ? 20 : 10, 1.5, 10, t, outside);
        o.mill.toTip = true;
        o.mill.threadUp = up;
        o.mill.compensation = comp;
        double low = 0;
        for (const MillMove& m : path(o, t)) low = std::min(low, m.to.z);
        EXPECT_GE(low, -10 - 1e-6);
        EXPECT_LT(low, -9.7);
    }
}
TEST(MillThread, CompensationFollowsTheEdge) {
    for (const bool outside : {false, true}) for (const bool up : {false, true}) {
        const Tool t = threadMill(7, 1.5, 8, outside);
        Operation o = thread(outside ? 20 : 10, 1.5, 10, t, outside);
        o.mill.compensation = true;
        o.mill.threadUp = up;
        const auto moves = path(o, t);
        int on = 0, off = 0;
        Point3 at{}, edge{};
        for (const MillMove& m : moves) {
            if (m.compensation == 1 || m.compensation == 2) { ++on; EXPECT_EQ(m.compensation == 1, threadClimbs(o.mill, t)); EXPECT_FALSE(m.centre); }
            if (m.compensation == 3) { ++off; EXPECT_FALSE(m.centre); }
            if (m.centre && m.edge) {
                // Both ends of the arc are as far from its middle, for the edge as for the centre of the cutter.
                EXPECT_NEAR(std::hypot(at.x - m.centre->x, at.y - m.centre->y), std::hypot(m.to.x - m.centre->x, m.to.y - m.centre->y), 1e-6);
                EXPECT_NEAR(std::hypot(edge.x - m.centre->x, edge.y - m.centre->y), std::hypot(m.edge->x - m.centre->x, m.edge->y - m.centre->y), 1e-6);
                EXPECT_NEAR(std::hypot(m.edge->x - m.to.x, m.edge->y - m.to.y), 3.5, 1e-6);
                if (std::hypot(m.centre->x - 20, m.centre->y - 5) < 1e-6) EXPECT_NEAR(std::hypot(m.edge->x - 20, m.edge->y - 5), outside ? 10 - o.threadDepth : 5, 1e-4);
            }
            at = m.to;
            edge = m.edge.value_or(m.to);
        }
        EXPECT_EQ(on, 1);
        EXPECT_EQ(off, 1);
    }
}
TEST(MillThread, StandsFreeOutsideABoss) {
    const Tool t = threadMill(12, 2, 1, true);
    Operation o = thread(24, 2, 15, t, true);
    o.mill.sideCuts = 2;
    o.threadStarts = 3;
    o.pitch = 2;
    const auto moves = path(o, t);
    Point3 at = moves.front().to;
    for (const MillMove& m : moves) {
        // Rapid moves below the surface keep the tool clear of the boss.
        if (m.kind == MoveKind::Rapid && at.z < 1) for (int i = 0; i <= 20; ++i) { const Point3 p = lerp(at, m.to, i / 20.0); if (p.z < 1) EXPECT_GT(std::hypot(p.x - 20, p.y - 5), 12 + 6 + 0.4); }
        at = m.to;
    }
}
TEST(MillThread, ATaperGetsNarrowerInTheHole) {
    Tool t = threadMill(12, 25.4 / 14, 1);
    t.threadForm = ThreadForm::PipeTaper;
    t.fitThreadMill();
    Operation o = thread(20, 25.4 / 14, 12, t);
    o.threadForm = ThreadForm::PipeTaper;
    o.mill.nullCuts = 0;
    const auto moves = path(o, t);
    double deepest = 0, shallowest = -100, low = 0, high = 0;
    Point3 at{};
    for (const MillMove& m : moves) {
        if (m.centre) EXPECT_NEAR(std::hypot(at.x - m.centre->x, at.y - m.centre->y), std::hypot(m.to.x - m.centre->x, m.to.y - m.centre->y), 1e-6);
        if (m.centre && std::hypot(m.centre->x - 20, m.centre->y - 5) < 0.05) { const double r = std::hypot(m.to.x - 20, m.to.y - 5); if (m.to.z < deepest) { deepest = m.to.z; low = r; } if (m.to.z > shallowest) { shallowest = m.to.z; high = r; } }
        at = m.to;
    }
    EXPECT_NEAR((high - low) / (shallowest - deepest), 1.0 / 32, 1e-4);
}
TEST(MillThread, FlankErrorGrowsWithTheCutter) {
    const std::vector<double> known{0.010, 0.015, 0.023, 0.040}; // M10 x 1.5 with 50, 60, 70 and 80 percent
    for (int i = 0; i < 4; ++i) {
        const Tool t = threadMill(5 + i, 1.5, 1);
        EXPECT_NEAR(threadFlankError(thread(10, 1.5, 12, t), t), known[static_cast<std::size_t>(i)], 0.0015);
    }
    const Tool big = threadMill(8.2, 1.5, 1);
    const auto p = makeMillPath(thread(10, 1.5, 12, big), big, kStock, integrexMachine());
    ASSERT_TRUE(p);
    EXPECT_FALSE(p->warnings.empty());
    const Tool no = threadMill(9, 1.5, 1);
    EXPECT_FALSE(makeMillPath(thread(10, 1.5, 12, no), no, kStock, integrexMachine()));
}
TEST(MillThread, IsCutAndWrittenForBothMachines) {
    for (const bool lathe : {true, false}) for (const bool comp : {false, true}) {
        Job j;
        j.machine = lathe ? integrexMachine() : fanucMill();
        j.partLength = 30;
        j.work.part = rectangle({-30, 0, 0, 20});
        j.work.stock = cylinderStock(30, 40, 0, 0, 0);
        Tool drill;
        drill.kind = ToolKind::Drill;
        drill.diameter = 8.4;
        drill.edgeLength = 60;
        const Tool t = threadMill(7, 1.5, 1);
        j.tools = {drill, t};
        Operation h;
        h.process = Process::Holes;
        h.depth = 20;
        h.rpm = 2000;
        h.mill.holes = {{0, 0}};
        Operation o = thread(10, 1.5, 12, t);
        o.toolId = 1;
        o.mill.holes = {{0, 0}};
        o.mill.compensation = comp;
        j.operations = {h, o};
        const auto r = calculate(j);
        ASSERT_EQ(r[1].error, "");
        EXPECT_TRUE(r[1].problems.empty()) << r[1].problems[0];
        EXPECT_TRUE(r[1].path.warnings.empty()) << r[1].path.warnings[0];
        // What is left between the hole and the thread is a bit more than half of a tube with the depth of the thread.
        const double tube = std::numbers::pi * (25 - 4.2 * 4.2) * 12;
        const double removed = r[1].solidBefore->volume() - r[1].solidAfter->volume();
        EXPECT_GT(removed, 0.4 * tube);
        EXPECT_LT(removed, 0.75 * tube);
        const char* file = lathe ? "mazak-integrex-i450hs.lua" : "fanuc-3-axis.lua";
        const auto text = runPost(read(file), file, j, r);
        ASSERT_TRUE(text) << text.error();
        EXPECT_NE(text->text.find(lathe ? "MILL THREADING" : "THREAD MILLING"), std::string::npos);
        EXPECT_NE(text->text.find("G3"), std::string::npos);
        EXPECT_EQ(text->text.find("G41") != std::string::npos, comp);
        if (comp) EXPECT_NE(text->text.find("R5."), std::string::npos) << text->text; // the major diameter
    }
}
