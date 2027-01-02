// Turning that takes the stock away in other ways than level layers in one direction: both ways, sloping, dynamic and along the
// shape, with the feed for round inserts and the stop for a new insert.
#include "core/post.hpp"
#include "core/region.hpp"
#include "core/simulate.hpp"
#include "core/turning.hpp"
#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <numbers>
#include <sstream>

using namespace nc;

namespace {
std::string wrong(const OperationResult& r) { std::string all = r.error; for (const Problem& p : r.problems) all += "\n" + p; for (const auto& w : r.path.warnings) all += "\n" + w; return all; }
std::string said(const OperationResult& r) { std::string all; for (const auto& n : r.path.notes) all += n + "\n"; return all; }
Tool roundInsert(double radius, ToolKind kind = ToolKind::Outside) {
    Tool t;
    t.number = 4; t.kind = kind; t.insert = "R"; t.inscribed = 2 * radius; t.noseRadius = radius; t.name = "ROUND"; t.edgeLength = 2 * radius; t.style.clear();
    return t;
}
// Two steps and a cone, out of a round bar.
Workpiece stepped() {
    const Region part = normalized({{{0, 0}, {0, 20}, {-30, 20}, {-45, 30}, {-60, 30}, {-60, 40}, {-90, 40}, {-90, 0}}});
    return {part, {}, rectangle({-120, 1, 0, 45})};
}
Workpiece bored() {
    const Region part = subtract(rectangle({-60, 0, 0, 50}), unite(rectangle({-61, 1, 0, 20}), rectangle({-35, 1, 0, 32})));
    return {part, {}, subtract(rectangle({-60, 1, 0, 50}), rectangle({-61, 2, 0, 18}))};
}
Job job(const Workpiece& w, const Tool& t, Approach a = Approach::Outside) {
    Job j;
    j.partLength = 90;
    j.work = w;
    j.tools = {t};
    Operation o;
    o.process = Process::Rough; o.approach = a; o.depthOfCut = 1; o.feed = 0.2; o.finishPass = false; o.finishStock = 0.3; o.pullOff = 0.5; o.undercuts = false;
    o.limits.zEnd = a == Approach::Inside ? -60 : -90;
    if (a == Approach::Face) o.limits.zEnd = 0;
    j.operations = {o};
    return j;
}
// How thick every cut is at its thickest: the largest disc that has room in what it takes.
struct Cuts { double thickest{0}, fastest{0}; int rapids{0}; };
Cuts measured(const Toolpath& path, const Tool& t, Region stock) {
    Cuts out;
    const Polyline insert = t.shape();
    const Point off = t.tipOffset();
    for (std::size_t i = 1; i < path.moves.size(); ++i) {
        const Move& m = path.moves[i];
        const Point from = path.moves[i - 1].to;
        Polyline line{from - off};
        appendPoints(Segment{from - off, m.to - off, m.center ? std::optional(*m.center - off) : std::nullopt, m.ccw}, 0.005, line);
        const Region cut = intersect(stock, sweepAlong(line, insert));
        if (m.kind == MoveKind::Rapid) { ++out.rapids; EXPECT_LT(area(cut), 0.02) << "rapid move " << i; continue; }
        out.fastest = std::max(out.fastest, m.feed);
        if (area(cut) < 1e-3) continue;
        double low = 0, high = 20;
        for (int k = 0; k < 12; ++k) { const double d = (low + high) / 2; (area(inflate(cut, -d / 2)) > 1e-3 ? low : high) = d; }
        out.thickest = std::max(out.thickest, high);
        stock = subtract(stock, cut);
    }
    return out;
}
double left(const Region& stock, const Region& part, const Box& in) { return area(subtract(intersect(stock, rectangle(in)), part)); }
std::string program(const Job& j) {
    std::ifstream f(std::string(SOURCE_DIR) + "/posts/mazak-integrex-i450hs.lua");
    std::stringstream s;
    s << f.rdbuf();
    const auto out = runPost(s.str(), "mazak", j, calculate(j));
    EXPECT_TRUE(out) << (out ? "" : out.error());
    std::string text = out ? out->text : std::string();
    std::erase(text, '\r');
    return text;
}
} // namespace

// Every style, outside, inside and on the face, takes the same away and never more than a layer.
TEST(Rough, EveryWayTakesTheStockAway) {
    for (const Approach a : {Approach::Outside, Approach::Inside, Approach::Face})
        for (const RoughStyle style : {RoughStyle::Layers, RoughStyle::Dynamic, RoughStyle::Follow})
            for (const bool both : {false, true}) for (const bool reverse : {false, true}) for (const bool ramp : {false, true}) for (const bool finish : {false, true}) {
                if (ramp && style != RoughStyle::Layers) continue;
                SCOPED_TRACE(testing::Message() << "approach " << int(a) << " style " << int(style) << " both " << both << " reverse " << reverse << " ramp " << ramp << " finish " << finish);
                Workpiece w = a == Approach::Inside ? bored() : stepped();
                if (a == Approach::Face) w.stock = rectangle({-120, 5, 0, 45});
                Job j = job(w, roundInsert(4, a == Approach::Inside ? ToolKind::Inside : ToolKind::Outside), a);
                Operation& o = j.operations[0];
                o.roughStyle = style; o.bothWays = both; o.reverse = reverse; o.rampLayers = ramp; o.finishPass = finish;
                const auto r = calculate(j)[0];
                EXPECT_EQ(wrong(r), "");
                EXPECT_EQ(said(r).find("goes through stock"), std::string::npos) << said(r);
                EXPECT_LT(area(subtract(w.part, r.stockAfter)), 0.01);
                const double over = left(r.stockAfter, w.part, a == Approach::Face ? Box{0, 10, 1, 45} : a == Approach::Inside ? Box{-59, 0, 0, 50} : Box{-89, 0, 0, 45});
                const double length = a == Approach::Inside ? 72 : a == Approach::Face ? 45 : 125;
                EXPECT_LT(over, 0.3 * length + (finish ? 12 : 60));
                const Cuts c = measured(r.path, j.tools[0], w.stock);
                EXPECT_LT(c.thickest, style == RoughStyle::Layers || finish ? 2.6 : 1.45);
            }
}
TEST(Rough, BothWaysHasFewerMovesInTheAir) {
    Job j = job(stepped(), roundInsert(4));
    const auto one = measured(calculate(j)[0].path, j.tools[0], j.work.stock);
    j.operations[0].bothWays = true;
    const auto both = measured(calculate(j)[0].path, j.tools[0], j.work.stock);
    EXPECT_LT(both.rapids, one.rapids);
    EXPECT_LT(calculate(j)[0].rapidTime, 0.6 * [&] { Job k = j; k.operations[0].bothWays = false; return calculate(k)[0].rapidTime; }());
    Tool cnmg; // almost no clearance behind
    j.tools[0] = cnmg;
    EXPECT_FALSE(doubts(j.operations[0], cnmg).empty());
}
TEST(Rough, SlopingLayersMoveTheContact) {
    Job j = job(stepped(), roundInsert(4));
    j.operations[0].rampLayers = true; j.operations[0].depthOfCut = 2;
    const auto r = calculate(j)[0];
    EXPECT_EQ(wrong(r), "");
    int slopes = 0, level = 0;
    for (std::size_t i = 1; i < r.path.moves.size(); ++i) {
        const Point d = r.path.moves[i].to - r.path.moves[i - 1].to;
        if (r.path.moves[i].kind != MoveKind::Feed || d.z > -20) continue;
        if (std::abs(d.x) < 1e-6) ++level; else { ++slopes; EXPECT_LT(d.x, 0); EXPECT_GT(d.x, -1.01); }
    }
    EXPECT_GT(slopes, 3);
    EXPECT_GE(level + 1, slopes);
}
// The thickness of the chip from a round insert is f * sqrt(2x - x^2), where x is the depth through the radius.
TEST(Rough, ThinChipsAreFedFaster) {
    Job j = job({rectangle({-90, 0, 0, 30}), {}, rectangle({-120, 1, 0, 34})}, roundInsert(6));
    Operation& o = j.operations[0];
    o.finishStock = 0; o.depthOfCut = 1;
    EXPECT_NEAR(measured(calculate(j)[0].path, j.tools[0], j.work.stock).fastest, 0.2, 1e-9);
    o.roundFeed = true;
    const auto r = calculate(j)[0];
    EXPECT_NEAR(measured(r.path, j.tools[0], j.work.stock).fastest, 0.2 * 1.8, 1e-9); // 1 / sqrt(11/36) = 1.809
    EXPECT_NEAR(r.path.moves.back().feed, 0, 1e-9);
    Tool pointed;
    j.tools[0] = pointed;
    EXPECT_NEAR(measured(calculate(j)[0].path, pointed, j.work.stock).fastest, 0.2, 1e-9); // only for round inserts
    EXPECT_TRUE(doubts(o, roundInsert(6)).empty());
    o.depthOfCut = 3.5;
    EXPECT_EQ(doubts(o, roundInsert(6)).size(), 1u);
}
TEST(Rough, StopsForANewInsert) {
    for (const RoughStyle style : {RoughStyle::Layers, RoughStyle::Dynamic, RoughStyle::Follow}) for (const InsertChange by : {InsertChange::Length, InsertChange::Time}) for (const bool both : {false, true}) for (const Approach a : {Approach::Outside, Approach::Inside}) {
        SCOPED_TRACE(testing::Message() << int(style) << " by " << int(by) << " both " << both << " approach " << int(a));
        Job j = job(a == Approach::Inside ? bored() : stepped(), roundInsert(4, a == Approach::Inside ? ToolKind::Inside : ToolKind::Outside), a);
        Operation& o = j.operations[0];
        o.roughStyle = style; o.bothWays = both; o.cuttingSpeed = 50;
        const auto plain = calculate(j)[0];
        o.insertChange = by; o.insertLength = style == RoughStyle::Dynamic ? 85 : 60; o.insertTime = style == RoughStyle::Dynamic ? 1.7 : 1.2; // a rolling cut is not divided
        const auto r = calculate(j)[0];
        EXPECT_EQ(wrong(r), "");
        EXPECT_EQ(said(r).find("goes through stock"), std::string::npos) << said(r);
        EXPECT_LT(area(subtract(r.stockAfter, plain.stockAfter)) + area(subtract(plain.stockAfter, r.stockAfter)), 0.05);
        int stops = 0;
        double worn = 0, most = 0;
        for (std::size_t i = 1; i < r.path.moves.size(); ++i) {
            const Move& m = r.path.moves[i];
            const Point from = r.path.moves[i - 1].to;
            if (m.kind != MoveKind::Rapid) worn += by == InsertChange::Time ? moveMinutes(o, from, m) : std::numbers::pi * (std::abs(from.x) + std::abs(m.to.x)) * distance(from, m.to) / m.feed / 1000;
            if (!m.newInsert) continue;
            ++stops;
            EXPECT_EQ(m.kind, MoveKind::Rapid);
            EXPECT_TRUE(a == Approach::Inside ? m.to.z > 1 : m.to.x > 45) << m.to.z << " " << m.to.x;
            most = std::max(most, worn); worn = 0;
        }
        EXPECT_GE(stops, 2);
        EXPECT_LT(std::max(most, worn), (by == InsertChange::Time ? 1.45 : 72) * (style == RoughStyle::Dynamic ? 1.42 : 1)) << said(r);
        measured(r.path, j.tools[0], j.work.stock); // no rapid move in the stock
        if (style != RoughStyle::Layers || both || a == Approach::Inside) continue;
        const std::string text = program(j);
        EXPECT_NE(text.find("M0\n( NEW INSERT IN T004.01 )\nG97S"), std::string::npos) << text;
        // After the stop the spindle starts again, and Z is in place before X.
        const std::string after = text.substr(text.find("( NEW INSERT"), 120);
        EXPECT_NE(after.find("M203"), std::string::npos) << after;
        EXPECT_NE(after.find("G0G95Z"), std::string::npos) << after;
    }
    Job j = job(stepped(), roundInsert(4));
    j.operations[0].insertChange = InsertChange::Time; j.operations[0].insertTime = 0;
    EXPECT_NE(calculate(j)[0].error, "");
}
// A casting with the same stock all over gets cuts along the shape, and no cuts in the air.
TEST(Rough, FollowsTheShapeOfACasting) {
    Workpiece w = stepped();
    w.stock = intersect(inflate(w.part, 3), rectangle({-90, 10, 0, 60}));
    Job j = job(w, roundInsert(4));
    Operation& o = j.operations[0];
    o.finishStock = 0; o.depthOfCut = 1.5; o.limits.zEnd = -85;
    const auto layers = calculate(j)[0];
    o.roughStyle = RoughStyle::Follow;
    const auto r = calculate(j)[0];
    EXPECT_EQ(wrong(r), "");
    EXPECT_LT(left(r.stockAfter, w.part, {-84, 0, 0, 45}), 8);
    EXPECT_LT(r.cuttingTime, 1.3 * layers.cuttingTime);
    EXPECT_LT(measured(r.path, j.tools[0], w.stock).thickest, 1.5 * 1.42);
}
