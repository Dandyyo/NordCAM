#include "cad/solids.hpp"
#include "core/post.hpp"
#include "core/sketch.hpp"
#include "core/turning.hpp"
#include <TopExp_Explorer.hxx>
#include <gtest/gtest.h>
using namespace nc;
using namespace nc::cad;

namespace {
constexpr double kPi = std::numbers::pi;
const Plane kFace{"XY", {0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
Plane lifted(double z) { Plane p = kFace; p.origin = {0, 0, z}; return p; }
std::vector<TopoDS_Shape> faces(const TopoDS_Shape& s) { std::vector<TopoDS_Shape> o; for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) o.push_back(e.Current()); return o; }
Profile circleAt(Point c, double r) { Sketch s; s.circle(c, r); return s.segments(1); }
} // namespace

TEST(Solids, LoftSweepSphere) {
    const auto l = loft({{rectangleShape({0, 0}, 20, 20, 0), kFace}, {rectangleShape({0, 0}, 10, 10, 0), lifted(30)}}, true);
    ASSERT_TRUE(l) << l.error();
    EXPECT_NEAR(volume(*l), 30.0 / 3 * (400 + 100 + 200), 1e-3);
    const auto s = sweep({circleAt({0, 0}, 5), kFace}, {{{{0, 0}, {40, 0}, {}, false}}, Plane{}}, true);
    ASSERT_TRUE(s) << s.error();
    EXPECT_NEAR(volume(*s), kPi * 25 * 40, 1);
    EXPECT_NEAR(volume(*sphere({1, 2, 3}, 10)), 4.0 / 3 * kPi * 1000, 1e-3);
}
TEST(Solids, SheetsBecomeASolid) {
    const auto side = extrudeSheet({rectangleShape({0, 0}, 20, 10, 0), kFace}, 30);
    const auto a = flatSheet({rectangleShape({0, 0}, 20, 10, 0)}, kFace), b = flatSheet({rectangleShape({0, 0}, 20, 10, 0)}, lifted(30));
    ASSERT_TRUE(side && a && b);
    EXPECT_FALSE(solidify(*side));
    const auto s = stitch({*side, *a, *b});
    ASSERT_TRUE(s) << s.error();
    const auto solid = solidify(*s);
    ASSERT_TRUE(solid) << solid.error();
    EXPECT_NEAR(volume(*solid), 6000, 1e-3);
    EXPECT_EQ(unstitch(*solid)->size(), 6u);
    const auto bigger = extendSheet(*a, 5);
    ASSERT_TRUE(bigger) << bigger.error();
    EXPECT_NEAR(extents(*bigger).hi.X(), 15, 1e-3);
    EXPECT_TRUE(revolveSheet({{{{0, 10}, {20, 10}, {}, false}}, Plane{}}, 360));
    EXPECT_TRUE(coons({{rectangleShape({0, 0}, 20, 10, 0), kFace}}));
}
TEST(Solids, ShellOffsetSliceSeparateDraft) {
    const auto b = box(20, 20, 20, {0, 0, 0});
    std::vector<TopoDS_Shape> top;
    for (const auto& f : faces(*b)) if (extents(f).lo.Z() > 19.9) top.push_back(f);
    ASSERT_EQ(top.size(), 1u);
    const auto s = shell(*b, top, 2);
    ASSERT_TRUE(s) << s.error();
    EXPECT_NEAR(volume(*s), 8000 - 16 * 16 * 18, 1e-2);
    const auto o = offset(*b, -2);
    ASSERT_TRUE(o) << o.error();
    EXPECT_NEAR(volume(*o), 16 * 16 * 16, 1e-2);
    const auto cut = slice(*b, lifted(5));
    ASSERT_TRUE(cut) << cut.error();
    ASSERT_EQ(cut->size(), 2u);
    EXPECT_NEAR(volume((*cut)[0]) + volume((*cut)[1]), 8000, 1e-3);
    EXPECT_FALSE(slice(*b, lifted(50)));
    const auto two = combine(*b, *box(5, 5, 5, {40, 0, 0}), Boolean::Add);
    EXPECT_EQ(separate(*two)->size(), 2u);
    EXPECT_FALSE(separate(*b));
    std::vector<TopoDS_Shape> side;
    for (const auto& f : faces(*b)) if (extents(f).lo.X() > 19.9) side.push_back(f);
    const auto d = draft(*b, side, 5, kFace);
    ASSERT_TRUE(d) << d.error();
    EXPECT_NEAR(std::abs(volume(*d) - 8000), 20 * 20 * std::tan(radians(5)) * 20 / 2, 1e-2);
    EXPECT_TRUE(heal(*b));
}
TEST(Solids, HolesAndSilhouette) {
    auto s = cylinder(60, 20, -20);
    for (const double x : {-18.0, 18.0}) s = combine(*s, *move(*cylinder(8, 40, -30), {x, 0, 0}), Boolean::Cut);
    const auto h = holes(*s, kFace, 0.01);
    ASSERT_TRUE(h) << h.error();
    ASSERT_EQ(h->size(), 2u);
    EXPECT_NEAR((*h)[0].radius, 4, 1e-9);
    EXPECT_FALSE(holes(*s, Plane{}, 0.01));
    const auto o = silhouette(*box(20, 10, 30, {0, 0, -30}), Plane{}, 0.01);
    ASSERT_TRUE(o) << o.error();
    const auto loops = chain(o->segments, 1e-3);
    ASSERT_EQ(loops.size(), 1u);
    EXPECT_NEAR(std::abs(area({toPolyline(loops[0], 0.01)})), 600, 0.1);
}
TEST(CutShape, OpenOutlinesWorkFromBareGeometry) {
    const Region stock = cylinderStock(80, 100, 0, 2, 10);
    // Outside: a step with a shoulder. Nothing behind the shoulder may be cut.
    const Profile shaft{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-30, 35}, {}, false}};
    const auto c = cutShape(shaft, false, stock);
    ASSERT_TRUE(c) << c.error();
    EXPECT_TRUE(strictlyInside(c->region, {-50, 30}));
    EXPECT_FALSE(strictlyInside(c->region, {-20, 30}));
    // The same outline drawn the other way gives the same material.
    Profile turned = shaft;
    std::ranges::reverse(turned);
    for (auto& s : turned) s = s.reversed();
    EXPECT_NEAR(area(cutShape(turned, false, stock)->region), area(c->region), 1e-6);
    // Inside: material lies outside the bore.
    const Profile bore{{{0, 25}, {-20, 25}, {}, false}, {{-20, 25}, {-20, 15}, {}, false}, {{-20, 15}, {-40, 15}, {}, false}};
    const auto i = cutShape(bore, true, stock);
    ASSERT_TRUE(i) << i.error();
    EXPECT_FALSE(strictlyInside(i->region, {-10, 20}));
    EXPECT_TRUE(strictlyInside(i->region, {-30, 20}));
    // Toolpaths from the shape alone.
    Job j;
    j.partLength = 80;
    j.work.stock = stock;
    Tool out, in;
    in.kind = ToolKind::Inside;
    Tool drill;
    drill.kind = ToolKind::Drill;
    drill.diameter = 25;
    j.tools = {out, in, drill};
    Operation od, d, id;
    od.shape = c->region; od.limits.zEnd = -30;
    d.process = Process::Drill; d.toolId = 2; d.depth = 50; d.css = false;
    id.approach = Approach::Inside; id.toolId = 1; id.shape = i->region; id.limits.zEnd = -40; id.clearance = 1;
    od.textBefore = "M10"; od.stop = 2; id.textAfter = "M11";
    j.operations = {od, d, id};
    j.comment = "Setup 1\nsoft jaws";
    const auto r = calculate(j);
    for (const auto& o : r) { EXPECT_EQ(o.error, ""); for (const auto& p : o.problems) ADD_FAILURE() << p; }
    EXPECT_FALSE(strictlyInside(r[2].stockAfter, {-10, 24}));
    EXPECT_TRUE(strictlyInside(r[2].stockAfter, {-30, 16}));
}
TEST(CutShape, MarkersLimitTheShape) {
    const Profile p{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-40, 30}, Point{-30, 30}, false}, {{-40, 30}, {-60, 30}, {}, false}};
    EXPECT_NEAR(distance(nearest(p, {-10, 28}).p, {-10, 20}), 0, 1e-9);
    const auto b = between(p, {-50, 31}, {-10, 21});
    ASSERT_EQ(b.size(), 3u);
    EXPECT_NEAR(b.front().a.z, -10, 1e-9);
    EXPECT_NEAR(b.back().b.z, -50, 1e-9);
}
TEST(Sketch, CopyMoveMirrorKeepJoints) {
    Sketch s;
    const auto ids = s.shape(rectangleShape({10, 10}, 10, 6, 1));
    const auto c = s.copy(s.withPoints(ids));
    s.apply(c, [](Point p) { return Point{-p.z, p.x}; });
    int f = 0;
    for (const int i : c) if (s.find(i)->feature()) f = i;
    const auto shape = s.connected(f);
    EXPECT_TRUE(shape.closed);
    EXPECT_EQ(shape.features.size(), 8u);
    Polyline l = toPolyline(shape.profile(), 1e-4);
    l.pop_back();
    EXPECT_NEAR(std::abs(area({l})), 60 - 4 + kPi, 1e-2);
    EXPECT_LT(l[0].z, 0);
    s.apply({ids[0]}, [](Point p) { return p + Point{0, 5}; }); // one side alone comes loose
    EXPECT_FALSE(s.trimmed(ids[0]));
}
