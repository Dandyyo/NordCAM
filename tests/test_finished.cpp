// Milling and drilling against the finished part, when that is a model.
#include "cad/triangles.hpp"
#include "core/finished.hpp"
#include "core/milling.hpp"
#include "core/turning.hpp"
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <gtest/gtest.h>
#include <numbers>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
Segment line(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y1}, {}, false}; }
Tool mill(double d, MillForm form = MillForm::End) {
    Tool t;
    t.number = 8;
    t.name = "MILL";
    t.kind = ToolKind::Mill;
    t.diameter = d;
    t.setMillForm(form);
    t.fitHolder();
    return t;
}
Tool drill(double d) {
    Tool t;
    t.number = 7;
    t.name = "DRILL";
    t.kind = ToolKind::Drill;
    t.diameter = d;
    t.edgeLength = 60;
    return t;
}
Profile rectangleOf(double x0, double y0, double x1, double y1) { return {line(x0, y0, x1, y0), line(x1, y0, x1, y1), line(x1, y1, x0, y1), line(x0, y1, x0, y0)}; }
Operation pocket(double a, double b, double depth) {
    Operation o;
    o.process = Process::MillRough;
    o.depth = depth;
    o.depthOfCut = 4;
    o.clearance = 3;
    o.finishStock = 0;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.mill.sideStep = 5;
    o.mill.shapes = {rectangleOf(-a, -b, a, b)};
    return o;
}
Operation hole(double x, double y, double depth) {
    Operation o;
    o.process = Process::Holes;
    o.depth = depth;
    o.clearance = 5;
    o.rpm = 2000;
    o.mill.feed = 200;
    o.mill.holes = {{x, y}};
    return o;
}
// 100 x 80 x 20 with the zero in the middle of the top: a pocket of 60 x 40, 8 deep, a hole of 10 with a flat bottom 12 deep at
// X40 Y30, and one of 8 all the way through at X-40 Y30.
TopoDS_Shape shape() {
    const auto round = [](double x, double y, double d, double depth) { return BRepPrimAPI_MakeCylinder(gp_Ax2({x, y, -depth}, {0, 0, 1}), d / 2, depth + 5).Shape(); };
    TopoDS_Shape s = *cad::combine(*cad::box(100, 80, 20, {-50, -40, -20}), *cad::box(60, 40, 20, {-30, -20, -8}), cad::Boolean::Cut);
    s = *cad::combine(s, round(40, 30, 10, 12), cad::Boolean::Cut);
    return *cad::combine(s, round(-40, 30, 8, 25), cad::Boolean::Cut);
}
std::shared_ptr<const FinishedModel> finished(const TopoDS_Shape& s) { return std::make_shared<const FinishedModel>([s] { return std::make_shared<const ModelMesh>(*cad::triangles(s, {}, 0.01)); }); }
Job plate(std::vector<Tool> tools, std::vector<Operation> ops) {
    static const auto model = finished(shape());
    Job j;
    j.machine = fanucMill();
    j.partLength = 20;
    j.blocks[0] = Box3{-50, 50, -40, 40, -20, 0};
    j.work.part = rectangle({-20, 0, 0, 50});
    j.work.stock = cylinderStock(20, 130, 0, 0, 0);
    j.tools = std::move(tools);
    j.operations = std::move(ops);
    j.finished[0] = model;
    return j;
}
const Problem* cut(const OperationResult& r) { for (const Problem& p : r.problems) if (p.find("into the finished part") != std::string::npos) return &p; return nullptr; }
std::string all(const OperationResult& r) { std::string t = r.error; for (const auto& p : r.problems) t += p + " (" + std::to_string(p.length) + " at " + std::to_string(p.move) + ")\n"; for (const auto& n : r.path.notes) t += n + "\n"; return t; }
OperationResult one(const Tool& t, const Operation& o) { return calculate(plate({t}, {o}))[0]; }
} // namespace

TEST(Finished, HowFarAPlaceIsFromTheSurface) {
    const FinishedModel ball([] { return std::make_shared<const ModelMesh>(*cad::triangles(BRepPrimAPI_MakeSphere(gp_Pnt(3, 4, 5), 20).Shape(), {}, 0.005)); });
    for (const double r : {0.0, 5.0, 19.0, 21.0, 60.0}) for (const Point3 way : {Point3{1, 0, 0}, {0, -1, 0}, {0.6, 0, 0.8}, {-0.48, 0.64, -0.6}})
        EXPECT_NEAR(ball.depth(Point3{3, 4, 5} + way * r), std::abs(20 - r), 0.012) << r; // it is made of flat pieces
    EXPECT_EQ(FinishedModel([] { return std::shared_ptr<const ModelMesh>(); }).depth({0, 0, 0}), 0);
}
TEST(Finished, TheModelInTheRaysOfTheStock) {
    const ModelMesh mesh = *cad::triangles(shape(), {}, 0.005);
    const Solid stock = Solid::block({-50, 50, -40, 40, -20, 0}), part = stock.through(mesh);
    EXPECT_TRUE(part.sameRays(stock));
    EXPECT_NEAR(part.volume(), 100 * 80 * 20 - 60 * 40 * 8 - kPi * 25 * 12 - kPi * 16 * 20, 400); // a ray counts for what is around it
    EXPECT_TRUE(part.contains({0, 0, -10}));
    EXPECT_FALSE(part.contains({0, 0, -7}));
    EXPECT_TRUE(part.contains({40, 30, -13}));
    EXPECT_FALSE(part.contains({40, 30, -11}));
    EXPECT_FALSE(part.contains({-40, 30, -19}));
    EXPECT_TRUE(part.contains({31, 0, -1}));
    EXPECT_TRUE(part.contains({-30.5, 21, -1}));
}
TEST(Finished, APocketThatIsRightSaysNothing) {
    for (const double stock : {0.0, 0.3}) for (const RoughWay way : {RoughWay::Rings, RoughWay::Rows}) {
        Operation o = pocket(30, 20, 8);
        o.finishStock = stock;
        o.mill.way = way;
        const auto r = one(mill(10), o);
        EXPECT_TRUE(r.problems.empty()) << all(r);
        EXPECT_TRUE(r.path.notes.empty()) << all(r);
    }
}
TEST(Finished, TooWideOrTooDeep) {
    const Problem* p = nullptr;
    const auto wide = one(mill(10), pocket(31.5, 20, 8));
    ASSERT_TRUE(p = cut(wide)) << all(wide);
    EXPECT_NEAR(p->length, 1.5, 0.06);
    const auto deep = one(mill(10), pocket(30, 20, 9));
    ASSERT_TRUE(p = cut(deep)) << all(deep);
    EXPECT_NEAR(p->length, 1, 0.06);
    // It is in the last of the levels: 3, 6 and 9.
    const auto& moves = deep.path.stations[0].moves;
    ASSERT_GT(p->move, 0);
    const double low = moves[std::min(moves.size() - 1, static_cast<std::size_t>(std::ceil(p->move)))].to.z;
    EXPECT_LT(low, -8.1);
    // A tenth and less is not worth a word.
    EXPECT_EQ(cut(one(mill(10), pocket(30.05, 20, 8))), nullptr);
    EXPECT_NE(cut(one(mill(10), pocket(30.2, 20, 8))), nullptr);
    // It is meant.
    Operation o = pocket(31.5, 20, 9);
    o.mayCutPart = true;
    const auto meant = one(mill(10), o);
    EXPECT_TRUE(meant.problems.empty()) << all(meant);
    // Without a model there is nothing to check against.
    Job j = plate({mill(10)}, {pocket(31.5, 20, 9)});
    j.finished[0] = nullptr;
    EXPECT_TRUE(calculate(j)[0].problems.empty());
}
TEST(Finished, OnlyTheOperationThatDoesIt) {
    const auto r = calculate(plate({mill(10), drill(10)}, {pocket(31, 20, 8), [] { Operation o = pocket(31, 20, 8); o.finishStock = 0; return o; }(), [] { Operation o = hole(40, 30, 12); o.toolId = 1; return o; }()}));
    EXPECT_NE(cut(r[0]), nullptr);
    EXPECT_EQ(cut(r[1]), nullptr) << all(r[1]); // the same once more takes nothing
    EXPECT_EQ(cut(r[2]), nullptr) << all(r[2]);
}
TEST(Finished, Holes) {
    // The bottom is drawn flat, and the point of the drill goes deeper.
    const auto r = one(drill(10), hole(40, 30, 12));
    EXPECT_TRUE(r.problems.empty()) << all(r);
    const Problem* p = nullptr;
    const auto deep = one(drill(10), hole(40, 30, 13));
    ASSERT_TRUE(p = cut(deep)) << all(deep);
    EXPECT_NEAR(p->length, 1, 0.06);
    const auto wide = one(drill(11), hole(40, 30, 12));
    ASSERT_TRUE(p = cut(wide)) << all(wide);
    EXPECT_NEAR(p->length, 0.5, 0.06);
    const auto there = one(drill(8), hole(-40, 30, 22));
    EXPECT_TRUE(there.problems.empty()) << all(there);
    const auto beside = one(drill(8), hole(-39, 30, 22));
    ASSERT_TRUE(p = cut(beside)) << all(beside);
    EXPECT_NEAR(p->length, 1, 0.06);
    const auto missing = one(drill(8), hole(0, 33, 10));
    ASSERT_TRUE(p = cut(missing)) << all(missing); // there is no hole there
    EXPECT_GT(p->length, 3.5);
}
TEST(Finished, AChamferThatIsNotDrawn) {
    Tool t = mill(12, MillForm::Chamfer);
    t.mill.angle = 90;
    t.mill.tip = 0;
    Operation o;
    o.process = Process::MillContour;
    o.depth = 1;
    o.depthOfCut = 4;
    o.clearance = 3;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.mill.chamfer = 1;
    o.mill.chamferBelow = 0.5;
    o.line = rectangleOf(-50, -40, 50, 40);
    const auto r = one(t, o);
    EXPECT_TRUE(r.problems.empty()) << all(r);
    ASSERT_EQ(r.path.notes.size(), 1u) << all(r);
    EXPECT_NE(r.path.notes[0].find("chamfer is larger"), std::string::npos);
    // One that is too wide by far is no chamfer.
    o.mill.chamferBelow = 0.5;
    o.line = rectangleOf(-47, -37, 47, 37);
    o.mill.chamfer = 1;
    EXPECT_NE(cut(one(t, o)), nullptr) << all(one(t, o));
    // On the edge of a hole of 8, with a countersink that is 10 wide.
    const auto sink = one(t, hole(-40, 30, 5));
    EXPECT_TRUE(sink.problems.empty()) << all(sink);
    ASSERT_EQ(sink.path.notes.size(), 1u) << all(sink);
    EXPECT_NE(sink.path.notes[0].find("chamfer is larger"), std::string::npos);
    EXPECT_NE(cut(one(t, hole(0, 33, 6.5))), nullptr); // there is no hole there
}
TEST(Finished, ARoundingThatIsNotDrawn) {
    Tool t = mill(12, MillForm::CornerRound);
    t.mill.corner = 2;
    Operation o;
    o.process = Process::MillContour;
    o.depth = 2;
    o.depthOfCut = 4;
    o.clearance = 3;
    o.rpm = 3000;
    o.mill.feed = 600;
    o.mill.plungeFeed = 200;
    o.line = rectangleOf(-50, -40, 50, 40);
    const auto r = one(t, o);
    EXPECT_TRUE(r.problems.empty()) << all(r);
    ASSERT_EQ(r.path.notes.size(), 1u) << all(r);
    EXPECT_NE(r.path.notes[0].find("rounding is larger"), std::string::npos);
}
TEST(Finished, CentreHolesThatAreNotDrawn) {
    Tool t = drill(2);
    t.centre = "A";
    t.pilotLength = 2.5;
    t.bodyDiameter = 5;
    const double cone = t.centreProfile().back().z;
    for (const double depth : {2.7, 4.7}) {
        const auto r = one(t, hole(0, 33, depth));
        EXPECT_TRUE(r.problems.empty()) << all(r);
        ASSERT_EQ(r.path.notes.size(), 1u) << all(r);
        EXPECT_NE(r.path.notes[0].find("centre hole is larger"), std::string::npos);
    }
    EXPECT_NE(cut(one(t, hole(0, 33, cone + 1))), nullptr);
    // In the centre line, on a shaft without a hole.
    Job j;
    j.partLength = 50;
    j.work.part = rectangle({-50, 0, 0, 30});
    j.work.stock = cylinderStock(50, 62, 0, 0, 0);
    j.finished[0] = finished(BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, {0, 0, 1}), 30, 50).Shape());
    j.tools = {t};
    Operation o;
    o.process = Process::Drill;
    o.depth = 4.7;
    o.clearance = 2;
    j.operations = {o};
    const auto r = calculate(j)[0];
    EXPECT_TRUE(r.problems.empty()) << all(r);
    EXPECT_TRUE(std::ranges::any_of(r.path.notes, [](const std::string& n) { return n.contains("centre hole is larger"); })) << all(r);
}
TEST(Finished, ReamersAndDrillsForThreads) {
    // The reamer has a lead, and it is the full diameter that goes to the bottom.
    Tool reamer = mill(10, MillForm::Reamer);
    Operation ream = hole(40, 30, 12);
    ream.toolId = 1;
    ream.mill.work = HoleWork::Ream;
    const auto run = [&](double depth) { ream.depth = depth; return calculate(plate({drill(9.8), reamer}, {hole(40, 30, 12), ream}))[1]; };
    ASSERT_GT(tipLength(reamer), 0.2);
    EXPECT_TRUE(run(12).problems.empty()) << all(run(12));
    const Problem* p = nullptr;
    const auto deep = run(13);
    ASSERT_TRUE(p = cut(deep)) << all(deep);
    EXPECT_NEAR(p->length, 1, 0.06);
    // M24, M20 and M36: the hole is drawn with the smallest diameter of the thread.
    for (const auto& [drawn, drilled] : {std::pair{20.752, 21.0}, {17.294, 17.5}, {31.670, 32.0}}) {
        const TopoDS_Shape s = *cad::combine(*cad::box(100, 80, 20, {-50, -40, -20}), BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -25}, {0, 0, 1}), drawn / 2, 40).Shape(), cad::Boolean::Cut);
        for (const double more : {0.0, 1.0}) {
            Job j = plate({drill(drilled + more)}, {hole(0, 0, 21)});
            j.finished[0] = finished(s);
            const auto r = calculate(j)[0];
            EXPECT_EQ(cut(r) != nullptr, more > 0) << drilled + more << all(r);
        }
    }
}
TEST(Finished, InTheCentreLine) {
    // A shaft of 60, 50 long, with a hole of 20 that is 30 deep.
    const TopoDS_Shape s = *cad::combine(BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -50}, {0, 0, 1}), 30, 50).Shape(), BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -30}, {0, 0, 1}), 10, 40).Shape(), cad::Boolean::Cut);
    Job j;
    j.partLength = 50;
    j.work.part = subtract(rectangle({-50, 0, 0, 30}), rectangle({-30, 1, -1, 10}));
    j.work.stock = cylinderStock(50, 62, 0, 0, 20);
    j.finished[0] = finished(s);
    const auto at = [&](double d, double depth, bool missing = false) {
        Job k = j;
        k.tools = {drill(d)};
        Operation o;
        o.process = Process::Drill;
        o.depth = depth;
        o.clearance = 2;
        k.operations = {o};
        if (missing) k.finished[0] = nullptr;
        return calculate(k)[0];
    };
    EXPECT_TRUE(at(20, 30).problems.empty()) << all(at(20, 30));
    EXPECT_TRUE(at(18, 30).problems.empty()) << all(at(18, 30));
    const Problem* p = nullptr;
    const auto wide = at(22, 30), deep = at(20, 33);
    ASSERT_TRUE(p = cut(wide)) << all(wide);
    EXPECT_NEAR(p->length, 1, 0.05);
    ASSERT_TRUE(p = cut(deep)) << all(deep);
    EXPECT_NEAR(p->length, 3, 0.05);
    const auto& moves = deep.path.moves;
    EXPECT_NEAR(positionAt(deep.path, p->move).z + tipLength(drill(20)), -30.1, 0.05) << moves.size();
    const auto thin = at(12, 39); // the whole depth is told, also when that is more than the radius
    ASSERT_TRUE(p = cut(thin)) << all(thin);
    EXPECT_NEAR(p->length, 9, 0.05);
    // There is a hole already, and then the tip takes nothing.
    j.work.stock = subtract(j.work.stock, rectangle({-51, 1, 0, 7}));
    j.work.part = subtract(j.work.part, rectangle({-51, 1, 0, 7}));
    EXPECT_TRUE(at(20, 30).problems.empty()) << all(at(20, 30));
    const auto after = at(20, 33);
    ASSERT_TRUE(p = cut(after)) << all(after);
    EXPECT_NEAR(p->length, 3, 0.05);
    EXPECT_TRUE(at(22, 33, true).problems.empty()); // it is drawn, and the hole may not be drawn yet
}
TEST(Finished, FromBothSpindles) {
    // The pocket is on the side that the second spindle sees.
    Job j = plate({mill(10)}, {pocket(31.5, 20, 8)});
    j.machine = integrexMachine();
    j.second = j.work;
    j.secondLength = 20;
    j.blocks[1] = j.blocks[0];
    j.operations[0].side = Side::Sub;
    std::swap(j.finished[0], j.finished[1]);
    const auto r = calculate(j);
    ASSERT_TRUE(r[0].error.empty()) << r[0].error;
    EXPECT_NE(cut(r[0]), nullptr) << all(r[0]);
    j.operations[0] = pocket(30, 20, 8);
    j.operations[0].side = Side::Sub;
    EXPECT_EQ(cut(calculate(j)[0]), nullptr);
}
TEST(Finished, TheTrianglesAreMadeOnceAndOnlyWhenNeeded) {
    int made = 0;
    const auto model = std::make_shared<const FinishedModel>([&made] { ++made; return std::make_shared<const ModelMesh>(*cad::triangles(shape(), {}, 0.01)); });
    Job j = plate({mill(10)}, {pocket(30, 20, 8), pocket(30, 20, 8)});
    j.finished[0] = model;
    j.operations[0].mayCutPart = j.operations[1].mayCutPart = true;
    (void)calculate(j);
    EXPECT_EQ(made, 0);
    j.operations[0].mayCutPart = j.operations[1].mayCutPart = false;
    (void)calculate(j);
    (void)calculate(j);
    EXPECT_EQ(made, 1);
}
