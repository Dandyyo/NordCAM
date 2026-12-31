// What belongs together on a model, for picking with the mouse.
#include "cad/pick.hpp"
#include "cad/solids.hpp"
#include "core/sketch.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gtest/gtest.h>
#include <numbers>
using namespace nc;
using namespace nc::cad;

namespace {
const std::vector<gp_Dir> kUp{gp_Dir(0, 0, 1)};
TopoDS_Shape cut(const TopoDS_Shape& a, const TopoDS_Shape& b) { return BRepAlgoAPI_Cut(a, b).Shape(); }
TopoDS_Shape bar(double x, double y, double top, double r, double deep) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, top - deep}, gp_Dir(0, 0, 1)), r, deep).Shape(); }
Pieces all(const TopoDS_Shape& s, TopAbs_ShapeEnum t) { Pieces o; TopTools_IndexedMapOfShape m; for (TopExp_Explorer e(s, t); e.More(); e.Next()) if (!m.Contains(e.Current())) { m.Add(e.Current()); o.push_back(e.Current()); } return o; }
// The face and the edge that are closest to a point.
TopoDS_Shape faceAt(const TopoDS_Shape& s, gp_Pnt p) {
    TopoDS_Shape best;
    double least = 1e300;
    for (const TopoDS_Shape& f : all(s, TopAbs_FACE)) {
        const BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(p).Vertex(), f);
        if (d.IsDone() && d.Value() < least - 1e-9) { least = d.Value(); best = f; }
    }
    return best;
}
TopoDS_Shape edgeAt(const TopoDS_Shape& s, gp_Pnt p) {
    TopoDS_Shape best;
    double least = 1e300;
    for (const TopoDS_Shape& e : all(s, TopAbs_EDGE)) {
        const BRepAdaptor_Curve c(TopoDS::Edge(e));
        for (int i = 0; i <= 200; ++i) if (const double d = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * i / 200).Distance(p); d < least) { least = d; best = e; }
    }
    return best;
}
const Group* find(const std::vector<Group>& g, Together t) { const auto i = std::ranges::find(g, t, &Group::how); return i == g.end() ? nullptr : &*i; }
// 100 x 80 x 30 with the top at Z0: a pocket 40 x 30 x 10 with corners of 5, four holes of 8 and one that is wider at the top.
TopoDS_Shape block() {
    TopoDS_Shape s = BRepPrimAPI_MakeBox(gp_Pnt(-50, -40, -30), 100, 80, 30).Shape();
    const Plane top{"XY", {0, 0, -10}, {1, 0, 0}, {0, 1, 0}};
    s = cut(s, *extrude({rectangleShape({0, 0}, 40, 30, 5)}, 20, top));
    for (const double x : {-40.0, 40.0}) for (const double y : {-30.0, 30.0}) s = cut(s, bar(x, y, 1, 4, 16));
    s = cut(cut(s, bar(0, 28, 1, 3, 40)), bar(0, 28, 1, 5, 6));
    return s;
}
} // namespace

TEST(Pick, AWholeHoleAndTheOnesLikeIt) {
    const TopoDS_Shape s = block();
    const PartMap m(s);
    const TopoDS_Shape wall = faceAt(s, {44, 30, -7});
    const Pieces hole = m.hole(wall);
    ASSERT_EQ(hole.size(), 1u);
    const What w = m.what(hole);
    EXPECT_EQ(w.form, Form::Hole);
    EXPECT_NEAR(*w.diameter, 8, 1e-6);
    EXPECT_NEAR(*w.length, 15, 1e-6);
    EXPECT_FALSE(w.through);
    EXPECT_TRUE(w.way.IsEqual(gp_Dir(0, 0, 1), 1e-6));
    const auto g = m.around(hole, kUp);
    ASSERT_FALSE(g.empty());
    EXPECT_EQ(g.front().how, Together::LikeHoles);
    EXPECT_EQ(g.front().count, 4);
    // The one in two diameters is two holes, and the circle between them belongs to the smaller.
    const What wide = m.what(m.hole(faceAt(s, {5, 28, -2}))), thin = m.what(m.hole(edgeAt(s, {3, 28, -5})));
    EXPECT_NEAR(*wide.diameter, 10, 1e-6);
    EXPECT_NEAR(*thin.diameter, 6, 1e-6);
    EXPECT_TRUE(thin.through);
    // The corners of the pocket are not holes.
    EXPECT_TRUE(m.hole(faceAt(s, {20 - 5 + 5 * std::sqrt(0.5), 15 - 5 + 5 * std::sqrt(0.5), -5})).empty());
    // From the circle at the top, the same circle of all four.
    const auto c = m.around({edgeAt(s, {44, 30, 0})}, kUp);
    ASSERT_FALSE(c.empty());
    EXPECT_EQ(c.front().how, Together::LikeHoles);
    EXPECT_EQ(c.front().shapes.size(), 4u);
    for (const TopoDS_Shape& e : c.front().shapes) EXPECT_NEAR(extents(e).lo.Z(), 0, 1e-3);
}
TEST(Pick, HolesInHalvesAndWithAPoint) {
    // Two halves, as many programs write it, and the point the drill leaves.
    TopoDS_Shape s = BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, -40), 40, 40, 40).Shape();
    const gp_Ax2 at({0, 0, -20}, gp_Dir(0, 0, 1));
    s = cut(s, BRepPrimAPI_MakeCylinder(at, 6, 30, std::numbers::pi).Shape());
    gp_Trsf half;
    half.SetRotation(gp::OZ(), std::numbers::pi);
    s = cut(s, BRepPrimAPI_MakeCylinder(at.Transformed(half), 6, 30, std::numbers::pi).Shape());
    s = cut(s, BRepPrimAPI_MakeCone(gp_Ax2({0, 0, -23}, gp_Dir(0, 0, 1)), 0, 6, 3).Shape());
    const auto found = bores(s);
    ASSERT_EQ(found.size(), 1u);
    const PartMap m(s);
    const Pieces hole = m.hole(faceAt(s, {6, 0.5, -10}));
    EXPECT_EQ(hole.size(), found[0].faces.size() + 1);
    EXPECT_EQ(m.what(hole).form, Form::Hole);
    EXPECT_NEAR(*m.what(hole).length, 20, 1e-6);
}
TEST(Pick, TheEndOfASlotIsNotAHole) {
    const Plane top{"XY", {0, 0, -10}, {1, 0, 0}, {0, 1, 0}};
    const TopoDS_Shape s = cut(BRepPrimAPI_MakeBox(gp_Pnt(-50, -40, -30), 100, 80, 30).Shape(), *extrude({rectangleShape({0, 0}, 60, 12, 6)}, 20, top));
    EXPECT_TRUE(bores(s).empty());
    EXPECT_TRUE(roundHoles(s).empty());
    const PartMap m(s);
    const auto g = m.around({faceAt(s, {0, 6, -5})}, kUp);
    const Group* smooth = find(g, Together::Smooth);
    ASSERT_TRUE(smooth);
    EXPECT_EQ(smooth->shapes.size(), 6u); // all the way round the slot, where each end is two quarters
}
TEST(Pick, OutlinesAtOneHeight) {
    const TopoDS_Shape s = block();
    const PartMap m(s);
    for (const double z : {0.0, -10.0}) {
        const Pieces p = m.outline(edgeAt(s, {0, 15, z}), kUp);
        EXPECT_EQ(p.size(), 8u) << z; // four sides and four corners
        for (const TopoDS_Shape& e : p) { EXPECT_NEAR(extents(e).lo.Z(), z, 1e-3); EXPECT_NEAR(extents(e).hi.Z(), z, 1e-3); }
        EXPECT_EQ(m.what(p).form, Form::Outline);
        EXPECT_TRUE(m.what(p).closed);
        EXPECT_NEAR(*m.what(p).length, 2 * 30 + 2 * 20 + 2 * std::numbers::pi * 5, 1e-3);
    }
    EXPECT_EQ(m.outline(edgeAt(s, {50, 0, 0}), kUp).size(), 4u);
    // An edge that stands up is part of the side of the block.
    const Pieces side = m.outline(edgeAt(s, {50, 40, -15}), kUp);
    EXPECT_EQ(side.size(), 4u);
    EXPECT_TRUE(m.what(side).closed);
    EXPECT_EQ(m.outline(edgeAt(s, {44, 30, 0}), kUp).size(), 1u);
    EXPECT_TRUE(m.nearestEdge(faceAt(s, {0, 0, -10}), {0, 14, -10}).IsSame(edgeAt(s, {0, 15, -10})));
}
TEST(Pick, AnOutlineThatGoesOutOfTheSide) {
    // A pocket that is open to one side, with a chamfer round the top of the block.
    TopoDS_Shape s = BRepPrimAPI_MakeBox(gp_Pnt(-50, -40, -30), 100, 80, 30).Shape();
    s = cut(s, BRepPrimAPI_MakeBox(gp_Pnt(0, -10, -8), 80, 20, 20).Shape());
    const PartMap m(s);
    const Pieces floor = m.outline(edgeAt(s, {20, 10, -8}), kUp);
    EXPECT_EQ(floor.size(), 4u); // the open side is an edge of the floor
    EXPECT_TRUE(m.what(floor).closed);
    EXPECT_EQ(m.outline(edgeAt(s, {20, 10, 0}), kUp).size(), 8u); // the top face has the pocket in its outline
}
TEST(Pick, PocketAndFacesAtOneHeight) {
    const TopoDS_Shape s = block();
    const PartMap m(s);
    const auto floor = m.around({faceAt(s, {0, 0, -10})}, kUp);
    const Group* pocket = find(floor, Together::Pocket);
    ASSERT_TRUE(pocket);
    EXPECT_EQ(pocket->shapes.size(), 9u); // the floor, four walls and four corners
    const auto corner = m.around({faceAt(s, {20 - 5 + 5 * std::sqrt(0.5), 15 - 5 + 5 * std::sqrt(0.5), -5})}, kUp);
    ASSERT_TRUE(find(corner, Together::SameRadius));
    EXPECT_EQ(find(corner, Together::SameRadius)->shapes.size(), 4u);
    EXPECT_EQ(find(corner, Together::Smooth)->shapes.size(), 8u);
    // The bottoms of the four holes lie at the same height.
    const auto level = m.around({faceAt(s, {40, 30, -15})}, kUp);
    ASSERT_TRUE(find(level, Together::Level));
    EXPECT_EQ(find(level, Together::Level)->shapes.size(), 4u);
}
TEST(Pick, WhatItIs) {
    TopoDS_Shape s = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -60}, gp_Dir(0, 0, 1)), 40, 40).Shape(), BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -20}, gp_Dir(0, 0, 1)), 25, 20).Shape()).Shape();
    s = *fillet(s, {edgeAt(s, {25, 0, -20})}, 3);
    s = *chamfer(s, {edgeAt(s, {25, 0, 0})}, 2);
    const PartMap m(s);
    const What d = m.what({faceAt(s, {25, 1, -10})}), r = m.what({faceAt(s, {25 + 3 - 3 * std::sqrt(0.5), 0, -20 + 3 - 3 * std::sqrt(0.5)})}), c = m.what({faceAt(s, {24, 0, -1})}), f = m.what({faceAt(s, {35, 0, -20})});
    EXPECT_EQ(d.form, Form::Round);
    EXPECT_TRUE(d.turned && !d.inside);
    EXPECT_NEAR(*d.diameter, 50, 1e-6);
    EXPECT_NEAR(*d.length, 15, 1e-6);
    EXPECT_EQ(r.form, Form::Fillet);
    EXPECT_TRUE(r.inside);
    EXPECT_NEAR(*r.radius, 3, 1e-6);
    EXPECT_EQ(c.form, Form::Cone);
    EXPECT_FALSE(c.inside);
    EXPECT_NEAR(*c.angle, 45, 1e-6);
    EXPECT_EQ(f.form, Form::Flat);
    EXPECT_TRUE(f.way.IsEqual(gp_Dir(0, 0, 1), 1e-9));
    EXPECT_NEAR(f.at.Z(), -20, 1e-6);
    // The groove: the small diameter, the rounding and the shoulder run into each other.
    const auto g = m.around({faceAt(s, {25, 1, -10})}, kUp);
    ASSERT_TRUE(find(g, Together::Smooth));
    EXPECT_EQ(find(g, Together::Smooth)->shapes.size(), 3u);
}
TEST(Pick, AListOfTheModel) {
    const auto list = PartMap(block()).found();
    ASSERT_GE(list.size(), 6u);
    EXPECT_EQ(list[0].what.form, Form::Hole);
    EXPECT_NEAR(*list[0].what.diameter, 6, 1e-6);
    EXPECT_EQ(list[0].each.size(), 1u);
    EXPECT_NEAR(*list[1].what.diameter, 8, 1e-6);
    EXPECT_EQ(list[1].each.size(), 4u);
    EXPECT_NEAR(*list[2].what.diameter, 10, 1e-6);
    EXPECT_EQ(list[3].what.form, Form::Flat); // from the front
    EXPECT_NEAR(list[3].what.at.Z(), 0, 1e-6);
    std::size_t faces = 0;
    for (const auto& f : list) for (const Pieces& p : f.each) faces += p.size();
    EXPECT_EQ(faces, all(block(), TopAbs_FACE).size());
}
TEST(Pick, MirroredModelsLookTheRightWay) {
    gp_Trsf t;
    t.SetMirror(gp::YOZ());
    const TopoDS_Shape s = BRepBuilderAPI_Transform(block(), t, true).Shape();
    const PartMap m(s);
    const What top = m.what({faceAt(s, {30, 0, 0})}), hole = m.what(m.hole(faceAt(s, {44, 30, -7})));
    EXPECT_TRUE(top.way.IsEqual(gp_Dir(0, 0, 1), 1e-6));
    EXPECT_EQ(hole.form, Form::Hole);
    EXPECT_EQ(m.found()[1].each.size(), 4u);
    EXPECT_TRUE(planeFrom(faceAt(s, {30, 0, 0}))->normal().IsEqual(gp_Dir(0, 0, 1), 1e-6));
    EXPECT_EQ(m.around({faceAt(s, {0, 0, -10})}, kUp).front().shapes.size(), 9u);
}
TEST(Pick, WallsAreLeftOut) {
    const TopoDS_Shape s = block();
    const PartMap m(s);
    const gp_Dir up(0, 0, 1);
    const TopoDS_Shape floor = faceAt(s, {0, 0, -10});
    const Pieces pocket = find(m.around({floor}, kUp), Together::Pocket)->shapes;
    const Pieces left = withoutWalls(pocket, up);
    ASSERT_EQ(left.size(), 1u);
    EXPECT_TRUE(left[0].IsSame(floor));
    // The top and a side of the block are two faces to work on.
    EXPECT_EQ(withoutWalls({faceAt(s, {30, 0, 0}), faceAt(s, {50, 0, -15})}, up).size(), 2u);
    // Only the walls: the line at their foot.
    Pieces walls;
    for (const TopoDS_Shape& f : pocket) if (!f.IsSame(floor)) walls.push_back(f);
    EXPECT_EQ(withoutWalls(walls, up).size(), 8u); // none of them is a floor
    const gp_Ax1 spindle(gp_Pnt(0, 0, 0), up);
    const Pieces foot = footOfWalls(walls, spindle);
    EXPECT_EQ(foot.size(), 8u);
    for (const TopoDS_Shape& e : foot) EXPECT_NEAR(extents(e).hi.Z(), -10, 1e-3);
    EXPECT_TRUE(footOfWalls({faceAt(s, {50, 0, -15})}, spindle).empty());
    EXPECT_TRUE(footOfWalls(pocket, spindle).empty());
}
TEST(Pick, HolesAndBossesStandOnTheirFoot) {
    const gp_Ax1 spindle(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1));
    const TopoDS_Shape s = block();
    const PartMap m(s);
    const auto holes = m.found()[1]; // see the test above
    ASSERT_EQ(holes.what.form, Form::Hole);
    for (const Pieces& h : holes.each) { const Pieces foot = footOfWalls(h, spindle); ASSERT_FALSE(foot.empty()); for (const TopoDS_Shape& e : foot) EXPECT_NEAR(extents(e).hi.Z(), extents(e).lo.Z(), 1e-3); }
    // A boss beside the centre line has a foot, and a turned diameter is worked round.
    const TopoDS_Shape boss = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(30, 0, 0), gp_Dir(0, 0, 1)), 10, 20).Shape(), shaft = BRepPrimAPI_MakeCylinder(10, 20).Shape();
    const Pieces foot = footOfWalls({faceAt(boss, {40, 0, 10})}, spindle);
    ASSERT_EQ(foot.size(), 1u);
    EXPECT_NEAR(extents(foot[0]).hi.Z(), 0, 1e-3);
    EXPECT_TRUE(footOfWalls({faceAt(shaft, {10, 0, 10})}, spindle).empty());
    // The sides of a block are four faces.
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(gp_Pnt(-10, -10, 0), gp_Pnt(10, 10, 20)).Shape();
    EXPECT_TRUE(footOfWalls({faceAt(box, {10, 0, 10}), faceAt(box, {0, 10, 10})}, spindle).empty());
}
