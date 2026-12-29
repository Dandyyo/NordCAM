#include "core/simulate.hpp"
#include "core/turning.hpp"
#include <algorithm>

namespace nc {

double revolvedVolume(const Region& r) {
    // Pappus via the signed integral of x^2 dz.
    double v = 0;
    for (const auto& path : r)
        for (std::size_t i = 0; i < path.size(); ++i) {
            const Point a = path[i];
            const Point b = path[(i + 1) % path.size()];
            v -= (b.z - a.z) * (a.x * a.x + a.x * b.x + b.x * b.x) / 3.0;
        }
    return std::abs(v) * std::numbers::pi;
}

const Tool* findTool(const Job& job, const Operation& op) {
    if (op.toolId < 0 || static_cast<std::size_t>(op.toolId) >= job.tools.size()) return nullptr;
    return &job.tools[static_cast<std::size_t>(op.toolId)];
}

Simulation simulate(const Operation& op, const Tool& tool, const Toolpath& path, const Region& part, const Region& stockIn,
                    std::size_t limit) {
    Simulation out;
    out.stock = stockIn;
    if (path.moves.empty()) return out;
    const Polyline shape = tool.shape();
    const Point toCentre = tool.tipOffset() * -1.0;
    const Region safePart = part.empty() ? Region{} : inflate(part, -0.004);
    Point at = path.moves.front().to;
    Region gouge;
    bool rapidHit = false;
    Region pending;
    const auto flush = [&] {
        if (pending.empty()) return;
        const Region swept = unite(pending, {});
        out.stock = subtract(out.stock, swept);
        if (!safePart.empty()) gouge = unite(gouge, intersect(safePart, swept));
        pending.clear();
    };
    std::size_t n = 0;
    for (const Move& m : path.moves) {
        if (n++ >= limit) break;
        const Segment s{at, m.to, m.center, m.ccw};
        Polyline line{at + toCentre};
        appendPoints(Segment{at + toCentre, m.to + toCentre, m.center ? std::optional(*m.center + toCentre) : std::nullopt, m.ccw},
                     0.002, line);
        double len = 0;
        for (std::size_t i = 1; i < line.size(); ++i) len += distance(line[i - 1], line[i]);
        if (m.kind == MoveKind::Rapid) {
            flush();
            if (n > 1 && len > 0) {
                const Region hit = intersect(out.stock, sweepAlong(line, shape));
                // Skin left by the discretisation is not a collision.
                if (!rapidHit && area(inflate(hit, -0.01)) > 0.005) {
                    rapidHit = true;
                    out.problems.emplace_back("Rapid move through the stock.");
                }
            }
            out.cuttingTime += len / 20000.0;
        } else {
            if (tool.kind != ToolKind::Thread && tool.kind != ToolKind::ThreadInside)
                for (auto& hull : sweepAlong(line, shape)) pending.push_back(std::move(hull));
            const double x = std::max(0.5, (at.x + m.to.x) / 2.0);
            double rpm = op.rpm;
            if (op.css) rpm = std::min(op.maxRpm, op.cuttingSpeed * 1000.0 / (2.0 * std::numbers::pi * x));
            if (m.feed > 0 && rpm > 0) out.cuttingTime += len / (m.feed * rpm);
        }
        at = s.b;
    }
    flush();
    if (!gouge.empty() && area(gouge) > 0.002) out.problems.emplace_back("The tool cuts into the finished part.");
    out.removed = std::max(0.0, revolvedVolume(stockIn) - revolvedVolume(out.stock));
    return out;
}

std::vector<OperationResult> calculate(const Job& job) {
    std::vector<OperationResult> out;
    Region stock = job.work.stock; // main spindle frame
    const Workpiece subBase = job.work.flipped(job.partLength);
    for (const Operation& op : job.operations) {
        OperationResult r;
        Workpiece w = op.side == Side::Sub ? subBase : job.work;
        w.stock = stock;
        if (op.side == Side::Sub) w.stock = Workpiece{{}, {}, stock}.flipped(job.partLength).stock;
        if (!op.shape.empty()) { w.part = op.shape; w.arcs = op.shapeArcs; }
        const Tool* tool = findTool(job, op);
        r.before = w;
        r.stockAfter = w.stock;
        if (op.process == Process::Code) {
            // Free text; nothing to calculate.
        } else if (!tool) {
            r.error = "Choose a tool.";
        } else if (auto path = makeToolpath(op, *tool, w)) {
            r.path = std::move(*path);
            r.problems = r.path.warnings;
            Simulation s = simulate(op, *tool, r.path, w.part, w.stock);
            r.problems.insert(r.problems.end(), s.problems.begin(), s.problems.end());
            r.cuttingTime = s.cuttingTime;
            // Parting off leaves only the piece on the spindle side.
            r.stockAfter = std::move(s.stock);
        } else {
            r.error = path.error();
        }
        stock = op.side == Side::Sub ? Workpiece{{}, {}, r.stockAfter}.flipped(job.partLength).stock : r.stockAfter;
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace nc
