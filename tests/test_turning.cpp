// The end of a cut-off, short pecks with a drill on the centre line, and threads that are written without the cycle of the machine.
#include "core/post.hpp"
#include "core/region.hpp"
#include "core/simulate.hpp"
#include "core/turning.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <fstream>
#include <numbers>
#include <regex>
#include <sstream>

using namespace nc;

namespace {
std::string post() {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/mazak-integrex-i450hs.lua");
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
std::string program(const Job& j) {
    const auto out = runPost(post(), "mazak", j, calculate(j));
    EXPECT_TRUE(out) << (out ? "" : out.error());
    return out ? std::regex_replace(out->text, std::regex("\r"), "") : std::string();
}
// A bar that is turned to Ø60, and a blade of 3 mm that parts it off at 50 mm.
Job parting(double end = 0) {
    Job j;
    j.partLength = 50;
    j.work.part = rectangle({-50, 0, 0, 30});
    j.work.stock = rectangle({-90, 0, 0, 30});
    Tool t; t.number = 7; t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 35; t.bAxis = 90;
    j.tools = {t};
    Operation o; o.process = Process::CutOff; o.limits.zEnd = -50; o.feed = 0.1; o.cuttingSpeed = 100; o.maxRpm = 1500; o.cutOffX = end;
    j.operations = {o};
    return j;
}
std::string wrong(const OperationResult& r) { std::string all = r.error; for (const Problem& p : r.problems) all += "\n" + p; return all; }
} // namespace

TEST(CutOff, IsTheSameAsBeforeWithoutTheNewNumbers) {
    Job j = parting();
    const auto r = calculate(j);
    ASSERT_TRUE(wrong(r[0]).empty()) << wrong(r[0]);
    const auto& m = r[0].path.moves;
    ASSERT_EQ(m.size(), 4u);
    EXPECT_NEAR(m[1].to.x, 4, 1e-9);
    EXPECT_NEAR(m[1].feed, 0.1, 1e-9);
    EXPECT_NEAR(m[2].to.x, 0, 1e-9);
    EXPECT_NEAR(m[2].feed, 0.05, 1e-9);
    EXPECT_EQ(program(j).find("G97S", program(j).find("G96S")), std::string::npos);
}
TEST(CutOff, IsSlowerWhereThePartComesLoose) {
    Job j = parting(1);
    Operation& o = j.operations[0];
    o.slowLast = 5;
    o.slowFeed = 40;
    o.slowRpm = 600;
    // 100 m/min is 600 rpm at Ø53, so the spindle is faster than that all the way in the slow part.
    auto r = calculate(j);
    ASSERT_TRUE(wrong(r[0]).empty()) << wrong(r[0]);
    for (const Move& m : r[0].path.moves) EXPECT_EQ(m.rpm > 0, &m >= &r[0].path.moves[2]) << m.to.x;
    std::string t = program(j);
    EXPECT_NE(t.find("\nG1X12.F.1\nG97S600R1\nX2.F.04\nG0X64.\nG97\n"), std::string::npos) << t;
    const double slower = r[0].cuttingTime;
    o.slowRpm = 0;
    EXPECT_LT(calculate(j)[0].cuttingTime, slower);
    // A slow part that begins far out: the spindle is not that fast there yet.
    o.slowLast = 25;
    o.slowRpm = 800;
    r = calculate(j);
    const double reached = 100 * 1000 / (2 * std::numbers::pi * 800);
    const auto first = std::ranges::find_if(r[0].path.moves, [](const Move& m) { return m.rpm > 0; });
    ASSERT_NE(first, r[0].path.moves.end());
    EXPECT_NEAR(std::prev(first)->to.x, reached, 1e-6);
    EXPECT_NEAR(std::prev(first)->feed, 0.04, 1e-9);
    // A speed that it never gets to changes nothing.
    o.slowRpm = 1500;
    for (const Move& m : calculate(j)[0].path.moves) EXPECT_EQ(m.rpm, 0);
    // With a constant speed it is slower from where the slow part begins.
    o.css = false; o.rpm = 1000; o.slowLast = 5; o.slowRpm = 400;
    t = program(j);
    EXPECT_NE(t.find("\nG1X12.F.1\nG97S400R1\nX2.F.04\n"), std::string::npos) << t;
    // The pecks are slower there too.
    o.peck = 2;
    r = calculate(j);
    for (std::size_t i = 1; i < r[0].path.moves.size(); ++i) {
        const Move& m = r[0].path.moves[i];
        if (m.kind == MoveKind::Feed) { EXPECT_NEAR(m.feed, m.to.x < 6 - 1e-6 ? 0.04 : 0.1, 1e-9) << m.to.x; }
    }
    // A post without the block must not leave it out in silence.
    const auto old = runPost(std::regex_replace(post(), std::regex("spindle_speed ="), "other ="), "old", j, calculate(j));
    ASSERT_FALSE(old);
    EXPECT_NE(old.error().find("spindle_speed"), std::string::npos);
}
TEST(CutOff, BreaksTheEdgeBeforeThePartComesLoose) {
    for (const double bore : {0.0, 12.0}) for (const bool corner : {false, true}) for (const Side side : {Side::Main, Side::Sub}) {
        Job j = parting();
        if (bore > 0) { j.work.part = rectangle({-50, 0, bore, 30}); j.work.stock = rectangle({-90, 0, bore, 30}); j.operations[0].cutOffX = bore - 0.5; }
        if (side == Side::Sub) { j.second = j.work; j.secondLength = 50; j.work = {}; }
        j.tools[0].otherCorner = corner;
        Operation& o = j.operations[0];
        o.side = side;
        o.edgeBreak = 1;
        o.peck = 4;
        const auto r = calculate(j);
        ASSERT_TRUE(wrong(r[0]).empty()) << wrong(r[0]);
        // The piece has a chamfer of 1 mm, and the rest of it is as it was.
        Region piece = intersect(r[0].stockAfter, rectangle({-50, 1, 0, 100}));
        const Region sharp = rectangle({-50, 0, bore, 30});
        const Region gone = subtract(sharp, piece);
        EXPECT_NEAR(area(gone), 0.5, 0.01);
        EXPECT_NEAR(bounds(gone)->xMin, 29, 0.01);
        EXPECT_NEAR(bounds(gone)->zMax, -49, 0.01);
        EXPECT_NEAR(area(r[0].path.broken), 0.5, 1e-9);
        // The bar behind it is only cut by the width of the blade.
        EXPECT_NEAR(area(intersect(r[0].stockAfter, rectangle({-90, -53, 0, 100}))), 37 * (30 - bore), 0.01);
    }
    // Without a part that is drawn the edge is the one of the stock.
    Job j = parting();
    j.work.part.clear();
    j.operations[0].edgeBreak = 0.5;
    auto r = calculate(j);
    ASSERT_TRUE(wrong(r[0]).empty()) << wrong(r[0]);
    EXPECT_NEAR(area(subtract(rectangle({-50, 0, 0, 30}), r[0].stockAfter)), 0.125, 0.005);
    // A chamfer that is drawn on the part already is the one that is cut.
    j.work.part = subtract(rectangle({-50, 0, 0, 30}), {{{-50, 29.5}, {-49.5, 30}, {-50, 30}}});
    r = calculate(j);
    ASSERT_TRUE(wrong(r[0]).empty()) << wrong(r[0]);
    EXPECT_NEAR(area(subtract(j.work.part, r[0].stockAfter)), 0, 0.005);
    // There has to be something left that holds the part, and there has to be a part.
    j.operations[0].cutOffX = 28.8;
    EXPECT_FALSE(calculate(j)[0].error.empty());
    j.operations[0].cutOffX = 0;
    j.operations[0].limits.zEnd = -95;
    EXPECT_FALSE(calculate(j)[0].error.empty());
    // A shoulder just in front of the cut is in the way, and it is told.
    j = parting();
    j.work.part = unite(rectangle({-50, 0, 0, 20}), rectangle({-49, 0, 0, 30}));
    j.work.stock = unite(rectangle({-90, 0, 0, 20}), rectangle({-49, 0, 0, 30}));
    EXPECT_EQ(wrong(calculate(j)[0]), "");
    j.operations[0].edgeBreak = 1;
    EXPECT_NE(wrong(calculate(j)[0]).find("Rapid move through the stock"), std::string::npos);
}
TEST(CutOff, ALargeChamferIsCutInSeveralPasses) {
    // 3 mm with a blade of 2 mm, and a bar that is still Ø80 over a part of Ø60.
    for (const bool thick : {false, true}) {
        Job j = parting();
        j.tools[0].width = thick ? 3 : 2;
        j.operations[0].edgeBreak = thick ? 1 : 3;
        if (thick) j.work.stock = rectangle({-90, 0, 0, 40});
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "");
        const auto& m = r[0].path.moves;
        int passes = 0;
        double before = bounds(j.work.stock)->xMax;
        for (std::size_t i = 1; i < m.size(); ++i) {
            if (m[i].kind != MoveKind::Feed || std::abs(m[i].to.z - m[i - 1].to.z) < 1e-9) continue;
            ++passes;
            EXPECT_NEAR(m[i].to.z - m[i - 1].to.z, m[i].to.x - m[i - 1].to.x, 1e-9); // 45 degrees
            EXPECT_LT(before - m[i].to.x, 0.81 * j.tools[0].width);
            before = m[i].to.x;
        }
        EXPECT_EQ(passes, thick ? 5 : 2);
        EXPECT_NEAR(area(subtract(rectangle({-50, 0, 0, 30}), r[0].stockAfter)), thick ? 0.5 : 4.5, 0.02);
    }
}
TEST(CutOff, IsSlowFromTheHole) {
    Job j = parting();
    j.work.part = rectangle({-50, 0, 20, 30});
    j.work.stock = rectangle({-90, 0, 20, 30});
    Operation& o = j.operations[0];
    o.slowRpm = 300;
    const auto r = calculate(j);
    ASSERT_EQ(wrong(r[0]), "");
    const auto& m = r[0].path.moves;
    ASSERT_EQ(m.size(), 5u);
    EXPECT_NEAR(m[1].to.x, 24, 1e-9); // 4 mm before the part is loose
    EXPECT_NEAR(m[2].to.x, 19, 1e-9);
    EXPECT_NEAR(m[2].feed, 0.05, 1e-9);
    EXPECT_EQ(m[2].rpm, 300);
    EXPECT_NEAR(m[3].to.x, 0, 1e-9);  // through the air
    EXPECT_NEAR(m[3].feed, 0.1, 1e-9);
    // A hole that ends inside the slot: the part is loose when the blade is through at one place.
    j.work.stock = subtract(rectangle({-90, 0, 0, 30}), rectangle({-51.5, 1, -1, 20}));
    EXPECT_NEAR(calculate(j)[0].path.moves[1].to.x, 24, 1e-9);
    // Nothing is slow, so the spindle is not either.
    o.slowLast = 0;
    for (const Move& move : calculate(j)[0].path.moves) EXPECT_EQ(move.rpm, 0);
}
TEST(Turning, AShortRetractBreaksTheChipOfADrill) {
    Job j;
    j.work.stock = rectangle({-100, 0, 0, 30});
    Tool t; t.kind = ToolKind::Drill; t.diameter = 10; t.edgeLength = 80; t.noseRadius = 0;
    j.tools = {t};
    Operation o; o.process = Process::Drill; o.css = false; o.depth = 40; o.peck = 10; o.feed = 0.1;
    j.operations = {o};
    const auto highest = [&] {
        const auto r = calculate(j);
        EXPECT_TRUE(wrong(r[0]).empty()) << wrong(r[0]);
        double top = -1e9;
        const auto& m = r[0].path.moves;
        for (std::size_t i = 1; i + 1 < m.size(); ++i) top = std::max(top, m[i].to.z);
        EXPECT_NEAR(bounds(subtract(j.work.stock, r[0].stockAfter))->zMin, -40 - 5 / std::tan(t.pointAngle * std::numbers::pi / 360), 0.01);
        return top;
    };
    EXPECT_NEAR(highest(), 2, 1e-9);   // all the way out
    j.operations[0].peckShort = true;
    j.operations[0].peckRetract = 0.5;
    EXPECT_NEAR(highest(), -9.5, 1e-9); // the first peck ends at -10
    j.operations[0].peckRetract = 10;
    EXPECT_FALSE(calculate(j)[0].error.empty());
}
TEST(Thread, RunInSmallestCutAndAngle) {
    Job j;
    j.work.stock = rectangle({-60, 0, 0, 15});
    Tool t; t.kind = ToolKind::Thread; t.noseRadius = 0.1; t.leadAngle = 60; t.tipAngle = 60;
    j.tools = {t};
    Operation o; o.process = Process::Thread; o.css = false; o.rpm = 800; o.threadDiameter = 30; o.pitch = 1.5; o.threadDepth = 0.92; o.firstCut = 0.25; o.threadAllowance = 0.05;
    o.limits.zStart = 0; o.limits.zEnd = -20; o.threadCycle = false;
    j.operations = {o};
    Operation& op = j.operations[0];
    const auto starts = [&] { // where each cut begins
        std::vector<Point> out;
        const auto r = calculate(j);
        EXPECT_TRUE(r[0].error.empty()) << r[0].error;
        const auto& m = r[0].path.moves;
        for (std::size_t i = 1; i < m.size(); ++i) if (m[i].kind == MoveKind::Thread) out.push_back(m[i - 1].to);
        return out;
    };
    const auto before = starts();
    EXPECT_EQ(before.size(), threadCuts(op).size());
    EXPECT_NEAR(before.back().z, 3, 1e-9); // two leads
    op.threadRunIn = 5;
    EXPECT_NEAR(starts().back().z, 5, 1e-9);
    EXPECT_TRUE(calculate(j)[0].problems.empty());
    op.threadRunIn = 1;
    EXPECT_FALSE(calculate(j)[0].problems.empty()); // less than a turn
    op.threadRunIn = 0;
    // No cut is thinner than this, apart from the finishing.
    op.smallestCut = 0.08;
    const auto cuts = threadCuts(op);
    EXPECT_LT(cuts.size(), before.size());
    for (std::size_t i = 1; i + 1 < cuts.size(); ++i) EXPECT_GE(cuts[i] - cuts[i - 1], 0.08 - 1e-9) << i;
    EXPECT_NEAR(cuts.back(), 0.92, 1e-9);
    EXPECT_EQ(starts().size(), cuts.size());
    {
        Operation n = op;
        n.firstCut = 0.1; n.smallestCut = 0.05; n.threadDepth = 0.5; // the sum of them is not exact
        const auto all = threadCuts(n);
        EXPECT_EQ(all.size(), 9u);
        for (std::size_t i = 1; i < all.size(); ++i) EXPECT_GT(all[i] - all[i - 1], 0.049) << i;
        n.firstCut = 0.25; n.smallestCut = 0.05; n.threadDepth = 0.31; // also the one after the first
        const auto three = threadCuts(n);
        ASSERT_EQ(three.size(), 3u);
        EXPECT_NEAR(three[0], 0.13, 1e-9);
        EXPECT_NEAR(three[1], 0.26, 1e-9);
        n.threadDepth = 0.5;
        n.firstCut = 0.12; n.smallestCut = 0.2;
        EXPECT_NEAR(threadCuts(n)[0], 0.12, 1e-9); // the first cut is the thickest
        for (std::size_t i = 1; i < threadCuts(n).size(); ++i) EXPECT_LT(threadCuts(n)[i] - threadCuts(n)[i - 1], 0.121) << i;
    }
    {
        Job tiny = j; // hundreds of cuts, and then all the rest in one
        tiny.operations[0].firstCut = 0.01;
        tiny.operations[0].smallestCut = 0;
        EXPECT_NE(calculate(tiny)[0].error.find("first cut"), std::string::npos);
    }
    // Along the flank a deeper cut starts nearer the thread, and one degree less makes the way in steeper.
    const auto angle = [&] { const auto s = starts(); return std::atan((s.front().z - s.back().z) / (s.front().x - s.back().x)) * 180 / std::numbers::pi; };
    EXPECT_NEAR(angle(), 30, 0.01);
    op.flankFree = 1;
    EXPECT_NEAR(angle(), 29, 0.01);
    op.flankInfeed = false;
    EXPECT_NEAR(angle(), 0, 0.01);
    // In the cycle the machine decides, so the path shows what it would have been.
    op.flankInfeed = true;
    op.threadCycle = true;
    EXPECT_EQ(threadCuts(op).size(), before.size());
    EXPECT_NEAR(angle(), 30, 0.01);
    op.threadRunIn = 6;
    EXPECT_NE(program(j).find("Z6."), std::string::npos);
}

TEST(Turning, TellsWhenTheFirstCutTakesWhatStandsOutsideTheLimit) {
    Job j;
    j.partLength = 60;
    j.work.part = rectangle({-60, 0, 0, 20});
    j.work.stock = rectangle({-90, 0, 0, 40});
    Tool t; t.number = 1; t.kind = ToolKind::Outside;
    j.tools = {t};
    Operation o; o.process = Process::Rough; o.depthOfCut = 2; o.limits.zEnd = -50;
    const auto told = [&](std::optional<double> largest) {
        o.limits.xMax = largest;
        j.operations = {o};
        const auto r = calculate(j);
        EXPECT_EQ(r[0].error, "");
        return std::ranges::any_of(r[0].path.warnings, [](const std::string& w) { return w.find("outside the limit") != std::string::npos; });
    };
    EXPECT_FALSE(told({}));
    EXPECT_FALSE(told(41));
    EXPECT_FALSE(told(40)); // as large as the bar
    EXPECT_TRUE(told(25)); // 15 mm of stock stands outside it
    // Turned off already, it is as it should be.
    Operation first = o; first.limits.xMax.reset(); first.limits.xMin = 25; first.tile = 1;
    o.limits.xMax = 25; o.tile = 2;
    j.operations = {first, o};
    const auto r = calculate(j);
    EXPECT_TRUE(r[1].path.warnings.empty()) << (r[1].path.warnings.empty() ? "" : r[1].path.warnings[0]);
    // In a recess, where nothing is open from the front.
    j.work.part = subtract(rectangle({-60, 0, 0, 30}), rectangle({-50, -20, 20, 31}));
    j.work.stock = rectangle({-90, 0, 0, 35});
    j.tools[0].tipAngle = 35; j.tools[0].leadAngle = 117.5;
    o.undercuts = true; o.limits.zStart = -20; o.limits.xMax.reset();
    EXPECT_FALSE(told({}));
    EXPECT_TRUE(told(30));
    j.work.stock = rectangle({-90, 0, 0, 30});
    EXPECT_FALSE(told(30));
}
