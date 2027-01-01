#include "hole_recipe.hpp"
#include "core/catalog.hpp"
#include "core/milling.hpp"
#include "units.hpp"
#include <QCoreApplication>
#include <algorithm>
#include <cmath>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Recipe) };
const ThreadSize* sizeOf(const HoleWish& w) { return w.thread >= 0 && w.thread < static_cast<int>(threadSizes().size()) ? &threadSizes()[static_cast<std::size_t>(w.thread)] : nullptr; }
double coreOf(const ThreadSize& z) { return z.major - z.pitch; } // what is drilled before a tap
bool straight(const ThreadSize& z) { return z.form == ThreadForm::Metric || z.form == ThreadForm::Unified || z.form == ThreadForm::Whitworth; }
bool tapOf(const Tool& t, const ThreadSize& z) { return t.milling() && t.rotation == Rotation::Cw && threadShape(t.threadForm).taper == 0 && t.mill.form == MillForm::Tap && std::abs(t.largest() - z.major) < 0.02 && std::abs(t.pitchMax - z.pitch) < 0.002; }
bool threadMillOf(const Tool& t, const ThreadSize& z) { return (t.mill.form == MillForm::ThreadSingle || threadShape(t.threadForm).taper == 0) && t.threadMill() && !t.mill.outside && z.pitch > t.pitchMin - 0.001 && z.pitch < t.pitchMax + 0.001 && threadShape(t.threadForm).lead == threadShape(z.form).lead && threadShape(t.threadForm).trail == threadShape(z.form).trail && t.diameter <= 0.95 * threadDiameterOf(z, true); }
bool drill(const Tool& t) { return t.kind == ToolKind::Drill && t.centre.empty(); }
bool reamerOf(const Tool& t, double d) { return t.milling() && (t.mill.form == MillForm::Reamer || t.mill.form == MillForm::BoringHead) && std::abs(t.largest() - d) < 0.006; }
// The one with the smallest number of those that `off` gives one for; -1 when there is none.
int best(const std::vector<Tool>& tools, const std::function<std::optional<double>(const Tool&)>& off) {
    int at = -1;
    double least = 0;
    for (int i = 0; i < static_cast<int>(tools.size()); ++i) if (const auto d = off(tools[static_cast<std::size_t>(i)]); d && (at < 0 || *d < least - 1e-9)) { at = i; least = *d; }
    return at;
}
// A drill a little narrower than the reamer.
bool beforeReamer(const Tool& t, double d) { return drill(t) && t.diameter >= d - std::max(0.35, 0.03 * d) && t.diameter <= d - 0.09; }
// Just as the tables have it, between the teeth or before the thread.
bool between(const ThreadSize& z, double d) { return std::abs(d - threadDiameterOf(z, true)) < 0.02; }
bool sure(const ThreadSize& z, double d) { return between(z, d) || std::abs(d - coreOf(z)) < 0.051; }
// How high the mouth of a hole `b` at `k` is, seen from the side that hole `h` is made from. Nothing when they are not on the same axis.
std::optional<double> mouthFrom(const HoleGroup& a, const Hole& h, const HoleGroup& b, const Hole& k) {
    if (a.plane != b.plane || std::abs(a.tilt - b.tilt) > 1e-3 || std::abs(h.x - k.x) > 1e-3) return {};
    const auto turned = [&](double by) { return std::abs(std::remainder(h.angle + by - k.angle, 360.0)) < 1e-3; };
    if (turned(0) && std::abs(h.y - k.y) < 1e-3) return b.top;
    if (a.plane == MillPlane::Around && b.through && turned(180) && std::abs(h.y + k.y) < 1e-3) return b.depth - b.top; // the other end of it
    return {};
}
QString named(const Tool& t) { return QStringLiteral("T%1 %2").arg(t.number).arg(QString::fromStdString(t.name)); }
} // namespace

QString holeKindName(HoleKind k) {
    switch (k) {
    case HoleKind::Skip: return Text::tr("Leave out");
    case HoleKind::Drill: return Text::tr("Drill");
    case HoleKind::Ream: return Text::tr("Drill and ream");
    case HoleKind::Tap: return Text::tr("Drill and tap");
    case HoleKind::MillThread: return Text::tr("Drill and mill a thread");
    case HoleKind::Round: return Text::tr("Mill in a spiral");
    }
    return {};
}
std::vector<int> threadsFor(const HoleGroup& g) {
    // A model has the diameter between the teeth, the one of the drill or the one of the thread.
    std::vector<std::pair<double, int>> fits;
    for (int i = 0; i < static_cast<int>(threadSizes().size()); ++i) {
        const ThreadSize& z = threadSizes()[static_cast<std::size_t>(i)];
        if (!straight(z)) continue;
        if (g.diameter <= 0) { fits.emplace_back(i, i); continue; } // a point can be any of them
        const double off = std::min(std::abs(g.diameter - threadDiameterOf(z, true)), std::abs(g.diameter - coreOf(z)));
        if (off < 0.12 * z.pitch) fits.emplace_back(off / z.pitch, i);
        else if (std::abs(g.diameter - z.major) < 0.01) fits.emplace_back(1, i);
    }
    // 6.8 is for M8, and not for the thread in inches that is a hundredth closer.
    std::ranges::stable_sort(fits, {}, [&](const std::pair<double, int>& f) { const ThreadSize& z = threadSizes()[static_cast<std::size_t>(f.second)]; return std::pair(g.diameter > 0 && !(z.form == ThreadForm::Metric && sure(z, g.diameter)), f.first); });
    std::vector<int> out;
    for (const auto& [off, i] : fits) out.push_back(i);
    return out;
}
namespace {
bool reaches(const Tool& t, double d) { return t.milling() && t.mill.form == MillForm::End && t.diameter >= d / 2 && t.diameter <= 0.85 * d; } // in a spiral, without leaving a pin in the middle
// What is made of a hole, from its diameter, what is around it and the tools there are.
void suggestKind(HoleWish& w, const std::vector<Tool>& tools, bool turns) {
    const HoleGroup& g = w.holes;
    const double d = g.diameter;
    const auto any = [&](auto what) { return std::ranges::any_of(tools, what); };
    const auto size = [](int i) -> const ThreadSize& { return threadSizes()[static_cast<std::size_t>(i)]; };
    const std::vector<int> threads = threadsFor(g);
    if (!threads.empty()) w.thread = threads[0];
    w.depth = g.depth;
    w.kind = HoleKind::Skip;
    if (w.behind || (turns && w.middle)) return; // the spindle turns the part for those in the middle
    w.kind = HoleKind::Drill;
    if (d <= 0) return;
    // The head of a screw is not deeper than it is wide, and flat at the bottom.
    if (w.inner > 0 && g.depth <= d + 1e-6) { w.kind = HoleKind::Round; return; }
    const bool exact = any([&](const Tool& t) { return drill(t) && std::abs(t.diameter - d) < 0.01; });
    if (any([&](const Tool& t) { return reamerOf(t, d); }) && (!exact || any([&](const Tool& t) { return beforeReamer(t, d); }))) { w.kind = HoleKind::Ream; return; }
    // A tap is for one thread. A thread mill makes nearly all of them, so then the hole has to be drawn with the thread in it.
    for (const int i : threads) if (sure(size(i), d) && any([&](const Tool& t) { return tapOf(t, size(i)); })) { w.kind = HoleKind::Tap; w.thread = i; return; }
    if (!threads.empty() && between(size(threads[0]), d) && any([&](const Tool& t) { return threadMillOf(t, size(threads[0])); })) { w.kind = HoleKind::MillThread; return; }
    if (w.inner > 0) { w.kind = HoleKind::Round; return; }
    if (exact) return;
    if (!threads.empty() && between(size(threads[0]), d)) { w.kind = HoleKind::Tap; return; } // no drill has such a diameter
    if (any([&](const Tool& t) { return reaches(t, d) && t.edgeLength >= g.depth; })) w.kind = HoleKind::Round;
}
} // namespace
std::vector<HoleWish> wishesFor(const FoundHoles& found, const std::vector<Tool>& tools, bool turns) {
    struct One { HoleWish w; int group; }; // one hole
    std::vector<One> ones;
    std::vector<std::pair<const HoleGroup*, Hole>> around;
    for (const auto* all : {&found.holes, &found.others}) for (const HoleGroup& g : *all) if (g.diameter > 0) for (const Hole& h : g.holes) around.emplace_back(&g, h);
    for (std::size_t i = 0; i < found.holes.size(); ++i) for (std::size_t k = 0; k < found.holes[i].holes.size(); ++k) {
        One o{{}, static_cast<int>(i)};
        HoleGroup& g = o.w.holes = found.holes[i];
        g.holes = {found.holes[i].holes[k]};
        g.from = {k < found.holes[i].from.size() ? found.holes[i].from[k] : ModelPart{}};
        // A hole through the part from the side is made from the side where it is wider.
        if (const double other = g.depth - g.top; g.plane == MillPlane::Around && g.through) {
            Hole from = g.holes[0];
            from.angle = from.angle < 180 ? from.angle + 180 : from.angle - 180;
            from.y = from.y == 0 ? 0 : -from.y;
            const auto over = [&](const Hole& h, double top) { return std::ranges::any_of(around, [&](const auto& a) { const auto at = mouthFrom(g, h, *a.first, a.second); return at && *at > top + 1e-3 && a.first->diameter > g.diameter + 1e-3; }); };
            if (!over(g.holes[0], g.top) && over(from, other)) { g.holes = {from}; g.top = other; g.rim = g.rimDiameter = 0; g.rounded = false; }
        }
        ones.push_back(std::move(o));
    }
    for (One& o : ones) {
        const HoleGroup& g = o.w.holes;
        const Hole& h = g.holes[0];
        o.w.middle = g.plane == MillPlane::Front && std::hypot(h.x, h.y) < 1e-3;
        double next = -1e300;
        for (const auto& [b, k] : around) if (const auto at = mouthFrom(g, h, *b, k)) {
            const bool narrower = b->diameter < g.diameter - 1e-3;
            if (*at > g.top + 1e-3) { o.w.under = std::max(o.w.under, b->diameter); o.w.behind |= narrower; }
            else if (*at < g.top - 1e-3 && narrower && g.depth > 0 && *at > g.top - g.depth - g.diameter / 2 - 0.05 && *at > next) { next = *at; o.w.inner = b->diameter; }
        }
    }
    // Holes that lie in the same way stay together. Those on top come first, so that the ones under them can tell which they are.
    std::vector<int> order, wishOf(ones.size(), -1);
    for (int i = 0; i < static_cast<int>(ones.size()); ++i) order.push_back(i);
    std::ranges::stable_sort(order, std::greater{}, [&](int i) { return ones[static_cast<std::size_t>(i)].w.holes.top; });
    std::vector<One> made;
    for (const int i : order) {
        One& o = ones[static_cast<std::size_t>(i)];
        for (const int k : order) if (k != i) if (const HoleGroup &a = o.w.holes, &b = ones[static_cast<std::size_t>(k)].w.holes; b.top > a.top + 1e-3) if (const auto at = mouthFrom(a, a.holes[0], b, b.holes[0]); at && *at == b.top && wishOf[static_cast<std::size_t>(k)] >= 0) o.w.above.push_back(wishOf[static_cast<std::size_t>(k)]);
        std::ranges::sort(o.w.above);
        const auto alike = std::ranges::find_if(made, [&](const One& m) { return m.group == o.group && m.w.holes.top == o.w.holes.top && m.w.above == o.w.above && m.w.under == o.w.under && m.w.inner == o.w.inner && m.w.behind == o.w.behind && m.w.middle == o.w.middle; });
        wishOf[static_cast<std::size_t>(i)] = static_cast<int>(alike - made.begin());
        if (alike == made.end()) { made.push_back(o); continue; }
        alike->w.holes.holes.push_back(o.w.holes.holes[0]);
        alike->w.holes.from.push_back(o.w.holes.from[0]);
    }
    // In the order they were found.
    std::vector<int> sorted, place(made.size());
    for (int i = 0; i < static_cast<int>(made.size()); ++i) sorted.push_back(i);
    std::ranges::stable_sort(sorted, {}, [&](int i) { return made[static_cast<std::size_t>(i)].group; });
    for (std::size_t i = 0; i < sorted.size(); ++i) place[static_cast<std::size_t>(sorted[i])] = static_cast<int>(i);
    std::vector<HoleWish> out;
    for (const int i : sorted) {
        HoleWish& w = out.emplace_back(std::move(made[static_cast<std::size_t>(i)].w));
        for (int& a : w.above) a = place[static_cast<std::size_t>(a)];
        suggestKind(w, tools, turns);
    }
    return out;
}
std::vector<std::vector<HoleStep>> holeSteps(const std::vector<HoleWish>& wishes, const HoleRules& rules, const std::vector<Tool>& tools, const FreshHole& fresh) {
    std::vector<std::vector<HoleStep>> out;
    const auto at = [&](int i) -> const Tool& { return tools[static_cast<std::size_t>(i)]; };
    for (const HoleWish& w : wishes) {
        std::vector<HoleStep>& steps = out.emplace_back();
        const HoleGroup& g = w.holes;
        const auto lack = [&](int phase, const QString& text, bool needed = true) { HoleStep s; s.phase = phase; s.text = text; s.needed = needed; steps.push_back(std::move(s)); };
        if (w.behind) lack(0, Text::tr("It is inside a narrower hole, so no tool gets to it from here."), w.kind != HoleKind::Skip);
        if (w.behind || w.kind == HoleKind::Skip) continue;
        const auto add = [&](int phase, Process p, int tool, const auto& set, bool needed = true) {
            HoleStep s;
            s.phase = phase;
            s.needed = needed;
            s.tool = tool;
            s.op = fresh(p, tool);
            Milling& m = s.op.mill;
            m.plane = g.plane; m.tilt = g.tilt; m.top = g.top; m.holes = g.holes; m.typedPlaces = false; m.modelChanged = false;
            m.from = std::ranges::any_of(g.from, [](const ModelPart& q) { return q.model > 0; }) ? g.from : std::vector<ModelPart>{};
            set(s.op);
            s.text = Text::tr("%1, depth %2").arg(named(at(tool)), lenUnit(s.op.depth));
            steps.push_back(std::move(s));
        };
        const bool threaded = w.kind == HoleKind::Tap || w.kind == HoleKind::MillThread;
        const ThreadSize* z = threaded ? sizeOf(w) : nullptr;
        if (w.depth <= 0) { lack(1, Text::tr("Type the depth. The drawing does not have it.")); continue; }
        if (threaded && !z) { lack(1, Text::tr("Choose the thread.")); continue; }
        if (!threaded && g.diameter <= 0) { lack(1, Text::tr("Type the diameter. A point has none.")); continue; }
        // Under a wider hole that is made here too, the drill goes in from the top, before the wide one is there.
        double top = g.top, face = g.top + g.rim; // the surface, over a chamfer that is drawn
        for (const int i : w.above) if (const HoleWish& o = wishes[static_cast<std::size_t>(i)]; o.kind != HoleKind::Skip && !o.behind && o.holes.top > top) { top = o.holes.top; face = top + o.holes.rim; }
        const double wide = threaded ? z->major : g.diameter, first = threaded ? coreOf(*z) : g.diameter; // what the drill makes

        const int last = w.kind == HoleKind::Ream ? best(tools, [&](const Tool& t) { return reamerOf(t, g.diameter) ? std::optional(-t.edgeLength) : std::nullopt; })
                       : z ? best(tools, [&](const Tool& t) { return (w.kind == HoleKind::Tap ? tapOf(t, *z) : threadMillOf(t, *z)) ? std::optional(-t.edgeLength) : std::nullopt; }) : -1;
        const double tip = last < 0 ? 0 : w.kind == HoleKind::MillThread ? threadMillTip(at(last), z->pitch) : tipLength(at(last));
        const double past = w.kind == HoleKind::Drill || w.kind == HoleKind::Round ? rules.past : std::max(rules.past, tip + rules.under); // the drill makes room for what follows it
        const double deep = w.depth + (g.through ? past : 0);
        const auto depth = [&](Operation& o, double from) { // all the way down, with the full diameter
            o.mill.top = from;
            o.mill.toTip = false;
            o.mill.depthOfHole = g.depth > 0 && from <= g.top + 1e-3;
            o.mill.pastHole = past;
            o.depth = deep + from - g.top;
        };
        const auto spiral = [&](double d) {
            const int i = best(tools, [&](const Tool& t) { return reaches(t, d) ? std::optional((t.edgeLength < deep ? 1000 : 0) - t.diameter) : std::nullopt; });
            if (i >= 0) add(2, Process::Holes, i, [&](Operation& o) { o.mill.work = HoleWork::Spiral; o.mill.holeDiameter = d; depth(o, g.top); });
            return i >= 0;
        };

        if (rules.centre && w.kind != HoleKind::Round && (w.under <= 0 || top > g.top)) {
            // As wide as it can be without a mark around the hole.
            const int i = best(tools, [&](const Tool& t) { return t.kind == ToolKind::Drill && !t.centre.empty() && t.diameter < 0.9 * first ? std::optional(-t.diameter) : std::nullopt; });
            if (i < 0) lack(0, Text::tr("No centre drill for ⌀%1. It is left out.").arg(len(first)), false);
            else add(0, Process::Holes, i, [&](Operation& o) { // and not deeper than the hole
                o.mill.top = face;
                o.mill.toTip = true;
                o.depth = std::max(0.1, std::floor(std::min({o.depth, at(i).centreDepth(0.95 * first), g.through ? 1e9 : w.depth + face - g.top}) * 100) / 100);
            }, false);
        }
        if (w.kind == HoleKind::Round) {
            if (!spiral(g.diameter)) lack(2, Text::tr("Missing: an end mill between ⌀%1 and ⌀%2").arg(len(g.diameter / 2), len(std::floor(8.5 * g.diameter) / 10)));
        } else {
            // Exactly as wide as the hole, a little narrower before a reamer, and close to what the tables say before a thread.
            const double low = w.kind == HoleKind::Ream ? g.diameter - std::max(0.35, 0.03 * g.diameter) : threaded ? threadDiameterOf(*z, true) - 0.02 : first - 0.01;
            const double high = w.kind == HoleKind::Ream ? g.diameter - 0.09 : threaded ? first + 0.12 * z->pitch : first + 0.01, aim = w.kind == HoleKind::Ream ? g.diameter - 0.2 : first;
            const int i = best(tools, [&](const Tool& t) { return drill(t) && t.diameter >= low && t.diameter <= high ? std::optional(std::abs(t.diameter - aim) + (t.edgeLength < deep + face - g.top + tipLength(t) ? 100 : 0)) : std::nullopt; });
            if (i >= 0) add(1, Process::Holes, i, [&](Operation& o) {
                depth(o, top);
                if (rules.peck > 0 && o.mill.work == HoleWork::Drill && o.depth > rules.peck * at(i).diameter) { o.mill.work = HoleWork::Peck; o.peck = std::min(o.peck, std::max(0.1, std::round(10 * at(i).diameter) / 10)); }
            });
            else if (!threaded || !spiral(first)) // a wide one can be milled
                lack(1, w.kind == HoleKind::Drill ? Text::tr("Missing: a drill ⌀%1").arg(len(first)) : Text::tr("Missing: a drill between ⌀%1 and ⌀%2").arg(len(std::ceil(100 * low - 1e-6) / 100), len(std::floor(100 * high + 1e-6) / 100)));
        }
        if (rules.chamfer && w.under <= 0 && g.rounded) lack(3, Text::tr("The mouth is rounded in the model, so it gets no chamfer."), false);
        else if (rules.chamfer && w.under <= 0) {
            // As it is drawn, or by the rule.
            const bool drawn = g.rim > 0;
            const double mouth = drawn ? g.rimDiameter : wide + rules.wider;
            const auto fits = [&](const Tool& t) {
                const double down = depthForDiameter(t, mouth) - g.rim; // the tip under the mouth of the hole
                if (drawn && std::abs(depthForDiameter(t, mouth) - depthForDiameter(t, g.diameter) - g.rim) > 0.05) return false; // another angle
                return g.through || down <= w.depth || diameterAtDepth(t, down - w.depth) <= w.inner;
            };
            const int i = best(tools, [&](const Tool& t) { return t.milling() && t.mill.form == MillForm::Chamfer && t.mill.tip < first - 0.2 && t.diameter >= mouth && fits(t) ? std::optional(t.diameter) : std::nullopt; });
            if (i < 0) lack(3, (drawn ? Text::tr("No chamfer mill fits the chamfer in the model, ⌀%1. It is left out.") : Text::tr("No chamfer mill fits ⌀%1. The chamfer is left out.")).arg(len(mouth)), false);
            else add(3, Process::Holes, i, [&](Operation& o) { o.mill.work = HoleWork::Drill; o.mill.top = g.top + g.rim; o.mill.toTip = true; o.depth = std::round(depthForDiameter(at(i), mouth) * 1000) / 1000; }, false);
        }
        if (w.kind != HoleKind::Ream && !threaded) continue;
        const double room = g.through ? w.depth : std::floor((w.depth - tip - rules.under) * 10 + 1e-6) / 10; // for the full diameter
        if (last < 0) lack(4, w.kind == HoleKind::Ream ? Text::tr("Missing: a reamer or a boring head ⌀%1").arg(len(g.diameter)) : (w.kind == HoleKind::Tap ? Text::tr("Missing: a tap %1") : Text::tr("Missing: a thread mill for %1")).arg(QString::fromStdString(z->name)));
        else if (room <= 0) lack(4, Text::tr("The hole is too short for the tip of %1.").arg(named(at(last))));
        else add(4, w.kind == HoleKind::MillThread ? Process::MillThread : Process::Holes, last, [&](Operation& o) {
            o.depth = room;
            o.mill.toTip = o.mill.depthOfHole = false;
            if (w.kind != HoleKind::MillThread) return;
            o.mill.threadOutside = false;
            const bool usual = o.mill.sideCuts == threadCuts(o.pitch); // and not the user's own number
            o.threadForm = z->form;
            o.pitch = z->pitch;
            if (usual) o.mill.sideCuts = threadCuts(z->pitch);
            o.threadDiameter = threadDiameterOf(*z, true);
            o.threadDepth = std::round(millThreadDepth(z->form, z->pitch, true, at(last)) * 1000) / 1000;
        });
        if (z && steps.back().tool >= 0) steps.back().text = QString::fromStdString(z->name) + ": " + steps.back().text;
    }
    return out;
}
std::vector<Operation> holeWork(const std::vector<std::vector<HoleStep>>& steps) {
    std::vector<const HoleStep*> all;
    for (const auto& of : steps) if (std::ranges::none_of(of, [](const HoleStep& s) { return s.tool < 0 && s.needed; })) for (const HoleStep& s : of) if (s.tool >= 0) all.push_back(&s);
    std::ranges::stable_sort(all, {}, &HoleStep::phase);
    std::vector<std::pair<int, Operation>> made;
    for (const HoleStep* s : all) {
        const auto alike = [&](const std::pair<int, Operation>& o) { Operation a = o.second; a.mill.holes = s->op.mill.holes; a.mill.from = s->op.mill.from; return o.first == s->phase && a == s->op; };
        if (const auto same = std::ranges::find_if(made, alike); same != made.end()) { addPlaces(same->second.mill, s->op.mill); continue; }
        // Beside the others with this tool.
        auto place = made.end();
        for (auto i = made.begin(); i != made.end(); ++i) if (i->first == s->phase && i->second.toolId == s->op.toolId) place = i + 1;
        made.insert(place, {s->phase, s->op});
    }
    std::vector<Operation> out;
    for (auto& o : made) out.push_back(std::move(o.second));
    return out;
}
