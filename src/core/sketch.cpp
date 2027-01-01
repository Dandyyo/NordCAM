#include "core/sketch.hpp"
#include "core/offset.hpp"
#include "core/operation.hpp"
#include "core/turning.hpp"
#include <algorithm>
#include <functional>
#include <map>

namespace nc {
namespace {
constexpr double kPi = std::numbers::pi;
double dot(Point a, Point b) { return a.z * b.z + a.x * b.x; }
double cross(Point a, Point b) { return a.z * b.x - a.x * b.z; }
Point unit(Point p) { const double l = length(p); return l > 0 ? p * (1 / l) : Point{1, 0}; }
Point left(Point d) { return {-d.x, d.z}; }
double angleOf(Point d) { return std::atan2(d.x, d.z); }
void addUnique(std::vector<Point>& v, Point p, double tol = 1e-6) { if (std::ranges::none_of(v, [&](Point q) { return distance(p, q) < tol; })) v.push_back(p); }

// Sweep from a to b, positive when counter-clockwise.
double sweepOf(const Segment& s) {
    double w = angleOf(s.b - *s.center) - angleOf(s.a - *s.center);
    if (s.ccw) { while (w <= 1e-9) w += 2 * kPi; } else { while (w >= -1e-9) w -= 2 * kPi; }
    return w;
}
Point at(const Segment& s, double t) { // t from 0 to 1
    if (!s.center) return s.a + (s.b - s.a) * t;
    const double a = angleOf(s.a - *s.center) + sweepOf(s) * t, r = s.radius();
    return *s.center + Point{r * std::cos(a), r * std::sin(a)};
}
double where(const Segment& s, Point p) {
    if (!s.center) { const Point d = s.b - s.a; return dot(p - s.a, d) / std::max(1e-30, dot(d, d)); }
    double w = angleOf(p - *s.center) - angleOf(s.a - *s.center);
    const double full = sweepOf(s);
    if (full > 0) { while (w < -1e-7) w += 2 * kPi; while (w > 2 * kPi - 1e-7) w -= 2 * kPi; }
    else { while (w > 1e-7) w -= 2 * kPi; while (w < -2 * kPi + 1e-7) w += 2 * kPi; }
    return w / full;
}
void addPieces(Profile& out, const Segment& s) { // keeps arcs below 180 degrees
    if (!s.center) { out.push_back(s); return; }
    const int n = std::max(1, static_cast<int>(std::ceil(std::abs(sweepOf(s)) / (kPi * 0.95))));
    for (int i = 0; i < n; ++i) out.push_back({i == 0 ? s.a : at(s, double(i) / n), i + 1 == n ? s.b : at(s, double(i + 1) / n), s.center, s.ccw});
}
std::vector<Point> lineLine(Point p, Point d, Point q, Point e) {
    const double c = cross(d, e);
    if (std::abs(c) < 1e-9) return {};
    return {p + d * (cross(q - p, e) / c)};
}
std::vector<Point> lineCircle(Point p, Point d, Point c, double r) {
    const double t = dot(c - p, d);
    const Point foot = p + d * t;
    const double h = distance(foot, c);
    if (h > r + 1e-6) return {};
    if (h > r - 1e-6) return {foot};
    const double s = std::sqrt(std::max(0.0, r * r - h * h));
    return {foot - d * s, foot + d * s};
}
std::vector<Point> circleCircle(Point c1, double r1, Point c2, double r2) {
    const double d = distance(c1, c2);
    if (d < 1e-9 || d > r1 + r2 + 1e-6 || d < std::abs(r1 - r2) - 1e-6) return {};
    const Point u = (c2 - c1) * (1 / d);
    const double a = (d * d + r1 * r1 - r2 * r2) / (2 * d), h2 = r1 * r1 - a * a;
    if (std::abs(d - r1 - r2) < 1e-6 || std::abs(d - std::abs(r1 - r2)) < 1e-6 || h2 <= 0) return {c1 + u * a};
    const double h = std::sqrt(h2);
    return {c1 + u * a + left(u) * h, c1 + u * a - left(u) * h};
}
Element asElement(const Segment& s) {
    Element e;
    if (s.center) { e.kind = Kind::Circle; e.p = *s.center; e.radius = s.radius(); }
    else { e.kind = Kind::Line; e.p = s.a; e.angle = angleOf(s.b - s.a); }
    return e;
}
std::vector<Point> crossings(const Segment& a, const Segment& b) {
    std::vector<Point> out;
    for (const Point p : intersections(asElement(a), asElement(b))) {
        const double t = where(a, p), u = where(b, p);
        if (t > -1e-6 && t < 1 + 1e-6 && u > -1e-6 && u < 1 + 1e-6) out.push_back(p);
    }
    return out;
}
Region regionOf(const Profile& p) {
    Polyline l = toPolyline(p, 0.0005);
    if (l.size() > 1) l.pop_back();
    if (area({l}) < 0) std::ranges::reverse(l);
    return {l};
}
} // namespace

std::string Element::label() const {
    return (kind == Kind::Point ? "P" : kind == Kind::Line ? "L" : kind == Kind::Circle ? "C" : "B") + std::to_string(id);
}
Profile OrderedShape::profile() const { Profile out; for (const Profile& p : parts) out.insert(out.end(), p.begin(), p.end()); return out; }

const Element* Sketch::find(int id) const { const auto i = std::ranges::find(items, id, &Element::id); return i == items.end() ? nullptr : &*i; }
Element* Sketch::find(int id) { const auto i = std::ranges::find(items, id, &Element::id); return i == items.end() ? nullptr : &*i; }
int Sketch::add(Element e) { e.id = nextId++; e.group = group; e.plane = plane; e.depth = depth; items.push_back(std::move(e)); return items.back().id; }
int Sketch::point(Point p) { Element e; e.p = p; return add(e); }
int Sketch::line(Point p, double angle) { Element e; e.kind = Kind::Line; e.p = p; e.angle = angle; return add(e); }
int Sketch::line(Point a, Point b) { return line(a, angleOf(b - a)); }
int Sketch::circle(Point c, double r) { Element e; e.kind = Kind::Circle; e.p = c; e.radius = r; return add(e); }
int Sketch::curve(Polyline pts) { Element e; e.kind = Kind::Curve; e.curve = std::move(pts); if (!e.curve.empty()) e.p = e.curve.front(); return add(e); }

std::vector<int> Sketch::shape(const Profile& in, bool closed) {
    // Pieces of the same circle become one feature again.
    Profile p;
    for (const Segment& s : in) {
        if (!s.center && distance(s.a, s.b) < 1e-7) continue;
        if (!p.empty() && s.center && p.back().center && distance(*s.center, *p.back().center) < 1e-6 && std::abs(s.radius() - p.back().radius()) < 1e-6 && s.ccw == p.back().ccw
            && std::abs(sweepOf(s)) + std::abs(sweepOf(p.back())) < 2 * kPi + 1e-6) p.back().b = s.b;
        else p.push_back(s);
    }
    if (p.empty()) return {};
    if (p.size() > 1 && closed && p.front().center && p.back().center && distance(*p.front().center, *p.back().center) < 1e-6 && std::abs(p.front().radius() - p.back().radius()) < 1e-6 && p.front().ccw == p.back().ccw) {
        p.front().a = p.back().a;
        p.pop_back();
    }
    std::vector<int> ids;
    if (p.size() == 1 && p[0].center && distance(p[0].a, p[0].b) < 1e-6) {
        ids.push_back(circle(*p[0].center, p[0].radius()));
        find(ids[0])->ccw = p[0].ccw;
        return ids;
    }
    for (const Segment& s : p) {
        const int id = s.center ? circle(*s.center, s.radius()) : line(s.a, s.b);
        if (s.center) { Element* e = find(id); e->ccw = s.ccw; e->major = std::abs(sweepOf(s)) > kPi + 1e-9; }
        ids.push_back(id);
    }
    const std::size_t n = p.size();
    if (closed && n == 1) closed = false;
    if (!closed) { const int t = point(p[0].a); find(t)->links = {ids[0], 0}; }
    for (std::size_t i = 0; i + 1 < n; ++i) { const int c = point(p[i].b); find(c)->links = {ids[i], ids[i + 1]}; }
    const int t = point(p[n - 1].b);
    find(t)->links = closed ? std::array{ids[n - 1], ids[0]} : std::array{ids[n - 1], 0};
    for (std::size_t i = 0; i < n; ++i) if (p[i].center) through(ids[i], at(p[i], 0.5));
    return ids;
}

std::vector<int> Sketch::pointsOn(int f) const {
    std::vector<int> out;
    for (const Element& e : items) if (e.kind == Kind::Point && f && e.linkedTo(f)) out.push_back(e.id);
    return out;
}
bool Sketch::trimmed(int f) const { const Element* e = find(f); return e && (e->kind == Kind::Curve || pointsOn(f).size() == 2); }

Profile Sketch::segments(int f) const {
    const Element* e = find(f);
    Profile out;
    if (!e || e->kind == Kind::Point) return out;
    if (e->kind == Kind::Curve) {
        for (std::size_t i = 1; i < e->curve.size(); ++i) out.push_back({e->curve[i - 1], e->curve[i], {}, false});
        return out;
    }
    const auto pts = pointsOn(f);
    if (e->kind == Kind::Circle && pts.size() < 2) {
        const Point a = e->p + Point{e->radius, 0};
        for (int i = 0; i < 3; ++i) {
            const double k = (e->ccw ? 2 : -2) * kPi / 3;
            const auto on = [&](int j) { return j % 3 == 0 ? a : e->p + Point{e->radius * std::cos(k * j), e->radius * std::sin(k * j)}; };
            out.push_back({on(i), on(i + 1), e->p, e->ccw});
        }
        return out;
    }
    if (pts.size() < 2) return out;
    Point a = find(pts[0])->p, b = find(pts[1])->p;
    if (e->kind == Kind::Line) return {{a, b, {}, false}};
    // The short side unless the arc has been switched to the long one.
    Segment s{a, b, e->p, e->ccw};
    if ((std::abs(sweepOf(s)) > kPi + 1e-9) != e->major) std::swap(s.a, s.b);
    addPieces(out, s);
    return out;
}

OrderedShape Sketch::connected(int f) const {
    OrderedShape out;
    const Element* start = find(f);
    if (!start || start->kind == Kind::Point) return out;
    const auto neighbours = [&](int id) {
        std::vector<std::pair<int, int>> n; // point, feature
        for (const int p : pointsOn(id)) { const Element* e = find(p); n.emplace_back(p, e->links[0] == id ? e->links[1] : e->links[0]); }
        return n;
    };
    // Walk back to one end, then forward through the shape.
    int first = f, via = 0;
    for (;;) {
        bool moved = false;
        for (const auto& [p, n] : neighbours(first)) if (p != via && n != 0) { first = n; via = p; moved = true; break; }
        if (!moved || first == f) break;
    }
    out.closed = first == f && via != 0;
    if (start->kind == Kind::Circle && pointsOn(f).empty()) out.closed = true;
    if (start->kind == Kind::Curve && start->curve.size() > 2 && distance(start->curve.front(), start->curve.back()) < 1e-6) out.closed = true;
    int id = first;
    via = 0;
    if (out.closed && !neighbours(first).empty()) via = neighbours(first).front().first;
    do {
        out.features.push_back(id);
        out.parts.push_back(segments(id));
        int next = 0;
        for (const auto& [p, n] : neighbours(id)) if (p != via && n != 0) { next = n; via = p; break; }
        id = next;
    } while (id != 0 && id != first && out.features.size() <= items.size());
    // Turn each piece so that it starts where the previous one ended.
    const auto flip = [](Profile& p) { std::ranges::reverse(p); for (Segment& s : p) s = s.reversed(); };
    for (std::size_t i = 0; i + 1 < out.parts.size(); ++i) {
        Profile &a = out.parts[i], &b = out.parts[i + 1];
        if (a.empty() || b.empty()) continue;
        if (i == 0) {
            const double keep = std::min(distance(a.back().b, b.front().a), distance(a.back().b, b.back().b));
            const double turn = std::min(distance(a.front().a, b.front().a), distance(a.front().a, b.back().b));
            if (turn < keep) flip(a);
        }
        if (distance(a.back().b, b.back().b) < distance(a.back().b, b.front().a)) flip(b);
    }
    return out;
}
std::vector<Profile> Sketch::shapes(int g) const {
    std::vector<Profile> out;
    std::vector<int> seen;
    for (const Element& e : items) {
        if (e.group != g || e.kind == Kind::Point || std::ranges::find(seen, e.id) != seen.end()) continue;
        const OrderedShape s = connected(e.id);
        seen.insert(seen.end(), s.features.begin(), s.features.end());
        if (Profile p = s.profile(); !p.empty()) out.push_back(std::move(p));
    }
    return out;
}
bool Sketch::liesOn(int f, Point p, double tol) const {
    const Element* e = find(f);
    if (!e) return false;
    switch (e->kind) {
    case Kind::Point: return distance(e->p, p) < tol;
    case Kind::Line: return std::abs(cross(p - e->p, e->dir())) < tol;
    case Kind::Circle: return std::abs(distance(p, e->p) - e->radius) < tol;
    case Kind::Curve: return !e->curve.empty() && (distance(e->curve.front(), p) < tol || distance(e->curve.back(), p) < tol);
    }
    return false;
}

Connection Sketch::connect(const std::vector<int>& sel, const std::vector<Point>& chosen) {
    std::vector<int> pts, feats;
    for (const int id : sel) if (const Element* e = find(id)) (e->kind == Kind::Point ? pts : feats).push_back(id);
    // Selected connectors or terminators alone: break them.
    if (feats.empty()) {
        bool any = false;
        for (const int id : pts) { Element* e = find(id); any |= e->state() != PointState::Plain; e->links = {}; }
        if (any) return {Connection::Disconnected, {}, {}};
        return {Connection::Failed, {}, "Select a connected point, or features that meet."};
    }
    const auto free = [&](int f) { return pointsOn(f).size() < 2; };
    if (pts.empty() && feats.size() == 2) {
        // Already joined to each other: disconnect.
        bool joined = false;
        if (chosen.empty()) for (Element& e : items) if (e.kind == Kind::Point && e.linkedTo(feats[0]) && e.linkedTo(feats[1])) { e.links = {}; joined = true; }
        if (joined) return {Connection::Disconnected, {}, {}};
        if (!free(feats[0]) || !free(feats[1])) return {Connection::Failed, {}, "One of the features already has two connections."};
        std::vector<Point> hits = chosen.empty() ? intersections(*find(feats[0]), *find(feats[1])) : chosen;
        if (hits.empty()) return {Connection::Failed, {}, "The features do not meet."};
        if (chosen.empty() && hits.size() > 1) return {Connection::Choose, hits, {}};
        for (const Point h : hits) {
            // Joined there already: a second connector would leave nothing of them.
            if (std::ranges::any_of(items, [&](const Element& e) { return e.kind == Kind::Point && e.linkedTo(feats[0]) && e.linkedTo(feats[1]) && distance(e.p, h) < 1e-4; })) continue;
            if (!free(feats[0]) || !free(feats[1])) break;
            int id = 0;
            for (const Element& e : items) if (e.kind == Kind::Point && e.state() == PointState::Plain && e.group == find(feats[0])->group && distance(e.p, h) < 1e-4) id = e.id;
            if (!id) { id = point(h); Element* e = find(id); const Element* f = find(feats[0]); e->group = f->group; e->plane = f->plane; e->depth = f->depth; }
            find(id)->links = {feats[0], feats[1]};
        }
        return {Connection::Done, {}, {}};
    }
    if (feats.size() > 2 || pts.empty()) return {Connection::Failed, {}, "Select a point and the features that meet there."};
    for (const int f : feats) for (const int p : pts) if (!liesOn(f, find(p)->p)) return {Connection::Failed, {}, "The point does not lie on the feature."};
    if (feats.size() == 2 && pts.size() == 1) {
        Element* e = find(pts[0]);
        if (e->linkedTo(feats[0]) && e->linkedTo(feats[1])) { e->links = {}; return {Connection::Disconnected, {}, {}}; }
        for (const int f : feats) if (!e->linkedTo(f) && !free(f)) return {Connection::Failed, {}, "One of the features already has two connections."};
        e->links = {feats[0], feats[1]};
        return {Connection::Done, {}, {}};
    }
    if (feats.size() != 1) return {Connection::Failed, {}, "Select a point and the features that meet there."};
    bool cut = false;
    for (const int p : pts) {
        Element* e = find(p);
        if (e->linkedTo(feats[0])) { for (int& l : e->links) if (l == feats[0]) l = 0; if (!e->links[0]) std::swap(e->links[0], e->links[1]); cut = true; continue; }
        if (!free(feats[0]) || e->state() == PointState::Connector) return {Connection::Failed, {}, "One of the features already has two connections."};
        (e->links[0] ? e->links[1] : e->links[0]) = feats[0];
    }
    return {cut ? Connection::Disconnected : Connection::Done, {}, {}};
}

void Sketch::erase(const std::vector<int>& ids) {
    const auto gone = [&](int id) { return std::ranges::find(ids, id) != ids.end(); };
    std::erase_if(items, [&](const Element& e) {
        if (gone(e.id)) return true;
        // A point goes with the last feature that used it.
        return e.kind == Kind::Point && e.links[0] && gone(e.links[0]) && (!e.links[1] || gone(e.links[1]));
    });
    for (Element& e : items) {
        for (int& l : e.links) if (l && gone(l)) l = 0;
        if (!e.links[0]) std::swap(e.links[0], e.links[1]);
    }
}
// An arc uses the side of its circle where this place is. For half a circle the order of its two points would decide.
void Sketch::through(int arc, Point on) {
    Element* e = find(arc);
    if (!e || e->kind != Kind::Circle || pointsOn(arc).size() != 2) return;
    if (std::ranges::none_of(segments(arc), [&](const Segment& s) { const double t = where(s, on); return t > -1e-6 && t < 1 + 1e-6; })) e->major = !e->major;
}
void Sketch::reverse(int id) {
    Element* e = find(id);
    if (!e || e->kind != Kind::Circle) return;
    e->ccw = !e->ccw;
    const auto pts = pointsOn(id);
    if (pts.size() == 2 && std::abs(std::abs(sweepOf({find(pts[0])->p, find(pts[1])->p, e->p, e->ccw})) - kPi) > 1e-9) e->major = !e->major; // for half a circle the direction alone gives the other half
}

void Sketch::apply(const std::vector<int>& ids, const std::function<Point(Point)>& map) {
    detach(ids);
    const Point o = map({0, 0});
    const bool mirrored = cross(map({1, 0}) - o, map({0, 1}) - o) < 0;
    const double scale = length(map({1, 0}) - o);
    for (const int id : ids) {
        Element* e = find(id);
        if (!e) continue;
        if (e->kind == Kind::Line) e->angle = angleOf(map(e->p + e->dir()) - map(e->p));
        e->p = map(e->p);
        e->radius *= scale;
        if (mirrored) e->ccw = !e->ccw;
        for (Point& p : e->curve) p = map(p);
    }
}
void Sketch::detach(const std::vector<int>& ids) {
    const auto in = [&](int id) { return std::ranges::find(ids, id) != ids.end(); };
    for (Element& e : items) {
        if (e.kind != Kind::Point) continue;
        for (int& l : e.links) if (l && in(l) != in(e.id)) l = 0;
        if (!e.links[0]) std::swap(e.links[0], e.links[1]);
    }
}
std::vector<int> Sketch::withPoints(const std::vector<int>& ids) const {
    std::vector<int> out = ids;
    for (const int id : ids) for (const int p : pointsOn(id)) if (std::ranges::find(out, p) == out.end()) out.push_back(p);
    std::ranges::sort(out); // as they were made: the order of its points decides which half of a circle is used
    return out;
}
std::vector<int> Sketch::copy(const std::vector<int>& ids) {
    std::map<int, int> to;
    for (const int id : ids) if (const Element* e = find(id)) { Element c = *e; c.id = nextId; to[id] = nextId++; items.push_back(std::move(c)); }
    std::vector<int> out;
    for (const auto& [from, id] : to) {
        out.push_back(id);
        Element* e = find(id);
        for (int& l : e->links) { const auto i = to.find(l); l = i == to.end() ? 0 : i->second; }
        if (!e->links[0]) std::swap(e->links[0], e->links[1]);
    }
    return out;
}

void Sketch::replaceCorner(int connector, int a, int b, Point onA, Point onB, int middle) {
    const Element old = *find(connector);
    std::erase_if(items, [&](const Element& e) { return e.id == connector; });
    for (const auto& [f, p] : {std::pair{a, onA}, std::pair{b, onB}}) {
        const int id = point(p);
        Element* e = find(id);
        e->group = old.group; e->plane = old.plane; e->depth = old.depth;
        e->links = {f, middle};
    }
    Element* m = find(middle);
    m->group = old.group; m->plane = old.plane; m->depth = old.depth;
}
std::expected<std::vector<int>, std::string> Sketch::fillet(int connector, double r) {
    const Element* c = find(connector);
    if (!c || c->state() != PointState::Connector) return std::unexpected("Select points that connect two features.");
    if (r <= 0) return std::unexpected("The radius must be positive.");
    const int a = c->links[0], b = c->links[1];
    const Profile sa = segments(a), sb = segments(b);
    if (sa.empty() || sb.empty() || find(a)->kind == Kind::Curve || find(b)->kind == Kind::Curve) return std::unexpected("Both features must be connected at both ends.");
    const auto touch = [](const Element& e, Point centre) { return e.kind == Kind::Line ? e.p + e.dir() * dot(centre - e.p, e.dir()) : e.p + unit(centre - e.p) * e.radius; };
    const auto on = [](const Profile& s, Point p) { return std::ranges::any_of(s, [&](const Segment& g) { const double t = where(g, p); return t > -1e-6 && t < 1 + 1e-6 && distance(at(g, std::clamp(t, 0.0, 1.0)), p) < 1e-4; }); };
    double best = 1e300;
    CircleAnswer answer{};
    Point ta, tb;
    for (const CircleAnswer& k : tangentCircles(*find(a), *find(b), r)) {
        const Point pa = touch(*find(a), k.centre), pb = touch(*find(b), k.centre);
        if (!on(sa, pa) || !on(sb, pb) || distance(pa, pb) < 1e-6) continue;
        if (const double d = distance(pa, c->p) + distance(pb, c->p); d < best) { best = d; answer = k; ta = pa; tb = pb; }
    }
    if (best > 1e299) return std::unexpected("The radius is too large for this corner.");
    const Point corner = c->p;
    const int arc = circle(answer.centre, r);
    find(arc)->ccw = cross(ta - answer.centre, tb - answer.centre) > 0;
    replaceCorner(connector, a, b, ta, tb, arc);
    // What is left of an arc stays on its own side of the circle, also when it is now less than half of it.
    const auto middle = [&](const Profile& s, Point cut) {
        Segment g{s.front().a, s.back().b, s.front().center, s.front().ccw};
        (distance(g.a, corner) < distance(g.b, corner) ? g.a : g.b) = cut;
        return at(g, 0.5);
    };
    if (sa.front().center) through(a, middle(sa, ta));
    if (sb.front().center) through(b, middle(sb, tb));
    return std::vector{arc};
}
std::expected<std::vector<int>, std::string> Sketch::chamfer(int connector, double size, ChamferBy by) {
    const Element* c = find(connector);
    if (!c || c->state() != PointState::Connector) return std::unexpected("Select points that connect two features.");
    const int a = c->links[0], b = c->links[1];
    const Profile sa = segments(a), sb = segments(b);
    if (sa.size() != 1 || sb.size() != 1 || sa[0].center || sb[0].center) return std::unexpected("A chamfer needs two trimmed lines.");
    const Point o = c->p;
    const Point ea = distance(sa[0].a, o) > distance(sa[0].b, o) ? sa[0].a : sa[0].b, eb = distance(sb[0].a, o) > distance(sb[0].b, o) ? sb[0].a : sb[0].b;
    const Point u = unit(ea - o), v = unit(eb - o);
    const double half = std::acos(std::clamp(dot(u, v), -1.0, 1.0)) / 2;
    const double side = by == ChamferBy::Side ? size : by == ChamferBy::Depth ? size / std::cos(half) : size / (2 * std::sin(half));
    if (!(side > 0) || side >= distance(ea, o) || side >= distance(eb, o)) return std::unexpected("The chamfer is too large for this corner.");
    const Point pa = o + u * side, pb = o + v * side;
    const int l = line(pa, pb);
    replaceCorner(connector, a, b, pa, pb, l);
    return std::vector{l};
}

OnProfile nearest(const Profile& p, Point q) {
    OnProfile best;
    double d = 1e300;
    for (std::size_t i = 0; i < p.size(); ++i) {
        for (const double t : {std::clamp(where(p[i], p[i].center && distance(q, *p[i].center) > 1e-9 ? *p[i].center + unit(q - *p[i].center) * p[i].radius() : q), 0.0, 1.0), 0.0, 1.0}) {
            const Point c = at(p[i], t);
            if (const double e = distance(c, q); e < d - 1e-12) { d = e; best = {i, t, c}; }
        }
    }
    return best;
}
Profile between(const Profile& p, Point a, Point b) {
    if (p.empty()) return {};
    OnProfile f = nearest(p, a), t = nearest(p, b);
    const auto after = [](const OnProfile& x, const OnProfile& y) { return x.segment > y.segment || (x.segment == y.segment && x.t > y.t); };
    if (after(f, t)) std::swap(f, t);
    Profile out;
    for (std::size_t i = f.segment; i <= t.segment; ++i) {
        const Point s = i == f.segment ? f.p : p[i].a, e = i == t.segment ? t.p : p[i].b;
        if (distance(s, e) > 1e-7) out.push_back({s, e, p[i].center, p[i].ccw});
    }
    return out;
}
namespace {
bool after(const OnProfile& x, const OnProfile& y) { return x.segment > y.segment || (x.segment == y.segment && x.t > y.t); }
// Makes the far end longer.
void lengthen(Segment& s, double by) {
    if (!s.center) { s.b = s.b + unit(s.b - s.a) * by; return; }
    const double sweep = sweepOf(s), room = std::max(0.0, 2 * kPi * 0.97 - std::abs(sweep));
    s.b = at(s, 1 + std::min(by / s.radius(), room) / std::abs(sweep));
}
// The line or arc a marker belongs to: the one that starts at the start marker, or stops at the end marker.
std::size_t owner(const Profile& p, const OnProfile& m, bool end) {
    const bool closed = isClosed(p, 1e-3);
    if (end && m.t < 1e-9 && (closed || m.segment > 0)) return (m.segment + p.size() - 1) % p.size();
    if (!end && m.t > 1 - 1e-9 && (closed || m.segment + 1 < p.size())) return (m.segment + 1) % p.size();
    return m.segment;
}
} // namespace
bool wholeWay(const Profile& p, const Markers& m) { return isClosed(p, 1e-3) && distance(m.a, m.b) < 1e-6; }
Markers inOrder(const Profile& p, Markers m) {
    if (!p.empty() && after(nearest(p, m.a), nearest(p, m.b))) return {m.b, m.a, 0, 0};
    return m;
}
Markers markersOn(const Profile& p, const Markers& m) {
    if (p.empty()) return m;
    return after(nearest(p, m.a), nearest(p, m.b)) ? Markers{m.b, m.a, m.beyondB, m.beyondA} : m;
}
Profile markedLine(const Profile& p, const Markers& given) {
    if (wholeWay(p, given)) return startingAt(p, given.a);
    const Markers m = inOrder(p, given);
    Profile out = between(p, m.a, m.b);
    if (out.empty()) return out;
    if (m.beyondA > 0) { Segment s = out.front().reversed(); lengthen(s, m.beyondA); out.front() = s.reversed(); }
    if (m.beyondB > 0) lengthen(out.back(), m.beyondB);
    return out;
}
Profile markedMaterial(const Profile& p, const Markers& given) {
    Markers m = inOrder(p, given);
    if (p.empty() || (m.beyondA <= 0 && m.beyondB <= 0)) return p;
    const bool closed = isClosed(p, 1e-3); // all of it round to the start again would cross the line that goes on
    if (m.beyondA <= 0) m.a = p.front().a;
    if (m.beyondB <= 0 && !closed) m.b = p.back().b;
    Profile out = markedLine(p, m);
    // The tool may go past the centre line, but there is no material on the other side.
    const auto stop = [](const Segment& s, Point& e, Point o) { if (!s.center && e.x < 0 && o.x > e.x) e = lerp(e, o, std::clamp(-e.x / (o.x - e.x), 0.0, 1.0)); };
    if (!out.empty()) { stop(out.front(), out.front().a, out.front().b); stop(out.back(), out.back().b, out.back().a); }
    std::erase_if(out, [](const Segment& s) { return !s.center && distance(s.a, s.b) < 1e-7; });
    return out;
}
namespace {
// Moves the other marker out of the way of the one that was just moved.
Markers makeWay(const Profile& p, Markers m, bool end) {
    if (isClosed(p, 1e-3)) return m; // round a closed shape there is always a way from the start to the end
    const OnProfile a = nearest(p, m.a), b = nearest(p, m.b);
    if (!after(a, b) && distance(a.p, b.p) > 1e-6) return m;
    const Segment& own = p[owner(p, end ? b : a, end)];
    Point& other = end ? m.a : m.b;
    const Point was = other;
    other = end ? own.a : own.b;
    if (distance(was, other) > 1e-6) (end ? m.beyondA : m.beyondB) = 0;
    if (distance(m.a, m.b) < 1e-6) (end ? m.b : m.a) = end ? own.b : own.a; // never nothing
    return m;
}
} // namespace
Markers placeMarker(const Profile& p, Markers m, bool end, Point at) {
    if (p.empty()) return m;
    (end ? m.b : m.a) = nearest(p, at).p;
    (end ? m.beyondB : m.beyondA) = 0;
    return makeWay(p, m, end);
}
Markers dragMarker(const Profile& p, Markers m, bool end, Point to, double snap, MarkerGrip grip) {
    if (p.empty()) return m;
    const OnProfile on = nearest(p, to);
    if (!end && wholeWay(p, m)) { // the end goes with it, and it is still all the way round
        m.a = m.b = grip == MarkerGrip::Square ? pointAt(p[on.segment], 0.5) : on.p;
        return m;
    }
    if (grip == MarkerGrip::Square) {
        (end ? m.b : m.a) = end ? p[on.segment].b : p[on.segment].a;
        (end ? m.beyondB : m.beyondA) = 0;
        return makeWay(p, m, end);
    }
    if (grip == MarkerGrip::Circle) {
        const Segment& own = p[owner(p, nearest(p, end ? m.b : m.a), end)];
        Segment s = end ? own : own.reversed(); // out along it
        const double t = where(s, to), over = (t - 1) * lengthOf(s);
        const double room = s.center ? (2 * kPi - std::abs(sweepOf(s))) * s.radius() : 1e300;
        const bool past = t > 1 && over < room * 0.97, front = s.center && t > 1 && over > room / 2; // an arc comes round to its other end
        (end ? m.beyondB : m.beyondA) = past && !front && over > snap ? std::max(0.1, std::round(over * 10) / 10) : 0;
        (end ? m.b : m.a) = at(s, front ? 0.0 : std::clamp(t, 0.0, 1.0));
        if (wholeWay(p, m)) return {m.a, m.b, 0, 0}; // there is nothing to go past
        return makeWay(p, m, end);
    }
    Point place = on.p;
    double beyond = 0;
    if (!isClosed(p, 1e-3)) {
        Segment s = end ? p.back() : p.front().reversed();
        const double t = where(s, to), over = (t - 1) * lengthOf(s);
        const bool near = !s.center || over < (2 * kPi - std::abs(sweepOf(s))) * s.radius() / 2;
        if (t > 1 && over > snap && near) {
            const Point corner = s.b;
            lengthen(s, over);
            if (distance(s.b, to) < distance(on.p, to)) { place = corner; beyond = std::max(0.1, std::round(over * 10) / 10); }
        }
    }
    (end ? m.b : m.a) = place;
    (end ? m.beyondB : m.beyondA) = beyond;
    return makeWay(p, m, end);
}
double markerNumber(const Profile& p, const Markers& m, bool end) {
    if (p.empty()) return 0;
    if (const double beyond = end ? m.beyondB : m.beyondA; beyond > 0) return beyond;
    const OnProfile on = nearest(p, end ? m.b : m.a);
    const std::size_t i = owner(p, on, end);
    const double t = i == on.segment ? on.t : end ? 1.0 : 0.0, inside = lengthOf(p[i]) * (end ? 1 - t : t);
    return inside < 1e-9 ? 0 : -inside;
}
std::expected<Markers, std::string> moveMarker(const Profile& p, Markers m, bool end, double number) {
    if (p.empty()) return std::unexpected("Select the shape to machine.");
    const Segment& s = p[owner(p, nearest(p, end ? m.b : m.a), end)];
    const double inside = std::max(0.0, -number) / std::max(1e-12, lengthOf(s));
    if (inside >= 1) return std::unexpected("The number is longer than the line or arc the marker is on.");
    (end ? m.b : m.a) = at(s, end ? 1 - inside : inside);
    (end ? m.beyondB : m.beyondA) = std::max(0.0, number);
    if (const OnProfile a = nearest(p, m.a), b = nearest(p, m.b); (!isClosed(p, 1e-3) && !after(b, a)) || distance(a.p, b.p) < 1e-6) return std::unexpected("The start point has to stay in front of the end point.");
    return m;
}
Profile frontFirst(Profile p, bool inside) {
    if (p.empty()) return p;
    const Point a = p.front().a, b = p.back().b;
    const bool turn = std::abs(a.z - b.z) > 1e-6 ? a.z < b.z : inside ? a.x < b.x : a.x > b.x;
    if (turn) { std::ranges::reverse(p); for (Segment& s : p) s = s.reversed(); }
    return p;
}
namespace {
// Whether an open line goes away from the centre where it is seen from the front, which is all that a tool there meets.
bool runsOutwards(const Profile& p) {
    const Polyline l = toPolyline(p, 0.1);
    const double front = std::ranges::max(l, {}, &Point::z).z;
    // Whether the line goes on towards the chuck from one of its points, in one of the two directions.
    const auto goesBack = [&](std::size_t from, int step) {
        for (auto i = static_cast<std::ptrdiff_t>(from) + step; i >= 0 && i < std::ssize(l); i += step) if (const double d = l[static_cast<std::size_t>(i)].z - l[from].z; std::abs(d) > 1e-6) return d < 0;
        return false;
    };
    double out = 0;
    for (std::size_t i = 1; i < l.size(); ++i) {
        const Point m = lerp(l[i - 1], l[i], 0.5);
        bool hidden = false;
        for (std::size_t k = 1; k < l.size() && !hidden; ++k) {
            const Point a = l[k - 1], b = l[k];
            if (k == i || std::abs(b.x - a.x) < 1e-9 || m.x < std::min(a.x, b.x) || m.x > std::max(a.x, b.x)) continue;
            hidden = lerp(a, b, (m.x - a.x) / (b.x - a.x)).z > m.z + 1e-6;
        }
        if (hidden) continue;
        // A wall that only goes on from its inner end is a step in a hole or one side of a groove. It says nothing about a front face.
        const bool up = l[i].x > l[i - 1].x;
        if (std::min(l[i].z, l[i - 1].z) < front - 1e-6 && (up ? goesBack(i - 1, -1) && !goesBack(i, 1) : goesBack(i, 1) && !goesBack(i - 1, -1))) continue;
        out += l[i].x - l[i - 1].x;
    }
    return std::abs(out) > 1e-6 ? out > 0 : p.front().a.z > p.back().b.z;
}
// The first and the last point of an arc along the spindle become corners, so that a shape can begin and end there.
Profile splitAtTheEnds(const Profile& p) {
    Profile out;
    for (const Segment& s : p) {
        std::vector<double> t{0, 1};
        if (s.center) for (const double r : {s.radius(), -s.radius()}) if (const Point q = *s.center + Point{r, 0}; distance(at(s, std::clamp(where(s, q), 0.0, 1.0)), q) < 1e-6) if (const double u = where(s, q); u > 1e-6 && u < 1 - 1e-6) t.push_back(u);
        std::ranges::sort(t);
        for (std::size_t i = 1; i < t.size(); ++i) out.push_back({i == 1 ? s.a : at(s, t[i - 1]), i + 1 == t.size() ? s.b : at(s, t[i]), s.center, s.ccw});
    }
    return out;
}
// A ring runs round the material. Nothing is turned at its back, so that is where it is opened, on the side of the cut.
Profile openedAtTheBack(Profile p, bool outer) {
    const double back = std::ranges::min(p, {}, [](const Segment& s) { return s.a.z; }).a.z;
    const auto there = [back](Point q) { return q.z < back + 1e-6; };
    const auto flat = [&](const Segment& s) { return !s.center && there(s.a) && there(s.b); };
    const bool face = std::ranges::any_of(p, flat);
    auto best = p.end();
    for (auto i = p.begin(); i != p.end(); ++i)
        if (face ? flat(*i) : there(i->a)) if (best == p.end() || (outer ? i->a.x > best->a.x : i->a.x < best->a.x)) best = i;
    std::ranges::rotate(p, best);
    if (face && !std::ranges::all_of(p, flat)) {
        while (flat(p.front())) p.erase(p.begin());
        while (flat(p.back())) p.pop_back();
    } else p.front().a = at(p.front(), std::min(0.5, 0.01 / std::max(1e-9, lengthOf(p.front())))); // both ends at one place could not be told apart
    return p;
}
} // namespace
Profile cuttingLine(Profile p, Approach way) {
    if (p.empty()) return p;
    if (!isClosed(p, 1e-3)) {
        if (way == Approach::Face) return runsOutwards(p) ? reversed(p) : p;
        const Polyline l = toPolyline(p, 0.01);
        if (std::max(l.front().z, l.back().z) > std::ranges::max(l, {}, &Point::z).z - 1e-6) return frontFirst(std::move(p), way == Approach::Inside);
        // Both ends are behind the front, as in a ring that is open at the back. The material goes on behind all of it.
        Polyline ring = l;
        const double back = std::ranges::min(l, {}, &Point::z).z - 1;
        for (const Point q : {l.back(), l.front()}) ring.push_back({back, q.x});
        return (area({ring}) > 0) == (way == Approach::Outside) ? p : reversed(p);
    }
    p = splitAtTheEnds(p);
    // Outside, the material is to the left of the cut. In a hole and on the front it is to the right.
    if ((area({toPolyline(p, 0.01)}) > 0) != (way == Approach::Outside)) p = reversed(p);
    const auto centre = [](const Segment& s) { return !s.center && std::abs(s.a.x) < 1e-6 && std::abs(s.b.x) < 1e-6; };
    const auto i = std::ranges::find_if(p, centre);
    if (i == p.end()) return openedAtTheBack(std::move(p), way == Approach::Outside);
    std::ranges::rotate(p, i);
    std::erase_if(p, centre);
    return p;
}
namespace {
// Behind its end an open shape carries on along the spindle. It runs from the front, or from the centre out.
Profile closedBehind(Profile p, bool inside, const Region& stock) {
    Box b = *bounds({toPolyline(p, 0.01)});
    if (const auto s = bounds(stock)) b = {std::min(b.zMin, s->zMin), std::max(b.zMax, s->zMax), 0, std::max(b.xMax, s->xMax)};
    const Point a = p.front().a, e = p.back().b;
    const double back = b.zMin - 10, side = inside ? b.xMax + 10 : 0.0;
    Point at = e;
    for (const Point q : {Point{back, e.x}, Point{back, side}, Point{a.z, side}, a}) { if (distance(at, q) > 1e-7) p.push_back({at, q, {}, false}); at = q; }
    return p;
}
std::expected<CutShape, std::string> filled(const Profile& given, const Profile& closed) {
    CutShape out;
    for (const Segment& s : given) if (s.center) out.arcs.push_back(s);
    Polyline l = toPolyline(closed, 0.001);
    for (Point& q : l) { if (q.x < -1e-3) return std::unexpected("The outline must stay on one side of the centre line."); q.x = std::max(0.0, q.x); }
    l.pop_back();
    if (l.size() < 3) return std::unexpected("The outline has no area.");
    out.region = normalized({l});
    if (area(out.region) < 1e-3) return std::unexpected("The outline has no area.");
    return out;
}
} // namespace
std::expected<CutShape, std::string> cutShape(Profile p, bool inside, const Region& stock) {
    if (p.empty()) return std::unexpected("Select the shape to machine.");
    return filled(p, isClosed(p, 1e-3) ? p : closedBehind(frontFirst(p, inside), inside, stock));
}
std::expected<CutShape, std::string> cutShape(Profile p, Approach way, const Region& stock) {
    if (p.empty()) return std::unexpected("Select the shape to machine.");
    if (isClosed(p, 1e-3)) return filled(p, p);
    if (way != Approach::Face) return filled(p, closedBehind(p, way == Approach::Inside, stock));
    // Of a hole in the front only the hole is drawn. The front face goes on from its mouth to the edge of the stock.
    Profile line = p;
    const Point mouth = p.front().a;
    if (const auto s = bounds(stock); s && s->xMax > mouth.x + 1e-3 && mouth.z > p.back().b.z + 1e-6 && mouth.z > bounds({toPolyline(p, 0.01)})->zMax - 1e-6) line.insert(line.begin(), {{mouth.z, s->xMax + 1}, mouth, {}, false});
    return filled(p, closedBehind(reversed(line), false, stock));
}

// ---- Constructions ----------------------------------------------------------
std::vector<Point> intersections(const Element& a, const Element& b) {
    constexpr Kind Line = Kind::Line, Circle = Kind::Circle, Curve = Kind::Curve;
    if (a.kind == Line && b.kind == Line) return lineLine(a.p, a.dir(), b.p, b.dir());
    if (a.kind == Line && b.kind == Circle) return lineCircle(a.p, a.dir(), b.p, b.radius);
    if (a.kind == Circle && b.kind == Line) return intersections(b, a);
    if (a.kind == Circle && b.kind == Circle) return circleCircle(a.p, a.radius, b.p, b.radius);
    if (b.kind == Curve && a.kind != Curve) return intersections(b, a);
    std::vector<Point> out;
    if (a.kind != Curve || a.curve.empty()) return out;
    for (const Point p : {a.curve.front(), a.curve.back()}) { // curves join at their ends
        const bool hit = b.kind == Curve ? !b.curve.empty() && (distance(b.curve.front(), p) < 1e-3 || distance(b.curve.back(), p) < 1e-3)
                       : b.kind == Line ? std::abs(cross(p - b.p, b.dir())) < 1e-3 : std::abs(distance(p, b.p) - b.radius) < 1e-3;
        if (hit) addUnique(out, p);
    }
    return out;
}
std::vector<LineAnswer> tangentLines(Point c1, double r1, Point c2, double r2) {
    std::vector<LineAnswer> out;
    const double d = distance(c1, c2);
    if (d < 1e-9) return out;
    const Point u = (c2 - c1) * (1 / d);
    const auto add = [&](Point n, double s2) { // n is the normal from circle 1 to the line
        const Point p = c1 + n * r1, q = c2 + n * (s2 * r2);
        const Point dir = distance(p, q) > 1e-9 ? unit(q - p) : left(n);
        for (const LineAnswer& o : out) if (std::abs(cross(o.p - p, dir)) < 1e-7 && std::abs(cross(Point{std::cos(o.angle), std::sin(o.angle)}, dir)) < 1e-9) return;
        out.push_back({p, angleOf(dir), p, q});
    };
    for (const double s2 : {1.0, -1.0}) {
        const double c = (r1 - s2 * r2) / d;
        if (std::abs(c) > 1 + 1e-9) continue;
        const double s = std::sqrt(std::max(0.0, 1 - c * c));
        for (const double k : {1.0, -1.0}) add(u * c + left(u) * (k * s), s2);
    }
    return out;
}
std::vector<CircleAnswer> tangentCircles(const Element& a, const Element& b, double r) {
    // Every place the centre can be: beside a line, or around a circle or point.
    const auto places = [r](const Element& e) {
        std::vector<Element> out;
        const auto ring = [&](double k) { if (k > 1e-9) { Element c; c.kind = Kind::Circle; c.p = e.p; c.radius = k; out.push_back(c); } };
        if (e.kind == Kind::Line) for (const double s : {1.0, -1.0}) { Element l = e; l.p = e.p + left(e.dir()) * (s * r); out.push_back(l); }
        else if (e.kind == Kind::Point) ring(r);
        else if (e.kind == Kind::Circle) { ring(e.radius + r); ring(std::abs(e.radius - r)); }
        return out;
    };
    std::vector<Point> centres;
    for (const Element& p : places(a)) for (const Element& q : places(b)) for (const Point c : intersections(p, q)) addUnique(centres, c);
    std::vector<CircleAnswer> out;
    for (const Point c : centres) out.push_back({c, r});
    return out;
}
std::vector<CircleAnswer> tangentCircles(const Element& a, const Element& b, const Element& c) {
    std::vector<CircleAnswer> out;
    const std::array in{a, b, c};
    // Unknowns z, x, r. Each row is A*z + B*x + C*r = D; circles add one quadratic.
    struct Row { double a, b, c, d; };
    for (int signs = 0; signs < 8; ++signs) {
        std::vector<Row> rows;
        const Element* base = nullptr;
        double baseR = 0;
        bool usable = true;
        for (int i = 0; i < 3; ++i) {
            const Element& e = in[static_cast<std::size_t>(i)];
            const double s = signs >> i & 1 ? -1.0 : 1.0;
            if (e.kind == Kind::Curve) usable = false;
            else if (e.kind == Kind::Line) { const Point n = left(e.dir()); rows.push_back({n.z, n.x, -s, dot(n, e.p)}); }
            else {
                const double ri = e.kind == Kind::Circle ? s * e.radius : 0.0; // distance = r + ri
                if (!base) { base = &e; baseR = ri; }
                else rows.push_back({2 * (e.p.z - base->p.z), 2 * (e.p.x - base->p.x), 2 * (ri - baseR), dot(e.p, e.p) - ri * ri - dot(base->p, base->p) + baseR * baseR});
            }
        }
        if (!usable) return {};
        const auto keep = [&](double z, double x, double r) {
            if (r < 1e-6 || r > 1e6 || !std::isfinite(z + x + r)) return;
            for (const Element& e : in) {
                const double d = distance({z, x}, e.p);
                const double off = e.kind == Kind::Line ? std::abs(std::abs(cross(Point{z, x} - e.p, e.dir())) - r)
                                 : e.kind == Kind::Point ? std::abs(d - r) : std::min(std::abs(d - r - e.radius), std::abs(d - std::abs(r - e.radius)));
                if (off > 1e-5) return;
            }
            for (const CircleAnswer& o : out) if (distance(o.centre, {z, x}) < 1e-5 && std::abs(o.radius - r) < 1e-5) return;
            out.push_back({{z, x}, r});
        };
        if (!base) {
            const Row &p = rows[0], &q = rows[1], &t = rows[2];
            const double det = p.a * (q.b * t.c - q.c * t.b) - p.b * (q.a * t.c - q.c * t.a) + p.c * (q.a * t.b - q.b * t.a);
            if (std::abs(det) < 1e-12) continue;
            keep((p.d * (q.b * t.c - q.c * t.b) - p.b * (q.d * t.c - q.c * t.d) + p.c * (q.d * t.b - q.b * t.d)) / det,
                 (p.a * (q.d * t.c - q.c * t.d) - p.d * (q.a * t.c - q.c * t.a) + p.c * (q.a * t.d - q.d * t.a)) / det,
                 (p.a * (q.b * t.d - q.d * t.b) - p.b * (q.a * t.d - q.d * t.a) + p.d * (q.a * t.b - q.b * t.a)) / det);
            continue;
        }
        // The two planes meet in a line u = o + t*v; put it into the quadratic.
        const Row &p = rows[0], &q = rows[1];
        const std::array v{p.b * q.c - p.c * q.b, p.c * q.a - p.a * q.c, p.a * q.b - p.b * q.a};
        std::array<double, 3> o{};
        if (std::abs(v[2]) >= std::abs(v[0]) && std::abs(v[2]) >= std::abs(v[1])) { if (std::abs(v[2]) < 1e-12) continue; o = {(p.d * q.b - p.b * q.d) / v[2], (p.a * q.d - p.d * q.a) / v[2], 0}; }
        else if (std::abs(v[0]) >= std::abs(v[1])) o = {0, (p.d * q.c - p.c * q.d) / v[0], (p.b * q.d - p.d * q.b) / v[0]};
        else o = {(p.c * q.d - p.d * q.c) / v[1], 0, (p.d * q.a - p.a * q.d) / v[1]};
        const double fz = o[0] - base->p.z, fx = o[1] - base->p.x, fr = o[2] + baseR;
        const double qa = v[0] * v[0] + v[1] * v[1] - v[2] * v[2], qb = 2 * (fz * v[0] + fx * v[1] - fr * v[2]), qc = fz * fz + fx * fx - fr * fr;
        const auto solution = [&](double t) { keep(o[0] + t * v[0], o[1] + t * v[1], o[2] + t * v[2]); };
        const double size = std::max({v[0] * v[0], v[1] * v[1], v[2] * v[2]});
        if (std::abs(qa) < 1e-10 * size) { if (std::abs(qb) > 1e-12) solution(-qc / qb); continue; }
        const double disc = qb * qb - 4 * qa * qc;
        if (disc < -1e-9 * qb * qb) continue;
        const double root = std::sqrt(std::max(0.0, disc));
        solution((-qb + root) / (2 * qa));
        solution((-qb - root) / (2 * qa));
    }
    return out;
}

// ---- Shapes -----------------------------------------------------------------
Profile roundedPolygon(const Polyline& c, double r) {
    Profile lines;
    for (std::size_t i = 0; i < c.size(); ++i) lines.push_back({c[i], c[(i + 1) % c.size()], {}, false});
    if (r <= 0) return lines;
    std::vector<Segment> arcs(lines.size());
    for (std::size_t i = 0; i < lines.size(); ++i) if (!filletCorner(lines[i], lines[(i + 1) % lines.size()], r, arcs[i])) return {};
    Profile out;
    for (std::size_t i = 0; i < lines.size(); ++i) { if (distance(lines[i].a, lines[i].b) > 1e-7) out.push_back(lines[i]); out.push_back(arcs[i]); }
    return out;
}
Profile rectangleShape(Point c, double h, double v, double r) {
    return roundedPolygon({{c.z - h / 2, c.x - v / 2}, {c.z + h / 2, c.x - v / 2}, {c.z + h / 2, c.x + v / 2}, {c.z - h / 2, c.x + v / 2}}, r);
}
Profile polygonShape(Point c, int n, double d, bool toFlat, double r) {
    Polyline p;
    const double radius = toFlat ? d / std::cos(kPi / n) : d;
    for (int i = 0; i < n; ++i) { const double a = -kPi / 2 + kPi / n + 2 * kPi * i / n; p.push_back(c + Point{radius * std::cos(a), radius * std::sin(a)}); }
    return roundedPolygon(p, r);
}
Polyline ellipseShape(Point c, double rh, double rv) {
    const double r = std::max(rh, rv);
    const int n = std::max(24, static_cast<int>(std::ceil(kPi / std::acos(1 - std::min(0.0005 / r, 0.5)))));
    Polyline out;
    for (int i = 0; i < n; ++i) { const double a = 2 * kPi * i / n; out.push_back(c + Point{rh * std::cos(a), rv * std::sin(a)}); }
    out.push_back(out.front());
    return out;
}
std::expected<std::vector<Profile>, std::string> offsetShape(const Profile& p, double d, bool square) {
    if (p.empty()) return std::unexpected("Select a shape to offset.");
    if (d <= 0) return std::unexpected("The distance must be positive.");
    const bool closed = isClosed(p, 1e-4);
    std::vector<Profile> out;
    for (const double side : {d, -d}) { // left, then right of the direction of travel
        Profile moved;
        std::vector<Point> corners;
        bool lost = false;
        for (const Segment& s : p) {
            if (!s.center) { const Point n = left(unit(s.b - s.a)) * side; moved.push_back({s.a + n, s.b + n, {}, false}); }
            else {
                const double r = s.radius() + (s.ccw ? -side : side);
                if (r < 1e-6) { lost = true; break; }
                moved.push_back({*s.center + unit(s.a - *s.center) * r, *s.center + unit(s.b - *s.center) * r, s.center, s.ccw});
            }
            corners.push_back(s.b);
        }
        if (lost) continue;
        Profile done;
        const std::size_t n = moved.size();
        std::vector<std::optional<Segment>> arcs(n);
        for (std::size_t i = 0; i < n; ++i) {
            if (i + 1 == n && !closed) break;
            Segment &a = moved[i], &b = moved[(i + 1) % n];
            if (distance(a.b, b.a) < 1e-6) { b.a = a.b; continue; }
            const Point ta = a.center ? left(a.b - *a.center) * (a.ccw ? 1.0 : -1.0) : a.b - a.a, tb = b.center ? left(b.a - *b.center) * (b.ccw ? 1.0 : -1.0) : b.b - b.a;
            const bool opens = cross(ta, tb) * side < 0; // the outside of the corner
            if (opens && !square) { arcs[i] = Segment{a.b, b.a, corners[i], side < 0}; continue; }
            const auto hits = intersections(asElement(a), asElement(b));
            if (hits.empty()) { lost = true; break; }
            const Point h = *std::ranges::min_element(hits, {}, [&](Point q) { return distance(q, corners[i]); });
            a.b = h;
            b.a = h;
        }
        for (std::size_t i = 0; i < n && !lost; ++i) {
            // A line that turned round was shorter than the offset.
            if (!moved[i].center && dot(moved[i].b - moved[i].a, p[i].b - p[i].a) < -1e-9) lost = true;
            // An arc whose ends have passed each other is gone in the same way.
            if (moved[i].center) {
                const Point c = *moved[i].center;
                const auto along = [&](Point from, Point to) { return std::remainder(angleOf(to - c) - angleOf(from - c), 2 * kPi) * (p[i].ccw ? 1 : -1); };
                if (std::abs(sweepOf(p[i])) - along(p[i].a, moved[i].a) + along(p[i].b, moved[i].b) < 1e-9) lost = true;
            }
            done.push_back(moved[i]);
            if (arcs[i]) done.push_back(*arcs[i]);
        }
        if (!lost) out.push_back(std::move(done));
    }
    if (out.empty()) return std::unexpected("The distance is too large for this shape.");
    return out;
}
std::expected<Polyline, std::string> gearTooth(const Gear& g, double tol) {
    const double rp = g.pitchDiameter / 2, rb = rp * std::cos(radians(g.pressureAngle));
    const double top = g.internal ? rp + g.dedendum : rp + g.addendum, bottom = g.internal ? rp - g.addendum : rp - g.dedendum;
    if (g.teeth < 4 || rp <= 0 || bottom <= 0 || top <= rb || g.pressureAngle <= 0 || g.pressureAngle >= 45) return std::unexpected("The gear data is not valid.");
    const auto inv = [](double a) { return std::tan(a) - a; };
    const double width = g.toothWidth > 0 ? g.toothWidth : kPi * rp / g.teeth;
    const double half = width / (2 * rp) + inv(radians(g.pressureAngle)); // half angle of the tooth at the base circle
    const double start = std::max(rb, bottom);
    if (half - inv(std::acos(std::min(1.0, rb / top))) <= 0) return std::unexpected("The tooth is pointed before it reaches the outside diameter.");
    const auto flank = [&](double r) { return half - inv(std::acos(std::min(1.0, rb / r))); };
    const auto pol = [](double r, double a) { return Point{r * std::sin(a), r * std::cos(a)}; }; // the tooth points up
    const int n = std::clamp(static_cast<int>(std::ceil(std::sqrt((top - start) / std::max(1e-4, tol)))) * 2, 8, 400);
    const double pitch = kPi / g.teeth;
    Polyline side;
    side.push_back(pol(bottom, -pitch));
    side.push_back(pol(bottom, -flank(start)));
    for (int i = 0; i <= n; ++i) { const double r = start + (top - start) * i / n; side.push_back(pol(r, -flank(r))); }
    const auto round = [&](Polyline& l, std::size_t k, double r) { // fillet between a flank and a circle
        if (r <= 0 || k == 0 || k + 1 >= l.size()) return;
        Segment a{l[k - 1], l[k], {}, false}, b{l[k], l[k + 1], {}, false}, arc;
        const Point corner = l[k];
        std::size_t e = k + 1;
        while (e + 1 < l.size() && distance(l[e], corner) < r * 1.5) ++e;
        b.b = l[e];
        if (!filletCorner(a, b, r, arc)) return;
        Polyline pts{arc.a};
        appendPoints(distance(arc.a, a.b) < 1e-6 ? arc : arc.reversed(), tol, pts);
        l.erase(l.begin() + static_cast<long>(k), l.begin() + static_cast<long>(e));
        l.insert(l.begin() + static_cast<long>(k), pts.begin(), pts.end());
    };
    round(side, 1, g.rootFillet);
    const double tip = flank(top);
    Polyline out = side;
    for (int i = 1; i < 12; ++i) out.push_back(pol(top, -tip + 2 * tip * i / 12));
    if (g.topFillet > 0) round(out, side.size() - 1, g.topFillet);
    // The right side mirrors the left one.
    Polyline leftSide;
    for (const Point p : out) if (p.z < -1e-9) leftSide.push_back(p);
    out = leftSide;
    out.push_back({0, top});
    for (auto i = leftSide.rbegin(); i != leftSide.rend(); ++i) out.push_back({-i->z, i->x});
    std::erase_if(out, [prev = Point{1e9, 0}](Point p) mutable { const bool same = distance(p, prev) < 1e-7; prev = p; return same; });
    return out;
}
Polyline camShape(CamMotion m, double r0, double r1, double a0, double a1, bool cw, double tol) {
    double sweep = a1 - a0;
    while (sweep <= 0) sweep += 360;
    if (cw) sweep = sweep - 360 == 0 ? -360 : -(360 - sweep);
    const auto lift = [m](double t) {
        switch (m) {
        case CamMotion::UniformVelocity: return t;
        case CamMotion::Harmonic: return (1 - std::cos(kPi * t)) / 2;
        case CamMotion::Cycloid: return t - std::sin(2 * kPi * t) / (2 * kPi);
        case CamMotion::ModifiedSine: {
            const double k = 1 / (4 + kPi);
            if (t < 0.125) return k * (kPi * t - std::sin(4 * kPi * t) / 4);
            if (t < 0.875) return k * (2 + kPi * t - 9.0 / 4 * std::sin((kPi + 4 * kPi * t) / 3));
            return k * (4 + kPi * t - std::sin(4 * kPi * t) / 4);
        }
        }
        return t;
    };
    const int n = std::clamp(static_cast<int>(std::abs(radians(sweep)) * std::sqrt(std::max(r0, r1) / (8 * std::max(1e-4, tol)))) * 2, 16, 4000);
    Polyline out;
    for (int i = 0; i <= n; ++i) { const double t = double(i) / n, a = radians(a0 + sweep * t), r = r0 + (r1 - r0) * lift(t); out.push_back({r * std::cos(a), r * std::sin(a)}); }
    return out;
}

std::expected<std::vector<Profile>, std::string> combineShapes(const std::vector<Profile>& in, Combine how) {
    if (in.size() < 2) return std::unexpected("Select two or more closed shapes.");
    std::vector<Segment> arcs;
    for (const Profile& p : in) {
        if (!isClosed(p, 1e-3)) return std::unexpected("The shapes must be closed.");
        for (const Segment& s : p) if (s.center) arcs.push_back(s);
    }
    Region r = regionOf(in[0]);
    for (std::size_t i = 1; i < in.size(); ++i) {
        const Region o = regionOf(in[i]);
        r = how == Combine::Union ? unite(r, o) : how == Combine::Subtract ? subtract(r, o) : intersect(r, o);
    }
    std::vector<Profile> out;
    for (Polyline l : r) {
        if (l.size() < 3) continue;
        // Start at a sharp corner so that no arc is split at the seam.
        std::size_t best = 0;
        double sharp = -1;
        for (std::size_t i = 0; i < l.size(); ++i) { const Point a = unit(l[i] - l[(i + l.size() - 1) % l.size()]), b = unit(l[(i + 1) % l.size()] - l[i]); if (std::abs(cross(a, b)) > sharp) { sharp = std::abs(cross(a, b)); best = i; } }
        std::ranges::rotate(l, l.begin() + static_cast<long>(best));
        l.push_back(l.front());
        out.push_back(fitArcs(l, arcs, {}, {}, 0.0015));
    }
    if (out.empty()) return std::unexpected("Nothing is left of the shapes.");
    return out;
}
namespace {
Profile splitAt(const Profile& p, const std::vector<Profile>& others) {
    Profile out;
    for (const Segment& s : p) {
        std::vector<double> cuts;
        for (const Profile& o : others) for (const Segment& t : o) for (const Point q : crossings(s, t)) if (const double w = where(s, q); w > 1e-7 && w < 1 - 1e-7) cuts.push_back(w);
        std::ranges::sort(cuts);
        cuts.erase(std::unique(cuts.begin(), cuts.end(), [](double a, double b) { return b - a < 1e-7; }), cuts.end());
        double from = 0;
        cuts.push_back(1);
        for (const double c : cuts) { out.push_back({from == 0 ? s.a : at(s, from), c == 1 ? s.b : at(s, c), s.center, s.ccw}); from = c; }
    }
    return out;
}
} // namespace
std::vector<Profile> trimShape(const Profile& p, const Profile& closed, bool keepInside) {
    const Region r = regionOf(closed);
    std::vector<Segment> keep;
    for (const Segment& s : splitAt(p, {closed})) if (strictlyInside(r, at(s, 0.5)) == keepInside) keep.push_back(s);
    return chain(keep, 1e-5);
}
std::vector<Profile> sliceShapes(const std::vector<Profile>& shapes) {
    std::vector<Profile> out;
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        std::vector<Profile> others;
        for (std::size_t k = 0; k < shapes.size(); ++k) if (k != i) others.push_back(shapes[k]);
        Profile piece;
        const auto cutHere = [&](Point q) { return std::ranges::any_of(others, [&](const Profile& o) { return std::ranges::any_of(o, [&](const Segment& s) { const double t = where(s, q); return t > -1e-6 && t < 1 + 1e-6 && distance(at(s, std::clamp(t, 0.0, 1.0)), q) < 1e-6; }); }); };
        const std::size_t first = out.size();
        for (const Segment& s : splitAt(shapes[i], others)) { piece.push_back(s); if (cutHere(s.b)) { out.push_back(piece); piece.clear(); } }
        if (!piece.empty()) {
            // The seam of a closed shape is not a cut.
            if (out.size() > first && isClosed(shapes[i], 1e-4) && !cutHere(shapes[i].front().a)) out[first].insert(out[first].begin(), piece.begin(), piece.end());
            else out.push_back(piece);
        }
    }
    return out;
}

// ---- Curves -----------------------------------------------------------------
Polyline lineFit(const Polyline& in, double tol, bool closed) {
    Polyline p = in;
    if (closed && p.size() > 2) p.push_back(p.front());
    if (tol <= 0 || p.size() < 3) return p;
    std::vector<bool> keep(p.size(), false);
    keep.front() = keep.back() = true;
    const std::function<void(std::size_t, std::size_t)> split = [&](std::size_t a, std::size_t b) {
        double worst = tol;
        std::size_t k = 0;
        const double len = distance(p[a], p[b]);
        for (std::size_t i = a + 1; i < b; ++i) if (const double d = len < 1e-9 ? distance(p[i], p[a]) : std::abs(cross(p[i] - p[a], p[b] - p[a])) / len; d > worst) { worst = d; k = i; }
        if (k) { keep[k] = true; split(a, k); split(k, b); }
    };
    split(0, p.size() - 1);
    Polyline out;
    for (std::size_t i = 0; i < p.size(); ++i) if (keep[i]) out.push_back(p[i]);
    return out;
}
Polyline curveFit(const Polyline& in, double tol, bool closed, Blending b) {
    Polyline p = tol > 0 ? lineFit(in, tol, false) : in;
    if (closed && p.size() > 2) p.push_back(p.front());
    const std::size_t n = p.size();
    if (n < 3) return p;
    // A cubic spline through the points; the blending decides the time per span.
    std::vector<double> h(n - 1);
    for (std::size_t i = 0; i + 1 < n; ++i) { const double d = std::max(1e-9, distance(p[i], p[i + 1])); h[i] = b == Blending::Uniform ? 1 : b == Blending::Centripetal ? std::sqrt(d) : d; }
    if (b == Blending::Foley) {
        const std::vector<double> d = h;
        const auto turn = [&](std::size_t i) { const double c = std::abs(cross(unit(p[i] - p[i - 1]), unit(p[i + 1] - p[i]))), k = dot(unit(p[i] - p[i - 1]), unit(p[i + 1] - p[i])); return std::min(std::atan2(c, k), kPi / 2); };
        for (std::size_t i = 0; i < h.size(); ++i) {
            double f = 1;
            if (i > 0) f += 1.5 * turn(i) * d[i - 1] / (d[i - 1] + d[i]);
            if (i + 1 < h.size()) f += 1.5 * turn(i + 1) * d[i + 1] / (d[i] + d[i + 1]);
            h[i] = d[i] * f;
        }
    }
    // Second derivatives, natural ends or periodic; solved by simple elimination.
    const std::size_t m = closed ? n - 1 : n;
    std::vector<std::vector<double>> a(m, std::vector<double>(m + 2, 0.0));
    const auto slope = [&](std::size_t i) { return (p[i + 1] - p[i]) * (1 / h[i]); };
    for (std::size_t i = 0; i < m; ++i) {
        if (!closed && (i == 0 || i == m - 1)) { a[i][i] = 1; continue; }
        const std::size_t q = (i + m - 1) % m, prev = closed ? q : i - 1;
        a[i][q] += h[prev]; a[i][i] += 2 * (h[prev] + h[i]); a[i][(i + 1) % m] += h[i];
        const Point d = (slope(i) - slope(prev)) * 6;
        a[i][m] = d.z; a[i][m + 1] = d.x;
    }
    for (std::size_t i = 0; i < m; ++i) for (std::size_t r = i + 1; r < m; ++r) if (a[r][i] != 0) { const double f = a[r][i] / a[i][i]; for (std::size_t c = i; c < m + 2; ++c) a[r][c] -= f * a[i][c]; }
    std::vector<Point> s(m);
    for (std::size_t i = m; i-- > 0;) { Point v{a[i][m], a[i][m + 1]}; for (std::size_t c = i + 1; c < m; ++c) v = v - s[c] * a[i][c]; s[i] = v * (1 / a[i][i]); }
    if (closed) s.push_back(s[0]);
    Polyline out{p[0]};
    for (std::size_t i = 0; i + 1 < n; ++i) {
        const int steps = std::clamp(static_cast<int>(std::ceil(std::sqrt(h[i] * h[i] * std::max(length(s[i]), length(s[i + 1])) / (8 * 0.001)))), 2, 400);
        for (int k = 1; k <= steps; ++k) {
            const double t = h[i] * k / steps, u = h[i] - t;
            out.push_back(k == steps ? p[i + 1] : s[i] * (u * u * u / (6 * h[i])) + s[i + 1] * (t * t * t / (6 * h[i])) + (p[i] * (1 / h[i]) - s[i] * (h[i] / 6)) * u + (p[i + 1] * (1 / h[i]) - s[i + 1] * (h[i] / 6)) * t);
        }
    }
    return out;
}
Polyline controlCurve(const Polyline& c) {
    const int n = static_cast<int>(c.size());
    if (n < 3) return c;
    const int k = std::min(3, n - 1); // degree; clamped, so the ends lie on the curve
    std::vector<double> knots;
    for (int i = 0; i < n + k + 1; ++i) knots.push_back(std::clamp(i - k, 0, n - k));
    const int steps = std::clamp((n - k) * 40, 40, 4000);
    Polyline out;
    for (int j = 0; j <= steps; ++j) {
        const double t = double(n - k) * j / steps;
        const int span = std::min(k + static_cast<int>(t), n - 1);
        std::vector<Point> d(c.begin() + (span - k), c.begin() + span + 1);
        for (int r = 1; r <= k; ++r) for (int i = k; i >= r; --i) {
            const double lo = knots[static_cast<std::size_t>(i + span - k)], hi = knots[static_cast<std::size_t>(i + 1 + span - r)];
            const double w = hi > lo ? (t - lo) / (hi - lo) : 0;
            d[static_cast<std::size_t>(i)] = d[static_cast<std::size_t>(i - 1)] * (1 - w) + d[static_cast<std::size_t>(i)] * w;
        }
        out.push_back(d[static_cast<std::size_t>(k)]);
    }
    return out;
}

} // namespace nc
