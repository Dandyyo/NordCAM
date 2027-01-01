#include "app/playback.hpp"
#include "core/milling.hpp"
#include <algorithm>
#include <cmath>

using namespace nc;

PlayPicture Playback::at(const Job& job, const std::vector<OperationResult>& results, std::size_t operation, double moves) {
    const Operation& op = job.operations[operation];
    const OperationResult& r = results[operation];
    const Tool& tool = *findTool(job, op);
    const std::size_t side = op.side == Side::Sub ? 1 : 0;
    const bool milling = mills(op.process);
    const double whole = std::floor(moves), all = milling ? millMoves(r.path) : static_cast<double>(r.path.moves.size());
    const auto cut = [&](const Kept& from, double to) {
        Kept k = from;
        k.moves = to;
        if (milling) {
            // The end is known, and it is what the next operation begins with.
            k.solid = to >= all ? r.solidAfter : mill(op, tool, r.path, from.solid, from.moves, to, job.machine.rapid, false).stock;
            return k;
        }
        Simulation s = simulate(op, tool, r.path, {}, from.stock, from.threads, from.moves, to);
        if (from.solid) {
            Solid turned = *from.solid;
            turned.removeRevolved(subtract(from.stock, s.stock), 2);
            k.solid = std::make_shared<const Solid>(std::move(turned));
        }
        k.stock = std::move(s.stock);
        k.threads = std::move(s.threads);
        return k;
    };
    if (kept_.empty() || operation_ != operation) {
        operation_ = operation;
        kept_.assign(2, {0, r.before.stock, r.threadsBefore, r.solidBefore});
    }
    // Whole moves are kept, so that playing on does not cut everything again, and some of them for the way back.
    const double apart = std::max(1.0, std::ceil(all / 24));
    Kept newest = std::move(kept_.back());
    kept_.pop_back();
    const auto before = std::ranges::upper_bound(kept_, whole, {}, &Kept::moves) - 1;
    if (newest.moves > whole || newest.moves < before->moves) newest = *before;
    if (milling && whole >= all) newest = cut(newest, whole);
    while (newest.moves < whole) {
        const double next = std::min(whole, (std::floor(newest.moves / apart) + 1) * apart);
        newest = cut(newest, next);
        if (next > kept_.back().moves && std::fmod(next, apart) == 0) kept_.push_back(newest);
    }
    Kept shown = moves > whole ? cut(newest, moves) : newest;
    kept_.push_back(std::move(newest));

    PlayPicture out;
    out.stock = std::move(shown.stock);
    out.threads = std::move(shown.threads);
    out.solid = std::move(shown.solid);
    const Held& held = r.held[side];
    if (milling) {
        const MillPlaceNow now = millPosition(r.path, moves);
        const Frame frame = millFrame(op.mill, now.angle);
        Toolpath here;
        here.stations = {{now.angle, {{MoveKind::Rapid, now.at, {}, false, 0}}, {}}};
        const ChuckHit hit = held.on ? millChuckHit(op, tool, here, held.swept()) : ChuckHit{};
        out.chuckHit = hit.insert || hit.holder;
        if (out.solid) out.holderHit = std::ranges::any_of(holderProfiles(tool), [&](const Polyline& p) { return out.solid->touched(p, frame, {now.at}) > 0.05; });
    } else {
        const Point tip = positionAt(r.path, moves);
        out.chuckHit = held.on && chuckHits(tool, tip, held.swept());
        if (const Held& other = r.held[1 - side]; r.together && other.on) out.otherHit = chuckHits(tool, tip, seenFromOther(other.swept(), r.lengths[side]));
        out.holderHit = holderHits(tool, tip, out.threads.cuts.empty() ? out.stock : out.threads.solid);
    }
    return out;
}
