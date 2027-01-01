// The way of a turning tool to the cut and away from it.
#include "core/route.hpp"
#include "core/simulate.hpp"
#include "core/turning.hpp"
#include <gtest/gtest.h>

using namespace nc;

namespace {
Profile loop(const std::vector<Point>& p) { Profile out; for (std::size_t i = 0; i < p.size(); ++i) out.push_back({p[i], p[(i + 1) % p.size()], {}, false}); return out; }
// A groove in the face at the bottom of a hole that is wide at the front: the way to it goes in front of the part, and then in.
Workpiece deepFace() {
    return makeWorkpiece({loop({{-70, 0}, {-70, 100}, {0, 100}, {0, 60}, {-30, 60}, {-30, 52}, {-38, 52}, {-38, 38}, {-30, 38}, {-30, 20}, {-50, 20}, {-50, 0}})},
                         subtract(rectangle({-70, 0.2, 0, 100.2}), rectangle({-29.8, 1, 0, 59.8})));
}
Tool faceBlade() {
    Tool t;
    t.kind = ToolKind::GrooveFace; t.width = 4; t.noseRadius = 0.4; t.edgeLength = 20; t.number = 7;
    t.holderWidth = 25; t.holderOffset = -10; t.holderLength = 150;
    return t;
}
Operation faceGroove() {
    Operation o;
    o.process = Process::Groove; o.approach = Approach::Face; o.feed = 0.1; o.depthOfCut = 0.8; o.clearance = 2; o.grooveStock = 0.1;
    o.limits.zEnd = -38; o.limits.xMin = 38; o.limits.xMax = 52;
    return o;
}
// Outside, with a groove between two shoulders.
Workpiece shaft() {
    return makeWorkpiece({loop({{-80, 0}, {-80, 40}, {-50, 40}, {-50, 25}, {-20, 25}, {-20, 35}, {0, 35}, {0, 0}})}, subtract(rectangle({-80, 1, 0, 40.5}), rectangle({-50, 2, 36, 50})));
}
Tool outsideBlade() {
    Tool t;
    t.kind = ToolKind::Groove; t.width = 3; t.noseRadius = 0.2; t.edgeLength = 20; t.number = 5;
    t.holderWidth = 25; t.holderLength = 120;
    return t;
}
Operation shaftGroove() {
    Operation o;
    o.process = Process::Groove; o.feed = 0.1; o.depthOfCut = 1; o.clearance = 2; o.grooveStock = 0.1;
    o.limits.zStart = -20; o.limits.zEnd = -50;
    return o;
}
OperationResult run(const Workpiece& w, const Tool& t, const Operation& o) {
    Job j;
    j.work = w; j.tools = {t}; j.operations = {o};
    return calculate(j)[0];
}
std::string told(const OperationResult& r) {
    std::string all = r.error;
    for (const Problem& p : r.problems) all += "\n" + p + " (" + std::to_string(p.move) + ")";
    return all;
}
// How many quick moves there are before the first cut.
std::size_t quick(const Toolpath& p) { std::size_t n = 0; while (n < p.moves.size() && p.moves[n].kind == MoveKind::Rapid) ++n; return n; }
bool has(const OperationResult& r, std::string_view text) { return std::ranges::any_of(r.problems, [&](const Problem& p) { return p.contains(text); }); }
} // namespace

TEST(Way, AFaceGrooveDeepInAHoleIsReachedFromTheFront) {
    for (const int rough : {0, 1, 2, 3, 4, 5, static_cast<int>(GrooveRough::Dynamic)}) for (const int finish : {0, 1, 2}) for (const bool reverse : {false, true}) {
        SCOPED_TRACE(testing::Message() << "rough " << rough << " finish " << finish << " reverse " << reverse);
        Operation o = faceGroove();
        o.grooveRough = static_cast<GrooveRough>(rough);
        o.grooveFinish = static_cast<GrooveFinish>(finish);
        o.grooveReverse = reverse;
        const auto r = run(deepFace(), faceBlade(), o);
        EXPECT_EQ(told(r), "");
        const auto& m = r.path.moves;
        const std::size_t in = quick(r.path);
        ASSERT_GE(in, 2u);
        for (std::size_t i = 1; i < in; ++i) { // one axis at a time, and across only in front of the part
            const Point d = m[i].to - m[i - 1].to;
            EXPECT_TRUE(std::abs(d.z) < 1e-6 || std::abs(d.x) < 1e-6);
            if (std::abs(d.x) > 15) EXPECT_GT(m[i].to.z, 0.2);
        }
        EXPECT_LT(m[in].to.x, 60); // the first cut is in the groove
        EXPECT_GT(m.back().to.z, 0.2);
    }
}
TEST(Way, TheRouterGoesAroundTheWorkAndTheHolderToo) {
    const Region stock{{{-100, 0}, {0, 0}, {0, 20}, {-40, 20}, {-40, 50}, {-60, 50}, {-60, 20}, {-100, 20}}};
    Tool t = outsideBlade();
    const Router router(t, stock, {}, 2);
    const auto way = router.between({-20, 22}, {-80, 22});
    ASSERT_TRUE(way);
    Polyline all{{-20, 22}};
    all.insert(all.end(), way->begin(), way->end());
    EXPECT_FALSE(wayHits(t, all, stock));
    EXPECT_NEAR(distance(all.back(), {-80, 22}), 0, 1e-9);
    EXPECT_GE(bounds({all})->xMax, 52 - 1e-6); // with all of the clearance over the collar
    for (std::size_t i = 1; i < all.size(); ++i) EXPECT_TRUE(std::abs(all[i].z - all[i - 1].z) < 1e-9 || std::abs(all[i].x - all[i - 1].x) < 1e-9);
    // From a tool change X comes in where the place is, and goes out the same way.
    ASSERT_TRUE(router.in({-80, 22}));
    EXPECT_NEAR(distance(router.in({-80, 22})->back(), {-80, 22}), 0, 1e-9);
    ASSERT_TRUE(router.out({-80, 22}));
    EXPECT_NEAR(router.out({-80, 22})->back().z, -80, 1e-9);
    EXPECT_GT(router.out({-80, 22})->back().x, 50);
    // A place inside the work cannot be reached, and a holder that is in the work there cannot either.
    EXPECT_FALSE(router.between({-20, 22}, {-50, 30}));
    EXPECT_FALSE(router.between({-20, 22}, {-62, 22}));
}
TEST(Way, AroundTheChuck) {
    // The jaws stand out past the work, so the tool comes down in front of them.
    const Region stock{rectangle({-60, 0, 0, 20})}, chuck{rectangle({-60, -40, 20, 80})};
    Tool t = outsideBlade();
    const Router router(t, stock, chuck, 2);
    const auto way = router.in({-30, 22});
    ASSERT_TRUE(way);
    EXPECT_FALSE(wayHits(t, *way, chuck));
    EXPECT_FALSE(wayHits(t, *way, stock));
}
TEST(Way, AChosenWayIsGoneAsItIs) {
    const Workpiece w = shaft();
    const Tool t = outsideBlade();
    const auto automatic = run(w, t, shaftGroove());
    EXPECT_EQ(told(automatic), "");
    for (const bool dynamic : {false, true}) {
        SCOPED_TRACE(dynamic);
        Operation o = shaftGroove();
        if (dynamic) o.grooveRough = GrooveRough::Dynamic;
        o.wayIn.kind = o.wayOut.kind = WayKind::ZFirst;
        o.wayOut.kind = WayKind::XFirst;
        auto r = run(w, t, o);
        EXPECT_EQ(told(r), "");
        std::size_t n = quick(r.path);
        ASSERT_EQ(n, 2u);
        EXPECT_NEAR(r.path.moves[0].to.z, r.path.moves[1].to.z, 1e-6); // over the groove, and straight down
        EXPECT_GT(r.path.moves[0].to.x, 42);
        const auto& last = r.path.moves;
        EXPECT_EQ(last.back().kind, MoveKind::Rapid);
        EXPECT_NEAR(last.back().to.z, last[last.size() - 2].to.z, 1e-6);
        // Straight there, both axes together.
        o.wayIn.kind = WayKind::Both;
        r = run(w, t, o);
        EXPECT_EQ(quick(r.path), 2u);
        EXPECT_GT(r.path.moves[0].to.z, 1);
        // Through the collar in front of the groove: it is told, and the work is not cut with a quick move that became a cut.
        o.wayIn.kind = WayKind::XFirst;
        o.grooveRough = GrooveRough::None;
        o.clearance = 0.5;
        o.wayIn = {WayKind::Points, {{5, 30}, {-35, 30}}};
        r = run(w, t, o);
        ASSERT_EQ(quick(r.path), 3u);
        EXPECT_NEAR(distance(r.path.moves[0].to, {5, 30}), 0, 1e-6);
        EXPECT_NEAR(distance(r.path.moves[1].to, {-35, 30}), 0, 1e-6);
        EXPECT_TRUE(has(r, "Rapid move through the stock.")) << told(r);
    }
    Operation o = shaftGroove();
    o.wayOut = {WayKind::Points, {{-35, 60}, {10, 70}}};
    const auto r = run(w, t, o);
    EXPECT_EQ(told(r), "");
    const auto& m = r.path.moves;
    EXPECT_NEAR(distance(m[m.size() - 2].to, {-35, 60}), 0, 1e-6);
    EXPECT_NEAR(distance(m.back().to, {10, 70}), 0, 1e-6);
    const auto ways = waysOf(r.path);
    ASSERT_EQ(ways[1].size(), 2u);
    EXPECT_NEAR(distance(ways[1][0], {-35, 60}), 0, 1e-6);
    ASSERT_FALSE(ways[0].empty());
    // The points that are taken from the automatic way give the same way again.
    Operation again = shaftGroove();
    again.wayIn = {WayKind::Points, waysOf(automatic.path)[0]};
    again.wayOut = {WayKind::Points, waysOf(automatic.path)[1]};
    const auto same = run(w, t, again);
    EXPECT_EQ(told(same), "");
    ASSERT_EQ(same.path.moves.size(), automatic.path.moves.size());
    for (std::size_t i = 0; i < same.path.moves.size(); ++i) EXPECT_NEAR(distance(same.path.moves[i].to, automatic.path.moves[i].to), 0, 1e-6) << i;
    again.wayIn.points.clear();
    EXPECT_EQ(run(w, t, again).error, "The way in has no points. Add them, or choose another way.");
}
TEST(Way, RoughingAndContourInAHole) {
    // A hole with a shoulder, worked from the front.
    const Workpiece w = makeWorkpiece({loop({{-60, 50}, {0, 50}, {0, 30}, {-30, 30}, {-30, 20}, {-60, 20}})}, rectangle({-60, 1, 15, 50}));
    Tool t;
    t.kind = ToolKind::Inside; t.noseRadius = 0.8; t.holderWidth = 16; t.holderOffset = 11; t.holderLength = 80;
    for (const Process p : {Process::Rough, Process::Contour}) for (const WayKind k : {WayKind::Auto, WayKind::ZFirst, WayKind::XFirst, WayKind::Both}) {
        SCOPED_TRACE(testing::Message() << "process " << int(p) << " way " << int(k));
        Operation o;
        o.process = p; o.approach = Approach::Inside; o.depthOfCut = 2; o.feed = 0.2; o.clearance = 1;
        o.wayIn.kind = o.wayOut.kind = k;
        if (k != WayKind::Auto) o.wayOut.kind = WayKind::XFirst; // towards the centre line first
        if (p == Process::Contour) { // what roughing leaves
            Job j;
            j.work = w; j.tools = {t};
            Operation rough = o;
            rough.process = Process::Rough; rough.finishStock = 0.3; rough.wayIn = rough.wayOut = {};
            j.operations = {rough, o};
            const auto r = calculate(j);
            EXPECT_EQ(told(r[1]), "");
        } else EXPECT_EQ(told(run(w, t, o)), "");
    }
}
TEST(Way, TheFinishCutHasItsOwnEntryAndExit) {
    // Both walls of a groove: each of them gets the arc from the middle of the groove, and lets go of the bottom upwards.
    Operation o = shaftGroove();
    o.entry = {true, 2, 90, 1};
    o.exit = {true, 1, 90, 0.5};
    const auto r = run(shaft(), outsideBlade(), o), plain = run(shaft(), outsideBlade(), shaftGroove());
    EXPECT_EQ(told(r), "");
    EXPECT_TRUE(r.path.warnings.empty());
    const auto arcs = [](const Toolpath& p) { return std::ranges::count_if(p.moves, [](const Move& m) { return m.kind == MoveKind::Arc; }); };
    EXPECT_EQ(arcs(r.path), arcs(plain.path) + 4);
    EXPECT_NEAR(area(r.stockAfter), area(plain.stockAfter), 0.5);
    o.exit.radius = 40; // there is no room for that between the walls
    const auto bad = run(shaft(), outsideBlade(), o);
    EXPECT_TRUE(has(bad, "The exit cuts into the shape.")) << told(bad);
    // The cut along the shape at the end of roughing.
    const Workpiece w = makeWorkpiece({loop({{-60, 0}, {-60, 40}, {-30, 40}, {-30, 20}, {0, 20}, {0, 0}})}, rectangle({-60, 1, 0, 42}));
    Operation rough;
    rough.depthOfCut = 2; rough.feed = 0.2; rough.clearance = 1;
    Operation own = rough;
    own.entry = {true, 1, 90, 2};
    own.exit = {true, 1, 45, 1};
    const Tool t;
    const auto a = run(w, t, rough), b = run(w, t, own);
    EXPECT_EQ(told(a), "");
    EXPECT_EQ(told(b), "");
    EXPECT_GE(arcs(b.path), arcs(a.path) + 1);
    EXPECT_NEAR(area(b.stockAfter), area(a.stockAfter), 2);
}
