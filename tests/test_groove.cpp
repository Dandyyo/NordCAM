#include "core/post.hpp"
#include "core/turning.hpp"
#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

using namespace nc;

namespace {
Segment line(double z0, double d0, double z1, double d1) { return {{z0, d0 / 2}, {z1, d1 / 2}, {}, false}; }
Tool blade(ToolKind kind, double width, double radius) {
    Tool t;
    t.kind = kind; t.width = width; t.noseRadius = radius; t.edgeLength = 30; t.number = 5;
    return t;
}
// Three parts with a groove 12 wide and 10 deep, with a slanted wall, R1 in the bottom and a step in one wall.
Workpiece piece(Approach a) {
    // Along the surface and into it: the same groove for all of them.
    const std::vector<Point> g{{0, 0}, {0, 3}, {-2, 3}, {-3, 9}, {-3.5, 10}, {-11, 10}, {-12, 9}, {-12, 0}};
    std::vector<Profile> loop(1);
    const auto shape = [&](std::vector<Point> p) { for (std::size_t i = 0; i < p.size(); ++i) loop[0].push_back({p[i], p[(i + 1) % p.size()], {}, false}); };
    std::vector<Point> p;
    if (a == Approach::Outside) {
        p = {{0, 0}, {0, 30}};
        for (const Point q : g) p.push_back({-20 + q.z, 30 - q.x});
        p.insert(p.end(), {{-60, 30}, {-60, 0}});
        shape(p);
        return makeWorkpiece(loop, rectangle({-60, 1, 0, 30.2}));
    }
    if (a == Approach::Inside) {
        p = {{0, 50}, {0, 30}};
        for (const Point q : g) p.push_back({-20 + q.z, 30 + q.x});
        p.insert(p.end(), {{-60, 30}, {-60, 50}});
        shape(p);
        return makeWorkpiece(loop, rectangle({-60, 1, 29.8, 50}));
    }
    p = {{-60, 60}, {0, 60}};
    for (const Point q : g) p.push_back({-q.x, 45 + q.z});
    p.insert(p.end(), {{0, 0}, {-60, 0}});
    shape(p);
    return makeWorkpiece(loop, rectangle({-60, 0.2, 0, 60}));
}
Operation grooving(Approach a) {
    Operation o;
    o.process = Process::Groove; o.approach = a; o.feed = 0.1; o.depthOfCut = 1.5; o.clearance = 1;
    if (a == Approach::Face) { o.limits.zEnd = -10; o.limits.xMin = 32.5; o.limits.xMax = 45.5; }
    else { o.limits.zStart = -19.5; o.limits.zEnd = -32.5; }
    return o;
}
Region window(Approach a) { return a == Approach::Face ? rectangle({-20, 0, 33.1, 44.9}) : rectangle({-31.9, -20.1, 0, 100}); }
ToolKind kindFor(Approach a) { return a == Approach::Face ? ToolKind::GrooveFace : a == Approach::Inside ? ToolKind::GrooveInside : ToolKind::Groove; }
std::vector<double> plunges(const Toolpath& p, Approach a) { // where the tool goes straight in
    std::vector<double> out;
    for (std::size_t i = 1; i < p.moves.size(); ++i) {
        const Point d = p.moves[i].to - p.moves[i - 1].to;
        const double across = a == Approach::Face ? d.x : d.z, along = a == Approach::Face ? -d.z : a == Approach::Inside ? d.x : -d.x;
        const double at = a == Approach::Face ? p.moves[i].to.x : p.moves[i].to.z;
        if (p.moves[i].kind == MoveKind::Feed && std::abs(across) < 1e-6 && along > 1 && (out.empty() || std::abs(out.back() - at) > 1e-6)) out.push_back(at);
    }
    return out;
}
} // namespace

TEST(Groove, EveryStrategyFinishesEveryGroove) {
    for (const Approach a : {Approach::Outside, Approach::Inside, Approach::Face})
        for (const auto& [width, radius] : {std::pair{3.0, 0.2}, {4.0, 2.0}, {2.0, 0.0}})
            for (const int rough : {0, 1, 2, 3, 4, static_cast<int>(GrooveRough::Dynamic)})
                for (int finish = 0; finish < 3; ++finish)
                    for (const bool reverse : {false, true}) {
                        SCOPED_TRACE(testing::Message() << "approach " << int(a) << " width " << width << " rough " << rough << " finish " << finish << " reverse " << reverse);
                        Job j;
                        j.work = piece(a);
                        j.tools = {blade(kindFor(a), width, radius)};
                        Operation o = grooving(a);
                        o.grooveRough = static_cast<GrooveRough>(rough);
                        o.grooveFinish = static_cast<GrooveFinish>(finish);
                        o.grooveReverse = reverse;
                        o.grooveStock = 0.15;
                        o.zigzag = finish != 1;
                        o.peck = finish == 1 ? 2 : 0;
                        o.peckFull = reverse;
                        j.operations = {o};
                        const auto r = calculate(j);
                        ASSERT_EQ(r[0].error, "");
                        for (const auto& p : r[0].problems) ADD_FAILURE() << p;
                        // Only what the round corners cannot reach is left.
                        const double left = area(subtract(intersect(r[0].stockAfter, window(a)), j.work.part));
                        EXPECT_LT(left, radius > 1 ? 4.0 : 0.15);
                    }
}
TEST(Groove, RoughingLeavesTheFinishStock) {
    for (const Approach a : {Approach::Outside, Approach::Inside, Approach::Face})
        for (int rough = 0; rough < 5; ++rough) {
            SCOPED_TRACE(testing::Message() << "approach " << int(a) << " rough " << rough);
            Job j;
            j.work = piece(a);
            j.tools = {blade(kindFor(a), 3, 0.2), blade(kindFor(a), 2, 0.2)};
            j.tools[1].number = 2;
            Operation o = grooving(a), f = o;
            o.grooveRough = static_cast<GrooveRough>(rough);
            o.finishPass = false;
            o.finishStock = 0.3;
            f.grooveRough = GrooveRough::None; // another tool finishes
            f.toolId = 1;
            j.operations = {o, f};
            const auto r = calculate(j);
            for (const auto& x : r) { ASSERT_EQ(x.error, ""); for (const auto& p : x.problems) ADD_FAILURE() << p; }
            EXPECT_LT(area(intersect(subtract(j.work.stock, r[0].stockAfter), inflate(j.work.part, 0.28))), 0.02);
            EXPECT_LT(area(subtract(intersect(r[1].stockAfter, window(a)), j.work.part)), 0.15);
        }
}
TEST(Groove, InsertAsWideAsTheGroove) {
    Job j;
    j.work = makeWorkpiece({{line(0, 0, 0, 60), line(0, 60, -20, 60), line(-20, 60, -20, 50), line(-20, 50, -23, 50), line(-23, 50, -23, 60), line(-23, 60, -40, 60), line(-40, 60, -40, 0), line(-40, 0, 0, 0)}}, cylinderStock(40, 60, 0, 0, 0));
    j.tools = {blade(ToolKind::Groove, 3, 0.2)};
    for (int rough = 0; rough < 5; ++rough) {
        Operation o = grooving(Approach::Outside);
        o.grooveRough = static_cast<GrooveRough>(rough);
        o.limits.zStart = -20; o.limits.zEnd = -23; o.endByMarker = true;
        j.operations = {o};
        const auto r = calculate(j);
        ASSERT_EQ(r[0].error, "") << rough;
        for (const auto& p : r[0].problems) ADD_FAILURE() << p;
        double low = 1e9;
        for (const Move& m : r[0].path.moves) if (m.kind == MoveKind::Feed) { EXPECT_NEAR(m.to.z, -23, 1e-4); low = std::min(low, m.to.x); }
        EXPECT_NEAR(low, 25, 1e-4);
        j.tools[0].width = 3.2;
        EXPECT_NE(calculate(j)[0].error, "");
        j.tools[0].width = 3;
    }
}
// The nose reaches over a marker to finish up to it, but a limit that was typed is for the edge of the insert.
TEST(Groove, ATypedLimitIsKeptWhenTheOtherEndIsAMarker) {
    Job j;
    j.partLength = 60;
    j.work.part = subtract(rectangle({-60, 0, 0, 30}), rectangle({-30, -20, 20, 50}));
    j.work.stock = rectangle({-60, 0, 0, 32});
    j.tools = {blade(ToolKind::Groove, 6, 3)};
    Operation o = grooving(Approach::Outside);
    o.limits.zStart = -15; o.limits.zEnd = -30; o.endByMarker = true;
    o.markerA = {-20, 30}; o.markerB = {-30, 30};
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    const auto b = bounds(subtract(j.work.stock, r[0].stockAfter));
    ASSERT_TRUE(b);
    EXPECT_LT(b->zMax, -14.99);
    EXPECT_GT(b->zMax, -18.5);
}
TEST(Groove, WithoutAPartTheLimitsAreTheEdgesOfTheGroove) {
    Job j;
    j.work.stock = cylinderStock(40, 80, 0, 0, 0);
    j.tools = {blade(ToolKind::GrooveFace, 4, 0.2)};
    Operation o = grooving(Approach::Face);
    o.limits.xMin = 20; o.limits.xMax = 30; o.limits.zEnd = -8;
    j.operations = {o};
    const auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_TRUE(r[0].problems.empty());
    const Region gone = subtract(j.work.stock, r[0].stockAfter);
    const auto b = bounds(gone);
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xMin, 20, 0.003); EXPECT_NEAR(b->xMax, 30, 0.003); EXPECT_NEAR(b->zMin, -8, 0.003);
    // The measured corner only moves the numbers in the program.
    j.tools[0].otherCorner = true;
    const auto other = calculate(j);
    ASSERT_EQ(other[0].path.moves.size(), r[0].path.moves.size());
    for (std::size_t i = 0; i < other[0].path.moves.size(); ++i) EXPECT_NEAR(other[0].path.moves[i].to.x - r[0].path.moves[i].to.x, 4, 1e-9);
    EXPECT_LT(area(subtract(r[0].stockAfter, other[0].stockAfter)), 1e-6);
}
TEST(Groove, OrderOfThePlunges) {
    Job j;
    j.work.stock = cylinderStock(40, 120, 0, 0, 0);
    j.tools = {blade(ToolKind::GrooveFace, 3, 0.2)};
    Operation o = grooving(Approach::Face);
    o.limits.xMin = 20; o.limits.xMax = 40; o.limits.zEnd = -8;
    const auto order = [&](GrooveRough g) { o.grooveRough = g; j.operations = {o}; return plunges(calculate(j)[0].path, Approach::Face); };
    // The outside first, on the way to the centre.
    const auto side = order(GrooveRough::Side);
    ASSERT_GT(side.size(), 5u);
    EXPECT_NEAR(side.front(), 37, 1e-3); EXPECT_NEAR(side.back(), 20, 1e-3);
    EXPECT_TRUE(std::ranges::is_sorted(side, std::greater{}));
    EXPECT_NEAR(order(GrooveRough::Centre).front(), 28.5, 1e-3);
    const auto ribs = order(GrooveRough::Alternate);
    EXPECT_GT(ribs[0] - ribs[1], 3.5); // a rib is left between them
    EXPECT_LT(ribs[0] - ribs[1], 3 + 3);
}
TEST(Groove, FaceRangeIsChecked) {
    Job j;
    j.work.stock = cylinderStock(40, 120, 0, 0, 0);
    j.tools = {blade(ToolKind::GrooveFace, 3, 0.2)};
    j.tools[0].faceMin = 60; j.tools[0].faceMax = 90;
    Operation o = grooving(Approach::Face);
    o.limits.xMin = 20; o.limits.zEnd = -8;
    const auto problems = [&](double outer) { o.limits.xMax = outer / 2; j.operations = {o}; return calculate(j)[0].problems.size(); };
    EXPECT_EQ(problems(80), 0u);
    EXPECT_EQ(problems(90), 0u);
    EXPECT_EQ(problems(100), 1u);
    EXPECT_EQ(problems(55), 1u);
    EXPECT_EQ(problems(120), 0u); // open on the outside
}
TEST(Groove, PeckAndFirstFeed) {
    Job j;
    j.work.stock = cylinderStock(40, 60, 0, 0, 0);
    j.tools = {blade(ToolKind::Groove, 3, 0.2)};
    Operation o = grooving(Approach::Outside);
    o.limits = {-10, -16, 25, {}}; // 5 deep
    o.peck = 2; o.firstFeed = 50;
    const auto count = [&] {
        j.operations = {o};
        const auto r = calculate(j);
        EXPECT_EQ(r[0].error, ""); EXPECT_TRUE(r[0].problems.empty());
        return std::pair{std::ranges::count_if(r[0].path.moves, [](const Move& m) { return m.kind == MoveKind::Feed; }), std::ranges::count_if(r[0].path.moves, [](const Move& m) { return m.kind == MoveKind::Feed && std::abs(m.feed - 0.05) < 1e-9; })};
    };
    EXPECT_EQ(count(), (std::pair<std::ptrdiff_t, std::ptrdiff_t>{9, 3}));
    o.peckFirst = true;
    EXPECT_EQ(count(), (std::pair<std::ptrdiff_t, std::ptrdiff_t>{5, 3}));
    o.peckFull = true;
    count();
}
TEST(Groove, ToolAndSideMustAgree) {
    Job j;
    j.work.stock = cylinderStock(40, 60, 0, 0, 0);
    j.tools = {blade(ToolKind::Groove, 3, 0.2)};
    j.operations = {grooving(Approach::Face)};
    EXPECT_EQ(calculate(j)[0].error, "Use a face grooving tool for the front face.");
    j.tools[0].kind = ToolKind::GrooveFace;
    j.operations = {grooving(Approach::Outside)};
    EXPECT_EQ(calculate(j)[0].error, "A face grooving tool only works on the front face.");
}
TEST(Groove, FaceHolderIsChecked) {
    for (const double b : {0.0, 90.0}) {
        Job j;
        j.work.stock = cylinderStock(60, 100, 0, 0, 0);
        j.tools = {blade(ToolKind::GrooveFace, 4, 0.2)};
        j.tools[0].bAxis = b;
        Operation o = grooving(Approach::Face);
        o.limits.xMin = 25; o.limits.xMax = 35; o.limits.zEnd = -15;
        j.operations = {o};
        const auto hit = [&](double reach) { j.tools[0].edgeLength = reach; j.tools[0].fitHolder(); const auto r = calculate(j); return std::ranges::find(r[0].problems, "The tool holder hits the workpiece.") != r[0].problems.end(); };
        EXPECT_FALSE(hit(20)) << b;
        EXPECT_TRUE(hit(10)) << b;
    }
}
TEST(Groove, FaceGrooveInTheProgram) {
    Job j;
    j.work.stock = cylinderStock(40, 80, 0, 0, 0);
    j.machine = integrexMachine();
    j.tools = {blade(ToolKind::GrooveFace, 4, 0.2)};
    Operation o = grooving(Approach::Face);
    o.limits.xMin = 20; o.limits.xMax = 24; o.limits.zEnd = -8;
    j.operations = {o};
    std::ifstream in(std::string(SOURCE_DIR) + "/posts/mazak-integrex-i450hs.lua");
    std::stringstream post;
    post << in.rdbuf();
    const auto out = runPost(post.str(), "mazak", j, calculate(j));
    ASSERT_TRUE(out) << out.error();
    EXPECT_NE(out->text.find("X40."), std::string::npos) << out->text; // the inner corner, as a diameter
    EXPECT_NE(out->text.find("G1Z-8.F.1"), std::string::npos) << out->text;
}
TEST(Groove, FinishAloneFollowsTheShape) {
    // The groove may be roughed with something left, roughed to size, or finished already.
    for (const Approach a : {Approach::Outside, Approach::Inside, Approach::Face})
        for (int before = 0; before < 3; ++before)
            for (int finish = 0; finish < 3; ++finish) {
                SCOPED_TRACE(testing::Message() << "approach " << int(a) << " before " << before << " finish " << finish);
                Job j;
                j.work = piece(a);
                j.tools = {blade(kindFor(a), 3, 0.2)};
                Operation o = grooving(a), f = o;
                o.finishPass = before == 2;
                o.grooveStock = before == 1 ? 0 : 0.1;
                f.grooveRough = GrooveRough::None;
                f.grooveFinish = static_cast<GrooveFinish>(finish);
                j.operations = {o, f};
                const auto r = calculate(j);
                for (const auto& x : r) { ASSERT_EQ(x.error, ""); for (const auto& p : x.problems) ADD_FAILURE() << p; }
                // What the roughing leaves is there for the next operation as well.
                if (before == 0) { EXPECT_LT(area(intersect(subtract(j.work.stock, r[0].stockAfter), inflate(j.work.part, 0.08))), 0.02); }
                EXPECT_LT(area(subtract(intersect(r[1].stockAfter, window(a)), j.work.part)), 0.1);
                double length = 0;
                for (std::size_t i = 1; i < r[1].path.moves.size(); ++i) if (r[1].path.moves[i].kind != MoveKind::Rapid) length += distance(r[1].path.moves[i].to, r[1].path.moves[i - 1].to);
                EXPECT_GT(length, 25); // both walls and the bottom
            }
}
TEST(Groove, FinishAloneInANarrowGroove) {
    for (const double chamfer : {0.0, 0.5})
        for (const double radius : {0.0, 0.2, 1.5})
            for (const double width : {2.9, 3.0, 3.1})
                for (const bool rough : {false, true}) {
                    SCOPED_TRACE(testing::Message() << "chamfer " << chamfer << " radius " << radius << " width " << width << " rough " << rough);
                    const double b = -20 - width, c = chamfer;
                    std::vector<Segment> s{line(0, 0, 0, 60), line(0, 60, -20 + c, 60)};
                    if (c > 0) s.push_back(line(-20 + c, 60, -20, 60 - 2 * c));
                    s.push_back(line(-20, 60 - 2 * c, -20, 50)); s.push_back(line(-20, 50, b, 50)); s.push_back(line(b, 50, b, 60 - 2 * c));
                    if (c > 0) s.push_back(line(b, 60 - 2 * c, b - c, 60));
                    s.push_back(line(b - c, 60, -40, 60)); s.push_back(line(-40, 60, -40, 0)); s.push_back(line(-40, 0, 0, 0));
                    Job j;
                    j.work = makeWorkpiece({s}, cylinderStock(40, 60, 0, 0, 0));
                    j.tools = {blade(ToolKind::Groove, 3, radius)};
                    Operation o = grooving(Approach::Outside);
                    if (!rough) o.grooveRough = GrooveRough::None;
                    o.grooveStock = 0.1;
                    o.limits.zStart = -20 + c; o.limits.zEnd = b - c; o.endByMarker = true;
                    j.operations = {o};
                    const auto r = calculate(j);
                    double low = 1e9;
                    for (const Move& m : r[0].path.moves) if (m.kind == MoveKind::Feed) low = std::min(low, m.to.x);
                    if (width < 3) { EXPECT_GT(low, 27); continue; }
                    ASSERT_EQ(r[0].error, "");
                    for (const auto& p : r[0].problems) ADD_FAILURE() << p;
                    EXPECT_NEAR(low, 25, 1e-4);
                }
}
TEST(Groove, ContourWithAGroovingInsert) {
    // 3 wide with R0.3 in the bottom, and an insert of 2 mm with R0.2.
    const auto arc = [](Point a, Point b, Point c) { Segment s{a, b, c, false}; const Point u = a - c, v = b - c; s.ccw = u.z * v.x - u.x * v.z > 0; return s; };
    Job j;
    j.work = makeWorkpiece({{line(0, 0, 0, 60), line(0, 60, -20, 60), line(-20, 60, -20, 54.6), arc({-20, 27.3}, {-20.3, 27}, {-20.3, 27.3}), line(-20.3, 54, -22.7, 54), arc({-22.7, 27}, {-23, 27.3}, {-22.7, 27.3}), line(-23, 54.6, -23, 60), line(-23, 60, -40, 60), line(-40, 60, -40, 0), line(-40, 0, 0, 0)}}, cylinderStock(40, 60, 0, 0, 0));
    j.tools = {blade(ToolKind::Groove, 2, 0.2)};
    Operation o = grooving(Approach::Outside);
    o.limits.zStart = -20; o.limits.zEnd = -23; o.endByMarker = true;
    o.markerA = {-20, 30}; o.markerB = {-23, 30};
    o.finishPass = false; o.grooveStock = 0.1;
    for (const Process p : {Process::Groove, Process::Contour}) {
        Operation f = o;
        f.process = p; f.grooveRough = GrooveRough::None;
        j.operations = {o, f};
        const auto r = calculate(j);
        for (const auto& x : r) { ASSERT_EQ(x.error, ""); for (const auto& q : x.problems) ADD_FAILURE() << q; }
        const auto left = [&](const Region& stock) { return area(subtract(intersect(stock, rectangle({-23, -20, 0, 30})), j.work.part)); };
        EXPECT_GT(left(r[0].stockAfter), 0.8);
        EXPECT_LT(left(r[1].stockAfter), 0.01);
    }
}

namespace {
// The work before every cut, and how thick the cut is: the largest disc that has room in what it takes away.
struct Followed { double thickest{0}, fastest{0}; Region left; std::vector<double> thick; };
Followed follow(const Toolpath& path, const Tool& t, Region stock) {
    Followed out;
    const Polyline insert = t.shape();
    const Point off = t.tipOffset();
    for (std::size_t i = 1; i < path.moves.size(); ++i) {
        const Move& m = path.moves[i];
        const Point from = path.moves[i - 1].to;
        out.thick.push_back(0);
        Polyline line{from - off};
        appendPoints(Segment{from - off, m.to - off, m.center ? std::optional(*m.center - off) : std::nullopt, m.ccw}, 0.005, line);
        const Region cut = intersect(stock, sweepAlong(line, insert));
        const double taken = area(cut);
        if (m.kind == MoveKind::Rapid) { EXPECT_LT(taken, 0.01) << "rapid move " << i; continue; }
        out.fastest = std::max(out.fastest, m.feed);
        if (taken < 1e-4) continue;
        double low = 0, high = 2 * t.width;
        for (int k = 0; k < 12; ++k) { const double d = (low + high) / 2; (area(inflate(cut, -d / 2)) > 1e-4 ? low : high) = d; }
        out.thick.back() = high;
        out.thickest = std::max(out.thickest, high);
        stock = subtract(stock, cut);
    }
    out.left = stock;
    return out;
}
Workpiece turned(const std::vector<Point>& p) {
    std::vector<Profile> loop(1);
    for (std::size_t i = 0; i < p.size(); ++i) loop[0].push_back({p[i], p[(i + 1) % p.size()], {}, false});
    return makeWorkpiece(loop, rectangle({-80, 0, 0, 60}));
}
Operation dynamicGroove(double layer) {
    Operation o;
    o.process = Process::Groove; o.grooveRough = GrooveRough::Dynamic; o.depthOfCut = layer; o.feed = 0.1; o.finishPass = false; o.limits.zStart = -20; o.limits.zEnd = -60;
    return o;
}
} // namespace

// Deep and wide: the middle is opened in thin layers that never touch a wall, and then every wall and corner is cut downwards.
TEST(Groove, DynamicOpensTheMiddleAndTakesTheCornersLast) {
    const Workpiece w = turned({{0, 0}, {0, 60}, {-20, 60}, {-20, 35}, {-60, 35}, {-60, 60}, {-80, 60}, {-80, 0}});
    const Tool t = blade(ToolKind::Groove, 4, 2);
    for (const auto& [reverse, zigzag] : {std::pair{false, true}, {true, true}, {false, false}, {true, false}}) {
        SCOPED_TRACE(testing::Message() << "reverse " << reverse << " both ways " << zigzag);
        Operation o = dynamicGroove(0.6);
        o.grooveReverse = reverse; o.zigzag = zigzag;
        const auto path = makeToolpath(o, t, w);
        ASSERT_TRUE(path) << path.error();
        EXPECT_TRUE(path->notes.empty());
        const auto cut = follow(*path, t, w.stock);
        EXPECT_LT(cut.thickest, 0.6 * 1.03); // also in the corners
        // The programmed point is the left side of the insert, on the bottom of it.
        const auto atWall = [](Point p) { return p.z < -59.95 || p.z > -24.05; };
        std::size_t wall = 0, bottom = 0, arcs = 0, rapids = 0, last = 0;
        for (std::size_t i = 1; i < path->moves.size(); ++i) {
            const Move& m = path->moves[i];
            const Point from = path->moves[i - 1].to;
            arcs += m.kind == MoveKind::Arc; rapids += m.kind == MoveKind::Rapid;
            if (m.kind == MoveKind::Rapid || cut.thick[i - 1] < 0.03) continue;
            if (std::abs(m.to.x - 35) < 0.01 && std::abs(m.to.z - from.z) > 20) bottom = i;
            if (!wall && atWall(m.to)) wall = i;
            if (atWall(from) || atWall(m.to)) { EXPECT_LT(m.to.x, from.x + 0.01) << "up along the wall in move " << i; last = i; }
        }
        ASSERT_GT(bottom, 0u); ASSERT_GT(wall, 0u);
        EXPECT_GT(wall, bottom); // the bottom of the middle is there before the first wall
        EXPECT_GT(last, wall);
        EXPECT_GT(arcs, 80u);
        EXPECT_LT(rapids, zigzag ? 30u : 160u);
        // Down to the bottom, and into both corners as far as the round insert goes.
        EXPECT_LT(area(intersect(cut.left, rectangle({-59.95, -20.05, 35.02, 60}))), 2 * (2 * 2 - 3.1416) + 0.05);
        // The feed is raised for the thin chip, but not above three times.
        EXPECT_GT(cut.fastest, 0.12);
        EXPECT_LT(cut.fastest, 0.301);
        Operation steady = o;
        steady.thinChips = false;
        for (const Move& m : makeToolpath(steady, t, w)->moves) if (m.kind == MoveKind::Arc) { EXPECT_NEAR(m.feed, 0.1, 1e-9); }
        Job j; j.work = w; j.tools = {t}; j.operations = {o};
        const auto r = calculate(j);
        EXPECT_TRUE(r[0].problems.empty()) << r[0].problems[0];
    }
}
// Shoulders, slanted walls, an island, one open side, a narrow groove, and what another tool has opened.
TEST(Groove, DynamicNeverCutsThickerThanALayer) {
    struct Shape { const char* name; std::vector<Point> part; double start, end; int corners; };
    const std::vector<Shape> shapes{
        {"shoulder", {{0, 0}, {0, 60}, {-20, 60}, {-20, 50}, {-32, 50}, {-32, 35}, {-55, 35}, {-57, 60}, {-80, 60}, {-80, 0}}, -20, -57, 3},
        {"slanted", {{0, 0}, {0, 60}, {-20, 60}, {-35, 35}, {-45, 35}, {-60, 60}, {-80, 60}, {-80, 0}}, -20, -60, 1},
        {"island", {{0, 0}, {0, 60}, {-20, 60}, {-20, 35}, {-34, 35}, {-34, 45}, {-44, 45}, {-44, 35}, {-60, 35}, {-60, 60}, {-80, 60}, {-80, 0}}, -20, -60, 4},
        {"open", {{0, 0}, {0, 40}, {-40, 40}, {-40, 60}, {-80, 60}, {-80, 0}}, 0, -40, 1},
        {"narrow", {{0, 0}, {0, 60}, {-20, 60}, {-20, 35}, {-27, 35}, {-27, 60}, {-80, 60}, {-80, 0}}, -20, -27, 2}};
    for (const Shape& s : shapes) for (const auto& [width, radius, layer] : {std::tuple{4.0, 2.0, 0.6}, {3.0, 0.4, 0.35}}) for (int before = 0; before < 2; ++before) {
        SCOPED_TRACE(testing::Message() << s.name << " width " << width << " opened before " << before);
        const Workpiece w = turned(s.part);
        const Tool t = blade(ToolKind::Groove, width, radius);
        Operation o = dynamicGroove(layer);
        o.limits.zEnd = s.end;
        if (s.start < 0) o.limits.zStart = s.start; else o.limits.zStart.reset();
        o.grooveReverse = before == 1;
        Workpiece now = w;
        if (before) { // plunges in a part of it
            const double middle = (s.start + s.end) / 2;
            now.stock = unite(subtract(w.stock, rectangle({middle - 4, middle + 3, 47, 100})), w.part);
        }
        const auto path = makeToolpath(o, t, now);
        ASSERT_TRUE(path) << path.error();
        const auto cut = follow(*path, t, now.stock);
        EXPECT_LT(cut.thickest, layer * 1.06);
        const Region left = subtract(intersect(cut.left, rectangle({s.end + 0.05, s.start - 0.05, 0, 60})), inflate(w.part, 0.02));
        EXPECT_LT(area(left), s.corners * radius * radius * (1 - 0.7854) + 0.15);
        EXPECT_LT(area(subtract(w.part, cut.left)), 0.02);
        for (const auto& note : path->notes) EXPECT_EQ(note.find("through stock"), std::string::npos);
    }
}
