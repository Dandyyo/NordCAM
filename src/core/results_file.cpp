// The results of a calculation as bytes, so that they can be kept together with the part. The same description of each type is
// used for writing and for reading. What several results share, as the workpiece between two operations, is written once.
#include "core/simulate.hpp"
#include "core/solid.hpp"
#include <cstring>
#include <map>
#include <typeindex>

namespace nc {
namespace {
struct Unreadable {};
constexpr std::uint32_t kForm = 3; // another number when something below changes

template <class T> concept Plain = std::is_arithmetic_v<T> || std::is_enum_v<T>;

class Writer {
public:
    static constexpr bool reads = false;
    std::string bytes;
    void raw(const void* p, std::size_t n) { bytes.append(static_cast<const char*>(p), n); }
    std::size_t count(std::size_t n) { const auto k = static_cast<std::uint32_t>(n); raw(&k, sizeof k); return n; }
    // The number of something that is shared, and whether it is there for the first time.
    std::pair<std::uint32_t, bool> number(const void* p) {
        if (!p) return {0, false};
        const auto [at, fresh] = known_.try_emplace(p, static_cast<std::uint32_t>(known_.size() + 1));
        return {at->second, fresh};
    }
private:
    std::map<const void*, std::uint32_t> known_;
};
class Reader {
public:
    static constexpr bool reads = true;
    explicit Reader(std::string_view b) : left_(b) {}
    void raw(void* p, std::size_t n) { if (n > left_.size()) throw Unreadable{}; if (n) std::memcpy(p, left_.data(), n); left_.remove_prefix(n); }
    std::size_t count(std::size_t) { std::uint32_t k = 0; raw(&k, sizeof k); if (k > left_.size()) throw Unreadable{}; return k; } // everything takes at least a byte
    // What is shared, in the order it came. A number that is for something else means that the bytes are wrong.
    [[nodiscard]] bool isKnown(std::uint32_t k) const { return k <= known_.size(); }
    std::size_t reserve(std::uint32_t k, std::type_index type) { if (k != known_.size() + 1) throw Unreadable{}; known_.emplace_back(type, nullptr); return k - 1; }
    void fill(std::size_t at, std::shared_ptr<const void> p) { known_[at].second = std::move(p); }
    template <class T> [[nodiscard]] std::shared_ptr<const T> get(std::uint32_t k) const {
        const auto& [type, p] = known_[k - 1];
        if (!p || type != typeid(T)) throw Unreadable{};
        return std::static_pointer_cast<const T>(p);
    }
    std::map<std::uint64_t, std::uint64_t> stamps;
    [[nodiscard]] bool done() const { return left_.empty(); }
private:
    std::vector<std::pair<std::type_index, std::shared_ptr<const void>>> known_;
    std::string_view left_;
};

template <class A, Plain T> void io(A& a, T& v) { a.raw(&v, sizeof v); }
template <class A> void io(A& a, bool& v) { std::uint8_t k = v ? 1 : 0; a.raw(&k, 1); v = k != 0; }
template <class A> void io(A& a, std::string& v) { v.resize(a.count(v.size())); a.raw(v.data(), v.size()); }
template <class A, class T> void io(A& a, std::vector<T>& v);
template <class A, class T, std::size_t N> void io(A& a, std::array<T, N>& v);
template <class A, class T> void io(A& a, std::optional<T>& v);
template <class A, class... T> requires(sizeof...(T) > 1) void io(A& a, T&... v) { (io(a, v), ...); }

template <class A> void io(A& a, Point& v) { io(a, v.z, v.x); }
template <class A> void io(A& a, Point3& v) { io(a, v.x, v.y, v.z); }
template <class A> void io(A& a, Segment& v) { io(a, v.a, v.b, v.center, v.ccw); }
template <class A> void io(A& a, Move& v) { io(a, v.kind, v.to, v.center, v.ccw, v.feed, v.rpm, v.newInsert); }
template <class A> void io(A& a, MillMove& v) { io(a, v.kind, v.to, v.centre, v.ccw, v.feed, v.edge, v.edgeCentre, v.compensation, v.rpm, v.dwell, v.heavy); }
template <class A> void io(A& a, Hole& v) { io(a, v.x, v.y, v.angle); }
template <class A> void io(A& a, MillStation& v) { io(a, v.angle, v.moves, v.holes); }
template <class A> void io(A& a, Toolpath& v) {
    io(a, v.moves, v.warnings, v.notes, v.broken, v.measure, v.lastCut, v.around, v.shown, v.stations, v.safe, v.retract, v.bottom, v.engagement, v.engagementLimit, v.polar, v.rolled, v.turnSpeed, v.tableRadius);
}
template <class A> void io(A& a, Workpiece& v) { io(a, v.part, v.arcs, v.stock); }
template <class A> void io(A& a, ThreadCut& v) { io(a, v.low, v.high, v.phase, v.lead, v.inside, v.tooth); }
template <class A> void io(A& a, Threads& v) { io(a, v.solid, v.cuts); }
template <class A> void io(A& a, Problem& v) { io(a, static_cast<std::string&>(v), v.move, v.length); }
template <class A> void io(A& a, JawStep& v) { io(a, v.depth, v.diameter, v.angle, v.radius); }
template <class A> void io(A& a, JawShape& v) { io(a, v.name, v.comment, v.length, v.width, v.height, v.inner, v.endRadius, v.noseWidth, v.noseAngle, v.chamfer, v.steps); }
template <class A> void io(A& a, HeldJaw& v) { io(a, v.angle, v.grip, v.inner, v.outer, v.left, v.right, v.end, v.shift); }
template <class A> void io(A& a, Held& v) { io(a, v.on, v.segments, v.front, v.step, v.workRadius, v.jawWidth, v.jawHeight, v.gap, v.diameter, v.height, v.bore, v.jaws, v.drawn); }
template <class A> void io(A& a, Moment::Place& v) { io(a, v.base, v.stock, v.threads, v.length); }

template <class A, class T> void shared(A& a, std::shared_ptr<const T>& v) {
    if constexpr (A::reads) {
        std::uint32_t k = 0;
        io(a, k);
        if (k == 0) { v = nullptr; return; }
        if (a.isKnown(k)) { v = a.template get<T>(k); return; }
        const std::size_t at = a.reserve(k, typeid(T)); // what is inside it gets the numbers after it
        auto made = std::make_shared<T>();
        io(a, *made);
        a.fill(at, made);
        v = std::move(made);
    } else {
        auto [k, fresh] = a.number(v.get());
        io(a, k);
        if (fresh) io(a, const_cast<T&>(*v)); // it is only read
    }
}
template <class A> void io(A& a, Solid& v);
template <class A> void io(A& a, std::shared_ptr<const Solid>& v) { shared(a, v); }
template <class A> void io(A& a, Moment& v) { io(a, v.at, v.solid, v.held, v.together); }
template <class A> void io(A& a, std::shared_ptr<const Moment>& v) { shared(a, v); }
template <class A> void io(A& a, OperationResult& v) {
    io(a, v.path, v.before, v.stockAfter, v.threadsBefore, v.threadsAfter, v.problems, v.error, v.cuttingTime, v.rapidTime, v.stickOut, v.together, v.held, v.stocks, v.threads, v.lengths);
    io(a, v.solidBefore, v.solidAfter, v.solids, v.from, v.to, v.start, v.outdated);
}

template <class A, class T> void io(A& a, std::vector<T>& v) {
    if constexpr (std::is_same_v<T, Problem>) { const std::size_t n = a.count(v.size()); while (v.size() < n) v.emplace_back(""); }
    else v.resize(a.count(v.size()));
    for (T& k : v) io(a, k);
}
template <class A, class T, std::size_t N> void io(A& a, std::array<T, N>& v) { for (T& k : v) io(a, k); }
template <class A, class T> void io(A& a, std::optional<T>& v) {
    bool has = v.has_value();
    io(a, has);
    if (!has) { v.reset(); return; }
    if (!v) v.emplace();
    io(a, *v);
}
} // namespace

struct SolidStore {
    using Row = Solid::Row;
    using Rows = Solid::Rows;
    static_assert(sizeof(Solid::End) == 8 && std::is_trivially_copyable_v<Solid::End>);
    template <class A> static void row(A& a, Row& v) {
        v.resize(a.count(v.size()));
        std::vector<std::uint8_t> counts(v.size());
        for (std::size_t i = 0; i < v.size(); ++i) counts[i] = static_cast<std::uint8_t>(std::min<std::uint32_t>(v[i].count, 255));
        a.raw(counts.data(), counts.size());
        std::vector<Solid::End> ends;
        for (std::size_t i = 0; i < v.size(); ++i) {
            std::uint32_t n = counts[i] < 255 ? counts[i] : v[i].count;
            if (counts[i] == 255) io(a, n);
            if constexpr (A::reads) {
                if (n > 1'000'000) throw Unreadable{};
                ends.resize(n);
                a.raw(ends.data(), n * sizeof(Solid::End));
                v[i].set(ends.data(), n);
            } else a.raw(v[i].begin(), n * sizeof(Solid::End));
        }
    }
    template <class A> static void all(A& a, Solid& v) {
        io(a, v.o_, v.n_, v.h_, v.m_, v.stamps_);
        // A stamp is for this run of the program only, and the solids that had the same one get the same new one.
        if constexpr (A::reads) for (std::uint64_t& s : v.stamps_) { auto& now = a.stamps[s]; if (!now) now = Solid::freshStamp(); s = now; }
        std::size_t blocks = 1;
        for (std::size_t k = 0; k < 3; ++k) { if (v.n_[k] < 0 || v.n_[k] > 100'000 || v.m_[k] != (v.n_[k] + Solid::kBlock - 1) / Solid::kBlock) throw Unreadable{}; blocks *= static_cast<std::size_t>(v.m_[k]); }
        if (v.stamps_.size() != blocks) throw Unreadable{};
        for (std::size_t k = 0; k < 3; ++k) {
            const auto high = static_cast<std::size_t>(v.n_[(k + 2) % 3]), wide = static_cast<std::size_t>(v.n_[(k + 1) % 3]);
            if constexpr (A::reads) v.rows_[k] = std::make_shared<Rows>(high);
            for (std::shared_ptr<Row>& r : *v.rows_[k]) {
                if constexpr (A::reads) {
                    std::uint32_t n = 0;
                    io(a, n);
                    if (n == 0) throw Unreadable{};
                    if (a.isKnown(n)) r = std::const_pointer_cast<Row>(a.template get<Row>(n)); // it is copied before it is changed, as ever
                    else { const std::size_t at = a.reserve(n, typeid(Row)); r = std::make_shared<Row>(); row(a, *r); a.fill(at, r); }
                    if (r->size() != wide) throw Unreadable{};
                } else {
                    auto [n, fresh] = a.number(r.get());
                    io(a, n);
                    if (fresh) row(a, *r);
                }
            }
        }
    }
};
namespace {
template <class A> void io(A& a, Solid& v) {
    bool some = !v.empty();
    io(a, some);
    if (some) SolidStore::all(a, v);
}
} // namespace

std::string packResults(const Job& job, const std::vector<OperationResult>& results) {
    Writer w;
    std::uint32_t form = kForm;
    io(w, form);
    w.count(results.size());
    for (std::size_t i = 0; i < results.size(); ++i) {
        bool holds = results[i].setup && i < job.operations.size() && sameSetup(*results[i].setup, job, job.operations[i]);
        io(w, holds);
        io(w, const_cast<OperationResult&>(results[i])); // it is only read
    }
    return std::move(w.bytes);
}
std::optional<std::vector<OperationResult>> unpackResults(const Job& job, std::string_view bytes) {
    try {
        Reader r(bytes);
        std::uint32_t form = 0;
        io(r, form);
        if (form != kForm) return {};
        std::vector<OperationResult> out(r.count(0));
        if (out.size() != job.operations.size()) return {};
        const auto setup = setupOf(job);
        for (OperationResult& o : out) {
            bool holds = false;
            io(r, holds);
            io(r, o);
            if (holds) o.setup = setup;
        }
        return r.done() ? std::optional(std::move(out)) : std::nullopt;
    } catch (const Unreadable&) { return {}; }
    catch (const std::bad_alloc&) { return {}; }
}

} // namespace nc
