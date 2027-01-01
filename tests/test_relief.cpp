#include "cad/triangles.hpp"
#include "core/offset.hpp"
#include "core/relief.hpp"
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp_Explorer.hxx>
#include <algorithm>
#include <gtest/gtest.h>
#include <random>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
using Loose = std::vector<std::array<Point3, 3>>;
void quad(Loose& l, std::vector<int>& f, Point3 a, Point3 b, Point3 c, Point3 d, int face) { l.push_back({a, b, c}); l.push_back({a, c, d}); f.push_back(face); f.push_back(face); }
void box(Loose& l, std::vector<int>& f, Point3 lo, Point3 hi) { // the top is face 0 of it
    const int n = f.empty() ? 0 : *std::ranges::max_element(f) + 1;
    const auto p = [&](int i) { return Point3{i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z}; };
    quad(l, f, p(4), p(5), p(7), p(6), n);
    quad(l, f, p(1), p(0), p(2), p(3), n + 1);
    quad(l, f, p(0), p(1), p(5), p(4), n + 2);
    quad(l, f, p(1), p(3), p(7), p(5), n + 3);
    quad(l, f, p(3), p(2), p(6), p(7), n + 4);
    quad(l, f, p(2), p(0), p(4), p(6), n + 5);
}
ModelMesh boxes(const std::vector<std::pair<Point3, Point3>>& all) { Loose l; std::vector<int> f; for (const auto& [a, b] : all) box(l, f, a, b); return ModelMesh::joined(l, f); }
ModelMesh dome(double r, int n) { // half a ball with its middle in the origin
    Loose l;
    std::vector<int> f;
    const auto at = [&](int i, int j) { const double a = kPi / 2 * i / n, b = 2 * kPi * (j % (4 * n)) / (4 * n); return Point3{r * std::sin(a) * std::cos(b), r * std::sin(a) * std::sin(b), r * std::cos(a)}; };
    for (int i = 0; i < n; ++i) for (int j = 0; j < 4 * n; ++j) quad(l, f, at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), 0);
    return ModelMesh::joined(l, f);
}
Tool mill(MillForm form, double d, double corner = 0, double angle = 45) {
    Tool t;
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(form);
    if (corner > 0) t.mill.corner = corner;
    t.mill.angle = angle;
    return t;
}
double size(const Region& r) { return area(r); }
} // namespace

TEST(Relief, TheEndOfTheToolIsTheSameAsItsProfile) {
    for (const Tool& t : {mill(MillForm::End, 10), mill(MillForm::Ball, 8), mill(MillForm::Bull, 12, 2), mill(MillForm::HighFeed, 16, 1.5), mill(MillForm::Face, 40), mill(MillForm::Taper, 3, 0.5, 5), mill(MillForm::Taper, 3, 1.5, 3)}) {
        const Nose n = Nose::of(t);
        EXPECT_NEAR(2 * n.radius, t.largest(), 1e-9);
        for (const Point p : t.millProfile()) { if (p.x > n.flat + 1e-9 && p.x < n.radius - 1e-9) { EXPECT_NEAR(n.rise(p.x), p.z, 0.006) << t.name << " " << p.x; } }
        EXPECT_EQ(n.rise(n.flat * 0.9), 0);
    }
}

TEST(Relief, NothingIsDeeperThanTheModelLets) {
    // Slanted faces every way, against the highest of many points on them.
    std::mt19937 random(7);
    std::uniform_real_distribution<double> u(-1, 1);
    Loose l;
    std::vector<int> f;
    for (int i = 0; i < 40; ++i) { const Point3 c{20 * u(random), 20 * u(random), 6 * u(random)}; std::array<Point3, 3> t; for (Point3& p : t) p = c + Point3{8 * u(random), 8 * u(random), 6 * u(random)}; l.push_back(t); f.push_back(i); }
    const ModelMesh m = ModelMesh::joined(l, f);
    ASSERT_EQ(m.triangles.size(), 40u);
    const Frame lean = millFrame(MillPlane::Tilted, 30, 25);
    for (const Nose n : {Nose{5, 0, 90, 5}, Nose{0, 4, 90, 4}, Nose{3, 1.5, 90, 4.5}, Nose{2, 0, 45, 5}, Nose{1, 1, 60, 6}}) for (const Frame& frame : {Frame{}, lean}) {
        const Relief r(m, frame, n);
        for (int k = 0; k < 60; ++k) {
            const Point p{18 * u(random), 18 * u(random)};
            double most = kNothing;
            for (const auto& t : l) {
                const std::array<Point3, 3> q{frame.local(t[0]), frame.local(t[1]), frame.local(t[2])};
                const int steps = 150;
                for (int i = 0; i <= steps; ++i) for (int j = 0; j <= steps - i; ++j) {
                    const Point3 s = q[0] + (q[1] - q[0]) * (static_cast<double>(i) / steps) + (q[2] - q[0]) * (static_cast<double>(j) / steps);
                    if (const double d = std::hypot(s.x - p.z, s.y - p.x); d <= n.radius) most = std::max(most, s.z - n.rise(d));
                }
            }
            const double h = r.height(p);
            if (most < -1e8) { EXPECT_LT(h, 10); continue; }
            EXPECT_GE(h, most - 1e-9);
            EXPECT_LE(h, most + 0.35) << n.corner; // the points are up to a tenth apart, and close to the rim it is steep
        }
    }
}

TEST(Relief, ABallOnABallStandsAtTheSumOfTheirRadii) {
    const Relief r(dome(20, 60), {}, Nose{0, 5, 90, 5});
    for (const double d : {0.0, 3.0, 10.0, 17.0, 20.0}) for (const double a : {0.1, 1.0, 2.7}) {
        const Relief::Touch t = r.touch({d * std::cos(a), d * std::sin(a)});
        EXPECT_NEAR(t.height, std::sqrt(25 * 25 - d * d) - 5, 0.01) << d;
        EXPECT_NEAR(std::hypot(t.normal.x, t.normal.y), d / 25, 0.03);
        EXPECT_NEAR(length(t.at), 20, 0.01);
        EXPECT_FALSE(t.edge);
    }
    EXPECT_LT(r.height({26, 0}), -1e8);
}

TEST(Relief, AreasHaveSharpAndRoundCornersWhereTheyShould) {
    // Walls around a pocket of 40 x 30, and a post of 10 x 10 in it.
    const ModelMesh m = boxes({{{-30, -25, -10}, {-20, 25, 0}}, {{20, -25, -10}, {30, 25, 0}}, {{-20, -25, -10}, {20, -15, 0}}, {{-20, 15, -10}, {20, 25, 0}}, {{-5, -5, -10}, {5, 5, -2}}, {{-30, -25, -12}, {30, 25, -10}}});
    const Relief r(m, {}, Nose{3, 0, 90, 3});
    const Grid g = Grid::over({-24, 24, -19, 19}, 0.4);
    const auto h = r.heights(g);
    const Region low = r.free(g, h, -10), high = r.free(g, h, -2), none = r.free(g, h, -10.5);
    EXPECT_TRUE(none.empty());
    EXPECT_NEAR(size(high), 34 * 24, 0.1);
    EXPECT_NEAR(size(low), 34 * 24 - (16 * 16 - (4 - kPi) * 9), 0.2);
    ASSERT_EQ(low.size(), 2u);
    for (const Polyline& p : low) for (const Point q : p) EXPECT_LE(r.height(q), -10 + 2e-4);
    // Something left on the walls makes it narrower, but not less deep.
    const Relief thick(m, {}, Nose{3, 0, 90, 3}.wider(0.5));
    EXPECT_NEAR(size(thick.free(g, thick.heights(g), -2)), 33 * 23, 0.1);
    // The model itself, from a height and up
    const Relief bare(m, {}, {});
    const auto k = bare.heights(g);
    EXPECT_NEAR(size(bare.above(g, k, -5)), (2 * 24 + 5) * (2 * 19 + 5) - 40 * 30 + 100, 500);
    EXPECT_NEAR(size(intersect(bare.above(g, k, -5), rectangle({-22, 22, -17, 17}))), 44 * 34 - 40 * 30 + 100, 0.05);
    EXPECT_NEAR(r.flats(1)[0], 0, 1e-9);
    EXPECT_NEAR(r.flats(1)[1], -2, 1e-9);
    EXPECT_NEAR(size(r.shadow()), 60 * 50, 0.05);
}

TEST(Relief, AreasGoRoundOuterCornersOnAnArc) {
    // Around a block the way of the tool has arcs that bulge outwards, on a grid that is almost as coarse as they are.
    const ModelMesh m = boxes({{{-20, -15, -10}, {20, 15, 0}}});
    for (const double step : {0.3, 0.75, 1.5}) {
        const Relief r(m, {}, Nose{0, 3, 90, 3});
        const Grid g = Grid::over({-24, 24, -19, 19}, step);
        for (const Polyline& l : r.free(g, r.heights(g), -5)) for (std::size_t i = 0; i < l.size(); ++i) for (int k = 0; k < 8; ++k) {
            const Point q = lerp(l[i], l[(i + 1) % l.size()], k / 8.0);
            if (std::abs(q.z) > 23.5 || std::abs(q.x) > 18.5) continue; // the edge of the grid
            EXPECT_NEAR(std::hypot(std::max(0.0, std::abs(q.z) - 20), std::max(0.0, std::abs(q.x) - 15)), 3, 0.005) << step << ": " << q.z << " " << q.x;
        }
    }
}

TEST(Relief, AModelCanBeCutOffAtAHeight) {
    const ModelMesh m = boxes({{{-20, -15, -10}, {20, 15, 0}}});
    const Relief r(m, {}, Nose{0, 3, 90, 3});
    const Relief::Touch wall = r.touch({22.9, 4}, kNothing, -4), top = r.touch({22.9, 4}), corner = r.touch({22, 17}, kNothing, -4);
    EXPECT_NEAR(top.height, -3 + std::sqrt(9 - 2.9 * 2.9), 1e-9);
    EXPECT_TRUE(top.edge);
    EXPECT_NEAR(wall.height, top.height - 4, 1e-9);
    EXPECT_FALSE(wall.edge);
    EXPECT_NEAR(corner.height, -7 + std::sqrt(9 - 8), 1e-9);
    EXPECT_LT(r.touch({22.9, 4}, kNothing, -10.5).height, -1e8);
    EXPECT_TRUE(r.touch({21, 16}).edge); // the corner, and not the plane it belongs to
    EXPECT_FALSE(r.touch({3, 3}).edge);
}

TEST(Relief, TwoCornersThatTouchAreToldApart) {
    const Grid g = Grid::over({-10, 10, -10, 10}, 0.5);
    const auto in = [](Point p) { return (p.z > 0.3 && p.x > 0.3 && p.z < 8 && p.x < 8) || (p.z < -0.3 && p.x < -0.3 && p.z > -8 && p.x > -8); };
    std::vector<char> on(g.size());
    for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) on[g.index(i, j)] = in(g.at(i, j));
    const Region r = outlineOf(g, on, in);
    ASSERT_EQ(r.size(), 2u);
    EXPECT_NEAR(size(r), 2 * 7.7 * 7.7, 0.05);
    const std::vector<char> back = nodesIn(r, g);
    for (std::size_t i = 0; i < on.size(); ++i) if (back[i] != on[i]) ADD_FAILURE() << g.at(static_cast<int>(i) % g.nx, static_cast<int>(i) / g.nx).z << " " << g.at(static_cast<int>(i) % g.nx, static_cast<int>(i) / g.nx).x;
}

TEST(Relief, TheStockIsSeenFromTheTool) {
    Solid s = Solid::block({-30, 30, -20, 20, -20, 0});
    const Polyline cutter{{0, 0}, {0, 5}, {30, 5}};
    s.cut(cutter, {}, {{-40, 0, -6}, {40, 0, -6}}, 1);
    const Grid g = Grid::over({-34, 34, -24, 24}, 0.5);
    std::vector<double> top = stockTop(s, {}, g);
    std::vector<double> same = stockTop(Solid::block({-30, 30, -20, 20, -20, 0}), {}, g);
    cutTop(same, g, {5, 0, 90, 5}, {-40, 0, -6}, {40, 0, -6});
    for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) {
        const Point p = g.at(i, j);
        const bool out = std::abs(p.z) > 30 || std::abs(p.x) > 20, edge = std::abs(std::abs(p.x) - 5) < 0.05 || std::abs(std::abs(p.z) - 30) < 0.05 || std::abs(std::abs(p.x) - 20) < 0.05;
        if (edge) continue;
        for (const auto& t : {top, same}) { if (out) { EXPECT_LT(t[g.index(i, j)], -1e8); } else { EXPECT_NEAR(t[g.index(i, j)], std::abs(p.x) < 5 ? -6 : 0, 0.01) << p.z << " " << p.x; } }
    }
    const Region left = standing(g, top, -3, 0), safe = standing(g, top, -3, g.step / 2);
    EXPECT_NEAR(size(left), 60 * 30, 60);
    EXPECT_GT(size(safe), 60 * 30);
    EXPECT_NEAR(size(safe), 60 * 30, 120);
    EXPECT_TRUE(standing(g, top, 0.1, 0.25).empty());
    // From the side
    const Frame side = millFrame(MillPlane::Around, 0, 0);
    const Grid k = Grid::over({0, 20, -20, 20}, 0.5);
    const auto wide = stockTop(s, side, k);
    EXPECT_NEAR(wide[k.index(k.nx / 2, k.ny / 2)], 30, 0.01);
}

TEST(Relief, ABallLeavesTheShapeOfItsPath) {
    const Grid g = Grid::over({-20, 20, -10, 10}, 0.25);
    std::vector<double> top(g.size(), 0.0);
    const Nose ball{0, 4, 90, 4};
    cutTop(top, g, ball, {-10, 0, -3}, {10, 0, -1});
    for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) {
        const Point p = g.at(i, j);
        double low = 0;
        for (int k = 0; k <= 4000; ++k) { const double x = -10 + 20.0 * k / 4000, d = std::hypot(p.z - x, p.x); if (d <= 4) low = std::min(low, -3 + 2.0 * k / 4000 + ball.rise(d)); }
        EXPECT_NEAR(top[g.index(i, j)], low, 0.002);
    }
}

TEST(Relief, AModelBecomesTriangles) {
    // A block with a round pocket: its walls are smooth enough to become arcs again.
    const auto block = cad::box(60, 50, 20, {-30, -25, -20});
    const TopoDS_Shape bore = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -12}, {0, 0, 1}), 18, 20).Shape();
    const auto part = cad::combine(*block, bore, cad::Boolean::Cut);
    ASSERT_TRUE(part);
    const auto m = cad::triangles(*part, {}, 0.005);
    ASSERT_TRUE(m) << m.error();
    EXPECT_EQ(m->faceCount, 8);
    double volume = 0;
    for (const auto& t : m->triangles) volume += dot(m->nodes[static_cast<std::size_t>(t[0])], cross(m->nodes[static_cast<std::size_t>(t[1])], m->nodes[static_cast<std::size_t>(t[2])])) / 6;
    EXPECT_NEAR(volume, 60 * 50 * 20 - kPi * 18 * 18 * 12, 20); // every triangle looks out
    std::vector<TopoDS_Shape> floor;
    for (TopExp_Explorer e(*part, TopAbs_FACE); e.More(); e.Next()) if (const auto p = cad::planeFrom(e.Current()); p && std::abs(p->origin.Z() + 12) < 1e-6 && std::abs(p->normal().Z()) > 0.9) floor.push_back(e.Current());
    ASSERT_EQ(floor.size(), 1u);
    const std::vector<int> number = cad::faceNumbers(*part, floor);
    ASSERT_EQ(number.size(), 1u);
    EXPECT_TRUE(cad::facesOf(*part, number)[0].IsSame(floor[0]));
    const Relief only(*m, {}, {}, number);
    EXPECT_NEAR(size(only.shadow()), kPi * 18 * 18, 0.5);
    EXPECT_NEAR(only.top(), -12, 1e-9);

    const Relief r(*m, {}, Nose{4, 1, 90, 5});
    const Grid g = Grid::over({-30, 30, -25, 25}, 0.5);
    const Region a = r.free(g, r.heights(g), -12);
    ASSERT_EQ(a.size(), 1u);
    for (const Point p : a[0]) EXPECT_NEAR(length(p), 13, 0.006);
    Polyline ring = a[0];
    ring.push_back(ring.front());
    const Profile arcs = withArcs(ring, 0.01);
    EXPECT_LE(arcs.size(), 6u);
    for (const Segment& s : arcs) EXPECT_LT(std::abs(sweepAngle(s)), radians(131)); // near half a circle, R says too little about the centre
    // The same model on the second spindle, which looks at it from behind
    gp_Trsf turned;
    turned.SetRotation(gp_Ax1({}, {1, 0, 0}), kPi);
    const auto back = cad::triangles(*part, turned, 0.005);
    ASSERT_TRUE(back);
    EXPECT_NEAR(Relief(*back, {}, {}).top(), 20, 1e-9);
}
