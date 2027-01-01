#include "core/expert.hpp"
#include "core/offset.hpp"
#include <algorithm>

namespace nc {
namespace {
constexpr double kPi = std::numbers::pi;
double dot(Point a, Point b) { return a.z * b.z + a.x * b.x; }
double cross(Point a, Point b) { return a.z * b.x - a.x * b.z; }
Point left(Point d) { return {-d.x, d.z}; }
Point dirOf(double deg) { return {std::cos(radians(deg)), std::sin(radians(deg))}; }
double degreesOf(Point d) { return std::atan2(d.x, d.z) * 180 / kPi; }

struct Item {
    std::size_t row{};
    bool arc{false}, ccw{false};
    bool known{false};          // geometry is settled
    Point p, d;                 // line: point and direction; arc: p is the centre
    double r{0};
    bool major{false};
    std::optional<Point> start, end; // given end points
    std::optional<double> corner;    // fillet radius or chamfer side after this item
    bool fillet{true};
    [[nodiscard]] Element element() const { Element e; e.kind = arc ? Kind::Circle : Kind::Line; e.p = p; e.radius = r; e.angle = std::atan2(d.x, d.z); return e; }
    // Direction of travel at a point on the feature.
    [[nodiscard]] Point travel(Point q) const { if (!arc) return d; const Point n = (q - p) * (1 / std::max(1e-12, r)); return ccw ? left(n) : left(n) * -1.0; }
};
// Signed radius: positive when the centre lies to the left of the travel.
double signedRadius(const Item& i) { return i.ccw ? i.r : -i.r; }

// A travelled line with this direction touching a travelled arc.
Point touching(const Item& arc, Point d) { return arc.p - left(d) * signedRadius(arc); }

// Centres for a travelled arc of radius r tangent to its neighbour, as a locus.
Element locus(const Item& n, double r, bool ccw) {
    Element e;
    if (!n.arc) { e.kind = Kind::Line; e.angle = std::atan2(n.d.x, n.d.z); e.p = n.p + left(n.d) * (ccw ? r : -r); return e; }
    e.kind = Kind::Circle;
    e.p = n.p;
    e.radius = n.ccw == ccw ? std::abs(n.r - r) : n.r + r;
    return e;
}
// Half an end point is enough when the line is known.
void halfEnd(Item& i, const ExpertRow& r) {
    if (i.arc || !i.known || i.end) return;
    if (r.epH && std::abs(i.d.z) > 1e-9) i.end = i.p + i.d * ((*r.epH - i.p.z) / i.d.z);
    else if (r.epV && std::abs(i.d.x) > 1e-9) i.end = i.p + i.d * ((*r.epV - i.p.x) / i.d.x);
}
bool settleArcEnds(Item& i, Point s, Point e, double r, bool major) {
    const double c = distance(s, e);
    if (c < 1e-9 || c > 2 * r + 1e-6) return false;
    const double h = std::sqrt(std::max(0.0, r * r - c * c / 4));
    const Point n = left((e - s) * (1 / c));
    i.p = (s + e) * 0.5 + n * (h * (i.ccw != major ? 1.0 : -1.0));
    i.r = r;
    i.major = major;
    return i.known = true;
}
} // namespace

ExpertResult solveExpert(const std::vector<ExpertRow>& rows) {
    ExpertResult out;
    out.status.assign(rows.size(), RowStatus::Incomplete);
    out.prompt.assign(rows.size(), "");
    std::vector<Item> v;
    std::optional<Point> first; // start point given by a row with only an end point
    for (std::size_t k = 0; k < rows.size(); ++k) {
        const ExpertRow& r = rows[k];
        if (r.type == RowType::Close) { out.closed = v.size() > 1; out.status[k] = out.closed ? RowStatus::Done : RowStatus::Incomplete; out.prompt[k] = "This row closes the shape."; continue; }
        if (r.type == RowType::Fillet || r.type == RowType::Chamfer) {
            const auto size = r.type == RowType::Fillet ? r.angle : r.length;
            if (v.empty() || !size || *size <= 0) { out.prompt[k] = r.type == RowType::Fillet ? "Enter the fillet radius." : "Enter the side of the chamfer."; continue; }
            v.back().corner = *size;
            v.back().fillet = r.type == RowType::Fillet;
            out.status[k] = RowStatus::Done;
            out.prompt[k] = "This row is created between the previous and the next feature.";
            continue;
        }
        const bool full = r.epH && r.epV;
        if (r.type == RowType::Line && v.empty() && !first && full && !r.lpH && !r.lpV && !r.length && !r.angle) {
            first = Point{*r.epH, *r.epV};
            out.status[k] = RowStatus::Done;
            out.prompt[k] = "This row is the start point of the shape.";
            continue;
        }
        Item i;
        i.row = k;
        if (v.empty()) i.start = first; else i.start = v.back().end;
        if (full) i.end = Point{*r.epH, *r.epV};
        if (r.type == RowType::Line) {
            if (r.angle) i.d = dirOf(*r.angle);
            const bool flat = r.angle && std::abs(i.d.x) < 1e-9, steep = r.angle && std::abs(i.d.z) < 1e-9;
            if (r.angle && r.lpH && r.lpV) { i.p = {*r.lpH, *r.lpV}; i.known = true; }
            else if (flat && r.lpV) { i.p = {0, *r.lpV}; i.known = true; }
            else if (steep && r.lpH) { i.p = {*r.lpH, 0}; i.known = true; }
            else if (flat && r.epV && !r.epH && !i.start) { i.p = {0, *r.epV}; i.known = true; }
            else if (steep && r.epH && !r.epV && !i.start) { i.p = {*r.epH, 0}; i.known = true; }
            else if (i.start && i.end && distance(*i.start, *i.end) > 1e-9) { i.p = *i.start; i.d = (*i.end - *i.start) * (1 / distance(*i.start, *i.end)); i.known = true; }
            else if (i.end && r.lpH && r.lpV) { const Point q{*r.lpH, *r.lpV}; if (distance(q, *i.end) > 1e-9) { i.p = q; i.d = (*i.end - q) * (1 / distance(*i.end, q)); i.known = true; } }
            else if (r.angle && (i.start || i.end)) { i.p = i.start ? *i.start : *i.end; i.known = true; }
            if (i.known && i.start && !full && r.angle && r.length) i.end = *i.start + i.d * *r.length; // a loaded line has all of them, and then the end point decides
            halfEnd(i, r);
        } else {
            i.arc = true;
            i.ccw = r.type == RowType::Ccw;
            if (r.angle) { i.r = std::abs(*r.angle); i.major = *r.angle < 0; }
            const bool centre = r.lpH && r.lpV;
            if (centre) {
                i.p = {*r.lpH, *r.lpV};
                if (i.r <= 0 && i.start) i.r = distance(*i.start, i.p);
                if (i.r <= 0 && i.end) i.r = distance(*i.end, i.p);
                i.known = i.r > 0;
            } else if (i.start && i.end && i.r > 0) {
                if (!settleArcEnds(i, *i.start, *i.end, i.r, i.major)) out.prompt[k] = "The radius is too small for these points.";
            }
        }
        v.push_back(i);
    }
    // Rows without enough data of their own lean on their neighbours.
    const std::size_t n = v.size();
    const auto prev = [&](std::size_t i) -> Item* { return i > 0 ? &v[i - 1] : out.closed && n > 2 ? &v[n - 1] : nullptr; };
    const auto next = [&](std::size_t i) -> Item* { return i + 1 < n ? &v[i + 1] : out.closed && n > 2 ? &v[0] : nullptr; };
    for (bool moved = true; moved;) {
        moved = false;
        for (std::size_t i = 0; i < n; ++i) {
            Item& me = v[i];
            if (me.known) continue;
            const ExpertRow& r = rows[me.row];
            Item *a = prev(i), *b = next(i);
            const bool ka = a && a->known, kb = b && b->known;
            if (!me.arc) {
                if (r.angle) {
                    // Tangent to the arc before it, or forward to the arc after it.
                    if (ka && a->arc) { me.p = touching(*a, me.d); me.known = true; }
                    else if (kb && b->arc) { me.p = touching(*b, me.d); me.known = true; }
                } else if (ka && kb && a->arc && b->arc) {
                    for (const LineAnswer& t : tangentLines(a->p, a->r, b->p, b->r)) {
                        const Point d = (t.to - t.from) * (1 / std::max(1e-12, distance(t.to, t.from)));
                        if (distance(touching(*a, d), t.from) < 1e-5 && distance(touching(*b, d), t.to) < 1e-5) { me.p = t.from; me.d = d; me.known = true; }
                    }
                } else if ((me.end && ka && a->arc) || (me.start && kb && b->arc)) {
                    const Item& c = me.end ? *a : *b;
                    const Point q = me.end ? *me.end : *me.start;
                    for (const LineAnswer& t : tangentLines(c.p, c.r, q, 0)) {
                        const Point d = (me.end ? q - t.from : t.from - q) * (1 / std::max(1e-12, distance(t.from, q)));
                        if (distance(touching(c, d), t.from) < 1e-5) { me.p = q; me.d = d; me.known = true; }
                    }
                }
            } else if (me.r > 0 && ka && (r.lpH.has_value() != r.lpV.has_value())) {
                // Half a centre point with tangency to the previous feature.
                Element l; l.kind = Kind::Line;
                if (r.lpH) { l.p = {*r.lpH, 0}; l.angle = kPi / 2; } else l.p = {0, *r.lpV};
                const auto c = intersections(locus(*a, me.r, me.ccw), l);
                if (c.size() == 1) { me.p = c[0]; me.known = true; }
                else if (c.size() > 1) {
                    if (r.pickCentre && *r.pickCentre < static_cast<int>(c.size())) { me.p = c[static_cast<std::size_t>(*r.pickCentre)]; me.known = true; }
                    else if (!out.askRow) { out.askRow = me.row; out.askCentre = true; out.choices = c; }
                }
            } else if (me.start && me.end && ka && me.r <= 0) {
                // Tangent at the start and through the end point.
                const Point t = a->travel(*me.start), c = *me.end - *me.start;
                const double s = cross(t, c);
                if (std::abs(s) > 1e-9 && (s > 0) == me.ccw) { me.r = dot(c, c) / (2 * std::abs(s)); me.p = *me.start + left(t) * (me.ccw ? me.r : -me.r); me.known = true; me.major = dot(t, c) < 0; }
            } else if (me.r > 0 && me.end && ka) {
                Element c; c.kind = Kind::Circle; c.p = *me.end; c.radius = me.r;
                const auto hits = intersections(locus(*a, me.r, me.ccw), c);
                if (!hits.empty()) { const bool other = me.major && hits.size() > 1; const auto near = [&](Point q) { const Point s = a->arc ? a->p + (q - a->p) * (a->r / std::max(1e-12, distance(q, a->p))) : a->p + a->d * dot(q - a->p, a->d); Segment g{s, *me.end, q, me.ccw}; Polyline l{s}; appendPoints(g, 0.01, l); double len = 0; for (std::size_t k = 1; k < l.size(); ++k) len += distance(l[k - 1], l[k]); return len; };
                    me.p = other ? *std::ranges::max_element(hits, {}, near) : *std::ranges::min_element(hits, {}, near); me.known = true; }
            } else if (me.r > 0 && ka && kb) {
                const auto c = intersections(locus(*a, me.r, me.ccw), locus(*b, me.r, me.ccw));
                if (c.size() == 1) { me.p = c[0]; me.known = true; }
                else if (c.size() > 1) {
                    if (r.pickCentre && *r.pickCentre < static_cast<int>(c.size())) { me.p = c[static_cast<std::size_t>(*r.pickCentre)]; me.known = true; }
                    else {
                        // The arc that turns the shorter way is nearly always meant.
                        const auto turn = [&](Point q) {
                            const auto foot = [&](const Item& o) { return o.arc ? o.p + (q - o.p) * ((o.r) / std::max(1e-12, distance(q, o.p))) : o.p + o.d * dot(q - o.p, o.d); };
                            Segment g{foot(*a), foot(*b), q, me.ccw};
                            Polyline l{g.a};
                            appendPoints(g, 0.01, l);
                            double len = 0;
                            for (std::size_t k = 1; k < l.size(); ++k) len += distance(l[k - 1], l[k]);
                            return len;
                        };
                        me.p = *std::ranges::min_element(c, {}, turn);
                        me.known = true;
                    }
                }
            }
            halfEnd(me, r);
            moved |= me.known;
        }
    }
    // Join each feature to the next, as far as they are known.
    std::vector<std::optional<Point>> joint(n);
    std::size_t usable = 0;
    while (usable < n && v[usable].known) ++usable;
    for (std::size_t i = 0; i < n; ++i) {
        const ExpertRow& r = rows[v[i].row];
        out.status[v[i].row] = v[i].known ? RowStatus::Done : r.angle || r.epH || r.epV || r.lpH || r.lpV || !out.prompt[v[i].row].empty() || i > 0 ? RowStatus::Floating : RowStatus::Incomplete;
        if (v[i].arc && !v[i].known && v[i].r <= 0 && !v[i].end) { out.status[v[i].row] = RowStatus::Incomplete; out.prompt[v[i].row] = "Enter the radius."; }
        else if (!v[i].known && out.prompt[v[i].row].empty()) out.prompt[v[i].row] = i == 0 ? "Enter a point on the line and its angle, or an end point." : "This feature is settled when the next one is entered.";
        else if (v[i].known) out.prompt[v[i].row] = v[i].arc ? "This row creates an arc." : "This row creates a line.";
    }
    for (std::size_t i = 0; i < usable; ++i) {
        if (v[i].end) { joint[i] = v[i].end; continue; }
        const std::size_t k = i + 1 < n ? i + 1 : 0;
        if ((k == 0 && !out.closed) || k >= usable) continue;
        const auto hits = intersections(v[i].element(), v[k].element());
        if (hits.empty()) { out.status[v[k].row] = RowStatus::Incomplete; out.prompt[v[k].row] = "This feature does not meet the previous one."; usable = k == 0 ? usable : k; break; }
        if (hits.size() == 1) { joint[i] = hits[0]; continue; }
        const auto& pick = rows[v[i].row].pick;
        if (pick && *pick >= 0 && *pick < static_cast<int>(hits.size())) { joint[i] = hits[static_cast<std::size_t>(*pick)]; continue; }
        if (!out.askRow) { out.askRow = v[i].row; out.choices = hits; }
        usable = i + 1;
        break;
    }
    if (out.askRow) out.closed = false;
    if (usable < n) out.closed = false;
    for (std::size_t i = 0; i < usable; ++i) {
        const std::optional<Point> a = v[i].start ? v[i].start : i > 0 ? joint[i - 1] : out.closed ? joint[usable - 1] : std::nullopt;
        const std::optional<Point> b = joint[i];
        if (!b) { out.status[v[i].row] = RowStatus::Floating; out.prompt[v[i].row] = "This feature is settled when the next one is entered."; }
        if (!a || !b) { if (!out.base.empty()) break; continue; }
        if (v[i].arc && std::max(std::abs(distance(*a, v[i].p) - v[i].r), std::abs(distance(*b, v[i].p) - v[i].r)) > 0.01) {
            out.status[v[i].row] = RowStatus::Incomplete;
            out.prompt[v[i].row] = "The start or the end is not on this circle.";
            out.closed = false;
            break;
        }
        if (distance(*a, *b) < 1e-9 && !v[i].arc) continue;
        out.base.push_back({*a, *b, v[i].arc ? std::optional(v[i].p) : std::nullopt, v[i].ccw});
        if (v[i].corner) out.corners.push_back({out.base.size() - 1, *v[i].corner, v[i].fillet});
    }
    return out;
}

std::expected<std::vector<int>, std::string> drawExpert(const ExpertResult& r, Sketch& s) {
    if (r.base.empty()) return std::vector<int>{};
    auto ids = s.shape(r.base, r.closed && isClosed(r.base, 1e-4));
    std::vector<std::pair<int, ExpertResult::Corner>> todo;
    for (const auto& c : r.corners) {
        const Point at = r.base[c.segment].b;
        for (const Element& e : s.items) if (e.kind == Kind::Point && e.state() == PointState::Connector && distance(e.p, at) < 1e-6 && std::ranges::find(ids, e.links[0]) != ids.end()) todo.emplace_back(e.id, c);
    }
    for (const auto& [id, c] : todo) {
        auto made = c.fillet ? s.fillet(id, c.size) : s.chamfer(id, c.size, ChamferBy::Side);
        if (!made) return std::unexpected(made.error());
        ids.insert(ids.end(), made->begin(), made->end());
    }
    return ids;
}

std::vector<ExpertRow> toExpert(const OrderedShape& s) {
    std::vector<ExpertRow> rows;
    if (s.parts.empty() || s.parts[0].empty()) return rows;
    const Point a = s.parts[0].front().a;
    ExpertRow start;
    start.epH = a.z;
    start.epV = a.x;
    rows.push_back(start);
    for (const Profile& p : s.parts) {
        if (p.empty()) continue;
        ExpertRow r;
        r.epH = p.back().b.z;
        r.epV = p.back().b.x;
        if (p.front().center) { r.type = p.front().ccw ? RowType::Ccw : RowType::Cw; r.angle = lengthOf(p) > kPi * p.front().radius() * (1 + 1e-9) ? -p.front().radius() : p.front().radius(); r.lpH = p.front().center->z; r.lpV = p.front().center->x; }
        else { double d = degreesOf(p.back().b - p.front().a); if (d < -1e-9) d += 360; r.angle = d; r.length = distance(p.front().a, p.back().b); }
        rows.push_back(r);
    }
    if (s.closed) { ExpertRow c; c.type = RowType::Close; rows.push_back(c); }
    return rows;
}

} // namespace nc
