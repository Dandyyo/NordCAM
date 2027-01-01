#include "cad/solids.hpp"
#include "core/offset.hpp"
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
    const Plane middle{"", gp_Pnt(0, 0, -25), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0)};
    s = combine(*s, *extrude({rectangleShape({0, 0}, 20, 12, 3)}, 30, middle), Boolean::Cut); // a pocket, and its corners are no holes
    ASSERT_TRUE(s) << s.error();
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
    in.kind = ToolKind::Inside; in.number = 2;
    Tool drill;
    drill.kind = ToolKind::Drill;
    drill.diameter = 25; drill.number = 3;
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
TEST(CutShape, MarkersOutsideTheShape) {
    const Profile p{{{0, 18}, {-2, 20}, {}, false}, {{-2, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-40, 30}, Point{-30, 30}, false}};
    Markers m{p.front().a, p.back().b};
    EXPECT_EQ(markedMaterial(p, m), p);
    // A line goes straight on.
    m = *moveMarker(p, m, false, std::sqrt(2.0));
    EXPECT_NEAR(distance(markedLine(p, m).front().a, {1, 17}), 0, 1e-9);
    // An arc follows its circle: a quarter more ends at the top.
    m = *moveMarker(p, m, true, 5 * std::numbers::pi);
    const Profile l = markedLine(p, m);
    ASSERT_EQ(l.size(), 3u);
    EXPECT_NEAR(distance(l.back().b, {-30, 40}), 0, 1e-9);
    EXPECT_NEAR(markerNumber(p, m, true), 5 * std::numbers::pi, 1e-9);
    // A negative number stops inside, on the same line; it is read back the same way.
    m = *moveMarker(p, {p.front().a, {-30, 20}}, true, -8);
    EXPECT_NEAR(distance(m.b, {-22, 20}), 0, 1e-9);
    EXPECT_NEAR(markerNumber(p, m, true), -8, 1e-9);
    EXPECT_FALSE(moveMarker(p, m, true, -40));
    EXPECT_FALSE(moveMarker(p, {{-20, 20}, {-22, 20}}, true, -15)); // in front of the start
    // Dragging: near the end it is the end; further out it is past it, in tenths.
    EXPECT_EQ(dragMarker(p, m, false, {0.3, 17.7}, 1).beyondA, 0);
    EXPECT_NEAR(dragMarker(p, m, false, {2, 16}, 1).beyondA, 2.8, 1e-9);
    EXPECT_NEAR(dragMarker(p, m, true, {-28, 39.9}, 1).beyondB, 17.7, 0.2);
    EXPECT_EQ(dragMarker(p, m, true, {-12, 21}, 1).beyondB, 0);
    // The markers change places when they are dragged past each other.
    EXPECT_EQ(inOrder(p, {{-20, 20}, {-10, 20}}), (Markers{{-10, 20}, {-20, 20}}));
    // Below the centre line there is no material.
    const Profile face{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-30, 20}, {}, false}};
    const Markers past{{0, 0}, {-30, 20}, 2, 0};
    EXPECT_NEAR(markedLine(face, past).front().a.x, -2, 1e-9);
    EXPECT_NEAR(markedMaterial(face, past).front().a.x, 0, 1e-9);
}
TEST(CutShape, SquaresGoToLinesAndCirclesStayOnThem) {
    // A closed ring section: front, bore, back and outside.
    const Profile p{{{0, 30}, {-40, 30}, {}, false}, {{-40, 30}, {-40, 10}, {}, false}, {{-40, 10}, {0, 10}, {}, false}, {{0, 10}, {0, 30}, {}, false}};
    ASSERT_TRUE(isClosed(p, 1e-3));
    Markers m = dragMarker(p, {{0, 30}, {-40, 30}}, true, {-41, 20}, 0.5, MarkerGrip::Square);
    EXPECT_NEAR(distance(m.b, {-40, 10}), 0, 1e-9); // the end of the back
    m = dragMarker(p, m, true, {-20, 31}, 0.5, MarkerGrip::Square);
    EXPECT_NEAR(distance(m.b, {-40, 30}), 0, 1e-9);
    // Its circle stays on the outside, also when another line is nearer, and goes past the end of it.
    m = dragMarker(p, m, true, {-30, 12}, 0.5, MarkerGrip::Circle);
    EXPECT_NEAR(distance(m.b, {-30, 30}), 0, 1e-9);
    m = dragMarker(p, m, true, {-45, 28}, 0.5, MarkerGrip::Circle);
    EXPECT_NEAR(m.beyondB, 5, 1e-9);
    m = dragMarker(p, m, false, {3, 33}, 0.5, MarkerGrip::Circle);
    EXPECT_NEAR(m.beyondA, 3, 1e-9);
    const Profile line = markedLine(p, m);
    ASSERT_EQ(line.size(), 1u);
    EXPECT_NEAR(distance(line[0].a, {3, 30}), 0, 1e-9);
    EXPECT_NEAR(distance(line[0].b, {-45, 30}), 0, 1e-9);
    EXPECT_EQ(markedMaterial(p, m).size(), 1u);
}
TEST(CutShape, TheMarkerThatIsMovedStaysWhatItIs) {
    const Profile p{{{0, 20}, {-10, 20}, {}, false}, {{-10, 20}, {-10, 30}, {}, false}, {{-10, 30}, {-40, 30}, {}, false}, {{-40, 30}, {-40, 40}, {}, false}};
    // The start goes to a line behind the end, and the end goes to the end of that line.
    const Markers first{{0, 20}, {-10, 20}, 0, 2};
    EXPECT_EQ(dragMarker(p, first, false, {-20, 31}, 0.5, MarkerGrip::Square), (Markers{{-10, 30}, {-40, 30}, 0, 0}));
    EXPECT_EQ(dragMarker(p, first, false, {-11, 25}, 0.5, MarkerGrip::Square), (Markers{{-10, 20}, {-10, 30}, 0, 0})); // right behind it
    EXPECT_EQ(placeMarker(p, first, false, {-25, 30.2}), (Markers{{-25, 30}, {-40, 30}, 0, 0}));
    const Markers last{{-40, 30}, {-40, 40}, 0, 0};
    EXPECT_EQ(dragMarker(p, last, true, {-5, 20.5}, 0.5, MarkerGrip::Square), (Markers{{0, 20}, {-10, 20}, 0, 0}));
    EXPECT_EQ(placeMarker(p, last, true, {-25, 30.2}), (Markers{{-10, 30}, {-25, 30}, 0, 0}));
    // Never nothing: at the very end of the shape the last line is cut.
    EXPECT_EQ(placeMarker(p, first, false, {-40, 40}), (Markers{{-40, 30}, {-40, 40}, 0, 0}));
    EXPECT_EQ(placeMarker(p, first, true, {0, 20}), (Markers{{0, 20}, {-10, 20}, 0, 0}));
    // The other one keeps what it has past the shape when it stays where it is.
    const Profile bore{{{0, 15}, {-40, 15}, {}, false}};
    EXPECT_EQ(dragMarker(bore, {{0, 15}, {-40, 15}, 0, 3}, false, {-41, 15}, 0.5, MarkerGrip::Circle), (Markers{{0, 15}, {-40, 15}, 0, 3}));
    EXPECT_EQ(placeMarker(bore, {{0, 15}, {-40, 15}, 3, 0}, true, {0, 15}), (Markers{{0, 15}, {-40, 15}, 3, 0}));
    // A line that runs the other way has the same places, also past the shape.
    EXPECT_EQ(markersOn(reversed(p), first), (Markers{{-10, 20}, {0, 20}, 2, 0}));
    EXPECT_EQ(markersOn(p, first), first);
}
TEST(CutShape, NumbersRoundAClosedShape) {
    // All the way round from a corner: the end is on the last line, and the start on the first.
    const Profile box{{{-20, -15}, {20, -15}, {}, false}, {{20, -15}, {20, 15}, {}, false}, {{20, 15}, {-20, 15}, {}, false}, {{-20, 15}, {-20, -15}, {}, false}};
    const Markers all{{-20, -15}, {-20, -15}, 0, 0};
    EXPECT_NEAR(markerNumber(box, all, true), 0, 1e-9);
    const auto end = moveMarker(box, all, true, -5), start = moveMarker(box, all, false, -5);
    ASSERT_TRUE(end && start);
    EXPECT_NEAR(distance(end->b, {-20, -10}), 0, 1e-9);
    EXPECT_NEAR(distance(start->a, {-15, -15}), 0, 1e-9);
    // The end may be in front of the start, but not at the same place.
    const auto over = moveMarker(box, {{20, 0}, {20, 10}, 0, 0}, true, -20);
    ASSERT_TRUE(over);
    EXPECT_NEAR(distance(over->b, {20, -5}), 0, 1e-9);
    EXPECT_FALSE(moveMarker(box, {{20, 0}, {20, 10}, 0, 0}, true, -15));
}
TEST(CutShape, FacingAHoleThatIsDrawnAlone) {
    // The front goes on from the mouth of the hole to the edge of the stock.
    const Region stock = cylinderStock(60, 100, 0, 2, 5);
    const Profile blind{{{0, 30}, {-30, 30}, {}, false}, {{-30, 30}, {-30, 0}, {}, false}}, stepped{{{0, 40}, {-20, 40}, {}, false}, {{-20, 40}, {-20, 30}, {}, false}, {{-20, 30}, {-45, 30}, {}, false}};
    for (const Profile& p : {blind, reversed(blind)}) {
        const Region r = cutShape(cuttingLine(p, Approach::Face), Approach::Face, stock)->region;
        EXPECT_TRUE(strictlyInside(r, {-1, 45}));
        EXPECT_FALSE(strictlyInside(r, {-1, 20}));
        EXPECT_NEAR(bounds(r)->zMax, 0, 1e-6);
    }
    for (const Profile& p : {stepped, reversed(stepped)}) EXPECT_NEAR(bounds(cutShape(cuttingLine(p, Approach::Face), Approach::Face, stock)->region)->zMax, 0, 1e-6);
}
TEST(CutShape, PastTheEndOfAClosedShape) {
    // A ring with a step in front. The bore goes past its front and past the back.
    const Profile ring{{{0, 40}, {-60, 40}, {}, false}, {{-60, 40}, {-60, 10}, {}, false}, {{-60, 10}, {-5, 10}, {}, false}, {{-5, 10}, {-5, 25}, {}, false}, {{-5, 25}, {0, 25}, {}, false}, {{0, 25}, {0, 40}, {}, false}};
    const Region stock = cylinderStock(60, 90, 0, 2, 5);
    for (const Profile& drawn : {ring, reversed(ring)}) {
        const auto shape = [&](Approach way, const Markers& m) { return cutShape(markedMaterial(cuttingLine(drawn, way), m), way, stock)->region; };
        // In at the bore's own diameter in front of the step: what is outside that diameter stays.
        const Region front = shape(Approach::Inside, {{-5, 10}, {-60, 10}, 7, 0});
        EXPECT_TRUE(strictlyInside(front, {-2, 12}));
        EXPECT_TRUE(strictlyInside(front, {-30, 12}));
        EXPECT_FALSE(strictlyInside(front, {-30, 8}));
        const Region through = shape(Approach::Inside, {{0, 25}, {-60, 10}, 0, 3});
        EXPECT_FALSE(strictlyInside(through, {-2, 12}));
        EXPECT_TRUE(strictlyInside(through, {-30, 12}));
        EXPECT_FALSE(strictlyInside(through, {-62, 8}));
        const Region both = shape(Approach::Inside, {{-5, 10}, {-60, 10}, 7, 3});
        EXPECT_TRUE(strictlyInside(both, {-2, 12}));
        EXPECT_FALSE(strictlyInside(both, {-30, 8}));
        // Facing from outside the stock and past the hole.
        for (const Markers& m : {Markers{{0, 40}, {0, 25}, 10, 0}, Markers{{0, 40}, {0, 25}, 0, 10}, Markers{{0, 40}, {0, 25}, 10, 10}}) {
            const Region face = shape(Approach::Face, m);
            EXPECT_TRUE(strictlyInside(face, {-2, 30}));
            EXPECT_FALSE(strictlyInside(face, {1, 30}));
        }
        const Region outside = shape(Approach::Outside, {{0, 40}, {-60, 40}, 3, 4});
        EXPECT_TRUE(strictlyInside(outside, {2, 38}));
        EXPECT_FALSE(strictlyInside(outside, {-30, 41}));
        EXPECT_TRUE(strictlyInside(outside, {-63, 38}));
    }
}
TEST(CutShape, ExtensionIntoThePartIsReported) {
    // The first diameter is cut 5 mm into the shoulder behind it.
    const Profile p{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-30, 35}, {}, false}, {{-30, 35}, {-60, 35}, {}, false}};
    Job j;
    j.partLength = 60;
    j.work.stock = cylinderStock(60, 72, 0, 0, 20);
    j.work.part = cutShape(p, false, j.work.stock)->region;
    j.tools = {Tool{}};
    Operation o;
    o.depthOfCut = 4;
    o.markerA = {0, 0}; o.markerB = {-30, 20}; o.endByMarker = true; o.limits.zEnd = -30;
    o.shape = j.work.part;
    j.operations = {o};
    EXPECT_TRUE(calculate(j)[0].problems.empty());
    o.beyondB = 5; o.limits.zEnd = -35;
    o.shape = cutShape(markedMaterial(p, {o.markerA, o.markerB, 0, 5}), false, j.work.stock)->region;
    j.operations = {o};
    const auto r = calculate(j)[0];
    EXPECT_EQ(r.error, "");
    ASSERT_EQ(r.problems.size(), 1u);
    EXPECT_EQ(r.problems[0], "Past the end of the shape the tool cuts into the finished part.");
}
TEST(CutShape, ExtensionPastThePartIsNoProblem) {
    // The shape has a rounded corner that the finished part does not have yet, and the cut goes 0.8 mm past the back of it.
    const Profile sharp{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-25, 20}, {}, false}, {{-25, 20}, {-25, 40}, {}, false}, {{-25, 40}, {-50, 40}, {}, false}};
    Profile round = sharp;
    round[2].b = {-25, 38}; round[3].a = {-27, 40};
    round.insert(round.begin() + 3, Segment{{-25, 38}, {-27, 40}, Point{-27, 38}, true});
    Job j;
    j.partLength = 50;
    j.work.stock = cylinderStock(50, 90, 0, 0, 20);
    j.work.part = cutShape(sharp, false, j.work.stock)->region;
    j.tools = {Tool{}};
    Operation o;
    o.process = Process::Contour;
    o.markerA = {0, 20}; o.markerB = {-50, 40}; o.beyondB = 0.8; o.limits.zEnd = -50.8;
    o.shape = cutShape(markedMaterial(round, {o.markerA, o.markerB, 0, 0.8}), false, j.work.stock)->region;
    j.operations = {o};
    const auto r = calculate(j)[0];
    EXPECT_EQ(r.error, "");
    EXPECT_TRUE(std::ranges::none_of(r.problems, [](const Problem& p) { return p.starts_with("Past the end"); }));
}
TEST(Lead, ArcAndLineTouchTheCut) {
    // A cut towards the chuck, with the tool outside: in from the front and above, out ahead and above.
    const Lead quarter{true, 2, 90, 3};
    const Profile in = leadPath(quarter, {0, 20}, {-1, 0}, true, false);
    ASSERT_EQ(in.size(), 2u);
    EXPECT_NEAR(distance(in[0].a, {2, 25}), 0, 1e-9);
    EXPECT_NEAR(distance(in[1].a, {2, 22}), 0, 1e-9);
    EXPECT_NEAR(distance(in[1].b, {0, 20}), 0, 1e-9);
    EXPECT_FALSE(in[1].ccw);
    Polyline points;
    appendPoints(in[1], 0.001, points);
    EXPECT_LT(points.size(), 200u);
    for (const Point p : points) EXPECT_GE(p.x, 20 - 1e-9); // the short way round
    const Profile out = leadPath({true, 0, 30, 4}, {-10, 20}, {-1, 0}, true, true);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_NEAR(distance(out[0].b, {-10 - 4 * std::cos(radians(30)), 22}), 0, 1e-9);
    // From the left everything is mirrored.
    EXPECT_NEAR(distance(leadPath(quarter, {0, 20}, {-1, 0}, false, false)[0].a, {2, 15}), 0, 1e-9);
}
TEST(Lead, ContourUsesItsOwnEntryAndExit) {
    const Profile p{{{0, 0}, {0, 20}, {}, false}, {{0, 20}, {-30, 20}, {}, false}, {{-30, 20}, {-30, 35}, {}, false}};
    Workpiece w;
    w.stock = cylinderStock(60, 72, 0, 1, 10);
    w.part = cutShape(p, false, w.stock)->region;
    const Tool t;
    Operation o;
    o.process = Process::Contour; o.limits.zEnd = -20; o.endByMarker = true; o.markerB = {-20, 20};
    o.entry = {true, 1, 90, 20}; o.exit = {true, 0, 45, 5};
    const auto r = makeToolpath(o, t, w);
    ASSERT_TRUE(r) << r.error();
    EXPECT_TRUE(r->warnings.empty());
    std::vector<Move> cut;
    for (const Move& m : r->moves) if (m.kind != MoveKind::Rapid) cut.push_back(m);
    ASSERT_EQ(cut.size(), 5u); // line, arc, the cylinder, line, and out through the stock that is left there
    const auto centre = [&](const Move& m) { return m.to - t.tipOffset(); };
    EXPECT_EQ(cut[1].kind, MoveKind::Arc);
    EXPECT_NEAR(distance(centre(cut[1]), {0, 20.8}), 0, 0.003); // where the nose touches the corner
    EXPECT_NEAR(distance(centre(cut[2]), {-20, 20.8}), 0, 0.003);
    EXPECT_NEAR(distance(centre(cut[3]), {-20 - 5 * std::sqrt(0.5), 20.8 + 5 * std::sqrt(0.5)}), 0, 0.003);
    // Each is chosen alone; the other one is found as before.
    o.exit.on = false;
    Operation plain = o;
    plain.entry.on = false;
    const auto a = makeToolpath(o, t, w), b = makeToolpath(plain, t, w);
    ASSERT_TRUE(a && b);
    EXPECT_NEAR(distance(a->moves.back().to, b->moves.back().to), 0, 1e-9);
    // Into the shoulder is reported.
    o.limits.zEnd = -29; o.markerB = {-29, 20}; o.exit = {true, 5, 90, 1};
    const auto bad = makeToolpath(o, t, w);
    ASSERT_TRUE(bad);
    ASSERT_EQ(bad->warnings.size(), 1u);
    EXPECT_EQ(bad->warnings[0], "The exit cuts into the shape. Change its radius, angle or line.");
}
TEST(CutShape, TheEndMarkerStopsAtAShoulder) {
    const auto lines = [](const std::vector<Point>& through) { Profile p; for (std::size_t i = 1; i < through.size(); ++i) p.push_back({through[i - 1], through[i], {}, false}); return p; };
    const auto end = [&](const std::vector<Point>& through, Point marker) {
        Workpiece w;
        w.stock = cylinderStock(60, 72, 0, 1, 10);
        w.part = cutShape(lines(through), false, w.stock)->region;
        const Tool t;
        Operation o;
        o.process = Process::Contour; o.endByMarker = true; o.markerB = marker; o.limits.zEnd = marker.z;
        o.exit = {true, 0, 90, 1}; // straight out
        const auto r = makeToolpath(o, t, w);
        EXPECT_TRUE(r) << r.error();
        std::vector<Point> cut;
        if (r) for (const Move& m : r->moves) if (m.kind != MoveKind::Rapid) cut.push_back(m.to - t.tipOffset());
        return cut.size() < 2 ? Point{0, 99} : cut[cut.size() - 2]; // the last one is out of the stock
    };
    // The floor falls towards the shoulder: a flat one, a slight taper, a relief, and a neck that the insert cannot go down into.
    for (const auto& [shape, marker] : std::vector<std::pair<std::vector<Point>, Point>>{
             {{{0, 20}, {-28, 20}, {-28, 30}, {-50, 30}}, {-28, 20}},
             {{{0, 20}, {-28, 19.9}, {-28, 30}, {-50, 30}}, {-28, 19.9}},
             {{{0, 20}, {-25, 20}, {-26.1, 19.7}, {-28, 19.7}, {-28, 30}, {-50, 30}}, {-28, 19.7}},
             {{{0, 20}, {-20, 20}, {-20, 16}, {-30, 16}, {-30, 30}, {-50, 30}}, {-30, 16}}}) EXPECT_LT(end(shape, marker).x, 22) << marker.x;
    // A chamfer at the back that is smaller than the nose is no shoulder.
    EXPECT_LT(end({{0, 20}, {-49.5, 20}, {-50, 19.5}}, {-50, 19.5}).z, -50);
    // Nor is it one behind a taper, or a floor that is a little lower in the middle.
    EXPECT_LT(end({{0, 19}, {-49.5, 20}, {-50, 19.5}}, {-50, 19.5}).z, -50);
    EXPECT_LT(end({{0, 20}, {-25, 19.9}, {-49.5, 20}, {-50, 19.5}}, {-50, 19.5}).z, -50);
}
TEST(CutShape, NoseCentreOnTheShape) {
    const Profile p{{{0, 20}, {-20, 20}, {}, false}, {{-20, 20}, {-30, 30}, Point{-20, 30}, false}};
    Operation o;
    o.process = Process::Contour; o.onLine = true; o.line = p;
    Workpiece w;
    w.stock = cylinderStock(60, 70, 0, 1, 10);
    const Tool t;
    const auto r = makeToolpath(o, t, w);
    ASSERT_TRUE(r) << r.error();
    std::vector<Point> centres;
    for (const Move& m : r->moves) if (m.kind != MoveKind::Rapid) centres.push_back(m.to - t.tipOffset());
    ASSERT_GE(centres.size(), 3u);
    EXPECT_NEAR(distance(centres[0], {0, 20}), 0, 1e-9);
    EXPECT_NEAR(distance(centres[1], {-20, 20}), 0, 1e-9);
    EXPECT_NEAR(distance(centres[2], {-30, 30}), 0, 1e-9);
    const auto arc = std::ranges::find(r->moves, MoveKind::Arc, &Move::kind);
    ASSERT_NE(arc, r->moves.end());
    EXPECT_FALSE(arc->ccw);
    EXPECT_NEAR(distance(*arc->center - t.tipOffset(), {-20, 30}), 0, 1e-9);
    // A typed end Z shortens it.
    o.limits.zEnd = -10; o.endByMarker = true;
    const auto s = makeToolpath(o, t, w);
    ASSERT_TRUE(s) << s.error();
    double z = 0;
    for (const Move& m : s->moves) if (m.kind != MoveKind::Rapid) z = std::min(z, (m.to - t.tipOffset()).z);
    EXPECT_NEAR(z, -10, 1e-6);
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
