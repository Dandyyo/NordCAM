#include "core/expert.hpp"
#include "core/offset.hpp"
#include "core/operation.hpp"
#include <algorithm>
#include <gtest/gtest.h>
using namespace nc;

namespace {
double areaOf(const Profile& p) { Polyline l = toPolyline(p, 1e-5); l.pop_back(); return std::abs(area({l})); }
Element el(Kind k, Point p, double v = 0) { Element e; e.kind = k; e.p = p; (k == Kind::Line ? e.angle : e.radius) = v; return e; }
constexpr double kPi = std::numbers::pi;
} // namespace

TEST(Sketch, ConnectTrimsAndDisconnects) {
    Sketch s;
    const int v = s.line({0, 0}, kPi / 2), h = s.line({0, 0}, 0.0), c = s.circle({0, 0}, 10);
    EXPECT_EQ(s.connect({v, h}).result, Connection::Done);
    EXPECT_FALSE(s.trimmed(v));
    // A line meets a circle twice: the user must choose.
    auto r = s.connect({h, c});
    ASSERT_EQ(r.result, Connection::Choose);
    ASSERT_EQ(r.choices.size(), 2u);
    EXPECT_EQ(s.connect({h, c}, {{10, 0}}).result, Connection::Done);
    EXPECT_TRUE(s.trimmed(h));
    EXPECT_NEAR(lengthOf(s.segments(h)), 10, 1e-9);
    EXPECT_EQ(s.connect({v, c}, {{0, 10}}).result, Connection::Done);
    const auto shape = s.connected(c);
    EXPECT_TRUE(shape.closed);
    EXPECT_EQ(shape.features.size(), 3u);
    EXPECT_NEAR(areaOf(shape.profile()), kPi * 100 / 4, 1e-2); // the short side of the circle
    s.reverse(c);
    EXPECT_NEAR(areaOf(s.connected(c).profile()), kPi * 100 * 3 / 4, 1e-2);
    s.reverse(c);
    // Both ends are used: nothing more can be attached.
    const int extra = s.line({5, -5}, kPi / 2);
    EXPECT_EQ(s.connect({h, extra}).result, Connection::Failed);
    // Deleting a line leaves terminators; breaking them makes plain points.
    s.erase({v});
    EXPECT_FALSE(s.connected(c).closed);
    int terminators = 0;
    for (const auto& e : s.items) terminators += e.kind == Kind::Point && e.state() == PointState::Terminator;
    EXPECT_EQ(terminators, 2);
    EXPECT_EQ(s.connect({s.pointsOn(h)[0]}).result, Connection::Disconnected);
    EXPECT_FALSE(s.trimmed(h));
}
TEST(Sketch, TerminateWithPointAndRejectWrongOnes) {
    Sketch s;
    const int l = s.line({0, 5}, 0.0), a = s.point({0, 5}), b = s.point({30, 5}), off = s.point({1, 6});
    EXPECT_EQ(s.connect({l, off}).result, Connection::Failed);
    EXPECT_EQ(s.connect({l, a, b}).result, Connection::Done);
    EXPECT_NEAR(lengthOf(s.segments(l)), 30, 1e-9);
    EXPECT_EQ(s.connect({s.point({3, 3})}).result, Connection::Failed);
}
TEST(Sketch, FilletAndChamferOnConnectors) {
    Sketch s;
    const auto ids = s.shape(rectangleShape({0, 0}, 40, 20, 0));
    ASSERT_EQ(ids.size(), 4u);
    std::vector<int> corners;
    for (const auto& e : s.items) if (e.state() == PointState::Connector) corners.push_back(e.id);
    ASSERT_EQ(corners.size(), 4u);
    ASSERT_TRUE(s.fillet(corners[0], 3));
    ASSERT_TRUE(s.chamfer(corners[1], 2, ChamferBy::Side));
    ASSERT_TRUE(s.chamfer(corners[2], std::numbers::sqrt2, ChamferBy::Depth));  // also a 2 mm side
    ASSERT_TRUE(s.chamfer(corners[3], 2 * std::numbers::sqrt2, ChamferBy::Length)); // and again
    EXPECT_FALSE(s.fillet(ids[0], 3));
    const auto shape = s.connected(ids[0]);
    EXPECT_TRUE(shape.closed);
    EXPECT_EQ(shape.features.size(), 8u);
    EXPECT_NEAR(areaOf(shape.profile()), 800 - (9 - kPi * 9 / 4) - 3 * 2, 1e-3);
}
TEST(Sketch, FilletBetweenLineAndArc) {
    Sketch s;
    const int c = s.circle({0, 0}, 10), l = s.line({0, 0}, 0.0), v = s.line({0, 0}, kPi / 2);
    s.connect({l, v}); s.connect({l, c}, {{10, 0}}); s.connect({v, c}, {{0, 10}});
    int corner = 0;
    for (const auto& e : s.items) if (e.kind == Kind::Point && distance(e.p, {10, 0}) < 1e-6) corner = e.id;
    const auto f = s.fillet(corner, 2);
    ASSERT_TRUE(f) << f.error();
    EXPECT_NEAR(length(s.find((*f)[0])->p), 8, 1e-9);     // touches the circle from inside
    EXPECT_NEAR(s.find((*f)[0])->p.x, 2, 1e-9);           // and the line from above
    EXPECT_TRUE(s.connected(c).closed);
}
TEST(Sketch, HalfCirclesKeepTheirSide) { // a slot, drawn from each of its four features
    const Profile slot{{{15, -5}, {15, 5}, Point{15, 0}, true}, {{15, 5}, {-15, 5}, {}, false}, {{-15, 5}, {-15, -5}, Point{-15, 0}, true}, {{-15, -5}, {15, -5}, {}, false}};
    const double want = 300 + 25 * kPi;
    const auto sizeOf = [](const Sketch& s, int id) { return std::abs(areaOf(s.connected(id).profile())); };
    for (std::size_t first = 0; first < 4; ++first) {
        Profile p = slot;
        std::ranges::rotate(p, p.begin() + static_cast<std::ptrdiff_t>(first));
        Sketch s;
        const auto ids = s.shape(p, true);
        ASSERT_EQ(ids.size(), 4u);
        EXPECT_NEAR(sizeOf(s, ids[0]), want, 1e-2) << first;
        const auto copied = s.copy(s.withPoints(ids));
        const int line = *std::ranges::find_if(copied, [&](int id) { return s.find(id)->kind == Kind::Line; });
        EXPECT_NEAR(sizeOf(s, line), want, 1e-2) << first;
        const int arc = *std::ranges::find_if(ids, [&](int id) { return s.find(id)->kind == Kind::Circle; });
        s.reverse(arc);
        EXPECT_NEAR(sizeOf(s, ids[0]), 300, 1e-2) << first; // it goes in now, and the other one still goes out
        s.reverse(arc);
        EXPECT_NEAR(sizeOf(s, ids[0]), want, 1e-2) << first;
    }
    Sketch s;
    const auto ids = s.shape(rectangleShape({0, 0}, 40, 10, 5), true); // as round as it can be
    ASSERT_EQ(ids.size(), 4u);
    EXPECT_NEAR(sizeOf(s, ids[0]), want, 1e-2);
    EXPECT_NEAR(std::abs(areaOf(rectangleShape({0, 0}, 40, 10, 4))), 400 - (4 - kPi) * 16, 1e-2);
    EXPECT_TRUE(rectangleShape({0, 0}, 40, 10, 5.1).empty());
}
TEST(Sketch, AFilletKeepsTheSideOfTheArc) { // also when less than half of the circle is left
    Sketch s;
    const double z = -1.74, x = std::sqrt(400 - z * z);
    const auto ids = s.shape({{{z, -x}, {z, x}, Point{0, 0}, true}, {{z, x}, {z, -x}, {}, false}}, true);
    const double before = std::abs(areaOf(s.connected(ids[0]).profile()));
    std::vector<int> corners;
    for (const auto& e : s.items) if (e.kind == Kind::Point) corners.push_back(e.id);
    ASSERT_EQ(corners.size(), 2u);
    for (const int c : corners) { const auto f = s.fillet(c, 3); ASSERT_TRUE(f) << f.error(); }
    EXPECT_LT(distanceTo(s.segments(ids[0]), {20, 0}), 1e-3);
    EXPECT_LT(lengthOf(s.segments(ids[0])), 20 * kPi);
    const double after = std::abs(areaOf(s.connected(ids[0]).profile()));
    EXPECT_LT(after, before);
    EXPECT_GT(after, before - 20);
}
TEST(Sketch, IsNotConnectedTwiceAtOnePlace) {
    Sketch s;
    const int v = s.line({0, 0}, kPi / 2), h = s.line({0, 0}, 0.0), c = s.circle({0, 0}, 10);
    EXPECT_EQ(s.connect({v, h}).result, Connection::Done);
    EXPECT_EQ(s.connect({v, h}, {{0, 0}}).result, Connection::Done);
    EXPECT_EQ(s.pointsOn(h).size(), 1u);
    EXPECT_FALSE(s.trimmed(h));
    const int across = s.line({0, 0}, 0.0);
    EXPECT_EQ(s.connect({across, c}, {{10, 0}}).result, Connection::Done);
    EXPECT_EQ(s.connect({across, c}, {{10, 0}, {-10, 0}}).result, Connection::Done);
    EXPECT_EQ(s.pointsOn(c).size(), 2u);
}
TEST(Construct, TangentLines) {
    EXPECT_EQ(tangentLines({0, 0}, 5, {30, 0}, 10).size(), 4u);
    EXPECT_EQ(tangentLines({0, 0}, 5, {30, 0}, 0).size(), 2u);
    EXPECT_EQ(tangentLines({0, 0}, 5, {5, 0}, 0).size(), 1u); // the point lies on the circle
    EXPECT_EQ(tangentLines({0, 0}, 5, {2, 0}, 0).size(), 0u);
    for (const auto& t : tangentLines({0, 0}, 5, {30, 4}, 10)) {
        const Element l = el(Kind::Line, t.p, t.angle);
        EXPECT_EQ(intersections(l, el(Kind::Circle, {0, 0}, 5)).size(), 1u);
        EXPECT_EQ(intersections(l, el(Kind::Circle, {30, 4}, 10)).size(), 1u);
    }
}
TEST(Construct, TangentCircles) {
    const Element h = el(Kind::Line, {0, 0}, 0), v = el(Kind::Line, {0, 0}, kPi / 2);
    EXPECT_EQ(tangentCircles(h, v, 3.0).size(), 4u);
    EXPECT_EQ(tangentCircles(h, el(Kind::Point, {5, 0}), 3.0).size(), 2u);
    EXPECT_EQ(tangentCircles(el(Kind::Circle, {0, 0}, 5), el(Kind::Circle, {30, 0}, 5), 2.0).size(), 0u);
    // Through three points, inside a triangle, and the eight circles of Apollonius.
    const auto p = tangentCircles(el(Kind::Point, {10, 0}), el(Kind::Point, {0, 10}), el(Kind::Point, {-10, 0}));
    ASSERT_EQ(p.size(), 1u);
    EXPECT_NEAR(p[0].radius, 10, 1e-6);
    EXPECT_EQ(tangentCircles(h, v, el(Kind::Line, {10, 0}, 3 * kPi / 4)).size(), 4u);
    EXPECT_EQ(tangentCircles(el(Kind::Circle, {0, 0}, 3), el(Kind::Circle, {30, 0}, 4), el(Kind::Circle, {12, 25}, 5)).size(), 8u);
}
TEST(Shapes, OffsetBothWays) {
    auto r = offsetShape(rectangleShape({0, 0}, 40, 20, 0), 3, true);
    ASSERT_TRUE(r);
    ASSERT_EQ(r->size(), 2u);
    EXPECT_NEAR(areaOf((*r)[0]), 34 * 14, 1e-6);
    EXPECT_NEAR(areaOf((*r)[1]), 46 * 26, 1e-6);
    r = offsetShape(rectangleShape({0, 0}, 40, 20, 0), 3, false);
    ASSERT_TRUE(r);
    EXPECT_NEAR(areaOf((*r)[1]), 46 * 26 - 4 * 9 + kPi * 9, 1e-3);
    r = offsetShape(rectangleShape({0, 0}, 40, 20, 0), 12, false); // only the outer one is possible
    ASSERT_TRUE(r);
    EXPECT_EQ(r->size(), 1u);
}
TEST(Shapes, AnArcThatTurnsRoundIsGone) {
    // A round bottom of R10 that is 8 wide, between two walls.
    const Profile p{{{-4, 20}, {-4, 0}, {}, false}, {{-4, 0}, {4, 0}, Point{0, std::sqrt(84.0)}, true}, {{4, 0}, {4, 20}, {}, false}};
    auto r = offsetShape(p, 5, false);
    ASSERT_TRUE(r) << r.error();
    ASSERT_EQ(r->size(), 1u);
    for (const Segment& s : (*r)[0]) EXPECT_LT(std::abs(sweepAngle(s)), kPi);
    r = offsetShape(p, 1, false);
    ASSERT_TRUE(r);
    EXPECT_EQ(r->size(), 2u);
}
TEST(Shapes, PolygonEllipseGearCam) {
    EXPECT_NEAR(areaOf(polygonShape({0, 0}, 6, 10, true, 0)), 2 * std::sqrt(3.0) * 100, 1e-4);
    EXPECT_NEAR(std::abs(area({ellipseShape({0, 0}, 20, 10)})), kPi * 200, 0.1);
    Gear g;
    const auto t = gearTooth(g, 0.001);
    ASSERT_TRUE(t) << t.error();
    double top = 0;
    for (const Point p : *t) top = std::max(top, length(p));
    EXPECT_NEAR(top, 27, 1e-6);
    // The tooth is half a pitch wide on the pitch circle.
    double width = 0;
    for (std::size_t i = 1; i < t->size(); ++i) if ((length((*t)[i - 1]) - 25) * (length((*t)[i]) - 25) < 0) width += std::abs(std::atan2((*t)[i].z, (*t)[i].x)) * 25;
    EXPECT_NEAR(width, kPi * 25 / 25, 0.02);
    // Neighbouring teeth meet.
    EXPECT_NEAR(std::atan2(t->back().z, t->back().x) * 2, 2 * kPi / 25, 1e-6);
    for (const auto m : {CamMotion::UniformVelocity, CamMotion::Harmonic, CamMotion::Cycloid, CamMotion::ModifiedSine}) {
        const Polyline c = camShape(m, 20, 30, 0, 180, false, 0.001);
        EXPECT_NEAR(length(c.front()), 20, 1e-9);
        EXPECT_NEAR(length(c.back()), 30, 1e-9);
        EXPECT_NEAR(length(c[c.size() / 2]), 25, 0.1);
        for (std::size_t i = 1; i < c.size(); ++i) EXPECT_GE(length(c[i]), length(c[i - 1]) - 1e-9);
    }
}
TEST(Shapes, CombineTrimSlice) {
    const Profile a = rectangleShape({0, 0}, 40, 20, 0), b = rectangleShape({20, 10}, 40, 20, 0);
    Sketch s;
    s.circle({20, 0}, 5);
    const Profile hole = s.segments(1);
    auto u = combineShapes({a, b}, Combine::Union);
    ASSERT_TRUE(u);
    EXPECT_NEAR(areaOf((*u)[0]), 1600 - 200, 1e-3);
    u = combineShapes({a, b}, Combine::Intersect);
    EXPECT_NEAR(areaOf((*u)[0]), 200, 1e-3);
    u = combineShapes({a, hole}, Combine::Subtract);
    ASSERT_TRUE(u);
    EXPECT_NEAR(areaOf((*u)[0]), 800 - kPi * 25 / 2, 0.02);
    EXPECT_EQ(std::ranges::count_if((*u)[0], [](const Segment& g) { return g.center.has_value(); }) > 0, true); // still a true arc
    EXPECT_FALSE(combineShapes({a}, Combine::Union));
    const Profile bar{{{-50, 0}, {50, 0}, {}, false}};
    auto t = trimShape(bar, a, true);
    ASSERT_EQ(t.size(), 1u);
    EXPECT_NEAR(lengthOf(t[0]), 40, 1e-9);
    t = trimShape(bar, a, false);
    EXPECT_EQ(t.size(), 2u);
    EXPECT_EQ(sliceShapes({bar, a}).size(), 5u); // three pieces of the bar, two of the rectangle
}
TEST(Curves, FitPassesThroughPoints) {
    const Polyline p{{0, 0}, {10, 8}, {20, 0}, {35, 5}};
    for (const auto b : {Blending::ChordLength, Blending::Uniform, Blending::Foley, Blending::Centripetal})
        for (const bool closed : {false, true}) {
            const Polyline c = curveFit(p, 0, closed, b);
            for (const Point q : p) EXPECT_LT(std::ranges::min(c, {}, [&](Point k) { return distance(k, q); }).z - q.z, 1e-9);
            EXPECT_EQ(distance(c.front(), c.back()) < 1e-9, closed);
        }
    const Polyline c = controlCurve(p);
    EXPECT_LT(distance(c.front(), p.front()), 1e-9);
    EXPECT_LT(distance(c.back(), p.back()), 1e-9);
    EXPECT_EQ(lineFit({{0, 0}, {5, 0.001}, {10, 0}, {10, 10}}, 0.01, false).size(), 3u);
}
TEST(Expert, ShaftWithFilletAndChamfer) {
    std::vector<ExpertRow> r(9);
    r[0].epH = 0; r[0].epV = 0;                              // start
    r[1].angle = 90; r[1].lpH = 0;                           // face
    r[2].type = RowType::Chamfer; r[2].length = 2;
    r[3].angle = 180; r[3].lpV = 20;                         // diameter 40
    r[4].type = RowType::Fillet; r[4].angle = 3;
    r[5].angle = 90; r[5].lpH = -30;                         // shoulder
    r[6].angle = 180; r[6].lpV = 35;
    r[7].angle = 270; r[7].lpH = -60;
    r[8].angle = 0; r[8].lpV = 0; r[8].epH = -50;            // half end point
    const auto e = solveExpert(r);
    for (const auto st : e.status) EXPECT_EQ(st, RowStatus::Done);
    ASSERT_EQ(e.base.size(), 6u);
    EXPECT_NEAR(distance(e.base.back().b, {-50, 0}), 0, 1e-9);
    Sketch s;
    const auto ids = drawExpert(e, s);
    ASSERT_TRUE(ids) << ids.error();
    EXPECT_EQ(s.connected((*ids)[0]).features.size(), 8u);
    // Round trip: loading the shape and solving again gives the same shape.
    const auto shape = s.connected((*ids)[0]);
    const auto again = solveExpert(toExpert(shape));
    EXPECT_NEAR(lengthOf(again.base), lengthOf(shape.profile()), 1e-6);
}
TEST(Expert, OnlyEndPoints) {
    std::vector<ExpertRow> r(4);
    r[0].epH = 0; r[0].epV = 0;
    r[1].epH = 0; r[1].epV = 20;
    r[2].type = RowType::Fillet; r[2].angle = 3;
    r[3].epH = -40; r[3].epV = 20;
    const auto e = solveExpert(r);
    ASSERT_EQ(e.base.size(), 2u);
    ASSERT_EQ(e.corners.size(), 1u);
    EXPECT_NEAR(distance(e.base[1].b, {-40, 20}), 0, 1e-9);
}
TEST(Shapes, CuttingLineOfAClosedOutline) {
    // Closed along the centre line: that line is not cut, whichever way the outline runs.
    Profile p{{{-30, 0}, {0, 0}, {}, false}, {{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-30, 0}, {}, false}};
    for (int i = 0; i < 2; ++i) {
        const Profile c = cuttingLine(p, Approach::Outside);
        ASSERT_EQ(c.size(), 3u);
        EXPECT_NEAR(distance(c.front().a, {0, 0}), 0, 1e-9);
        EXPECT_NEAR(distance(c.back().b, {-30, 0}), 0, 1e-9);
        std::ranges::reverse(p);
        for (Segment& s : p) s = s.reversed();
    }
}
TEST(Shapes, CuttingLineGoesTheWayOfTheTool) {
    const auto runs = [](const Profile& p, std::vector<Point> through) {
        if (p.size() + 1 != through.size()) return false;
        for (std::size_t i = 0; i < p.size(); ++i) if (distance(p[i].a, through[i]) > 1e-9 || distance(p[i].b, through[i + 1]) > 1e-9) return false;
        return true;
    };
    const auto lines = [](const std::vector<Point>& through) { Profile p; for (std::size_t i = 1; i < through.size(); ++i) p.push_back({through[i - 1], through[i], {}, false}); return p; };
    // A ring, drawn both ways and from every corner: it is open at the back.
    const std::vector<Point> ring{{0, 40}, {-60, 40}, {-60, 10}, {0, 10}};
    for (std::size_t from = 0; from < 4; ++from) for (const bool turn : {false, true}) {
        std::vector<Point> c;
        for (std::size_t i = 0; i < 5; ++i) c.push_back(ring[(from + (turn ? 5 - i : i)) % 4]);
        const Profile p = lines(c);
        EXPECT_TRUE(runs(cuttingLine(p, Approach::Outside), {{-60, 10}, {0, 10}, {0, 40}, {-60, 40}}));
        EXPECT_TRUE(runs(cuttingLine(p, Approach::Inside), {{-60, 40}, {0, 40}, {0, 10}, {-60, 10}}));
        EXPECT_TRUE(runs(cuttingLine(p, Approach::Face), {{-60, 40}, {0, 40}, {0, 10}, {-60, 10}}));
    }
    // One that ends in a point at the back still has two ends.
    const Profile point = cuttingLine(lines({{0, 40}, {-60, 25}, {0, 10}, {0, 40}}), Approach::Inside);
    EXPECT_FALSE(isClosed(point, 1e-3));
    EXPECT_NEAR(distance(point.front().a, point.back().b), 0.01, 1e-6);
    // A blind hole in a part that is closed along the centre line: in from the front, down to the bottom.
    const Profile cup = lines({{-20, 0}, {-20, 10}, {0, 10}, {0, 30}, {-60, 30}, {-60, 0}, {-20, 0}});
    for (const Profile& p : {cup, reversed(cup)}) {
        const Profile in = cuttingLine(p, Approach::Inside);
        EXPECT_NEAR(distance(in.back().b, {-20, 0}), 0, 1e-9);
        EXPECT_NEAR(distance(in[in.size() - 2].a, {0, 10}), 0, 1e-9);
        EXPECT_NEAR(distance(cuttingLine(p, Approach::Outside).front().a, {-20, 0}), 0, 1e-9);
    }
    // Open lines: a shaft, a shaft that ends further in, and a step that is only drawn from the outside in.
    for (const auto& c : std::vector<std::vector<Point>>{{{-60, 30}, {-2, 30}, {0, 28}, {0, 0}}, {{-60, 10}, {-60, 30}, {-2, 30}, {0, 28}, {0, 20}}, {{0, 30}, {-3, 30}, {-3, 10}}, {{-20, 30}, {0, 30}}})
        for (const Profile& p : {lines(c), reversed(lines(c))}) EXPECT_TRUE(runs(cuttingLine(p, Approach::Face), c));
    // Only the outside or only the hole, with steps and a groove: a wall further back is not the front face.
    for (const auto& c : std::vector<std::vector<Point>>{{{-60, 20}, {-23, 20}, {-23, 18}, {-20, 18}, {-20, 20}, {0, 20}}, {{-60, 20}, {-20, 20}, {-20, 25}, {-20, 30}, {0, 30}}, {{-60, 15}, {-12, 15}, {-12, 20}, {0, 20}}, {{-60, 30}, {-2, 30}, {0, 32}}})
        for (const Profile& p : {lines(c), reversed(lines(c))}) EXPECT_TRUE(runs(cuttingLine(p, Approach::Face), c));
    // The front face with a hole, and without the outside.
    for (const auto& c : std::vector<std::vector<Point>>{{{0, 35}, {0, 18}, {-60, 18}}, {{0, 35}, {0, 19}, {-1, 18}, {-60, 18}}, {{-60, 35}, {-1, 35}, {0, 34}, {0, 18}, {-60, 18}}})
        for (const Profile& p : {lines(c), reversed(lines(c))}) EXPECT_TRUE(runs(cuttingLine(p, Approach::Face), c));
    // A ring that is open at the back, with one end further back than the other.
    for (const auto& c : std::vector<std::vector<Point>>{{{-60, 10}, {0, 10}, {0, 40}, {-50, 40}}, {{-50, 10}, {0, 10}, {0, 40}, {-60, 40}}, {{-60, 10}, {0, 10}, {0, 40}, {-60, 40}}})
        for (const Profile& p : {lines(c), reversed(lines(c))}) {
            EXPECT_TRUE(runs(cuttingLine(p, Approach::Outside), c));
            EXPECT_TRUE(runs(cuttingLine(p, Approach::Inside), {c.rbegin(), c.rend()}));
        }
    // Only the chamfer or the centre hole of the other side: a slender shaft in front of a flange, a spool, and a wide room in a hole.
    for (const auto& c : std::vector<std::vector<Point>>{{{-1, 10}, {0, 11}, {0, 15}, {-60, 15}, {-60, 30}, {-80, 30}}, {{-5, 0}, {-3, 2}, {0, 4}, {0, 10}, {-100, 10}, {-100, 40}, {-110, 40}}, {{-1, 10}, {0, 11}, {0, 25}, {-5, 25}, {-5, 13}, {-55, 13}, {-55, 25}, {-60, 25}}})
        for (const Profile& p : {lines(c), reversed(lines(c))}) EXPECT_TRUE(runs(cuttingLine(p, Approach::Outside), c));
    const std::vector<Point> room{{-1, 30}, {0, 29}, {0, 15}, {-10, 15}, {-10, 28}, {-50, 28}, {-50, 15}, {-60, 15}};
    for (const Profile& p : {lines(room), reversed(lines(room))}) EXPECT_TRUE(runs(cuttingLine(p, Approach::Inside), room));
}
TEST(Shapes, RoundEndsAreCorners) {
    // A circle, and a ring with a round back: they are open at the point that is furthest back, and start at the one in front.
    const Point c{-20, 40};
    const Profile circle{{{-30, 40 + 10 * std::sqrt(3.0)}, {-30, 40 - 10 * std::sqrt(3.0)}, c, true}, {{-30, 40 - 10 * std::sqrt(3.0)}, {-30, 40 + 10 * std::sqrt(3.0)}, c, true}};
    for (const Profile& p : {circle, reversed(circle)}) for (const Approach way : {Approach::Outside, Approach::Inside, Approach::Face}) {
        const Profile l = cuttingLine(p, way);
        EXPECT_LT(distance(l.front().a, {-40, 40}), 0.02);
        EXPECT_LT(distance(l.back().b, {-40, 40}), 0.02);
        EXPECT_TRUE(std::ranges::any_of(l, [](const Segment& s) { return distance(s.a, {0, 40}) < 1e-6; }));
        EXPECT_NEAR(lengthOf(l), 40 * std::numbers::pi, 0.02);
    }
    // A fillet that only touches there is left as it is.
    const Profile ring{{{0, 40}, {-55, 40}, {}, false}, {{-55, 40}, {-60, 35}, Point{-55, 35}, true}, {{-60, 35}, {-60, 10}, {}, false}, {{-60, 10}, {0, 10}, {}, false}, {{0, 10}, {0, 40}, {}, false}};
    EXPECT_EQ(cuttingLine(ring, Approach::Outside).size(), 4u);
}
TEST(Expert, FloatingFeaturesAndLargeArc) {
    // A line, a floating arc of R5, and a line: the arc is tangent to both.
    std::vector<ExpertRow> r(4);
    r[0].epH = 0; r[0].epV = 0;
    r[1].angle = 0;
    r[2].type = RowType::Ccw; r[2].angle = 5;
    EXPECT_EQ(solveExpert({r[0], r[1], r[2]}).status[2], RowStatus::Floating);
    r[3].angle = 90; r[3].lpH = 20; r[3].epV = 30;
    auto e = solveExpert(r);
    ASSERT_EQ(e.base.size(), 3u);
    EXPECT_NEAR(distance(*e.base[1].center, {15, 5}), 0, 1e-6);
    // Two arcs with an open line between them: the common tangent.
    std::vector<ExpertRow> t(4);
    t[0].epH = 0; t[0].epV = 10;
    t[1].type = RowType::Cw; t[1].lpH = 0; t[1].lpV = 0;
    t[2] = {};
    t[3].type = RowType::Cw; t[3].angle = 10; t[3].lpH = 40; t[3].lpV = 0; t[3].epH = 50; t[3].epV = 0;
    e = solveExpert(t);
    ASSERT_EQ(e.base.size(), 3u);
    EXPECT_NEAR(e.base[1].a.x, 10, 1e-6);
    EXPECT_NEAR(e.base[1].b.z, 40, 1e-6);
    // R and -R give the short and the long way round.
    std::vector<ExpertRow> a(2);
    a[0].epH = 0; a[0].epV = 0;
    a[1].type = RowType::Ccw; a[1].angle = 10; a[1].epH = 10; a[1].epV = 10;
    EXPECT_NEAR(lengthOf(solveExpert(a).base), 10 * kPi / 2, 1e-3);
    a[1].angle = -10;
    EXPECT_NEAR(lengthOf(solveExpert(a).base), 10 * kPi * 3 / 2, 1e-3);
}
TEST(Expert, AsksWhenThereAreTwoAnswersAndClosesShapes) {
    std::vector<ExpertRow> r(3);
    r[0].epH = -20; r[0].epV = 0;
    r[1].angle = 0;
    r[2].type = RowType::Ccw; r[2].angle = 10; r[2].lpH = 0; r[2].lpV = 0; r[2].epH = 0; r[2].epV = 10;
    auto e = solveExpert(r);
    ASSERT_TRUE(e.askRow);
    EXPECT_EQ(e.choices.size(), 2u);
    r[1].pick = 1;
    e = solveExpert(r);
    EXPECT_FALSE(e.askRow);
    EXPECT_EQ(e.base.size(), 2u);
    std::vector<ExpertRow> q(5);
    q[0].angle = 0; q[0].lpV = 0; q[1].angle = 90; q[1].lpH = 40; q[2].angle = 180; q[2].lpV = 20; q[3].angle = 270; q[3].lpH = 0; q[4].type = RowType::Close;
    e = solveExpert(q);
    ASSERT_TRUE(e.closed);
    EXPECT_NEAR(areaOf(e.base), 800, 1e-9);
}
TEST(Expert, ALoadedShapeTakesANewNumber) {
    Sketch s;
    const Polyline c{{0, 0}, {0, 40}, {-30, 40}, {-30, 60}, {-60, 60}};
    Profile p;
    for (std::size_t i = 1; i < c.size(); ++i) p.push_back({c[i - 1], c[i], {}, false});
    auto rows = toExpert(s.connected(s.shape(p, false)[0]));
    ASSERT_EQ(rows.size(), 5u);
    rows[2].epV = 42; // the row that ends at -30/40
    rows[2].angle.reset();
    rows[2].length.reset();
    const auto e = solveExpert(rows);
    for (const auto st : e.status) EXPECT_EQ(st, RowStatus::Done);
    ASSERT_EQ(e.base.size(), 4u);
    EXPECT_NEAR(distance(e.base[1].b, {-30, 42}), 0, 1e-9);
    for (const std::size_t k : {3u, 4u}) EXPECT_NEAR(distance(e.base[k - 1].b, {*rows[k].epH, *rows[k].epV}), 0, 1e-9) << k; // what comes after is where it was
    // The long way round is a radius below zero.
    Sketch k;
    const auto arc = toExpert(k.connected(k.shape({{{10, 0}, {0, -10}, Point{0, 0}, true}}, false)[0]));
    ASSERT_EQ(arc.size(), 2u);
    EXPECT_NEAR(*arc[1].angle, -10, 1e-9);
}
TEST(Expert, TheEndsOfAnArcAreOnItsCircle) {
    std::vector<ExpertRow> r(2);
    r[0].epH = 0; r[0].epV = 10;
    r[1].type = RowType::Ccw; r[1].lpH = 0; r[1].lpV = 0; r[1].angle = 8; r[1].epH = 8; r[1].epV = 0;
    auto e = solveExpert(r);
    EXPECT_EQ(e.status[1], RowStatus::Incomplete);
    EXPECT_TRUE(e.base.empty());
    r[1].angle = 10; r[1].epH = 10;
    e = solveExpert(r);
    EXPECT_EQ(e.status[1], RowStatus::Done);
    EXPECT_EQ(e.base.size(), 1u);
    std::vector<ExpertRow> t(3);
    t[0].epH = 0; t[0].epV = 10;
    t[1].angle = 180; t[1].lpV = 10;
    t[2].type = RowType::Ccw; t[2].lpH = -20; t[2].lpV = 15; t[2].angle = 5; t[2].epH = -30; t[2].epV = 17;
    e = solveExpert(t);
    EXPECT_EQ(e.status[2], RowStatus::Incomplete);
    EXPECT_EQ(e.base.size(), 1u);
}
TEST(Expert, HalfAnEndPointAfterAnArc) {
    std::vector<ExpertRow> r(3);
    r[0].epH = 0; r[0].epV = 0;
    r[1].type = RowType::Ccw; r[1].lpH = 0; r[1].lpV = 10; r[1].angle = 10;
    r[2].angle = 180;
    EXPECT_EQ(solveExpert(r).status[2], RowStatus::Floating); // it has no end yet, so nothing is drawn
    r[2].epH = -50;
    const auto e = solveExpert(r);
    for (const auto st : e.status) EXPECT_EQ(st, RowStatus::Done);
    ASSERT_EQ(e.base.size(), 2u);
    EXPECT_NEAR(distance(e.base.back().b, {-50, 20}), 0, 1e-9);
}
TEST(Expert, TheCentreAndThePlaceAreTwoQuestions) {
    // An arc of R8 that touches another one, with half a centre, and a line across it.
    std::vector<ExpertRow> r(4);
    r[0].epH = 0; r[0].epV = 10;
    r[1].type = RowType::Cw; r[1].lpH = 0; r[1].lpV = 0;
    r[2].type = RowType::Ccw; r[2].angle = 8; r[2].lpH = 10;
    r[3].angle = 0; r[3].lpV = 0; r[3].epH = 60;
    auto e = solveExpert(r);
    ASSERT_TRUE(e.askRow);
    EXPECT_TRUE(e.askCentre);
    EXPECT_EQ(e.choices.size(), 2u);
    // The line has to cross the arc twice for the second question.
    r[2].pickCentre = e.choices[0].x > 0 ? 0 : 1;
    r[3].lpV = e.choices[static_cast<std::size_t>(*r[2].pickCentre)].x;
    e = solveExpert(r);
    ASSERT_TRUE(e.askRow);
    EXPECT_FALSE(e.askCentre);
    EXPECT_EQ(*e.askRow, 2u);
    std::vector<Point> ends, centres;
    for (const int k : {0, 1}) { r[2].pick = k; const auto a = solveExpert(r); ASSERT_GE(a.base.size(), 2u); ends.push_back(a.base[1].b); centres.push_back(*a.base[1].center); }
    EXPECT_GT(distance(ends[0], ends[1]), 1);
    EXPECT_NEAR(distance(centres[0], centres[1]), 0, 1e-9);
}
