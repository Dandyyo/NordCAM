// A contour in several cuts, the stop to measure before the last one, and chips that are broken on the way.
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
std::string program(const Job& j) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/mazak-integrex-i450hs.lua");
    std::stringstream s;
    s << f.rdbuf();
    const auto out = runPost(s.str(), "mazak", j, calculate(j));
    EXPECT_TRUE(out) << (out ? "" : out.error());
    return out ? std::regex_replace(out->text, std::regex("\r"), "") : std::string();
}
std::string wrong(const OperationResult& r) { std::string all = r.error; for (const Problem& p : r.problems) all += "\n" + p; for (const auto& w : r.path.warnings) all += "\n" + w; return all; }
// Ø40 and Ø60, with 1 mm of stock in radius on both.
Job shaft() {
    Job j;
    j.partLength = 80;
    j.work.part = unite(rectangle({-30, 0, 0, 20}), rectangle({-80, -30, 0, 30}));
    j.work.stock = unite(rectangle({-29, 0.0, 0, 21}), rectangle({-120, -29, 0, 31}));
    Tool t; t.number = 3; t.kind = ToolKind::Outside; t.noseRadius = 0.4; t.tipAngle = 55; t.leadAngle = 93;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.limits.zEnd = -70; o.feed = 0.1;
    j.operations = {o};
    return j;
}
// The diameters where the insert goes straight along Z at the feed, in the order they are cut.
std::vector<double> diameters(const Toolpath& p) {
    std::vector<double> out;
    for (std::size_t i = 1; i < p.moves.size(); ++i)
        if (p.moves[i].kind == MoveKind::Feed && std::abs(p.moves[i].to.x - p.moves[i - 1].to.x) < 1e-6 && std::abs(p.moves[i].to.z - p.moves[i - 1].to.z) > 5) out.push_back(std::round(p.moves[i].to.x * 2000) / 1000);
    return out;
}
using Sizes = std::vector<double>;
} // namespace

TEST(Cuts, GoFromTheOutermostToTheFinishedSize) {
    Job j = shaft();
    EXPECT_EQ(diameters(calculate(j)[0].path), (Sizes{40, 60}));
    Operation& o = j.operations[0];
    o.cuts = 3; o.cutStep = 0.3; o.springCuts = 1;
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_EQ(diameters(r[0].path), (Sizes{41.2, 61.2, 40.6, 60.6, 40, 60, 40, 60}));
    // They are on top of what the operation leaves.
    o.finishStock = 0.1;
    EXPECT_EQ(diameters(calculate(j)[0].path), (Sizes{41.4, 61.4, 40.8, 60.8, 40.2, 60.2, 40.2, 60.2}));
    o.cutStep = 0;
    EXPECT_NE(calculate(j)[0].error, "");
}
TEST(Cuts, GoDownBehindTheFrontCorner) {
    Job j = shaft();
    Tool& t = j.tools[0];
    t.tipAngle = 35;
    // A neck between two collars of the same size, and a relief behind a chamfered end.
    j.work.part = unite(unite(rectangle({-20, 0, 0, 30}), rectangle({-50, -20, 0, 20})), rectangle({-80, -50, 0, 30}));
    j.work.stock = intersect(inflate(j.work.part, 0.5), rectangle({-120, 0, 0, 60}));
    auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_EQ(diameters(r[0].path), (Sizes{60, 40, 60}));
    j.work.part = unite(normalized({{{0, 0}, {0, 14}, {-1, 15}, {-20, 15}, {-20, 0}}}), unite(rectangle({-30, -20, 0, 12.5}), rectangle({-80, -30, 0, 20})));
    j.work.stock = intersect(inflate(j.work.part, 0.5), rectangle({-120, 0, 0, 60}));
    r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_EQ(diameters(r[0].path), (Sizes{30, 25, 40}));
    // The cut still begins at the corner in front, and not down at the centre line.
    for (const Move& m : r[0].path.moves) EXPECT_GT(m.to.x, 12.4);
    // A part that is thinner behind, and a hole that is wider behind its opening.
    j.work.part = unite(rectangle({-20, 0, 0, 30}), rectangle({-80, -20, 0, 20}));
    j.work.stock = intersect(inflate(j.work.part, 0.5), rectangle({-120, 0, 0, 60}));
    EXPECT_EQ(diameters(calculate(j)[0].path), (Sizes{60, 40}));
    j.work.part = subtract(subtract(rectangle({-80, 0, 0, 50}), rectangle({-81, 1, 0, 25})), rectangle({-50, -20, 0, 30}));
    j.work.stock = intersect(inflate(j.work.part, 0.5), rectangle({-120, 0, 0, 60}));
    t.kind = ToolKind::Inside;
    j.operations[0].approach = Approach::Inside;
    r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_EQ(diameters(r[0].path), (Sizes{50, 60, 50}));
    // With a limit behind the part it stops at the corner there, and does not go down the back.
    t.kind = ToolKind::Outside;
    j.operations[0].approach = Approach::Outside;
    j.operations[0].limits.zEnd = -84;
    j.work.part = unite(rectangle({-20, 0, 0, 20}), rectangle({-80, -20, 0, 30}));
    j.work.stock = unite(intersect(inflate(j.work.part, 0.5), rectangle({-80, 0, 0, 60})), rectangle({-120, -80, 0, 40}));
    r = calculate(j);
    EXPECT_EQ(r[0].error, "");
    for (const Move& m : r[0].path.moves) EXPECT_GT(m.to.x, 19.5); // it begins at the corner in front
    for (const Move& m : r[0].path.moves) if (m.to.z < -70) { EXPECT_GT(m.to.x, 29.5); }
}
TEST(Cuts, StopToMeasureBeforeTheLastOne) {
    Job j = shaft();
    Operation a = j.operations[0];
    a.cuts = 2; a.cutStep = 0.25; a.springCuts = 1; a.part = 1; a.stop = 2; a.tile = 1;
    Operation b = a;
    b.part = 2; b.stop = 0; b.tile = 2;
    j.operations = {a, b};
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]) + wrong(r[1]), "");
    EXPECT_EQ(diameters(r[0].path), (Sizes{40.5, 60.5}));
    EXPECT_EQ(r[0].path.measure, (Sizes{20.25, 30.25}));
    EXPECT_EQ(diameters(r[1].path), (Sizes{40, 60, 40, 60}));
    EXPECT_TRUE(r[1].path.measure.empty());
    const std::string nc = program(j);
    const auto at = nc.find("( MEASURE D40.5 D60.5 )\n( THE LAST CUT TAKES .5 ON THE DIAMETER )\nM0\n");
    ASSERT_NE(at, std::string::npos) << nc;
    EXPECT_EQ(nc.find("MEASURE", at + 10), std::string::npos);
    // The tool is called once more after the stop, so that a changed offset is read.
    EXPECT_NE(nc.find("T003", at), std::string::npos) << nc.substr(at);
    // One cut is not enough to stop before the last.
    j.operations[0].cuts = j.operations[1].cuts = 1;
    EXPECT_EQ(diameters(calculate(j)[0].path), (Sizes{40.5, 60.5}));
}
bool noted(const OperationResult& r, const char* text) { return std::ranges::any_of(r.path.notes, [&](const std::string& n) { return n.find(text) != std::string::npos; }); }
TEST(Cuts, OnlyWhatIsCutIsMeasured) {
    Job j = shaft();
    Operation& o = j.operations[0];
    o.cuts = 2; o.cutStep = 0.25; o.part = 1; o.stop = 2;
    EXPECT_TRUE(calculate(j)[0].path.notes.empty());
    // 0.2 mm is left on the first diameter: the cut at 0.25 goes past it, and the tool says nothing about its size there.
    j.work.stock = unite(rectangle({-29, 0.0, 0, 20.2}), rectangle({-120, -29, 0, 31}));
    auto r = calculate(j)[0];
    EXPECT_EQ(wrong(r), "");
    EXPECT_EQ(r.path.measure, (Sizes{30.25}));
    EXPECT_TRUE(noted(r, "less stock than the last cut takes"));
    EXPECT_NE(program(j).find("( MEASURE D60.5 )\n( THE LAST CUT TAKES .5 ON THE DIAMETER )\nM0\n"), std::string::npos);
    // It is there when one of the cuts before the stop takes it.
    o.cutStep = 0.1; o.cuts = 3;
    EXPECT_EQ(calculate(j)[0].path.measure, (Sizes{20.1, 30.1}));
    // And nothing at all.
    o.cutStep = 0.25; o.cuts = 2;
    j.work.stock = unite(rectangle({-29.8, 0.0, 0, 20.2}), rectangle({-120, -29.8, 0, 30.2}));
    r = calculate(j)[0];
    EXPECT_TRUE(r.path.measure.empty());
    EXPECT_TRUE(noted(r, "nothing to measure"));
    const std::string nc = program(j);
    EXPECT_EQ(nc.find("MEASURE"), std::string::npos) << nc;
    EXPECT_EQ(nc.find("LAST CUT"), std::string::npos) << nc;
}
TEST(Cuts, OneStopForSeveralShapes) {
    Job j = shaft();
    Operation a = j.operations[0];
    a.cuts = 2; a.cutStep = 0.25; a.part = 1; a.limits.zEnd = -28;
    Operation b = a;
    b.limits.zStart = -31; b.limits.zEnd = -70; b.stop = 2;
    Operation c = a, d = b;
    c.part = d.part = 2; d.stop = 0;
    j.operations = {a, b, c, d};
    for (std::size_t i = 0; i < 4; ++i) j.operations[i].tile = static_cast<int>(i) + 1;
    std::string nc = program(j);
    EXPECT_NE(nc.find("( MEASURE D40.5 D60.5 )\n( THE LAST CUT TAKES .5 ON THE DIAMETER )\nM0\n"), std::string::npos) << nc;
    EXPECT_EQ(nc.find("MEASURE"), nc.rfind("MEASURE"));
    for (const auto& r : calculate(j)) EXPECT_FALSE(noted(r, "no program stop"));
    // An optional stop is a stop as well, and the spindle must stand still then too.
    const auto stops = [](const std::string& t) { const auto at = t.find("( MEASURE"); return t.substr(t.rfind("T003", at), at - t.rfind("T003", at)).find("M205") != std::string::npos; };
    EXPECT_TRUE(stops(nc)) << nc;
    j.operations[1].stop = 1;
    nc = program(j);
    EXPECT_NE(nc.find("( THE LAST CUT TAKES .5 ON THE DIAMETER )\nM1\n"), std::string::npos) << nc;
    EXPECT_TRUE(stops(nc)) << nc;
    // It goes with the operation that has it.
    j.operations[1].stop = 2;
    j.operations[1].off = j.operations[3].off = true;
    const auto r = calculate(j);
    EXPECT_TRUE(noted(r[0], "no program stop before the last cut"));
}
TEST(Cuts, FacingTellsWhatIsLeftInZ) {
    Job j = shaft();
    j.work.stock = unite(rectangle({-29, 1, 0, 21}), rectangle({-120, -29, 0, 31}));
    Operation& o = j.operations[0];
    o.approach = Approach::Face; o.limits = {}; o.limits.xMax = 21; o.limits.zEnd = 0; o.part = 1; o.stop = 2; o.cuts = 2; o.cutStep = 0.2;
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_TRUE(r[0].path.measure.empty());
    const std::string nc = program(j);
    EXPECT_NE(nc.find("( THE LAST CUT TAKES .2 IN Z )\nM0\n"), std::string::npos) << nc;
    EXPECT_EQ(nc.find("MEASURE"), std::string::npos);
}
TEST(Cuts, AGrooveThatIsTooNarrowForAllOfThem) {
    Job j;
    j.partLength = 60;
    j.work.part = subtract(rectangle({-60, 0, 0, 30}), rectangle({-34, -30, 24, 40})); // 4 mm wide
    j.work.stock = subtract(rectangle({-90, 0, 0, 30}), rectangle({-33.9, -30.1, 24.1, 40}));
    Tool t; t.number = 5; t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 12; t.bAxis = 90;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.feed = 0.05; o.limits.zStart = -25; o.limits.zEnd = -40;
    j.operations = {o};
    EXPECT_EQ(wrong(calculate(j)[0]), "");
    j.operations[0].cuts = 3;
    j.operations[0].cutStep = 0.3; // 0.6 on both sides is too much, 0.3 is not
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_TRUE(std::ranges::any_of(r[0].path.notes, [](const std::string& n) { return n.find("no room for all the cuts") != std::string::npos; }));
    EXPECT_LT(area(subtract(intersect(r[0].stockAfter, rectangle({-40, -25, 0, 40})), j.work.part)), 0.1);
}

TEST(Cuts, AGrooveWithoutRoomBeforeTheStop) {
    Job j;
    j.partLength = 60;
    j.work.part = subtract(rectangle({-60, 0, 0, 30}), rectangle({-33.4, -30, 24, 40}));
    j.work.stock = subtract(rectangle({-90, 0, 0, 30}), rectangle({-33.3, -30.1, 25, 40}));
    Tool t; t.number = 5; t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 12; t.bAxis = 90;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.feed = 0.05; o.limits.zStart = -25; o.limits.zEnd = -40; o.cuts = 2; o.cutStep = 0.25; o.part = 1; o.stop = 2;
    j.operations = {o};
    // It does not go over the top of the groove instead, and call that a size.
    EXPECT_NE(calculate(j)[0].error.find("no room in the groove"), std::string::npos) << calculate(j)[0].error;
    j.operations[0].part = 2;
    EXPECT_EQ(wrong(calculate(j)[0]), "");
    j.operations[0].part = 1;
    j.operations[0].cutStep = 0.1;
    const auto r = calculate(j);
    EXPECT_EQ(wrong(r[0]), "");
    EXPECT_EQ(r[0].path.measure.size(), 1u);
}
TEST(Cuts, StartInFrontAlsoWhenTheFirstHasNoRoom) {
    Job j;
    j.partLength = 60;
    j.work.part = subtract(rectangle({-60, 0, 25, 40}), rectangle({-34, -30, 0, 28})); // 4 mm wide, in a hole
    j.work.stock = subtract(rectangle({-90, 0, 25, 40}), rectangle({-33.9, -30.1, 0, 27.9}));
    Tool t; t.number = 6; t.kind = ToolKind::GrooveInside; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 6; t.bAxis = 0;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.approach = Approach::Inside; o.feed = 0.05; o.limits.zStart = -30; o.limits.zEnd = -34; o.cuts = 3; o.cutStep = 0.3;
    j.operations = {o};
    const auto r = calculate(j)[0];
    ASSERT_EQ(r.error, "");
    EXPECT_TRUE(noted(r, "no room for all the cuts"));
    EXPECT_GT(r.path.moves.front().to.z, 0);
    EXPECT_TRUE(std::ranges::none_of(r.problems, [](const Problem& p) { return p.find("between the cut and the tool change") != std::string::npos; }));
}

namespace {
// The longest chip, in metres, and how many times it is broken.
std::pair<double, int> chips(const Toolpath& p) {
    double now = 0, most = 0;
    int pieces = 0;
    for (std::size_t i = 1; i < p.moves.size(); ++i) {
        const Point a = p.moves[i - 1].to, b = p.moves[i].to;
        if (p.moves[i].kind == MoveKind::Rapid) { pieces += now > 0; now = 0; continue; }
        now += std::numbers::pi * (std::abs(a.x) + std::abs(b.x)) * distance(a, b) / p.moves[i].feed / 1000;
        if (pieces > 0) most = std::max(most, now); // the first one also has the way in, through the air
    }
    return {most, pieces};
}
} // namespace
TEST(Chips, AreBrokenInRoughing) {
    Job j = shaft();
    j.work.stock = rectangle({-120, 0, 0, 34});
    Operation& o = j.operations[0];
    o.process = Process::Rough; o.depthOfCut = 2.5; o.feed = 0.25;
    for (const Approach way : {Approach::Outside, Approach::Face}) for (const bool reverse : {false, true}) for (const bool finish : {false, true}) {
        if (way == Approach::Face && reverse) continue;
        o.finishPass = finish;
        j.tools[0].tipAngle = reverse ? 35 : 55; j.tools[0].leadAngle = reverse ? 117.5 : 93;
        o.approach = way; o.reverse = reverse; o.chipBreak = false; o.limits = {};
        if (way == Approach::Outside) o.limits.zEnd = -70; else { o.limits.zEnd = 0; j.work.stock = rectangle({-120, 6, 0, 34}); }
        const auto plain = calculate(j)[0];
        EXPECT_EQ(wrong(plain), "");
        o.chipBreak = true;
        o.chipLength = 2;
        const auto r = calculate(j)[0];
        EXPECT_EQ(wrong(r), "");
        const auto [before, few] = chips(plain.path);
        const auto [after, many] = chips(r.path);
        EXPECT_GT(before, 4.0);
        EXPECT_LT(after, 2.0 + 2 * std::numbers::pi * 34 * 1.5 / 0.25 / 1000); // the last piece can be a little longer
        EXPECT_GT(many, 2 * few);
        // The same is cut, and the insert never goes with rapid into what is left.
        EXPECT_LT(std::abs(area(subtract(plain.stockAfter, r.stockAfter)) + area(subtract(r.stockAfter, plain.stockAfter))), 0.05);
        EXPECT_TRUE(std::ranges::none_of(r.path.notes, [](const std::string& n) { return n.find("goes through stock") != std::string::npos; }));
    }
    o.chipLength = 0;
    EXPECT_NE(calculate(j)[0].error, "");
}
TEST(Chips, AreBrokenAlongAContour) {
    Job j = shaft();
    Operation& o = j.operations[0];
    const auto plain = calculate(j)[0];
    o.chipBreak = true; o.chipLength = 4;
    for (const bool reverse : {false, true}) {
        o.reverse = reverse;
        if (reverse) { j.tools[0].tipAngle = 35; j.tools[0].leadAngle = 117.5; }
        const auto r = calculate(j)[0];
        EXPECT_EQ(wrong(r), "");
        EXPECT_GT(chips(r.path).second, 5);
        EXPECT_LT(chips(r.path).first, 4.6);
        EXPECT_LT(area(subtract(j.work.part, r.stockAfter)), 0.01);
        o.chipBreak = false;
        const auto same = calculate(j)[0];
        o.chipBreak = true;
        EXPECT_LT(area(subtract(same.stockAfter, r.stockAfter)) + area(subtract(r.stockAfter, same.stockAfter)), 0.02);
        // The cuts are drawn on the surface, also after the insert has let go.
        for (std::size_t i = 1; i < r.path.moves.size(); ++i) {
            const Point a = r.path.moves[i - 1].to, b = r.path.moves[i].to;
            if (r.path.moves[i].kind != MoveKind::Feed || std::abs(a.x - b.x) > 1e-6 || (reverse ? b.z - a.z : a.z - b.z) < 2) continue;
            EXPECT_NEAR(r.path.shown[i].front().x, a.x < 25 ? 20 : 30, 0.01) << i;
            EXPECT_NEAR(r.path.shown[i].back().x, a.x < 25 ? 20 : 30, 0.01) << i;
        }
    }
}
TEST(Chips, CanBeBrokenAnywhere) {
    // Also right at the start and the end of the small arcs around the corners.
    Job j = shaft();
    j.tools[0].tipAngle = 80; j.tools[0].leadAngle = 95; j.tools[0].noseRadius = 0.8;
    Operation& o = j.operations[0];
    const auto plain = calculate(j)[0];
    o.chipBreak = true;
    for (int i = 0; i < 60; ++i) {
        o.chipLength = 1 + 0.1 * i;
        const auto r = calculate(j)[0];
        ASSERT_EQ(wrong(r), "") << o.chipLength;
        EXPECT_LT(area(subtract(plain.stockAfter, r.stockAfter)) + area(subtract(r.stockAfter, plain.stockAfter)), 0.02) << o.chipLength;
    }
}
TEST(Chips, AreBrokenOnArcs) {
    // A crown with a radius of 200 on a shaft.
    Job j;
    j.partLength = 100;
    const Profile crown{{{0, 48}, {-80, 48}, Point{-40, 48 - std::sqrt(200.0 * 200 - 1600)}, true}};
    Polyline top = toPolyline(crown, 0.002);
    for (const Point p : {Point{-100, 48}, Point{-100, 0}, Point{0, 0}}) top.push_back(p);
    j.work.part = normalized({top});
    j.work.arcs = crown;
    j.work.stock = unite(inflate(j.work.part, 0.5), rectangle({-140, -99, 0, 48.5}));
    Tool t; t.number = 3; t.kind = ToolKind::Outside; t.noseRadius = 0.4; t.tipAngle = 55; t.leadAngle = 93;
    j.tools = {t};
    Operation o; o.process = Process::Contour; o.limits.zEnd = -90; o.feed = 0.2;
    j.operations = {o};
    const auto plain = calculate(j)[0];
    EXPECT_EQ(wrong(plain), "");
    ASSERT_TRUE(std::ranges::any_of(plain.path.moves, [](const Move& m) { return m.kind == MoveKind::Arc; }));
    j.operations[0].chipBreak = true;
    const auto r = calculate(j)[0];
    EXPECT_EQ(wrong(r), "");
    EXPECT_LT(chips(r.path).first, 5.7);
    EXPECT_GT(chips(r.path).second, 20);
    EXPECT_GT(std::ranges::count(r.path.moves, MoveKind::Arc, &Move::kind), 15);
    EXPECT_LT(area(subtract(plain.stockAfter, r.stockAfter)) + area(subtract(r.stockAfter, plain.stockAfter)), 0.05);
}
TEST(Chips, AreNotBrokenIntoTheWallOfTheCut) {
    // Straight down into solid material, with the nose centre on the line: there is a wall on both sides.
    Job j = shaft();
    j.tools[0].insert = "R"; j.tools[0].noseRadius = 2;
    j.work.stock = rectangle({-120, 0, 0, 31});
    Operation& o = j.operations[0];
    o.onLine = true; o.limits = {}; o.chipBreak = true; o.chipLength = 3; o.feed = 0.1;
    o.line = {{{-20, 32}, {-20, 20}, {}, false}};
    const auto r = calculate(j)[0];
    EXPECT_EQ(wrong(r), "");
    EXPECT_GT(chips(r.path).second, 2);
    for (const Move& m : r.path.moves) if (m.kind == MoveKind::Rapid && m.to.x < 32) { EXPECT_NEAR(m.to.z, -22, 1e-6); } // the corner of a round insert, 2 mm from its centre
}
TEST(Chips, AreLeftToTheGroovingInsert) {
    Job j = shaft();
    Tool t; t.number = 5; t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 12; t.bAxis = 90;
    j.tools = {t};
    const auto plain = calculate(j)[0];
    ASSERT_EQ(plain.error, "");
    j.operations[0].chipBreak = true; j.operations[0].chipLength = 1;
    const auto r = calculate(j)[0];
    ASSERT_EQ(r.path.moves.size(), plain.path.moves.size());
    for (std::size_t i = 0; i < r.path.moves.size(); ++i) EXPECT_LT(distance(r.path.moves[i].to, plain.path.moves[i].to), 1e-9);
}
