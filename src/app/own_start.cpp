#include "own_start.hpp"
#include "dialogs.hpp"
#include "document.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
bool sided(Process p) { return p == Process::Rough || p == Process::Contour || p == Process::Groove || p == Process::Thread; } // other values inside than outside
bool same(const Operation& o, Process p, Approach a) { return o.process == p && (!sided(p) || o.approach == a); }
QString fileIn(const QString& folder) { return folder + "/own-start.ncamstart"; }
// All of them; empty when there is no file.
std::expected<std::vector<ProcessTile>, QString> all(const QString& folder) {
    const QString file = fileIn(folder);
    if (!QFileInfo::exists(file)) return std::vector<ProcessTile>{};
    Document d;
    if (const QString e = d.load(file); !e.isEmpty()) return std::unexpected(Text::tr("Your start values cannot be read: %1").arg(QDir::toNativeSeparators(file) + ": " + e));
    return d.state().processes;
}
QString write(const QString& folder, std::vector<ProcessTile> list) {
    if (!QDir().mkpath(folder)) return Text::tr("The folder for process groups cannot be made: %1").arg(folder);
    for (std::size_t i = 0; i < list.size(); ++i) list[i].tile = static_cast<int>(i) + 1;
    Document d;
    d.edit({}, [&](State& s) { s = State{}; s.processes = std::move(list); });
    return d.save(fileIn(folder));
}
} // namespace

bool canStartAs(Process p) { return p != Process::Code; }
QString startName(Process p, Approach a) { return sided(p) ? processName(p) + ", " + approachName(a) : processName(p); }
QString keepStart(const QString& folder, const Operation& o, double clearance) {
    auto list = all(folder);
    if (!list) return list.error();
    std::erase_if(*list, [&](const ProcessTile& p) { return same(p.op, o.process, o.approach); });
    Operation plain;
    plain.process = o.process;
    plain.approach = o.approach;
    startAs(plain, o, {});
    plain.coolants = o.coolants;
    if (std::abs(o.clearance - clearance) < 1e-9) plain.clearance = -1; // the one in the document, also in another part
    list->push_back({0, true, false, plain});
    return write(folder, std::move(*list));
}
QString forgetStart(const QString& folder, Process p, Approach a) {
    auto list = all(folder);
    if (!list) return list.error();
    std::erase_if(*list, [&](const ProcessTile& q) { return same(q.op, p, a); });
    return write(folder, std::move(*list));
}
std::expected<std::optional<Operation>, QString> ownStart(const QString& folder, Process p, Approach a) {
    const auto list = all(folder);
    if (!list) return std::unexpected(list.error());
    const auto i = std::ranges::find_if(*list, [&](const ProcessTile& q) { return same(q.op, p, a); });
    return i == list->end() ? std::nullopt : std::optional(i->op);
}
void startAs(Operation& to, const Operation& from, const std::vector<CoolantType>& coolants) {
    const auto take = [&](auto... f) { ((to.*f = from.*f), ...); };
    const auto milled = [&](auto... f) { ((to.mill.*f = from.mill.*f), ...); };
    using O = Operation;
    using M = Milling;
    // Another machine can have other kinds of coolant. Then it is the ones that the machine starts with.
    std::vector<CoolantUse> known;
    for (const CoolantUse& c : from.coolants) if (const auto i = std::ranges::find(coolants, c.id, &CoolantType::id); i != coolants.end())
        known.push_back({c.id, c.level.empty() || std::ranges::any_of(i->levels, [&](const CoolantLevel& l) { return l.name == c.level; }) ? c.level : i->standardLevel});
    if (from.coolants.empty() || !known.empty()) to.coolants = std::move(known);
    if (from.clearance >= 0) take(&O::clearance);
    if (mills(to.process)) { milled(&M::toolCheck, &M::smooth, &M::smoothLevel); if (from.mill.toolCheck) milled(&M::checkTolerance); }
    if (choosesWay(to.process)) { // own points are places on that part
        take(&O::entry, &O::exit);
        for (const auto way : {&O::wayIn, &O::wayOut}) if ((from.*way).kind != WayKind::Points) to.*way = {(from.*way).kind, {}};
    }
    switch (to.process) {
    case Process::Rough: take(&O::depthOfCut, &O::pullOff, &O::finishPass, &O::roughStyle, &O::bothWays, &O::rampLayers, &O::roundFeed, &O::insertChange, &O::insertLength, &O::insertTime, &O::rollRadius, &O::thinChips, &O::firstFeed); [[fallthrough]];
    case Process::Contour:
        take(&O::finishStock, &O::xStock, &O::zStock, &O::undercuts, &O::chipBreak, &O::chipLength, &O::chipRetract, &O::corners, &O::cornerSize);
        if (to.process == Process::Contour) take(&O::cuts, &O::cutStep, &O::springCuts, &O::measure);
        break;
    case Process::Groove: take(&O::finishStock, &O::xStock, &O::zStock, &O::finishPass, &O::grooveRough, &O::grooveFinish, &O::grooveStock, &O::zigzag, &O::peck, &O::peckFull, &O::peckFirst, &O::peckRetract, &O::firstFeed, &O::thinChips); break;
    case Process::Thread: take(&O::threadAllowance, &O::springPasses, &O::threadCycle, &O::flankInfeed, &O::threadRunOut, &O::threadRunIn, &O::smallestCut, &O::flankFree); break;
    case Process::Drill: take(&O::peck, &O::peckShort, &O::peckRetract); break;
    case Process::CutOff: take(&O::peck, &O::slowLast, &O::slowFeed, &O::slowRpm, &O::edgeBreak); break;
    case Process::Transfer: take(&O::pressDistance, &O::pressFeed, &O::thrust); break;
    case Process::Holes:
        take(&O::peck);
        milled(&M::dwell, &M::climb, &M::depthOfHole, &M::pastHole);
        if (startsInHole(from.mill.work) || from.mill.work == HoleWork::Spiral) milled(&M::work); // the others belong to the tool
        break;
    case Process::MillContour:
        take(&O::finishStock, &O::entry, &O::exit);
        milled(&M::climb, &M::floorStock, &M::lastCut, &M::spiral, &M::sideCuts, &M::sideStep, &M::nullCuts, &M::overlap, &M::roundCorners, &M::compensation, &M::innerFeed, &M::finishCut, &M::finishStep, &M::finishWhole, &M::depthFirst, &M::bothWays, &M::loopCorners);
        break;
    case Process::MillDynamic: take(&O::thinChips); [[fallthrough]];
    case Process::MillRough:
        take(&O::finishStock);
        if (to.process == Process::MillRough) take(&O::entry, &O::exit);
        if (from.mill.entry != RoughEntry::Hole) milled(&M::entry); // the hole is a place on that part
        if (from.mill.area != RoughArea::Face || from.mill.way != RoughWay::Rows) milled(&M::way); // a face mill chose that
        milled(&M::climb, &M::floorStock, &M::lastCut, &M::overlap, &M::minRadius, &M::lift, &M::border, &M::leftOver, &M::innerFeed, &M::roundCorners);
        milled(&M::slotFeed, &M::cornerFeed, &M::ringRadius, &M::rollIn, &M::holderClear, &M::stepFeed, &M::leastStep, &M::circles, &M::bothWays, &M::evenFeed, &M::firstMore, &M::stayDown);
        break;
    case Process::MillThread: milled(&M::evenChip, &M::sideCuts, &M::nullCuts, &M::compensation, &M::innerFeed); break;
    case Process::Mill3D:
        take(&O::finishStock, &O::entry, &O::exit);
        milled(&M::climb, &M::surface, &M::way, &M::steep, &M::overlap, &M::border, &M::leftOver);
        break;
    case Process::Code: break;
    }
}
void startAfterTool(Operation& to, const Operation& from, const Tool& t) {
    const bool edge = t.milling() && (t.mill.form == MillForm::Chamfer || t.mill.form == MillForm::CornerRound);
    switch (to.process) {
    case Process::Groove: to.depthOfCut = grooveLayer(to.grooveRough, t.width); break;
    case Process::MillContour:
        if (edge) { // what is left for a later cut is not for the tool that breaks the edge
            to.finishStock = to.mill.floorStock = to.mill.lastCut = 0;
            to.mill.sideCuts = 1;
            to.mill.spiral = false;
        } else if (to.mill.sideCuts > 1) to.mill.sideStep = std::min(to.mill.sideStep, 0.5 * t.largest()); // it can have been a wider tool
        break;
    case Process::MillThread: to.mill.sideCuts = from.mill.sideCuts; break;
    case Process::Mill3D: to.entry.radius = from.entry.radius; to.exit.radius = from.exit.radius; break;
    default: break;
    }
}
