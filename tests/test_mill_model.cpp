// Clearing directly on a model, and rest milling of what the simulation says is left.
#include "cad/triangles.hpp"
#include "core/mill_model.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include <BRepPrimAPI_MakeSphere.hxx>
#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

using namespace nc;

namespace {
Tool mill(MillForm form, double d, double corner = 0) {
    Tool t;
    t.number = 6;
    t.name = "MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(form);
    if (corner > 0) t.mill.corner = corner;
    t.fitHolder();
    return t;
}
// 80 x 60 x 20 with the zero in the middle of the top. A pocket of 40 x 40, 12 deep, with a dome in it, and to the right the top
// falls away at 30 degrees.
TopoDS_Shape shape() {
    TopoDS_Shape s = *cad::combine(*cad::box(80, 60, 20, {-40, -30, -20}), *cad::box(40, 40, 30, {-35, -20, -12}), cad::Boolean::Cut);
    const TopoDS_Shape ball = *cad::combine(BRepPrimAPI_MakeSphere(gp_Pnt(-15, 0, -14), 10).Shape(), *cad::box(30, 30, 20, {-30, -15, -13}), cad::Boolean::Common);
    s = *cad::combine(s, ball, cad::Boolean::Add);
    gp_Trsf turn, way;
    turn.SetRotation(gp_Ax1({}, {0, 1, 0}), radians(30));
    way.SetTranslation({15, 0, 0});
    return *cad::combine(s, cad::box(60, 80, 40, {0, -40, 0})->Moved(TopLoc_Location(way * turn)), cad::Boolean::Cut);
}
const ModelMesh& model() { static const ModelMesh m = *cad::triangles(shape(), {}, 0.01); return m; }
Operation clear(double depth, double side, Process process = Process::MillDynamic) {
    Operation o;
    o.id = 1;
    o.process = process;
    o.model = 7;
    o.rpm = 6000;
    o.clearance = 2;
    o.finishStock = 0.3;
    o.depthOfCut = depth;
    o.mill.floorStock = 0.2;
    o.mill.feed = 1000;
    o.mill.plungeFeed = 300;
    o.mill.sideStep = side;
    o.mill.area = RoughArea::Model;
    o.mill.height = MillTop::Auto;
    o.mill.faceCount = model().faceCount;
    return o;
}
Profile box(double x0, double x1, double y0, double y1) { return {{{x0, y0}, {x1, y0}, {}, false}, {{x1, y0}, {x1, y1}, {}, false}, {{x1, y1}, {x0, y1}, {}, false}, {{x0, y1}, {x0, y0}, {}, false}}; }
Reach block(const Solid* s) { Reach r; r.front = 0; r.radius = 50; r.back = -20; r.block = Box3{-40, 40, -30, 30, -20, 0}; r.solid = s; r.model = &model(); return r; }
const Solid& whole() { static const Solid s = Solid::block({-40, 40, -30, 30, -20, 0}); return s; }
Toolpath path(const Operation& o, const Tool& t, const Solid& s = whole()) { auto p = makeMillPath(o, t, block(&s), fanucMill()); if (!p) { ADD_FAILURE() << p.error(); return {}; } return *p; }
std::string all(const std::vector<std::string>& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }

// The stock as heights, which the tool cuts as it goes. It tells what every move takes.
struct Heights {
    Grid grid = Grid::over({-60, 60, -50, 50}, 0.5);
    std::vector<double> top = std::vector<double>(grid.size(), kNothing);
    Heights() { for (int j = 0; j < grid.ny; ++j) for (int i = 0; i < grid.nx; ++i) if (const Point p = grid.at(i, j); std::abs(p.z) <= 40 && std::abs(p.x) <= 30) top[grid.index(i, j)] = 0; }
    struct Taken { double most{0}, volume{0}; };
    Taken cut(const Nose& n, Point3 p) {
        Taken out;
        for (int j = std::max(0, static_cast<int>(std::ceil((p.y - n.radius - grid.y0) / grid.step))); j < grid.ny && grid.y0 + j * grid.step <= p.y + n.radius; ++j) for (int i = std::max(0, static_cast<int>(std::ceil((p.x - n.radius - grid.x0) / grid.step))); i < grid.nx && grid.x0 + i * grid.step <= p.x + n.radius; ++i) {
            const double d = distance(grid.at(i, j), {p.x, p.y});
            if (d > n.radius) continue;
            double& t = top[grid.index(i, j)];
            if (const double h = p.z + n.rise(d); t > h) { out.most = std::max(out.most, t - h); out.volume += (t - h) * grid.step * grid.step; t = h; }
        }
        return out;
    }
};
template <class F> void along(const Toolpath& p, F&& f) { // every place that the tip comes to
    Point3 at = p.stations[0].moves[0].to;
    for (const MillMove& m : p.stations[0].moves) for (const Point3 q : millPoints(at, m, 0.005)) {
        const int n = 1 + static_cast<int>(distance(at, q) / 0.3);
        for (int i = 1; i <= n; ++i) f(m, lerp(at, q, static_cast<double>(i) / n), distance(at, q) / n);
        at = q;
    }
}
struct Seen { double into{0}, rapid{0}, links{0}, volume{0}, cut{0}, air{0}; Heights left; };
Seen follow(const Operation& o, const Tool& t, const Toolpath& p, Heights h = {}, const Frame& f = {}) {
    Seen out;
    const Nose n = Nose::of(t);
    const Relief r(model(), f, n.wider(o.finishStock - 0.02));
    along(p, [&](const MillMove& m, Point3 q, double l) {
        out.into = std::max(out.into, r.height({q.x, q.y}) + o.mill.floorStock - 0.002 - q.z);
        const auto k = h.cut(n, q);
        out.volume += k.volume;
        const bool link = m.kind != MoveKind::Rapid && m.feed == o.mill.linkFeed;
        if (m.kind == MoveKind::Rapid) out.rapid = std::max(out.rapid, k.most);
        else if (link) out.links += k.volume;
        else { out.cut += l; if (k.volume < 1e-9) out.air += l; }
    });
    out.left = std::move(h);
    return out;
}
double highestLeft(const Seen& s, const Box& in) { // over the model itself
    const std::vector<double> best = Relief(model(), {}, {}).heights(s.left.grid);
    double most = 0;
    for (int j = 0; j < s.left.grid.ny; ++j) for (int i = 0; i < s.left.grid.nx; ++i) if (const Point p = s.left.grid.at(i, j); p.z > in.zMin && p.z < in.zMax && p.x > in.xMin && p.x < in.xMax) most = std::max(most, s.left.top[s.left.grid.index(i, j)] - best[s.left.grid.index(i, j)]);
    return most;
}
std::vector<double> order(const Toolpath& p, const Operation& o, const Box& in) { // the heights of the cuts there, in the order that they come
    std::vector<double> out;
    Point3 at = p.stations[0].moves[0].to;
    for (const MillMove& m : p.stations[0].moves) {
        const bool cuts = m.kind != MoveKind::Rapid && m.feed != o.mill.linkFeed && m.feed != o.mill.plungeFeed && std::abs(m.to.z - at.z) < 1e-9;
        if (cuts && m.to.x > in.zMin && m.to.x < in.zMax && m.to.y > in.xMin && m.to.y < in.xMax && (out.empty() || std::abs(out.back() - m.to.z) > 1e-6)) out.push_back(m.to.z);
        at = m.to;
    }
    return out;
}
constexpr Box kSlope{22, 39, -28, 28}, kPocket{-36, 6, -21, 21};
} // namespace

TEST(MillModel, NeverCutsIntoTheModel) {
    for (const auto& [t, process] : {std::pair{mill(MillForm::End, 10), Process::MillDynamic}, std::pair{mill(MillForm::Bull, 10, 2), Process::MillDynamic}, std::pair{mill(MillForm::Ball, 8), Process::MillDynamic}, std::pair{mill(MillForm::End, 10), Process::MillRough}, std::pair{mill(MillForm::Bull, 12, 3), Process::MillRough}}) {
        Operation o = clear(process == Process::MillRough ? 4 : 10, process == Process::MillRough ? 5 : 1.2, process);
        o.mill.stepUp = 2;
        const Toolpath p = path(o, t);
        const Seen s = follow(o, t, p);
        EXPECT_LE(s.into, 0) << t.diameter;
        EXPECT_LE(s.rapid, 0.02) << t.diameter;
        EXPECT_LT(s.links, 0.004 * s.volume) << t.diameter;
        EXPECT_GT(s.volume, 18000) << t.diameter;
    }
}

TEST(MillModel, GoesDeepFirstAndThenUpInSteps) {
    const Tool t = mill(MillForm::End, 10);
    Operation o = clear(20, 1);
    const Seen rough = follow(o, t, path(o, t));
    EXPECT_GT(highestLeft(rough, kSlope), 8); // one deep cut leaves the slope as it is
    o.mill.stepUp = 1;
    const Toolpath p = path(o, t);
    const Seen s = follow(o, t, p);
    EXPECT_LT(highestLeft(s, kSlope), 1 + 0.2 + 0.3 * std::tan(radians(30)) + 0.1); // a step, and what is to be left
    EXPECT_NEAR(p.bottom, -14.43 + 0.2 + 0.3 * std::tan(radians(30)), 0.4); // the end of the slope
    // At the slope all the steps come from below and up, and none of them twice.
    const std::vector<double> z = order(p, o, {30, 60, -28, 28});
    ASSERT_GT(z.size(), 8u);
    EXPECT_NEAR(z.front(), p.bottom, 1e-6);
    for (std::size_t i = 1; i < z.size(); ++i) EXPECT_GT(z[i], z[i - 1]);
    // The floor of the pocket gets its own height.
    const std::vector<double> in = order(p, o, kPocket);
    EXPECT_NE(std::ranges::find_if(in, [](double v) { return std::abs(v + 11.8) < 1e-3; }), in.end());
    // Several deep cuts share the depth.
    o.depthOfCut = 8;
    const std::vector<double> two = order(path(o, t), o, {30, 60, -28, 28});
    EXPECT_NEAR(two.front(), p.bottom / 2, 1e-6);
    EXPECT_EQ(std::ranges::count_if(two, [&](double v) { return std::abs(v - p.bottom) < 1e-6; }), 1);
}

TEST(MillModel, DeepCutsEndOnLevelPlaces) {
    using clearing::deepCuts;
    EXPECT_EQ(deepCuts(0, -20, 20, {-8}), (std::vector<double>{-20})); // one cut is enough
    EXPECT_EQ(deepCuts(0, -20, 12, {-9}), (std::vector<double>{-9, -20}));
    EXPECT_EQ(deepCuts(0, -20, 12, {-5}), (std::vector<double>{-10, -20})); // it would take one more
    EXPECT_EQ(deepCuts(0, -30, 11, {-9, -10.5, -20}), (std::vector<double>{-10.5, -20, -30}));
}

TEST(MillModel, CutsNoDeeperThanTheEdgesReach) {
    const Tool t = mill(MillForm::End, 5); // 11 mm
    const Toolpath p = path(clear(12, 0.6), t);
    EXPECT_EQ(p.notes.size(), 1u);
    const std::vector<double> z = order(p, clear(12, 0.6), kPocket);
    ASSERT_FALSE(z.empty());
    EXPECT_GE(z.front(), -11.01);
    EXPECT_TRUE(path(clear(10, 0.6), t).notes.empty());
}

TEST(MillModel, RestMillsWhatALargerToolLeft) {
    const Tool large = mill(MillForm::End, 9), small = mill(MillForm::End, 5);
    Operation a = clear(12, 1), b = clear(12, 0.6);
    const Toolpath first = path(a, large);
    const Seen before = follow(a, large, first);
    Solid s = whole();
    std::vector<Point3> way;
    along(first, [&](const MillMove&, Point3 q, double) { way.push_back(q); });
    s.cut(cutterProfile(large), {}, way, 1);
    const Toolpath second = path(b, small, s);
    const Seen after = follow(b, small, second, before.left), full = follow(b, small, path(b, small));
    EXPECT_LE(after.into, 0);
    EXPECT_LE(after.rapid, 0.02);
    EXPECT_GT(after.volume, 100); // the corners
    EXPECT_NEAR(before.volume + after.volume, full.volume, 0.02 * full.volume);
    EXPECT_LT(after.cut, 0.3 * full.cut) << after.volume << " " << full.volume;
    // Then there is nothing for the same tool to do.
    std::vector<Point3> more;
    along(second, [&](const MillMove&, Point3 q, double) { more.push_back(q); });
    s.cut(cutterProfile(small), {}, more, 1);
    const auto again = makeMillPath(b, small, block(&s), fanucMill());
    ASSERT_FALSE(again);
    EXPECT_NE(again.error().find("nothing left"), std::string::npos) << again.error();
}

TEST(MillModel, StaysInTheShapeAndAtTheChosenFaces) {
    const Tool t = mill(MillForm::End, 10);
    Operation o = clear(10, 1);
    o.mill.shapes = {box(-38, 0, -28, 25)};
    const auto reach = [&](const Operation& k) { Box b{1e9, -1e9, 1e9, -1e9}; along(path(k, t), [&](const MillMove& m, Point3 q, double) { if (m.kind != MoveKind::Rapid) b = {std::min(b.zMin, q.x), std::max(b.zMax, q.x), std::min(b.xMin, q.y), std::max(b.xMax, q.y)}; }); return b; };
    for (const auto& [border, more] : {std::pair{BorderAt::Inside, -5.0}, std::pair{BorderAt::On, 0.0}, std::pair{BorderAt::Past, 5.0}}) {
        o.mill.border = border;
        const Box b = reach(o);
        EXPECT_LE(b.zMax, 0 + more + 0.01);
        EXPECT_GE(b.zMin, -38 - more - 0.01);
        EXPECT_NEAR(b.zMax, std::min(0 + more, 5 - 5 - 0.3), 0.05); // the wall of the pocket comes first
        EXPECT_LE(b.xMax, 25 + more + 0.01);
    }
    // Only the slope, and only as deep as it goes
    o = clear(10, 1);
    o.mill.stepUp = 1;
    for (int f = 0; f < model().faceCount; ++f) if (const Relief r(model(), {}, {}, {f}); r.bounds() && r.bounds()->zMin > 14 && r.bounds()->zMax - r.bounds()->zMin > 20 && r.top() > -0.01 && r.bottom() > -15 && r.bounds()->xMax - r.bounds()->xMin > 50) o.mill.faces.push_back(f);
    ASSERT_EQ(o.mill.faces.size(), 1u);
    const Seen s = follow(o, t, path(o, t));
    EXPECT_GT(highestLeft(s, kPocket), 11.9);
    EXPECT_LT(highestLeft(s, kSlope), 1.6);
    EXPECT_LE(s.into, 0);
}

TEST(MillModel, OnlyWhatIsLeftOfAnOrdinaryShape) {
    const Tool large = mill(MillForm::End, 16), small = mill(MillForm::End, 6);
    Job j;
    j.machine = fanucMill();
    j.partLength = 20;
    j.blocks[0] = Box3{-40, 40, -30, 30, -20, 0};
    j.work.part = rectangle({-20, 0, 0, 40});
    j.work.stock = cylinderStock(20, 100, 0, 0, 0);
    j.tools = {large, small};
    j.tools[1].number = 7;
    for (const Process process : {Process::MillDynamic, Process::MillRough}) {
        Operation a = clear(12, 1.6), b = clear(12, process == Process::MillRough ? 3 : 0.7, process);
        a.model = b.model = 0;
        a.mill.area = b.mill.area = RoughArea::Inside;
        a.mill.shapes = b.mill.shapes = {box(-35, 5, -20, 20)};
        a.depth = b.depth = 10;
        a.finishStock = b.finishStock = a.mill.floorStock = b.mill.floorStock = 0;
        b.toolId = 1;
        b.id = 2;
        b.mill.onlyLeft = true;
        Operation c = b, d = b;
        c.id = 3;
        d.mill.onlyLeft = false;
        j.operations = {a, b, c};
        const auto r = calculate(j);
        ASSERT_TRUE(r[0].error.empty()) << r[0].error;
        ASSERT_TRUE(r[1].error.empty()) << r[1].error;
        const double corners = 4 * (1 - std::numbers::pi / 4) * (64 - 9) * 10;
        EXPECT_NEAR(r[1].solidBefore->volume() - r[1].solidAfter->volume(), corners, 0.04 * corners);
        EXPECT_TRUE(r[1].problems.empty()) << all(r[1].problems);
        EXPECT_NE(r[2].error.find("nothing left"), std::string::npos) << r[2].error;
        j.operations = {a, d};
        const auto f = calculate(j);
        EXPECT_LT(r[1].cuttingTime, 0.45 * f[1].cuttingTime);
    }
}

TEST(MillModel, TiltedAndAtManyPlaces) {
    // A bar with four sloping hollows, a quarter of a turn apart
    TopoDS_Shape bar = *cad::cylinder(40, 60, -60);
    for (int i = 0; i < 4; ++i) {
        gp_Trsf turn;
        turn.SetRotation(gp_Ax1({}, {0, 0, 1}), std::numbers::pi / 2 * i);
        bar = *cad::combine(bar, cad::box(20, 16, 24, {13, -8, -36})->Moved(TopLoc_Location(turn)), cad::Boolean::Cut);
    }
    const ModelMesh m = *cad::triangles(bar, {}, 0.01);
    const Tool t = mill(MillForm::End, 8);
    Operation o = clear(4, 1);
    o.mill.plane = MillPlane::Around;
    o.mill.tilt = 90;
    o.mill.count = 4;
    o.mill.faceCount = m.faceCount;
    const Frame f = millFrame(o.mill, 0);
    for (int k = 0; k < m.faceCount; ++k) if (const Relief r(m, f, {}, {k}); r.bounds() && std::abs(r.bottom() - 13) < 0.01 && std::abs(r.top() - 13) < 0.01) o.mill.faces.push_back(k);
    ASSERT_EQ(o.mill.faces.size(), 1u);
    const Solid stock = Solid::revolved(rectangle({-60, 0, 0, 20}));
    Reach r;
    r.radius = 20; r.back = -60; r.solid = &stock; r.model = &m;
    const auto p = makeMillPath(o, t, r, integrexMachine());
    ASSERT_TRUE(p) << p.error();
    ASSERT_EQ(p->stations.size(), 4u);
    const Relief safe(m, f, Nose::of(t).wider(o.finishStock - 0.02));
    double into = 0;
    along(*p, [&](const MillMove&, Point3 q, double) { into = std::max(into, safe.height({q.x, q.y}) + o.mill.floorStock - 0.002 - q.z); });
    EXPECT_LE(into, 0);
    const MillRun run = nc::mill(o, t, *p, std::make_shared<const Solid>(stock));
    EXPECT_TRUE(run.problems.empty()) << all(run.problems);
    EXPECT_GT(run.removed, 4 * 15.4 * 23.4 * 4.5);
    EXPECT_LT(run.removed, 4 * 16 * 24 * 7);
}

TEST(MillModel, IsWrittenForBothMachines) {
    for (const bool lathe : {false, true}) {
        Job j;
        j.machine = lathe ? integrexMachine() : fanucMill();
        j.partLength = 20;
        j.blocks[0] = Box3{-40, 40, -30, 30, -20, 0};
        j.work.part = rectangle({-20, 0, 0, 40});
        j.work.stock = cylinderStock(20, 100, 0, 0, 0);
        j.tools = {mill(MillForm::End, 10)};
        j.models = {{7, Side::Main, std::make_shared<const ModelMesh>(model())}};
        Operation o = clear(10, 1.5);
        o.mill.stepUp = 2;
        j.operations = {o};
        const char* file = lathe ? "mazak-integrex-i450hs.lua" : "fanuc-3-axis.lua";
        std::ifstream f(std::string(SOURCE_DIR) + "/posts/" + file, std::ios::binary);
        std::stringstream s;
        s << f.rdbuf();
        const auto results = calculate(j);
        ASSERT_TRUE(results[0].error.empty()) << results[0].error;
        const auto r = runPost(s.str(), file, j, results);
        ASSERT_TRUE(r) << r.error();
        EXPECT_NE(r->text.find("DYNAMIC"), std::string::npos) << r->text.substr(0, 1500);
        EXPECT_NE(r->text.find("G3"), std::string::npos);
    }
}

TEST(MillModel, SaysWhatIsMissing) {
    const Tool t = mill(MillForm::End, 10);
    const auto problem = [&](auto&& change) { Operation o = clear(10, 1); Reach r = block(&whole()); change(o, r); const auto p = makeMillPath(o, t, r, integrexMachine()); return p ? std::string() : p.error(); };
    EXPECT_NE(problem([](Operation& o, Reach&) { o.model = 0; }).find("Select a model"), std::string::npos);
    EXPECT_NE(problem([](Operation&, Reach& r) { r.model = nullptr; }).find("gone"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.faces = {0}; o.mill.faceCount = 3; }).find("has changed"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.turning = true; }).find("C axis"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.stepUp = -1; }).find("steps"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.shapes = {box(0, 5, 0, 5)}; }).find("no room"), std::string::npos);
    // From a height that is typed, and as deep as that says
    Operation o = clear(10, 1);
    o.mill.height = MillTop::Own;
    o.depth = 6;
    EXPECT_NEAR(path(o, t).bottom, -5.8, 1e-9);
}
