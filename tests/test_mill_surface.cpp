#include "cad/triangles.hpp"
#include "core/offset.hpp"
#include "core/post.hpp"
#include "core/relief.hpp"
#include "core/turning.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <sstream>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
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
// 80 x 60 x 20 with the zero in the middle of the top. A pocket of 40 x 40 with round corners and a round bottom edge, 12 deep,
// has a dome in it, and to the right the top falls away.
TopoDS_Shape shape() {
    const auto edges = [](const TopoDS_Shape& s, auto&& take) { std::vector<TopoDS_Shape> out; for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) { const BRepAdaptor_Curve c(TopoDS::Edge(e.Current())); if (take(c.Value(c.FirstParameter()), c.Value(c.LastParameter()))) out.push_back(e.Current()); } return out; };
    TopoDS_Shape pocket = *cad::box(40, 40, 30, {-35, -20, -12});
    pocket = *cad::fillet(pocket, edges(pocket, [](const gp_Pnt& a, const gp_Pnt& b) { return std::abs(a.Z() - b.Z()) > 1; }), 7);
    pocket = *cad::fillet(pocket, edges(pocket, [](const gp_Pnt& a, const gp_Pnt& b) { return std::abs(a.Z() + 12) < 1e-6 && std::abs(b.Z() + 12) < 1e-6; }), 4);
    TopoDS_Shape s = *cad::combine(*cad::box(80, 60, 20, {-40, -30, -20}), pocket, cad::Boolean::Cut);
    const TopoDS_Shape ball = *cad::combine(BRepPrimAPI_MakeSphere(gp_Pnt(-15, 0, -14), 10).Shape(), *cad::box(30, 30, 10, {-30, -15, -29}), cad::Boolean::Cut);
    s = *cad::combine(s, *cad::combine(ball, *cad::box(30, 30, 20, {-30, -15, -13}), cad::Boolean::Common), cad::Boolean::Add);
    // A slope of 30 degrees from X15 and down to the right
    gp_Trsf turn, way;
    turn.SetRotation(gp_Ax1({}, {0, 1, 0}), radians(30));
    way.SetTranslation({15, 0, 0});
    return *cad::combine(s, cad::box(60, 80, 40, {0, -40, 0})->Moved(TopLoc_Location(way * turn)), cad::Boolean::Cut);
}
const ModelMesh& model() { static const ModelMesh m = *cad::triangles(shape(), {}, 0.01); return m; }
// The faces with all of their surface between two heights, and level or not.
std::vector<int> faces(const ModelMesh& m, double low, double high, const std::function<bool(const Relief&)>& take = {}) {
    std::vector<int> out;
    for (int f = 0; f < m.faceCount; ++f) if (const Relief r(m, {}, {}, {f}); r.bounds() && r.bottom() > low - 1e-6 && r.top() < high + 1e-6 && (!take || take(r))) out.push_back(f);
    return out;
}
Operation over(const Tool&, double step = 0.8) {
    Operation o;
    o.id = 1;
    o.process = Process::Mill3D;
    o.model = 7;
    o.rpm = 8000;
    o.clearance = 2;
    o.finishStock = 0;
    o.depthOfCut = step;
    o.entry = o.exit = {true, 1, 90, 0};
    o.mill.feed = 1200;
    o.mill.plungeFeed = 400;
    o.mill.sideStep = step;
    o.mill.way = RoughWay::Rows;
    o.mill.height = MillTop::Auto;
    o.mill.faceCount = model().faceCount;
    return o;
}
Solid roughed(double left) { // with a little on it
    static std::map<double, Solid> known;
    if (const auto f = known.find(left); f != known.end()) return f->second;
    Solid s = Solid::block({-40, 40, -30, 30, -20, left});
    const Tool t = mill(MillForm::Ball, 8);
    const Relief r(model(), {}, Nose::of(t).thicker(left));
    for (double y = -35; y <= 35; y += 1) { std::vector<Point3> w; for (double x = -46; x <= 46; x += 1) w.push_back({x, y, std::max(-21.0, r.height({x, y}) + left)}); s.cut(cutterProfile(t), {}, w, 1); }
    return known.emplace(left, std::move(s)).first->second;
}
Reach block(const Solid* s = nullptr) { Reach r; r.front = 0; r.radius = 50; r.back = -20; r.block = Box3{-40, 40, -30, 30, -20, 0}; r.solid = s; r.model = &model(); return r; }
Toolpath path(const Operation& o, const Tool& t, const Reach& r) { auto p = makeMillPath(o, t, r, fanucMill()); if (!p) { ADD_FAILURE() << p.error(); return {}; } return *p; }
// How much the tool goes into the model, with a hundredth to go on: 0 when it does not.
double cutsInto(const Operation& o, const Tool& t, const Toolpath& path, const ModelMesh& m, const Frame& f = {}) {
    const Relief r(m, f, Nose::of(t).thicker(o.finishStock - 0.01));
    double worst = 0;
    std::vector<Point3> all;
    Point3 at = path.stations[0].moves[0].to;
    for (const MillMove& k : path.stations[0].moves) for (const Point3 p : millPoints(at, k, 0.002)) { const int n = 1 + static_cast<int>(distance(at, p) / 0.3); for (int i = 1; i <= n; ++i) all.push_back(lerp(at, p, static_cast<double>(i) / n)); at = p; }
    std::vector<double> deep(all.size());
    inParallel(static_cast<int>(all.size()), [&](int i) { const std::size_t k = static_cast<std::size_t>(i); deep[k] = std::max(0.0, r.height({all[k].x, all[k].y}) + o.finishStock - 0.01 - all[k].z); });
    for (const double d : deep) worst = std::max(worst, d);
    return worst;
}
struct Left { double most{0}, mean{0}; };
// What stands over the best that the tool can do, inside a box. Where it is steep, a hair to the side is much in height, so that is not counted.
Left leaves(const Operation& o, const Tool& t, const Toolpath& path, const Box& where, double start = 0.5) {
    const Grid g = Grid::over({where.zMin - 8, where.zMax + 8, where.xMin - 8, where.xMax + 8}, 0.4);
    const Nose n = Nose::of(t);
    const Relief r(model(), {}, n.thicker(o.finishStock));
    const std::vector<double> at = r.heights(g);
    std::vector<double> best(g.size(), 1e9), top(g.size(), start);
    const int k = static_cast<int>(n.radius / g.step) + 1;
    inParallel(g.ny, [&](int j) { for (int i = 0; i < g.nx; ++i) for (int y = std::max(0, j - k); y <= std::min(g.ny - 1, j + k); ++y) for (int x = std::max(0, i - k); x <= std::min(g.nx - 1, i + k); ++x) if (const double d = distance(g.at(i, j), g.at(x, y)); d <= n.radius) best[g.index(i, j)] = std::min(best[g.index(i, j)], std::max(-30.0, at[g.index(x, y)] + o.finishStock) + n.rise(d)); });
    Point3 p = path.stations[0].moves[0].to;
    for (const MillMove& m : path.stations[0].moves) for (const Point3 q : millPoints(p, m, 0.01)) { if (m.kind != MoveKind::Rapid) cutTop(top, g, n, p, q); p = q; }
    Left out;
    std::vector<double> found;
    for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) if (const Point q = g.at(i, j); q.z > where.zMin && q.z < where.zMax && q.x > where.xMin && q.x < where.xMax) {
        const double h = best[g.index(i, j)];
        bool steep = false;
        for (const auto& [a, b] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) steep = steep || std::abs(best[g.index(i + a, j + b)] - h) > 1.2 * g.step;
        if (steep) continue;
        found.push_back(top[g.index(i, j)] - best[g.index(i, j)]); out.mean += found.back(); }
    std::ranges::sort(found);
    out.mean /= static_cast<double>(found.size());
    out.most = found[found.size() * 995 / 1000];
    return out;
}
int count(const Toolpath& p, MoveKind k) { return static_cast<int>(std::ranges::count(p.stations[0].moves, k, &MillMove::kind)); }
template <class F> void eachCut(const Toolpath& p, F&& f) { Point3 at = p.stations[0].moves[0].to; for (const MillMove& m : p.stations[0].moves) { if (m.kind != MoveKind::Rapid) f(at, m); at = m.to; } }
double cutLength(const Toolpath& p) { double l = 0; eachCut(p, [&](Point3 at, const MillMove& m) { for (const Point3 q : millPoints(at, m)) { l += distance(at, q); at = q; } }); return l; }
std::string all(const auto& v) { std::string t; for (const auto& s : v) t += s + "\n"; return t; }
} // namespace

namespace {
void neverCuts(const Tool& t, const std::vector<RoughWay>& ways, double left = 0) {
    const Solid stock = roughed(0.3);
    for (const SurfaceWork work : {SurfaceWork::Both, SurfaceWork::Pattern, SurfaceWork::Levels}) for (const RoughWay way : ways) {
        if (work == SurfaceWork::Levels && way != ways[0]) continue;
        Operation o = over(t, 2);
        o.mill.surface = work;
        o.mill.way = way;
        o.mill.rowAngle = 25;
        o.finishStock = left;
        const Toolpath p = path(o, t, block(&stock));
        ASSERT_FALSE(p.empty());
        EXPECT_EQ(cutsInto(o, t, p, model()), 0) << static_cast<int>(work) << " " << static_cast<int>(way);
        EXPECT_GT(cutLength(p), 1000);
        for (const MillMove& m : p.stations[0].moves) ASSERT_TRUE(std::isfinite(m.to.x + m.to.y + m.to.z));
    }
}
} // namespace
TEST(MillSurface, ABallNeverCutsIntoTheModel) { neverCuts(mill(MillForm::Ball, 6), {RoughWay::Rows, RoughWay::OneWay, RoughWay::Rings, RoughWay::Inwards}); }
TEST(MillSurface, ACornerRadiusNeverCutsIntoTheModel) { neverCuts(mill(MillForm::Bull, 8, 1), {RoughWay::Rows, RoughWay::Rings}, 0.2); }
TEST(MillSurface, ASharpCornerNeverCutsIntoTheModel) { neverCuts(mill(MillForm::End, 6), {RoughWay::Rows, RoughWay::Rings}); }
TEST(MillSurface, ATaperNeverCutsIntoTheModel) { neverCuts(mill(MillForm::Taper, 3, 1), {RoughWay::Rows, RoughWay::Rings}); }

TEST(MillSurface, LeavesOnlyTheRidges) {
    const Solid stock = roughed(0.3);
    const Tool ball = mill(MillForm::Ball, 6);
    Operation o = over(ball, 0.6);
    const double cusp = cuspHeight(ball, 0.6); // on a level place; twice as much at 45 degrees
    EXPECT_NEAR(cusp, 0.015, 0.0002);
    for (const RoughWay way : {RoughWay::Rows, RoughWay::Rings}) {
        o.mill.way = way;
        const Toolpath p = path(o, ball, block(&stock));
        const Left l = leaves(o, ball, p, {-39, 39, -29, 29});
        EXPECT_LT(l.mean, cusp);
        EXPECT_LT(l.most, 0.16) << static_cast<int>(way); // in the round edge, which is only a little larger than the tool
        EXPECT_LT(count(p, MoveKind::Rapid), 260);
    }
    // The same everywhere, with stock left on it
    o.mill.way = RoughWay::Rows;
    o.finishStock = 0.25;
    EXPECT_LT(leaves(o, ball, path(o, ball, block(&stock)), {-39, 39, -29, 29}).mean, cusp);
}

TEST(MillSurface, LevelsGoAllTheWayDownAndRoundTheCorners) {
    // A square pocket with straight walls, and a tool with a sharp corner
    const TopoDS_Shape s = *cad::combine(*cad::box(60, 60, 20, {-30, -30, -20}), *cad::box(40, 40, 30, {-20, -20, -7}), cad::Boolean::Cut);
    const ModelMesh m = *cad::triangles(s, {}, 0.01);
    const Tool t = mill(MillForm::End, 8);
    Operation o = over(t, 3);
    o.mill.surface = SurfaceWork::Levels;
    o.mill.faceCount = m.faceCount;
    o.mill.faces = faces(m, -7, 0, [](const Relief& r) { return r.top() - r.bottom() > 6; }); // the walls
    ASSERT_EQ(o.mill.faces.size(), 4u);
    Reach r = block();
    r.model = &m;
    for (const bool climb : {true, false}) {
        o.mill.climb = climb;
        const Toolpath p = path(o, t, r);
        std::map<long, double> length;
        double turned = 0;
        eachCut(p, [&](Point3 at, const MillMove& k) {
            for (const Point3 q : millPoints(at, k)) { if (std::abs(q.z - at.z) < 1e-9 && q.z < 0) { length[std::lround(q.z * 1000)] += distance(at, q); turned += at.x * q.y - at.y * q.x; } at = q; }
            EXPECT_LE(std::max(std::abs(k.to.x), std::abs(k.to.y)), 16.002);
        });
        // Three levels of the same depth, each once around with the lead
        ASSERT_EQ(length.size(), 3u);
        EXPECT_NEAR(static_cast<double>(length.begin()->first), -7000, 1);
        EXPECT_NEAR(static_cast<double>(std::next(length.begin())->first), -4667, 1);
        for (const auto& [z, l] : length) EXPECT_NEAR(l, 4 * 32 + kPi, 2.5) << z;
        EXPECT_EQ(turned > 0, climb); // against the clock inside a pocket is climb milling
        EXPECT_LE(count(p, MoveKind::Rapid), 4);
        EXPECT_EQ(cutsInto(o, t, p, m), 0);
    }
    // Around the outside the corners are arcs
    o.mill.climb = true;
    o.mill.faces = faces(m, -20, 0, [](const Relief& k) { return k.top() - k.bottom() > 19; });
    ASSERT_EQ(o.mill.faces.size(), 4u);
    const Toolpath p = path(o, t, r);
    int corners = 0;
    eachCut(p, [&](Point3, const MillMove& k) { if (k.centre && std::abs(std::abs(k.centre->x) - 30) < 0.02 && std::abs(std::abs(k.centre->y) - 30) < 0.02) ++corners; });
    EXPECT_GE(corners, 4 * 7);
    EXPECT_LE(count(p, MoveKind::Rapid), 4);
    // One wall alone: it does not go on around the corners.
    o.mill.faces.resize(1);
    o.entry.on = o.exit.on = false;
    const Relief wall(m, {}, {}, o.mill.faces);
    eachCut(path(o, t, r), [&](Point3, const MillMove& k) {
        if (k.to.z > -0.1) return;
        EXPECT_GT(k.to.x, wall.bounds()->zMin - 4.05); EXPECT_LT(k.to.x, wall.bounds()->zMax + 4.05);
        EXPECT_GT(k.to.y, wall.bounds()->xMin - 4.05); EXPECT_LT(k.to.y, wall.bounds()->xMax + 4.05);
        const bool alongX = wall.bounds()->zMax - wall.bounds()->zMin > 1;
        EXPECT_LT(std::abs(alongX ? k.to.x : k.to.y), 30.3);
    });
}

TEST(MillSurface, OnlyTheChosenFaces) {
    const Tool ball = mill(MillForm::Ball, 5);
    Operation o = over(ball);
    o.mill.faces = faces(model(), -12, -12); // the floor of the pocket
    ASSERT_EQ(o.mill.faces.size(), 1u);
    const Toolpath p = path(o, ball, block());
    eachCut(p, [&](Point3, const MillMove& m) { EXPECT_GT(m.to.x, -31.5); EXPECT_LT(m.to.x, 1.5); EXPECT_LT(std::abs(m.to.y), 16.5); EXPECT_GT(m.to.z, -12.002); });
    EXPECT_EQ(cutsInto(o, ball, p, model()), 0);
    // It is not milled under the dome, and all the way to the round edge.
    const Left l = leaves(o, ball, p, {-28, -26, -13, 13});
    EXPECT_LT(l.most, 0.05);
    // Another count of faces is another model.
    o.mill.faceCount += 1;
    EXPECT_FALSE(makeMillPath(o, ball, block(), fanucMill()));
}

// A thin rib across the floor is in the way of the line out of the cut, although there is room behind it.
TEST(MillSurface, TheLineOutOfTheCutIsFree) {
    const ModelMesh m = *cad::triangles(*cad::combine(*cad::box(40, 20, 10, {-20, -10, -10}), *cad::box(1, 20, 4, {5, -10, -1}), cad::Boolean::Add), {}, 0.01);
    const Tool ball = mill(MillForm::Ball, 2);
    Operation o = over(ball);
    o.entry = o.exit = {true, 0, 30, 10};
    o.mill.faceCount = m.faceCount;
    o.mill.faces = faces(m, -0.01, 0.01, [](const Relief& r) { return r.bounds()->zMax < 5.5; });
    ASSERT_EQ(o.mill.faces.size(), 1u);
    Reach r;
    r.front = 3; r.radius = 30; r.back = -10; r.block = Box3{-20, 20, -10, 10, -10, 3}; r.model = &m;
    const Toolpath p = path(o, ball, r);
    ASSERT_FALSE(p.stations.empty());
    EXPECT_EQ(cutsInto(o, ball, p, m), 0);
}
TEST(MillSurface, StopsWhereTheFacesEnd) {
    // A shallow round groove across a block. The tool does not go down over the ends of it.
    const TopoDS_Shape block40 = *cad::combine(*cad::box(40, 40, 20, {-20, -20, -20}), BRepPrimAPI_MakeCylinder(gp_Ax2({-30, 0, 16}, {1, 0, 0}), 18, 60).Shape(), cad::Boolean::Cut);
    const ModelMesh m = *cad::triangles(block40, {}, 0.005);
    std::vector<int> groove;
    for (int f = 0; f < m.faceCount; ++f) if (const Relief r(m, {}, {}, {f}); r.bounds() && r.bottom() > -2.1 && r.top() < 0.01 && r.top() - r.bottom() > 1) groove.push_back(f);
    ASSERT_EQ(groove.size(), 1u);
    const Tool ball = mill(MillForm::Ball, 10);
    Operation o = over(ball);
    o.mill.faces = groove;
    o.mill.faceCount = m.faceCount;
    o.mill.overlap = 0.5;
    o.entry.on = o.exit.on = false;
    Reach stock{0.2, 40, -20, Box3{-20, 20, -20, 20, -20, 0.2}};
    stock.model = &m;
    for (const SurfaceWork work : {SurfaceWork::Both, SurfaceWork::Pattern, SurfaceWork::Levels}) for (const RoughWay way : {RoughWay::Rows, RoughWay::Rings}) for (const double angle : {0.0, 90.0, 30.0}) {
        o.mill.surface = work;
        o.mill.way = way;
        o.mill.rowAngle = angle;
        const auto p = makeMillPath(o, ball, stock, fanucMill());
        ASSERT_TRUE(p) << p.error();
        EXPECT_GT(p->bottom, -2.05) << static_cast<int>(work) << " " << static_cast<int>(way) << " " << angle;
        EXPECT_LT(p->bottom, -1.95);
    }
}

TEST(MillSurface, FindsTheWayInToTheFaces) {
    const ModelMesh& m = model();
    const Machine lathe = integrexMachine();
    const auto facing = [&](Point3 way) { // the flat faces that look this way
        std::set<int> yes, no;
        for (std::size_t i = 0; i < m.triangles.size(); ++i) {
            const auto at = [&](std::size_t k) { return m.nodes[static_cast<std::size_t>(m.triangles[i][k])]; };
            const Point3 n = cross(at(1) - at(0), at(2) - at(0));
            (dot(n, way) > 0.9999 * length(n) ? yes : no).insert(m.faces[i]);
        }
        std::vector<int> out;
        std::ranges::set_difference(yes, no, std::back_inserter(out));
        return out;
    };
    const auto aim = [&](const std::vector<int>& f) { const Aim a = aimAt(m, f, lathe); return std::pair{a.plane, a.angle}; };
    EXPECT_EQ(aim({}), std::pair(MillPlane::Front, 0.0));
    EXPECT_EQ(aim(faces(m, -12, -12)), std::pair(MillPlane::Front, 0.0)); // the floor of the pocket
    EXPECT_EQ(aim(faces(m, -12, -8)), std::pair(MillPlane::Front, 0.0));  // with the round edge
    EXPECT_EQ(aim(facing({0, -1, 0})).first, MillPlane::Around);
    std::vector<int> outside, inside;
    for (const int f : facing({0, -1, 0})) (Relief(m, {}, {}, {f}).bounds()->xMax < -29 ? outside : inside).push_back(f);
    ASSERT_TRUE(!outside.empty() && !inside.empty());
    EXPECT_EQ(aim(outside), std::pair(MillPlane::Around, -90.0));
    EXPECT_EQ(aim(inside), std::pair(MillPlane::Front, 0.0)); // a wall of the pocket cannot be seen from the side
    EXPECT_EQ(aimAt(m, outside, fanucMill()).plane, MillPlane::Front);
}

TEST(MillSurface, StaysInTheShape) {
    const Tool ball = mill(MillForm::Ball, 6);
    const double w = 14;
    Operation o = over(ball);
    o.mill.shapes = {{{{-w, -w}, {w, -w}, {}, false}, {{w, -w}, {w, w}, {}, false}, {{w, w}, {-w, w}, {}, false}, {{-w, w}, {-w, -w}, {}, false}}};
    for (const RoughWay way : {RoughWay::Rows, RoughWay::Rings}) for (const auto& [border, limit] : {std::pair{BorderAt::Inside, w - 3}, std::pair{BorderAt::On, w}, std::pair{BorderAt::Past, w + 3}}) {
        o.mill.way = way;
        o.mill.border = border;
        const Toolpath p = path(o, ball, block());
        double most = 0;
        for (const MillMove& m : p.stations[0].moves) most = std::max({most, std::abs(m.to.x), std::abs(m.to.y)});
        EXPECT_LE(most, limit + 0.003);
        EXPECT_GT(most, limit - 0.8);
        EXPECT_EQ(cutsInto(o, ball, p, model()), 0);
    }
    o.mill.border = BorderAt::Inside;
    o.mill.shapes[0].pop_back();
    EXPECT_FALSE(makeMillPath(o, ball, block(), fanucMill()));
}

TEST(MillSurface, SlopesAndHeights) {
    const Tool ball = mill(MillForm::Ball, 6);
    const Relief r(model(), {}, Nose::of(ball));
    Operation o = over(ball);
    o.mill.surface = SurfaceWork::Pattern;
    o.mill.slopeFrom = 25;
    o.mill.slopeTo = 35;
    o.entry.on = o.exit.on = false;
    double slope = 0, all0 = 0; // most of it is the slope to the right
    eachCut(path(o, ball, block()), [&](Point3 at, const MillMove& m) { const double l = distance(at, m.to), tilt = degrees(std::acos(r.touch({m.to.x, m.to.y}).normal.z)); all0 += l; if (tilt > 24.9 && tilt < 35.1) slope += l; });
    EXPECT_GT(slope, 0.95 * all0);
    EXPECT_GT(slope, 28.0 * 60 / 0.8 * 0.95);
    o.mill.slopeFrom = 0;
    o.mill.slopeTo = 90;
    o.mill.height = MillTop::Own;
    o.mill.top = -3;
    o.depth = 4;
    double low = 0, high = -99;
    Operation flat = o;
    flat.mill.surface = SurfaceWork::Both;
    for (const Operation& k : {o, flat}) { const Toolpath p = path(k, ball, block()); eachCut(p, [&](Point3 at, const MillMove& m) { if (m.feed > 1000 && std::hypot(m.to.x - at.x, m.to.y - at.y) > 1e-6) { low = std::min(low, m.to.z); high = std::max(high, m.to.z); } }); EXPECT_EQ(cutsInto(k, ball, p, model()), 0); }
    EXPECT_NEAR(low, -7, 0.01);
    EXPECT_LT(high, -3 + 1.6); // the links go over what is between
}

TEST(MillSurface, OnlyWhatIsLeft) {
    // A large ball leaves the corners, and a small one takes them.
    const Tool large = mill(MillForm::Ball, 12), small = mill(MillForm::Ball, 6);
    Job j;
    j.machine = fanucMill();
    j.partLength = 20;
    j.blocks[0] = Box3{-40, 40, -30, 30, -20, 0};
    j.work.part = rectangle({-20, 0, 0, 40});
    j.work.stock = cylinderStock(20, 100, 0, 0, 0);
    j.tools = {large, small};
    j.tools[0].number = 1;
    j.tools[1].number = 2;
    j.models = {{7, Side::Main, std::make_shared<const ModelMesh>(model())}};
    Operation a = over(large, 1.2), b = over(small, 0.7), c = b;
    b.toolId = c.toolId = 1;
    b.id = 2; c.id = 3;
    a.mill.height = b.mill.height = c.mill.height = MillTop::Own; // not all the way down the outside
    a.depth = b.depth = c.depth = 12;
    a.mill.feed = 1100;
    b.mill.onlyLeft = c.mill.onlyLeft = true;
    b.mill.leftOver = c.mill.leftOver = 0.12;
    j.operations = {a, b, c};
    const auto r = calculate(j);
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    ASSERT_TRUE(r[1].error.empty()) << r[1].error;
    EXPECT_NE(all(r[0].path.warnings).find("Rough it first"), std::string::npos); // out of the solid
    Operation full = b;
    full.mill.onlyLeft = false;
    EXPECT_LT(cutLength(r[1].path), 0.35 * cutLength(path(full, small, block())));
    EXPECT_EQ(cutsInto(b, small, r[1].path, model()), 0);
    // The corner between the dome and the floor, and the round edge of the pocket
    int inside = 0, outside = 0;
    eachCut(r[1].path, [&](Point3, const MillMove& m) { if (m.to.z < -5) ++(std::abs(m.to.x + 15) < 18 && std::abs(m.to.y) < 18 ? inside : outside); });
    EXPECT_GT(inside, 100);
    // Then nothing is left for a third time.
    EXPECT_NE(r[2].error.find("no stock left"), std::string::npos) << r[2].error << (r[2].path.empty() ? 0 : cutLength(r[2].path));
}

TEST(MillSurface, FromTheSideAndTiltedAtManyPlaces) {
    // A bar with four round hollows along it, a quarter of a turn apart
    TopoDS_Shape bar = *cad::cylinder(40, 60, -60);
    for (int i = 0; i < 4; ++i) { const double a = kPi / 2 * i; bar = *cad::combine(bar, BRepPrimAPI_MakeSphere(gp_Pnt(24 * std::cos(a), 24 * std::sin(a), -25), 12).Shape(), cad::Boolean::Cut); }
    const ModelMesh m = *cad::triangles(bar, {}, 0.01);
    const Tool ball = mill(MillForm::Ball, 6);
    for (const double tilt : {90.0, 60.0}) {
        Operation o = over(ball);
        o.mill.plane = tilt == 90 ? MillPlane::Around : MillPlane::Tilted;
        o.mill.tilt = tilt;
        o.mill.count = 4;
        o.mill.faceCount = m.faceCount;
        const Frame f = millFrame(o.mill, 0);
        for (int k = 0; k < m.faceCount; ++k) if (const Relief r(m, {}, {}, {k}); r.bounds() && r.bounds()->zMin > 10 && std::abs(r.bounds()->xMin + r.bounds()->xMax) < 1 && r.bottom() > -40) o.mill.faces.push_back(k);
        ASSERT_EQ(o.mill.faces.size(), 1u);
        const Solid stock = Solid::revolved(rectangle({-60, 0, 0, 20}));
        Reach r;
        r.radius = 20; r.back = -60; r.solid = &stock; r.model = &m;
        const auto p = makeMillPath(o, ball, r, integrexMachine());
        ASSERT_TRUE(p) << p.error();
        ASSERT_EQ(p->stations.size(), 4u);
        EXPECT_NEAR(p->stations[1].angle, 90, 1e-9);
        EXPECT_EQ(cutsInto(o, ball, *p, m, f), 0);
        EXPECT_EQ(all(p->warnings).find("not the same"), std::string::npos) << all(p->warnings);
        const MillRun run = nc::mill(o, ball, *p, std::make_shared<const Solid>(stock));
        EXPECT_NEAR(run.stock->volume(), Solid::revolved(rectangle({-60, 0, 0, 20})).volume() - run.removed, 1);
        EXPECT_GT(run.removed, 4 * 800);
        // When the first of them is done already, the stock that stands at the others is still the one to look out for.
        Operation once = o;
        once.mill.count = 1;
        const auto one = makeMillPath(once, ball, r, integrexMachine());
        ASSERT_TRUE(one) << one.error();
        const auto left = nc::mill(once, ball, *one, std::make_shared<const Solid>(stock)).stock;
        Reach later = r;
        later.solid = left.get();
        for (const bool only : {false, true}) {
            o.mill.onlyLeft = only;
            const auto next = makeMillPath(o, ball, later, integrexMachine());
            ASSERT_TRUE(next) << next.error();
            const MillRun rest = nc::mill(o, ball, *next, left);
            EXPECT_EQ(all(rest.problems).find("Rapid move"), std::string::npos) << all(rest.problems);
            EXPECT_GT(rest.removed, 3 * 800);
        }
        o.mill.onlyLeft = false;
        // With other angles the hollows are not there.
        o.mill.even = false;
        o.mill.step = 70;
        const auto wrong = makeMillPath(o, ball, r, integrexMachine());
        ASSERT_TRUE(wrong);
        EXPECT_NE(all(wrong->warnings).find("not the same"), std::string::npos);
    }
}

TEST(MillSurface, IsWrittenForBothMachines) {
    const Tool ball = mill(MillForm::Ball, 6);
    for (const bool lathe : {false, true}) {
        Job j;
        j.machine = lathe ? integrexMachine() : fanucMill();
        j.partLength = 20;
        j.blocks[0] = Box3{-40, 40, -30, 30, -20, 0};
        j.work.part = rectangle({-20, 0, 0, 40});
        j.work.stock = cylinderStock(20, 100, 0, 0, 0);
        j.tools = {ball};
        j.models = {{7, Side::Main, std::make_shared<const ModelMesh>(model())}};
        Operation o = over(ball, 1.5);
        o.mill.faces = faces(model(), -12, -4);
        o.comment = "DOME";
        j.operations = {o};
        const char* file = lathe ? "mazak-integrex-i450hs.lua" : "fanuc-3-axis.lua";
        std::ifstream f(std::string(SOURCE_DIR) + "/posts/" + file, std::ios::binary);
        std::stringstream s;
        s << f.rdbuf();
        const auto r = runPost(s.str(), file, j, calculate(j));
        ASSERT_TRUE(r) << r.error();
        EXPECT_NE(r->text.find(lathe ? "MILL 3D" : "3D MILLING"), std::string::npos) << r->text.substr(0, 1500);
        EXPECT_NE(r->text.find("F1200"), std::string::npos);
        EXPECT_NE(r->text.find("G2"), std::string::npos);
    }
}

TEST(MillSurface, SaysWhatIsMissing) {
    const Tool ball = mill(MillForm::Ball, 6);
    const auto problem = [&](auto&& change, const Tool& t) { Operation o = over(t); Reach r = block(); change(o, r); const auto p = makeMillPath(o, t, r, fanucMill()); return p ? std::string() : p.error(); };
    EXPECT_NE(problem([](Operation& o, Reach&) { o.model = 0; }, ball).find("Select a model"), std::string::npos);
    EXPECT_NE(problem([](Operation&, Reach& r) { r.model = nullptr; }, ball).find("gone"), std::string::npos);
    EXPECT_NE(problem([](Operation&, Reach&) {}, mill(MillForm::Tap, 6)).find("ball nose"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.sideStep = 0; }, ball).find("stepover"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.depthOfCut = 0; }, ball).find("levels"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.slopeFrom = 50; o.mill.slopeTo = 40; }, ball).find("slopes"), std::string::npos);
    EXPECT_NE(problem([](Operation& o, Reach&) { o.mill.height = MillTop::Own; o.mill.top = 50; o.depth = 10; }, ball).find("cannot reach"), std::string::npos);
}

TEST(MillSurface, RidgesFollowTheStepover) {
    const Tool ball = mill(MillForm::Ball, 10), bull = mill(MillForm::Bull, 10, 2), flat = mill(MillForm::End, 10);
    EXPECT_NEAR(cuspHeight(ball, 1), 5 - std::sqrt(25 - 0.25), 1e-12);
    EXPECT_NEAR(cuspHeight(bull, 5), 0, 1e-12);
    EXPECT_NEAR(cuspHeight(bull, 8), 2 - std::sqrt(4 - 1), 1e-12);
    EXPECT_NEAR(cuspHeight(bull, 1, true), 2 - std::sqrt(4 - 0.25), 1e-12);
    EXPECT_EQ(cuspHeight(flat, 4), 0);
    for (const Tool& t : {ball, bull}) for (const bool wall : {false, true}) EXPECT_NEAR(cuspHeight(t, cuspStep(t, 0.02, wall), wall), 0.02, 1e-12);
}
