// What was calculated before is kept: only the operation that was changed is calculated again.
#include "core/milling.hpp"
#include "core/progress.hpp"
#include "core/simulate.hpp"
#include "core/solid.hpp"
#include "core/turning.hpp"
#include <algorithm>
#include <gtest/gtest.h>

using namespace nc;

namespace {
Tool tool(ToolKind kind, double d = 0) {
    Tool t;
    t.number = kind == ToolKind::Mill ? 2 : 1;
    t.kind = kind;
    if (kind == ToolKind::Mill) { t.diameter = d; t.setMillForm(MillForm::End); }
    else { applyInsertCode(t, "CNMG 120408"); t.leadAngle = 95; t.style = "L"; }
    t.fitHolder();
    return t;
}
Operation pocket(double x, double depth) {
    Operation o;
    o.process = Process::MillRough;
    o.toolId = 1;
    o.depth = depth; o.depthOfCut = 2; o.clearance = 3; o.finishStock = 0; o.rpm = 3000;
    o.mill.feed = 600; o.mill.plungeFeed = 200; o.mill.sideStep = 5;
    o.mill.plane = MillPlane::Front;
    const Point a{x + 9, 0}, b{x - 9, 0}, c{x, 0};
    o.mill.shapes = {Profile{Segment{a, b, c, true}, Segment{b, a, c, true}}};
    return o;
}
// A bar that is turned in two operations, and then gets a pocket that is made deeper, all at the main spindle.
Job job() {
    Job j;
    j.machine = integrexMachine();
    j.partLength = 60;
    j.work = {cylinderStock(60, 50, 0, 0, 0), {}, cylinderStock(60, 60, 0, 1, 0)};
    j.tools = {tool(ToolKind::Outside), tool(ToolKind::Mill, 8)};
    Operation rough;
    rough.toolId = 0; rough.finishStock = 0.5; rough.limits.zEnd = -50;
    Operation finish = rough;
    finish.process = Process::Contour; finish.finishStock = 0;
    j.operations = {rough, finish, pocket(0, 4), pocket(0, 8)};
    for (int i = 0; Operation& o : j.operations) o.tile = ++i;
    return j;
}
std::vector<OperationResult> next(const Job& before, const std::vector<OperationResult>& results, const Job& now, bool all = false) { return calculate(now, nullptr, {before, results}, all); }
std::string kept(const std::vector<OperationResult>& r) { std::string s; for (const auto& o : r) s += o.outdated ? (o.kept ? 'o' : 'O') : o.kept ? 'k' : 'N'; return s; } // N = calculated now, and O when what it came from is outdated
void expectSame(const std::vector<OperationResult>& a, const std::vector<OperationResult>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(a[i].error, b[i].error);
        EXPECT_EQ(a[i].stockAfter, b[i].stockAfter);
        EXPECT_EQ(a[i].before, b[i].before);
        EXPECT_EQ(a[i].path.notes, b[i].path.notes);
        EXPECT_EQ(a[i].problems.size(), b[i].problems.size());
        EXPECT_EQ(a[i].cuttingTime, b[i].cuttingTime);
        ASSERT_EQ(a[i].path.moves.size(), b[i].path.moves.size());
        for (std::size_t k = 0; k < a[i].path.moves.size(); ++k) EXPECT_EQ(a[i].path.moves[k].to, b[i].path.moves[k].to);
        ASSERT_EQ(a[i].path.stations.size(), b[i].path.stations.size());
        for (std::size_t k = 0; k < a[i].path.stations.size(); ++k) EXPECT_EQ(a[i].path.stations[k].moves.size(), b[i].path.stations[k].moves.size());
        EXPECT_EQ(a[i].stocks, b[i].stocks);
        EXPECT_EQ(a[i].held, b[i].held);
        ASSERT_EQ(!a[i].solidAfter, !b[i].solidAfter);
        if (a[i].solidAfter) EXPECT_TRUE(a[i].solidAfter->sameAs(*b[i].solidAfter));
    }
}
} // namespace

TEST(Kept, NothingIsCalculatedForAComment) {
    const Job j = job();
    const auto r = calculate(j);
    for (const auto& o : r) ASSERT_EQ(o.error, "");
    EXPECT_EQ(kept(r), "NNNN");
    Job k = j;
    k.operations[1].comment = "FINISH";
    k.operations[2].coolants = {{"flood", ""}};
    k.tools[0].comment = "the best one";
    const auto s = next(j, r, k);
    EXPECT_EQ(kept(s), "kkkk");
    expectSame(s, r);
}
TEST(Kept, OnlyTheChangedOneIsCalculated) {
    const Job j = job();
    const auto r = calculate(j);
    Job k = j;
    k.operations[3].mill.feed = 500; // the last one
    EXPECT_EQ(kept(next(j, r, k)), "kkkN");
    k = j;
    k.operations[0].feed *= 0.9; // the stock after it is the same, so what follows still holds
    EXPECT_EQ(kept(next(j, r, k)), "Nkkk");
    k = j;
    k.operations[2].depth = 5; // what follows is kept as it was, and is told to be outdated
    const auto s = next(j, r, k);
    EXPECT_EQ(kept(s), "kkNo");
    EXPECT_EQ(s[3].path.stations.size(), r[3].path.stations.size());
    // Back again: everything that was there still holds.
    EXPECT_EQ(kept(next(k, s, j)), "kkNk");
    // And when it is asked for, it is the same as from the start.
    const auto all = next(k, s, k, true);
    EXPECT_EQ(kept(all), "kkkN");
    expectSame(all, calculate(k));
}
TEST(Kept, WorkAfterAnOutdatedOperationIsOutdatedToo) {
    const Job j = job();
    const auto r = calculate(j);
    Job k = j;
    k.operations[0].finishStock = 1;
    const auto s = next(j, r, k);
    EXPECT_EQ(kept(s), "Nooo");
    Job m = k;
    m.operations[3].depth = 9;
    const auto t = next(k, s, m);
    EXPECT_EQ(kept(t), "kooO");
    const auto all = next(m, t, m, true);
    EXPECT_EQ(std::ranges::count_if(all, &OperationResult::outdated), 0);
    expectSame(all, calculate(m));
}
TEST(Kept, AnotherStockOrMachineOutdatesAll) {
    const Job j = job();
    const auto r = calculate(j);
    Job k = j;
    k.work.stock = cylinderStock(60, 64, 0, 1, 0);
    const auto s = next(j, r, k);
    EXPECT_EQ(kept(s), "oooo");
    EXPECT_EQ(kept(next(k, s, j)), "kkkk");
    // Still outdated when something else is done afterwards.
    Job m = k;
    m.operations[1].comment = "x";
    EXPECT_EQ(kept(next(k, s, m)), "oooo");
    expectSame(next(k, s, k, true), calculate(k));
    k = j;
    k.machine.coolants.clear(); // only for the program
    EXPECT_EQ(kept(next(j, r, k)), "kkkk");
    k.machine.rapid /= 2;
    EXPECT_EQ(kept(next(j, r, k)), "oooo");
}
TEST(Kept, MovedRemovedAndNewOperations) {
    const Job j = job();
    const auto r = calculate(j);
    Job k = j;
    k.operations.erase(k.operations.begin() + 1);
    EXPECT_EQ(kept(next(j, r, k)), "koo");
    k = j;
    k.operations[1].off = true;
    EXPECT_EQ(kept(next(j, r, k)).substr(2), "oo");
    k = j;
    k.operations.push_back(pocket(0, 10));
    EXPECT_EQ(kept(next(j, r, k)), "kkkkN");
    k = j;
    std::swap(k.operations[2], k.operations[3]);
    EXPECT_EQ(kept(next(j, r, k)), "kkoo");
    k = j;
    k.tools[1].diameter = 6; // both pockets have this tool
    EXPECT_EQ(kept(next(j, r, k)), "kkNN");
}
TEST(Kept, EachSpindleIsOnItsOwn) {
    Job j = job();
    j.second = {cylinderStock(40, 50, 0, 0, 0), {}, cylinderStock(40, 60, 0, 1, 0)};
    j.secondLength = 40;
    Operation there = j.operations[0];
    there.side = Side::Sub; there.limits.zEnd = -20; there.tile = 5;
    j.operations.push_back(there);
    const auto r = calculate(j);
    EXPECT_EQ(r[4].error, "");
    Job k = j;
    k.operations[2].depth = 5;
    EXPECT_EQ(kept(next(j, r, k)), "kkNok");
}
TEST(Kept, WhatWasDoneBeforeAStopIsKept) {
    const Job j = job();
    Progress p;
    p.stop();
    const auto r = calculate(j, &p, Earlier{}, true);
    ASSERT_EQ(r.size(), 4u);
    EXPECT_FALSE(r[3].from);
    EXPECT_NE(kept(next(j, r, j)).find('N'), std::string::npos);
    expectSame(next(j, r, j), calculate(j));
}
TEST(Kept, ResultsAreTheSameAfterTheFile) {
    Job j = job();
    j.chucking[0].on = true;
    auto r = calculate(j);
    const std::string bytes = packResults(j, r);
    const auto back = unpackResults(j, bytes);
    ASSERT_TRUE(back);
    expectSame(*back, r);
    EXPECT_EQ(kept(next(j, *back, j)), "kkkk");
    Job k = j;
    k.operations[3].depth = 9;
    expectSame(next(j, *back, k), calculate(k));
    // An outdated one is still outdated.
    k = j;
    k.operations[2].depth = 5;
    const auto s = next(j, r, k);
    EXPECT_EQ(kept(next(k, *unpackResults(k, packResults(k, s)), k)), "kkko");
    // What is cut short or wrong is not read.
    for (const std::size_t n : {std::size_t{0}, std::size_t{3}, bytes.size() / 3, bytes.size() - 1}) EXPECT_FALSE(unpackResults(j, std::string_view(bytes).substr(0, n)));
    for (std::size_t at = 8; at < bytes.size(); at += bytes.size() / 97) { std::string bad = bytes; bad[at] = static_cast<char>(bad[at] ^ 0x5a); (void)unpackResults(j, bad); }
    j.operations.pop_back();
    EXPECT_FALSE(unpackResults(j, bytes));
}
TEST(Kept, ATransferTakesItsStateAlong) {
    Job j = job();
    j.operations.resize(2);
    Operation over;
    over.process = Process::Transfer; over.transferW = -500; over.tile = 3;
    Operation there = j.operations[0];
    there.side = Side::Sub; there.limits.zEnd = -5; there.tile = 4;
    j.operations.push_back(over);
    j.operations.push_back(there);
    const auto r = calculate(j);
    Job k = j;
    k.operations[3].feed *= 0.5;
    EXPECT_EQ(kept(next(j, r, k)), "kkkN");
    expectSame(next(j, r, k), calculate(k));
    k = j;
    k.operations[1].limits.zEnd = -40;
    EXPECT_EQ(kept(next(j, r, k)), "kNoo");
    expectSame(next(k, next(j, r, k), k, true), calculate(k));
}
TEST(LeftBehind, RoughTellsAndTheFinishingCutTellsToo) {
    // 120 in front and 112 behind it, out of a bar of 130.
    Job j;
    j.machine = integrexMachine();
    j.partLength = 100;
    const Region part{{{0, 0}, {0, 60}, {-20, 60}, {-20, 56}, {-80, 56}, {-80, 62}, {-100, 62}, {-100, 0}}};
    j.work = {part, {}, cylinderStock(100, 130, 0, 0, 0)};
    j.tools = {tool(ToolKind::Outside)};
    j.tools[0].style = "J"; j.tools[0].insert = "D"; j.tools[0].tipAngle = 55; j.tools[0].leadAngle = 93; j.tools[0].fitHolder();
    Operation rough;
    rough.toolId = 0; rough.finishStock = 0.3; rough.limits.zEnd = -79;
    Operation finish = rough;
    finish.process = Process::Contour; finish.finishStock = 0;
    j.operations = {rough, finish};
    const auto has = [](const OperationResult& r, const char* what) { return std::ranges::any_of(r.path.notes, [&](const std::string& n) { return n.find(what) != std::string::npos; }); };
    auto r = calculate(j);
    ASSERT_EQ(r[0].error, "");
    EXPECT_TRUE(has(r[0], "behind a shoulder"));
    EXPECT_TRUE(has(r[1], "more than a finishing cut"));
    j.operations[0].undercuts = true;
    r = calculate(j);
    EXPECT_FALSE(has(r[0], "behind a shoulder"));
    EXPECT_FALSE(has(r[1], "more than a finishing cut"));
}
