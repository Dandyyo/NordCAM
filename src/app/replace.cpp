// What an operation has that its process does not know, and what becomes of it when Redo makes operations instead of others.
#include "app/document.hpp"
#include <algorithm>

using namespace nc;

namespace {
// The cuts of one shape, by their places in the list: two when it stops to be measured before the last one.
struct Shape { int first{-1}, last{-1}; };
struct Made { std::vector<Shape> shapes; std::vector<int> all; }; // everything from one process
bool sameShape(const Operation& a, const Operation& b) {
    if (a.side != b.side || a.model != b.model || !std::ranges::is_permutation(a.features, b.features)) return false;
    return !a.features.empty() || (a.mill.outline == b.mill.outline && a.mill.shapes == b.mill.shapes);
}
// Holes of each depth come back as a process of their own.
std::vector<Made> byProcess(const std::vector<Operation>& all) {
    std::vector<Made> out;
    std::map<std::pair<int, int>, std::size_t> known;
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const Operation& o = all[static_cast<std::size_t>(i)];
        const auto [at, fresh] = o.step > 0 && !atPlaces(o.process) ? known.try_emplace({o.link, o.step}, out.size()) : std::pair{known.end(), true};
        if (fresh) out.emplace_back();
        Made& m = fresh ? out.back() : out[at->second];
        m.all.push_back(i);
        const auto half = o.part == 2 ? std::ranges::find_if(m.shapes, [&](const Shape& s) { return s.first >= 0 && s.last < 0 && sameShape(all[static_cast<std::size_t>(s.first)], o); }) : m.shapes.end();
        if (half != m.shapes.end()) half->last = i;
        else m.shapes.push_back({o.part == 2 ? -1 : i, o.part == 1 ? -1 : i});
    }
    return out;
}
} // namespace

void keepData(Operation& to, const Operation& from) {
    to.css = from.css; to.cuttingSpeed = from.cuttingSpeed; to.rpm = from.rpm; to.maxRpm = from.maxRpm; to.feed = from.feed;
    to.mill.feed = from.mill.feed; to.mill.plungeFeed = from.mill.plungeFeed; to.mill.linkFeed = from.mill.linkFeed;
    to.coolants = from.coolants; to.comment = from.comment;
}
void asOneCut(Operation& o) {
    if (o.part == 1) o.stop = 0;
    o.part = 0;
}
void stopToMeasure(std::vector<Operation>& made, std::size_t first) {
    if (made.size() <= first) return;
    std::vector<Operation> last(made.begin() + static_cast<std::ptrdiff_t>(first), made.end());
    for (std::size_t i = first; i < made.size(); ++i) { made[i].part = 1; made[i].stop = 0; made[i].textAfter.clear(); }
    for (Operation& o : last) { o.part = 2; o.textBefore.clear(); }
    made.back().stop = 2;
    made.insert(made.end(), last.begin(), last.end());
}
std::set<int> duplicateOperations(State& s, const std::set<int>& tiles) {
    int last = 0, link = 0;
    for (const Operation& o : s.operations) { last = std::max(last, o.tile); link = std::max(link, o.link); }
    std::vector<Operation> made;
    std::map<int, int> links; // the two halves of a contour that stops to be measured stay together
    for (const Operation& o : s.operations) {
        const bool half = o.part && std::ranges::any_of(s.operations, [&](const Operation& p) { return tiles.contains(p.tile) && p.link == o.link && p.step == o.step && p.part; });
        if (!tiles.contains(o.tile) && !half) continue;
        made.push_back(o);
        made.back().link = !half ? 0 : links.try_emplace(o.link, link + 1 + static_cast<int>(links.size())).first->second;
        made.back().tile = ++last;
    }
    std::set<int> out;
    for (Operation& o : made) { out.insert(o.tile); s.operations.push_back(std::move(o)); }
    return out;
}
std::vector<int> replaceOperations(State& s, const std::set<int>& tiles, std::vector<Operation>& made) {
    std::vector<Operation> before;
    for (const Operation& o : s.operations) if (tiles.contains(o.tile)) before.push_back(o);
    std::erase_if(s.operations, [&](const Operation& o) { return tiles.contains(o.tile); });
    const auto at = [&](int i) { return i < 0 ? nullptr : &before[static_cast<std::size_t>(i)]; };
    const std::vector<Made> old = byProcess(before), now = byProcess(made);

    // Each process goes with the one it was. The order stays, and one with another function takes what is left.
    std::vector<int> from(now.size(), -1);
    std::vector<bool> used(old.size());
    for (const int alike : {3, 2, 1, 0}) for (std::size_t g = 0; g < now.size(); ++g) for (std::size_t k = 0; k < old.size() && from[g] < 0; ++k) {
        const Operation &a = *at(old[k].all[0]), &b = made[static_cast<std::size_t>(now[g].all[0])];
        if (used[k] || (alike > 0 && a.process != b.process) || (alike > 1 && (a.toolId != b.toolId || a.approach != b.approach)) || (alike > 2 && !(atPlaces(a.process) && a.mill.holes == b.mill.holes))) continue;
        from[g] = static_cast<int>(k);
        used[k] = true;
    }
    // And each shape in it with the same shape, or the next one that is left.
    std::vector<Shape> was(made.size());
    std::vector<int> places(made.size(), -1); // and the places of a process are used again in the same order
    for (std::size_t g = 0; g < now.size(); ++g) {
        if (from[g] < 0) continue;
        const Made& theirs = old[static_cast<std::size_t>(from[g])];
        for (std::size_t i = 0; i < std::min(now[g].all.size(), theirs.all.size()); ++i) places[static_cast<std::size_t>(now[g].all[i])] = theirs.all[i];
        const auto one = [](const Shape& q) { return q.last < 0 ? q.first : q.last; };
        std::vector<bool> gone(theirs.shapes.size()), found(now[g].shapes.size());
        for (const bool same : {true, false}) for (std::size_t i = 0; i < found.size(); ++i) for (std::size_t k = 0; k < gone.size() && !found[i]; ++k) {
            const Shape &mine = now[g].shapes[i], &other = theirs.shapes[k];
            if (gone[k] || (same && !sameShape(made[static_cast<std::size_t>(one(mine))], *at(one(other))))) continue;
            gone[k] = found[i] = true;
            for (const int m : {mine.first, mine.last}) if (m >= 0) was[static_cast<std::size_t>(m)] = other;
        }
        // All the shapes have one stop to measure, after the last of them. It can have been made optional.
        int stop = 0;
        for (const Shape& q : theirs.shapes) if (const Operation* o = at(q.first); o && o->part == 1 && o->stop) stop = o->stop;
        if (stop) for (const Shape& q : now[g].shapes) if (q.first >= 0) if (Operation& o = made[static_cast<std::size_t>(q.first)]; o.part == 1 && o.stop) o.stop = stop;
    }

    std::vector<int> kept;
    int last = before.empty() ? 0 : before.front().tile - 1;
    for (std::size_t i = 0; i < made.size(); ++i) {
        Operation& o = made[i];
        // What goes before the cut comes from the first half, and what goes after it from the last one. A half that is new has neither.
        const Operation *first = at(was[i].first), *end = at(was[i].last);
        const Operation* in = o.part != 2 ? first : end && end->part == 2 ? end : nullptr;
        const Operation* out = o.part != 1 ? end : first && first->part == 1 ? first : nullptr;
        const Operation* self = o.part == 1 ? (first ? first : end) : end ? end : first;
        const int place = std::max(places[i] < 0 ? 0 : at(places[i])->tile, last + 1);
        if (std::ranges::any_of(s.operations, [&](const Operation& p) { return p.tile == place; })) { // make room
            for (Operation& p : s.operations) if (p.tile >= place) ++p.tile;
            for (Operation& p : before) if (p.tile >= place) ++p.tile;
        }
        o.tile = last = place;
        if (in) { o.simulationStop = in->simulationStop; o.textBefore = in->textBefore; }
        if (out) { o.textAfter = out->textAfter; if (o.part != 1) o.stop = out->stop; }
        if (!self) continue;
        o.mayCutPart = self->mayCutPart;
        o.off = self->off;
        if (self->lockData && self->process == o.process) { // the numbers of one function mean nothing in another
            const Operation asked = o;
            keepData(o, *self);
            if (!(o == asked)) kept.push_back(o.tile);
            o.lockData = true;
        }
    }
    return kept;
}
