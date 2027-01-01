#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/lsan_interface.h>
#endif
#include "cad/holes.hpp"
#include "cad/shapes.hpp"
#include "core/sketch.hpp"
#include "core/turning.hpp"
#include "core/simulate.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gtest/gtest.h>
#include <iostream>

using namespace nc;
namespace fs = std::filesystem;

namespace {
std::vector<Profile> outline() {
    return {{{{0, 0}, {0, 18}, {}, false}, {{0, 18}, {-20, 18}, {}, false}, {{-20, 18}, {-24, 22}, Point{-20, 22}, false},
             {{-24, 22}, {-24, 30}, {}, false}, {{-24, 30}, {-50, 30}, {}, false}, {{-50, 30}, {-50, 0}, {}, false}, {{-50, 0}, {0, 0}, {}, false}}};
}
fs::path temp(const char* n) { return fs::temp_directory_path() / n; }
} // namespace

// Open CASCADE 7.9 leaks once inside its STL reader (Poly_MergeNodesTool); look away only there.
static cad::Result<TopoDS_Shape> importAny(const std::filesystem::path& f) {
#ifdef __SANITIZE_ADDRESS__
    if (f.extension() == ".stl") { const __lsan::ScopedDisabler known; return cad::importFile(f); }
#endif
    return cad::importFile(f);
}

TEST(Cad, RevolveAndExtractProfile) {
    const auto s = cad::revolve(outline());
    ASSERT_TRUE(s) << s.error();
    const auto p = cad::turningProfile(*s);
    ASSERT_TRUE(p) << p.error();
    EXPECT_NEAR(p->maxDiameter, 60, 1e-6);
    EXPECT_NEAR(p->length, 50, 1e-3);
    ASSERT_EQ(p->loops.size(), 1u);
    int arcs = 0;
    for (const Segment& g : p->loops[0]) if (g.center) { ++arcs; EXPECT_NEAR(g.radius(), 4, 1e-6); }
    EXPECT_EQ(arcs, 1);
    EXPECT_NEAR(revolvedVolume(makeWorkpiece(p->loops, {}).part), cad::volume(*s), cad::volume(*s) * 1e-4);
}
TEST(Cad, StepAndStlRoundTrip) {
    const auto s = cad::revolve(outline());
    ASSERT_TRUE(s);
    for (const char* name : {"nordcam_æøå.step", "nordcam.stl", "nordcam.brep"}) {
        const fs::path f = temp(name);
        const auto w = cad::exportFile(*s, f);
        ASSERT_TRUE(w) << w.error();
        const auto r = importAny(f);
        ASSERT_TRUE(r) << name << ": " << r.error();
        EXPECT_NEAR(cad::volume(*r), cad::volume(*s), cad::volume(*s) * 0.01) << name;
        fs::remove(f);
    }
}
TEST(Cad, BooleanFilletAndText) {
    const auto a = cad::cylinder(60, 50, -50);
    const auto b = cad::cylinder(20, 60, -55);
    ASSERT_TRUE(a && b);
    const auto c = cad::combine(*a, *b, cad::Boolean::Cut);
    ASSERT_TRUE(c) << c.error();
    EXPECT_NEAR(cad::volume(*c), std::numbers::pi * 50 * (900 - 100), 1);
    std::vector<TopoDS_Shape> edges;
    for (TopExp_Explorer e(*a, TopAbs_EDGE); e.More(); e.Next()) { edges.push_back(e.Current()); break; }
    EXPECT_TRUE(cad::fillet(*a, edges, 2));
    EXPECT_FALSE(cad::fillet(*a, edges, 500));
    const auto t = cad::fromText(cad::toText(*c));
    ASSERT_TRUE(t);
    EXPECT_NEAR(cad::volume(*t), cad::volume(*c), 1e-3);
}
TEST(Cad, BadInputIsAnErrorNotACrash) {
    EXPECT_FALSE(cad::importFile("/does/not/exist.step"));
    EXPECT_FALSE(cad::importFile("file.xyz"));
    EXPECT_FALSE(cad::fromText("rubbish"));
    EXPECT_FALSE(cad::revolve({}));
}
TEST(Cad, AlignToSpindle) {
    const auto s = cad::revolve(outline());
    ASSERT_TRUE(s);
    auto r = cad::rotate(*s, 'Y', 90);
    ASSERT_TRUE(r);
    r = cad::move(*r, {100, 20, 3});
    ASSERT_TRUE(r);
    const auto a = cad::alignToSpindle(*r);
    ASSERT_TRUE(a) << a.error();
    const auto e = cad::extents(*a);
    EXPECT_NEAR(e.hi.Z(), 0, 1e-3);
    EXPECT_NEAR(e.hi.X(), 30, 1e-3);
    EXPECT_NEAR(e.lo.X(), -30, 1e-3);
}
namespace {
double totalLength(const std::vector<Segment>& v) {
    double sum = 0;
    for (const Segment& s : v) { const Polyline p = toPolyline({s}, 1e-4); for (std::size_t i = 1; i < p.size(); ++i) sum += distance(p[i - 1], p[i]); }
    return sum;
}
} // namespace
TEST(Cad, FindsTheRoundHoles) {
    // A shaft with a blind and a through hole in the front, one from the side and a bore in the middle.
    const auto drill = [](gp_Pnt at, gp_Dir way, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2(at, way), d / 2, l).Shape(); };
    TopoDS_Shape s = BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, gp_Dir(0, 0, 1)), 30, 50).Shape();
    for (const TopoDS_Shape& c : {drill({20, 0, 1}, {0, 0, -1}, 8, 16), drill({0, 20, 1}, {0, 0, -1}, 6, 60), drill({40, 0, -25}, {-1, 0, 0}, 5, 20), drill({0, 0, 1}, {0, 0, -1}, 16, 11)})
        s = BRepAlgoAPI_Cut(s, c).Shape();
    const auto holes = cad::roundHoles(s, {});
    ASSERT_EQ(holes.size(), 4u);
    const auto find = [&](double d) { const auto i = std::ranges::find_if(holes, [&](const cad::RoundHole& h) { return std::abs(h.diameter - d) < 1e-6; }); EXPECT_NE(i, holes.end()); return *i; };
    const auto blind = find(8);
    EXPECT_NEAR(blind.depth, 15, 1e-6);
    EXPECT_FALSE(blind.through);
    EXPECT_NEAR(blind.mouth.Distance({20, 0, 0}), 0, 1e-6);
    EXPECT_NEAR(blind.out.Z(), 1, 1e-9);
    const auto open = find(6);
    EXPECT_TRUE(open.through);
    EXPECT_NEAR(open.depth, 50, 1e-6);
    const auto side = find(5);
    EXPECT_NEAR(side.out.X(), 1, 1e-9);
    EXPECT_NEAR(side.mouth.X(), 30, 0.2);
    EXPECT_NEAR(side.mouth.Z(), -25, 1e-6);
    // The outside of a shaft is round, and it is no hole.
    EXPECT_TRUE(cad::roundHoles(BRepPrimAPI_MakeCylinder(10, 20).Shape(), {}).empty());
}
TEST(Cad, AHoleKnowsTheChamferOverIt) {
    TopoDS_Shape s = BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, -40), 140, 40, 40).Shape();
    const auto drill = [](double x, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, 0, 1}, gp_Dir(0, 0, -1)), d / 2, l + 1).Shape(); };
    for (const TopoDS_Shape& c : {drill(0, 6.8, 20), BRepPrimAPI_MakeCone(gp_Ax2({0, 0, 0}, gp_Dir(0, 0, -1)), 4.2, 3.4, 0.8).Shape(), drill(40, 9, 60), drill(80, 12, 15)}) s = BRepAlgoAPI_Cut(s, c).Shape();
    // A rounding of 1 on the edge of the last one.
    BRepFilletAPI_MakeFillet fillet(s);
    for (TopExp_Explorer e(s, TopAbs_EDGE); e.More(); e.Next()) {
        const BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
        if (c.GetType() == GeomAbs_Circle && std::abs(c.Circle().Radius() - 6) < 1e-6 && std::abs(c.Circle().Location().Z()) < 1e-6) { fillet.Add(1, TopoDS::Edge(e.Current())); break; }
    }
    s = fillet.Shape();
    for (const cad::RoundHole& h : cad::roundHoles(s)) {
        if (std::abs(h.diameter - 6.8) < 1e-6) { EXPECT_NEAR(h.mouth.Z(), -0.8, 1e-6); EXPECT_NEAR(h.rim, 0.8, 1e-6); EXPECT_NEAR(h.rimDiameter, 8.4, 1e-6); EXPECT_FALSE(h.rounded); }
        else if (std::abs(h.diameter - 9) < 1e-6) { EXPECT_EQ(h.rim, 0); EXPECT_EQ(h.rimDiameter, 0); }
        else { EXPECT_NEAR(h.diameter, 12, 1e-6); EXPECT_NEAR(h.rim, 1, 1e-6); EXPECT_NEAR(h.rimDiameter, 14, 1e-6); EXPECT_TRUE(h.rounded); }
    }
    EXPECT_EQ(cad::roundHoles(s).size(), 3u);
}
TEST(Cad, AHoleWithStepsComesOutOnce) {
    const auto drill = [](double x, double z, double way, double d, double l) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, 0, z}, gp_Dir(0, 0, way)), d / 2, l).Shape(); };
    const auto cone = [](double x, double z, double r, double l) { return BRepPrimAPI_MakeCone(gp_Ax2({x, 0, z}, gp_Dir(0, 0, -1)), r, 0, l).Shape(); };
    TopoDS_Shape s = BRepPrimAPI_MakeBox(gp_Pnt(-10, -20, -40), 200, 40, 40).Shape();
    for (const TopoDS_Shape& c : {drill(0, 1, -1, 8, 50), drill(0, 1, -1, 14, 9),     // a screw with its head in the front
                                  drill(30, 1, -1, 7, 50), drill(30, -41, 1, 13, 9),  // and one with its head at the back
                                  drill(60, 1, -1, 6, 31), drill(60, 1, -1, 10, 16),  // steps in a blind hole
                                  drill(90, 1, -1, 9, 21), cone(90, -20, 4.5, 2.7),   // the point of a drill
                                  drill(120, 1, -1, 12, 21), cone(120, -20, 6, 6),    // a point of 90 degrees
                                  drill(150, 1, -1, 11, 50)})
        s = BRepAlgoAPI_Cut(s, c).Shape();
    const auto holes = cad::roundHoles(s, {});
    ASSERT_EQ(holes.size(), 9u);
    const auto check = [&](double d, double depth, bool through, double mouth, double way) {
        const auto i = std::ranges::find_if(holes, [&](const cad::RoundHole& h) { return std::abs(h.diameter - d) < 1e-6; });
        ASSERT_NE(i, holes.end()) << d;
        EXPECT_NEAR(i->depth, depth, 1e-6) << d;
        EXPECT_EQ(i->through, through) << d;
        EXPECT_NEAR(i->mouth.Z(), mouth, 1e-6) << d;
        EXPECT_NEAR(i->out.Z(), way, 1e-9) << d;
    };
    check(14, 8, false, 0, 1); check(8, 32, true, -8, 1);
    check(13, 8, false, -40, -1); check(7, 32, true, 0, 1);
    check(10, 15, false, 0, 1); check(6, 15, false, -15, 1);
    check(9, 20, false, 0, 1);
    check(12, 20, false, 0, 1);
    check(11, 40, true, 0, 1);
}

TEST(Extract, SectionInAnyPlane) {
    const auto tube = cad::combine(*cad::cylinder(60, 50, -50), *cad::cylinder(20, 60, -55), cad::Boolean::Cut);
    ASSERT_TRUE(tube);
    // Across the axis: two circles.
    cad::Plane across{"XY", gp_Pnt(0, 0, -20), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0)};
    auto r = cad::section(*tube, across);
    ASSERT_TRUE(r) << r.error();
    EXPECT_NEAR(totalLength(r->segments), std::numbers::pi * 80, 0.01);
    for (const Segment& s : r->segments) EXPECT_TRUE(s.center);
    EXPECT_EQ(chain(r->segments).size(), 2u);
    // Along the axis: two rectangles on both sides of the centre line.
    r = cad::section(*tube, {});
    ASSERT_TRUE(r);
    EXPECT_NEAR(totalLength(r->segments), 2 * (2 * 50 + 2 * 20), 1e-3);
    // Tilted 30 degrees: closed loops, and longer than the round section.
    cad::Plane tilted{"T", gp_Pnt(0, 0, -25), gp_Dir(std::cos(radians(30)), 0, std::sin(radians(30))), gp_Dir(0, 1, 0)};
    r = cad::section(*tube, tilted);
    ASSERT_TRUE(r) << r.error();
    for (const Profile& p : chain(r->segments, 1e-3)) EXPECT_TRUE(isClosed(p, 1e-3));
    EXPECT_FALSE(cad::section(*tube, {"far", gp_Pnt(0, 0, 500), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0)}));
}
TEST(Extract, SpunOutlineAroundAnyAxis) {
    const auto block = cad::box(20, 20, 30, {-10, -10, -30});
    ASSERT_TRUE(block);
    auto r = cad::spun(*block, {}, 72); // a square bar swings to its corners
    ASSERT_TRUE(r) << r.error();
    double top = 0;
    for (const Segment& s : r->segments) top = std::max(top, s.a.x);
    EXPECT_NEAR(top, 10 * std::sqrt(2), 1e-3);
    cad::Plane alongX{"X axis", gp_Pnt(0, 0, -15), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0)};
    r = cad::spun(*block, alongX, 72);
    ASSERT_TRUE(r) << r.error();
    top = 0;
    for (const Segment& s : r->segments) top = std::max(top, s.a.x);
    EXPECT_NEAR(top, std::hypot(10, 15), 0.03);
}
TEST(Extract, SingleEdgesFacesAndPoints) {
    const auto block = cad::box(20, 10, 30, {0, 0, 0});
    ASSERT_TRUE(block);
    TopExp_Explorer v(*block, TopAbs_VERTEX);
    auto r = cad::project({v.Current()}, {});
    ASSERT_TRUE(r);
    EXPECT_EQ(r->points.size(), 1u);
    r = cad::project({*block}, {}); // the whole box seen along Y: four lines, four points
    ASSERT_TRUE(r);
    EXPECT_EQ(r->segments.size(), 4u);
    EXPECT_EQ(r->points.size(), 4u);
    EXPECT_FALSE(cad::project({}, {}));
}
TEST(Extract, CirclesSeenFromTheSideAreLines) {
    const auto bar = cad::rotate(*cad::cylinder(60, 40, -40), 'Z', 40); // the seam is not at the outermost place
    ASSERT_TRUE(bar);
    auto r = cad::project({*bar}, {});
    ASSERT_TRUE(r) << r.error();
    ASSERT_EQ(r->segments.size(), 3u); // both ends and the seam
    int ends = 0;
    for (const Segment& s : r->segments) if (std::abs(s.a.z - s.b.z) < 1e-6) { ++ends; EXPECT_NEAR(distance(s.a, s.b), 60, 1e-4); EXPECT_NEAR(std::min(s.a.x, s.b.x), -30, 1e-4); }
    EXPECT_EQ(ends, 2);
    // An arc that turns back on the way.
    const auto at = [](double deg) { return gp_Pnt(30 * std::cos(radians(deg)), 30 * std::sin(radians(deg)), 0); };
    r = cad::project({BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2({0, 0, 0}, {0, 0, 1}), 30), at(-20), at(100)).Edge()}, {});
    ASSERT_TRUE(r) << r.error();
    ASSERT_EQ(r->segments.size(), 1u);
    EXPECT_NEAR(std::max(r->segments[0].a.x, r->segments[0].b.x), 30, 1e-4);
    EXPECT_NEAR(std::min(r->segments[0].a.x, r->segments[0].b.x), 30 * std::cos(radians(100)), 1e-4);
    EXPECT_EQ(cad::toShape({{5, 5}, {5, 5}, Point{5, 5}, true}, {}).ShapeType(), TopAbs_VERTEX); // a circle with no radius is a point
}
TEST(Extract, ShapesBesideAndInsideEachOther) {
    const auto square = [](double side, Point c = {}) { return rectangleShape(c, side, side, 0); };
    auto s = cad::extrude({rectangleShape({0, 0}, 40, 20, 0), rectangleShape({50, 0}, 20, 10, 0)}, 10);
    ASSERT_TRUE(s) << s.error();
    EXPECT_NEAR(cad::volume(*s), 10000, 1e-3);
    s = cad::extrude({square(10), square(40), square(20)}, 10); // material, hole and material again
    ASSERT_TRUE(s) << s.error();
    EXPECT_NEAR(cad::volume(*s), (1600 - 400 + 100) * 10, 1e-3);
    s = cad::extrude({square(20), square(20)}, 10); // drawn twice
    ASSERT_TRUE(s) << s.error();
    EXPECT_NEAR(cad::volume(*s), 4000, 1e-3);
}
TEST(Extract, BecomesASolidAgain) {
    const auto s = cad::revolve(outline());
    ASSERT_TRUE(s);
    cad::Plane across{"XY", gp_Pnt(5, 3, -30), gp_Dir(0, 1, 0), gp_Dir(-1, 0, 0)};
    const auto r = cad::section(*s, across);
    ASSERT_TRUE(r);
    const auto bar = cad::extrude(chain(r->segments), 10, across);
    ASSERT_TRUE(bar) << bar.error();
    EXPECT_NEAR(cad::volume(*bar), std::numbers::pi * 900 * 10, 1);
    EXPECT_NEAR(cad::extents(*bar).hi.X(), 30, 1e-3);
}
TEST(Geometry, CornerEdits) {
    Segment a{{0, 0}, {10, 0}, {}, false}, b{{10, 0}, {10, 10}, {}, false}, arc;
    ASSERT_TRUE(filletCorner(a, b, 2, arc));
    EXPECT_NEAR(a.b.z, 8, 1e-9);
    EXPECT_NEAR(b.a.x, 2, 1e-9);
    EXPECT_NEAR(distance(*arc.center, {8, 2}), 0, 1e-9);
    EXPECT_FALSE(filletCorner(a, b, 50, arc));
    Segment c{{0, 0}, {5, 0}, {}, false}, d{{9, 3}, {9, 10}, {}, false};
    ASSERT_TRUE(joinCorner(c, d));
    EXPECT_NEAR(c.b.z, 9, 1e-9);
    EXPECT_NEAR(d.a.x, 0, 1e-9);
}
TEST(Cad, PrivatePart) {
    const fs::path f = fs::path(SOURCE_DIR) / "testdata/privat/Test.STEP";
    if (!fs::exists(f)) GTEST_SKIP() << "private test data is not present";
    const auto s = cad::importFile(f);
    ASSERT_TRUE(s) << s.error();
    const auto e = cad::extents(*s);
    std::cout << "model " << e.lo.X() << ' ' << e.lo.Y() << ' ' << e.lo.Z() << " .. " << e.hi.X() << ' ' << e.hi.Y() << ' ' << e.hi.Z() << " volume " << cad::volume(*s) << '\n';
    const auto a = cad::alignToSpindle(*s);
    ASSERT_TRUE(a) << a.error();
    // Turn the blank for the real part: clean paths and no gouge.
    const auto env = cad::turningEnvelope(*a, 24);
    ASSERT_TRUE(env) << env.error();
    EXPECT_NEAR(env->length, 51, 0.01);
    EXPECT_NEAR(env->maxDiameter, 165, 0.01);
    Job j;
    j.partLength = env->length;
    j.work.part = env->part;
    j.work.arcs = env->arcs;
    j.work.stock = cylinderStock(51, 172, 0, 4, 30);
    Tool cnmg; cnmg.noseRadius = 1.2; cnmg.edgeLength = 16;
    Tool fine; fine.number = 2; fine.noseRadius = 0.4;
    j.tools = {cnmg, fine};
    Operation face; face.approach = Approach::Face; face.limits.zEnd = 0;
    Operation od; od.finishStock = 0.2; od.depthOfCut = 2.4; od.limits.zEnd = -40; od.limits.xMin = 62.5;
    Operation fin; fin.process = Process::Contour; fin.toolId = 1; fin.feed = 0.12; fin.limits.zEnd = -39;
    j.operations = {face, od, fin};
    const auto r = calculate(j);
    for (const auto& o : r) { EXPECT_EQ(o.error, ""); for (const auto& p : o.problems) ADD_FAILURE() << p; }
    // The machine code finishes the R3 fillet with G2 R2.6 and the 0.4 nose.
    bool fillet = false;
    for (const Move& m : r[2].path.moves) if (m.kind == MoveKind::Arc && std::abs(distance(m.to, *m.center) - 2.6) < 0.003) fillet = true;
    EXPECT_TRUE(fillet);

    // Roughing with the values the original program used gives the same shoulder, fillet and
    // pull-off as the posted program: X125.4 Z-36.5, then G2 X129. Z-38.3 R1.8.
    Tool nose1; nose1.noseRadius = 1.0; nose1.edgeLength = 16;
    Operation rough; rough.finishStock = 0.2; rough.depthOfCut = 2; rough.clearance = 2.2; rough.limits.zEnd = -40.0387; rough.limits.xMin = 62.5;
    j.work.stock = cylinderStock(51, 171, 0, 0, 30);
    j.tools = {nose1};
    j.operations = {rough};
    const auto same = calculate(j);
    ASSERT_EQ(same[0].error, "");
    EXPECT_TRUE(same[0].problems.empty());
    const auto& mv = same[0].path.moves;
    bool found = false;
    for (std::size_t i = 1; i < mv.size(); ++i)
        found |= mv[i].kind == MoveKind::Arc && !mv[i].ccw && std::abs(distance(mv[i].to, *mv[i].center) - 1.8) < 0.003
              && distance(mv[i - 1].to, {-36.5, 62.7}) < 0.003 && distance(mv[i].to, {-38.3, 64.5}) < 0.003;
    EXPECT_TRUE(found);
}

TEST(Cad, ThreadMeshIsARealHelix) {
    for (const bool inside : {false, true}) {
        Job j;
        Tool t;
        ASSERT_TRUE(applyInsertCode(t, inside ? "16IR 3 ISO" : "16ER 3 ISO"));
        j.tools = {t};
        j.work.stock = inside ? cylinderStock(40, 60, 26.752, 0, 0) : cylinderStock(40, 30, 0, 0, 0);
        Operation o; o.process = Process::Thread; o.css = false; o.threadDiameter = inside ? 26.752 : 30; o.pitch = 3; o.threadDepth = threadDepthFor(o.threadForm, 3, inside, t);
        o.limits.zStart = 0; o.limits.zEnd = -24;
        j.operations = {o};
        const auto r = calculate(j);
        ASSERT_TRUE(r[0].error.empty());
        const Threads& th = r[0].threadsAfter;
        const auto mesh = cad::revolvedMesh(th.solid, 0, 360, th.cuts);
        ASSERT_FALSE(mesh.IsNull());
        double volume = 0;
        for (int i = 1; i <= mesh->NbTriangles(); ++i) {
            int a = 0, b = 0, c = 0;
            mesh->Triangle(i).Get(a, b, c);
            volume += mesh->Node(a).XYZ().Dot(mesh->Node(b).XYZ().Crossed(mesh->Node(c).XYZ())) / 6;
        }
        double exact = 0;
        for (int k = 0; k < 24; ++k) exact += revolvedVolume(threadSection(th.solid, th.cuts, k / 24.0)) / 24;
        const double cut = revolvedVolume(th.solid) - exact;
        EXPECT_GT(cut, 500);
        EXPECT_NEAR(std::abs(volume), exact, 0.05 * cut) << inside;
        EXPECT_FALSE(cad::revolvedMesh(th.solid, 90, 270, th.cuts).IsNull());
    }
}

TEST(Cad, TurnLinesFollowTheModel) {
    const auto body = cad::revolve(outline());
    const auto bore = cad::cylinder(20, 40, -30); // a blind hole from the front, 30 deep
    ASSERT_TRUE(body && bore);
    const auto part = cad::combine(*body, *bore, cad::Boolean::Cut);
    ASSERT_TRUE(part) << part.error();
    const auto e = cad::turningEnvelope(*part, 24);
    ASSERT_TRUE(e) << e.error();
    const TurnLines l = turnLines(e->part, e->arcs);
    ASSERT_EQ(l.outside.size(), 5u); // face, cylinder, fillet, shoulder, cylinder
    EXPECT_LT(distance(l.outside.front().a, {0, 10}), 2e-3);
    EXPECT_LT(distance(l.outside.back().b, {-50, 30}), 2e-3);
    ASSERT_TRUE(l.outside[2].center);
    EXPECT_NEAR(l.outside[2].radius(), 4, 1e-2);
    ASSERT_EQ(l.inside.size(), 2u); // the hole and its bottom
    EXPECT_LT(distance(l.inside.front().a, {0, 10}), 2e-3);
    EXPECT_LT(distance(l.inside.back().b, {-30, 0}), 2e-3);
    EXPECT_TRUE(turnLines(makeWorkpiece(outline(), {}).part, {}).inside.empty());
    // From the back there is no hole.
    const Workpiece back = Workpiece{e->part, e->arcs, {}}.flipped(50);
    EXPECT_TRUE(turnLines(back.part, back.arcs).inside.empty());
}

TEST(Cad, TheOutlineReachesARoundEdgeBesideTheAxis) {
    // A round boss of 20 that goes 40 out. Its rim reaches farthest between the sections, and at another angle for each height.
    const auto part = cad::combine(*cad::cylinder(60, 60, -60), BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -30}, gp_Dir(1, 0, 0), gp_Dir(0, 0, 1)), 10, 40).Shape(), cad::Boolean::Add);
    ASSERT_TRUE(part) << part.error();
    const auto e = cad::turningEnvelope(*part, 24);
    ASSERT_TRUE(e) << e.error();
    EXPECT_NEAR(bounds(e->part)->xMax, std::hypot(40, 10), 0.01);
    for (double z = -9; z <= 9; z += 1.5) EXPECT_TRUE(strictlyInside(e->part, {-30 + z, std::sqrt(1600 + 100 - z * z) - 0.1})) << z;
}
TEST(Cad, NumbersAreReadOffShapes) {
    // A bar of 40 mm and a cone.
    const TopoDS_Shape bar = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -50), gp_Dir(0, 0, 1)), 20, 50).Shape();
    int cylinders = 0, circles = 0, ends = 0;
    for (TopExp_Explorer x(bar, TopAbs_FACE); x.More(); x.Next()) {
        const cad::Reading r = cad::read(x.Current(), gp_Pnt(20, 0, -10));
        if (r.diameter) { ++cylinders; EXPECT_NEAR(*r.diameter, 40, 1e-9); EXPECT_NEAR(*r.length, 50, 1e-9); EXPECT_FALSE(r.angle); }
        else { ++ends; EXPECT_FALSE(r.length); EXPECT_NEAR(std::hypot(r.at.X(), r.at.Y()), 20, 1e-9); }
    }
    for (TopExp_Explorer x(bar, TopAbs_EDGE); x.More(); x.Next()) {
        const cad::Reading r = cad::read(x.Current(), gp_Pnt(20, 0, -10));
        if (r.diameter) { ++circles; EXPECT_NEAR(*r.diameter, 40, 1e-9); }
        else { EXPECT_NEAR(*r.length, 50, 1e-9); EXPECT_NEAR(*r.angle, 0, 1e-6); EXPECT_NEAR(r.at.Z(), 0, 1e-9); } // the end closest to the click
    }
    EXPECT_EQ(cylinders, 1);
    EXPECT_EQ(ends, 2);
    EXPECT_GE(circles, 2);
    const TopoDS_Shape cone = BRepPrimAPI_MakeCone(20, 10, 10).Shape();
    bool leans = false;
    for (TopExp_Explorer x(cone, TopAbs_FACE); x.More(); x.Next()) if (const cad::Reading r = cad::read(x.Current(), gp_Pnt(15, 0, 5)); r.angle) { leans = true; EXPECT_NEAR(*r.angle, 45, 1e-9); EXPECT_NEAR(*r.length, 10, 1e-9); }
    EXPECT_TRUE(leans);
}
