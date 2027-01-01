#include "cad/triangles.hpp"
#include "core/milling.hpp"
#include "core/offset.hpp"
#include "core/progress.hpp"
#include "core/turning.hpp"
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <gtest/gtest.h>
#include <mutex>
#include <set>
#include <thread>

using namespace nc;

namespace {
Tool tool(ToolKind kind, double d, MillForm form = MillForm::End) {
    Tool t;
    t.number = 1;
    t.kind = kind;
    if (kind == ToolKind::Mill) { t.diameter = d; t.setMillForm(form); }
    else { applyInsertCode(t, "CNMG 120412"); t.leadAngle = 95; t.style = "L"; }
    t.fitHolder();
    return t;
}
// A bar that is turned, and gets a bowl in the front: opened in thin layers, then roughed on the model, and milled over with a ball nose.
Job job() {
    Job j;
    j.machine = integrexMachine();
    j.partLength = 60;
    j.work = {cylinderStock(60, 50, 0, 0, 0), {}, cylinderStock(60, 60, 0, 1, 0)};
    j.tools = {tool(ToolKind::Outside, 0), tool(ToolKind::Mill, 10), tool(ToolKind::Mill, 8, MillForm::Ball)};
    Operation turn;
    turn.toolId = 0;
    turn.limits.zEnd = -50;
    Operation area;
    area.toolId = 1;
    area.depth = 8;
    area.clearance = 3;
    area.finishStock = 0;
    area.rpm = 3000;
    area.mill.feed = 600;
    area.mill.plungeFeed = 200;
    area.mill.plane = MillPlane::Front;
    const Point middle{0, 0};
    area.mill.shapes = {Profile{Segment{{12, 0}, {-12, 0}, middle, true}, Segment{{-12, 0}, {12, 0}, middle, true}}};
    Operation thin = area, levels = area;
    thin.process = Process::MillDynamic; thin.depth = thin.depthOfCut = 5; thin.mill.sideStep = 1;
    levels.process = Process::MillRough; levels.depthOfCut = 4; levels.mill.sideStep = 5;
    Operation bowl = area;
    bowl.process = Process::Mill3D;
    bowl.toolId = 2;
    bowl.model = 7;
    bowl.depthOfCut = bowl.mill.sideStep = 2;
    bowl.mill.shapes.clear();
    bowl.mill.height = MillTop::Auto;
    const auto body = BRepAlgoAPI_Cut(BRepPrimAPI_MakeCylinder(gp_Ax2({0, 0, -60}, gp_Dir(0, 0, 1)), 25, 60).Shape(), BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, 8), 20).Shape()).Shape();
    const auto mesh = std::make_shared<const ModelMesh>(*cad::triangles(body, {}, 0.02));
    bowl.mill.faceCount = mesh->faceCount;
    levels.model = 7;
    levels.mill.area = RoughArea::Model;
    levels.mill.shapes.clear();
    levels.mill.height = MillTop::Auto;
    levels.mill.faceCount = mesh->faceCount;
    levels.mill.stepUp = 0;
    levels.finishStock = levels.mill.floorStock = 0.2;
    j.models.push_back({7, Side::Main, mesh});
    j.operations = {turn, thin, levels, bowl};
    return j;
}
double seconds(std::chrono::steady_clock::time_point since) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count(); }
} // namespace

TEST(Progress, APartOfAPartIsAPartOfTheWhole) {
    Progress p;
    tell(0.5); // no one listens
    EXPECT_EQ(p.done(), 0);
    {
        const Telling all(Teller{&p, 0, 1});
        tell(0.1);
        EXPECT_DOUBLE_EQ(p.done(), 0.1);
        {
            const Telling half(0.2, 0.7);
            tell(0.5);
            EXPECT_DOUBLE_EQ(p.done(), 0.45);
            { const Telling quiet(Teller{}); tell(1.0); }
            EXPECT_DOUBLE_EQ(p.done(), 0.45);
            tell(0.1); // it never goes back
            EXPECT_DOUBLE_EQ(p.done(), 0.45);
        }
        EXPECT_DOUBLE_EQ(p.done(), 0.7);
        std::set<double> seen;
        std::mutex m;
        const Telling rest(0.7, 0.9);
        inParallel(10, [&](int) { tell(1.0); const std::scoped_lock lock(m); seen.insert(p.done()); });
        EXPECT_LE(*seen.rbegin(), 0.9 + 1e-12);
        EXPECT_DOUBLE_EQ(p.done(), 0.9);
    }
    EXPECT_DOUBLE_EQ(p.done(), 1);
}
TEST(Progress, WhatIsNotWantedAnyMoreStops) {
    Progress p;
    const Telling all(Teller{&p, 0, 1});
    std::atomic<int> count{0};
    EXPECT_THROW(inParallel(1000, [&](int i) { ++count; if (i == 3) p.stop(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }), Progress::Stopped);
    EXPECT_LT(count, 900);
    EXPECT_THROW(tell(1.0), Progress::Stopped);
}
// The bar goes from one end to the other and never back, and the answer is the same as when no one looks.
TEST(Progress, FollowsACalculation) {
    const Job j = job();
    Progress p;
    std::atomic<bool> over{false};
    std::vector<double> dots;
    std::vector<int> operations;
    std::thread look([&] { while (!over) { dots.push_back(p.done()); operations.push_back(p.operation()); std::this_thread::sleep_for(std::chrono::milliseconds(2)); } });
    const auto r = calculate(j, &p);
    over = true;
    look.join();
    const auto same = calculate(j);
    ASSERT_EQ(r.size(), 4u);
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_EQ(r[i].error, "") << i;
        EXPECT_EQ(r[i].problems, same[i].problems) << i;
        EXPECT_EQ(r[i].path.moves.size(), same[i].path.moves.size()) << i;
        EXPECT_EQ(millMoves(r[i].path), millMoves(same[i].path)) << i;
        ASSERT_EQ(!r[i].solidAfter, !same[i].solidAfter) << i;
        if (r[i].solidAfter) { EXPECT_DOUBLE_EQ(r[i].solidAfter->volume(), same[i].solidAfter->volume()) << i; }
    }
    EXPECT_TRUE(std::ranges::is_sorted(dots));
    EXPECT_TRUE(std::ranges::is_sorted(operations));
    EXPECT_EQ(p.done(), 1);
    EXPECT_EQ(p.operation(), 3);
    ASSERT_EQ(p.took.size(), 4u);
    for (const auto& e : p.took) EXPECT_GT(e.path, 0);
    for (const auto& e : p.took) EXPECT_GT(e.trying, 0);
    EXPECT_GT(std::set(dots.begin(), dots.end()).size(), 20u);
    // The next time the parts are as they were measured. An operation that is off takes no part of it.
    Job less = j;
    less.operations[1].off = true;
    Progress q;
    q.expected = {{1, 0}, {}, {1, 0}, {1, 1}};
    over = false;
    std::thread follow([&] {
        while (!over) {
            const int from = q.operation();
            const double done = q.done();
            if (from == 3) { EXPECT_GE(done, 0.499); }
            if (q.operation() < 3) { EXPECT_LE(done, 0.501); }
            if (q.operation() < 2) { EXPECT_LE(done, 0.251); }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    calculate(less, &q);
    over = true;
    follow.join();
    EXPECT_EQ(q.done(), 1);
    EXPECT_EQ(q.took[1].trying, 0);
}
// Also where the heights are typed, the heights are followed one by one, and not only the first look at the model.
TEST(Progress, FollowsRoughingWithTypedHeights) {
    Job j = job();
    j.operations = {j.operations[0], j.operations[2]};
    auto& m = j.operations[1].mill;
    m.height = MillTop::Own;
    j.operations[1].depthOfCut = 1.5;
    Progress p;
    p.expected = {{}, {1, 1}}; // the toolpath is the first half of the roughing
    std::atomic<bool> over{false};
    std::set<double> dots;
    std::thread look([&] { while (!over) { dots.insert(p.done()); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } });
    const auto r = calculate(j, &p);
    over = true;
    look.join();
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[1].error, "");
    EXPECT_GT(millMoves(r[1].path), 10);
    EXPECT_GT(std::ranges::count_if(dots, [](double d) { return d > 0.1 && d < 0.45; }), 3);
}
TEST(Progress, ACalculationCanBeStoppedAnywhere) {
    const Job j = job();
    const auto from = std::chrono::steady_clock::now();
    calculate(j);
    const double whole = seconds(from);
    for (const double at : {0.0, 0.2, 0.5, 0.8}) {
        Progress p;
        std::atomic<double> stopped{0};
        std::thread stop([&] { while (p.done() < at) std::this_thread::yield(); p.stop(); stopped = seconds(from); });
        EXPECT_THROW(calculate(j, &p), Progress::Stopped) << at;
        const double end = seconds(from);
        stop.join();
        EXPECT_LT(end - stopped, 0.5 * whole) << at;
    }
}
