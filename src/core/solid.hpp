// The workpiece in three dimensions, for milling. It is kept as rays along X, Y and Z, each with the places where the
// material starts and ends. A place on a ray is exact, and the distance between the rays is the fineness of the picture.
#pragma once
#include "core/operation.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>

namespace nc {

// Where a milling tool works: Z points out of the work along the tool, and X and Y lie across it.
struct Frame {
    Point3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, origin{};
    [[nodiscard]] Point3 at(Point3 p) const { return origin + x * p.x + y * p.y + z * p.z; }
    [[nodiscard]] Point3 local(Point3 p) const { const Point3 d = p - origin; return {dot(d, x), dot(d, y), dot(d, z)}; }
};

class Solid {
public:
    struct Mesh {
        std::vector<std::array<float, 3>> nodes, normals; // four of each for every face
        std::vector<std::uint8_t> tags;                   // for every face, what cut it
        [[nodiscard]] std::size_t faces() const { return nodes.size() / 4; }
    };
    // About this many rays in all; the distance between them follows from the size.
    static Solid revolved(const Region& r, int rays = kRays);
    static Solid block(const Box3& b, int rays = kRays);
    static constexpr int kRays = 220'000;

    // Removes what a turned profile sweeps from one place of its tip to the next. `half` goes from the tip and back.
    void cut(const Polyline& half, const Frame& f, const std::vector<Point3>& path, std::uint8_t tag);
    // The longest piece of a ray that the profile would take on that way, but nothing is removed.
    [[nodiscard]] double touched(const Polyline& half, const Frame& f, const std::vector<Point3>& path) const;
    void removeRevolved(const Region& r, std::uint8_t tag);
    // A closed model, in the same rays as this one. A ray that goes in and does not come out again is left empty.
    [[nodiscard]] Solid through(const ModelMesh& m) const;
    [[nodiscard]] bool sameRays(const Solid& s) const { return o_ == s.o_ && n_ == s.n_ && h_ == s.h_; }
    // Every place where `after` ends and `before` did not, more than `least` inside `part`, and how far it is to the end of
    // the part along the ray. All three have the same rays.
    template <class F> static void eachCut(const Solid& before, const Solid& after, const Solid& part, double least, F&& f) {
        if (before.empty() || after.empty() || part.empty()) return;
        for (int a = 0; a < 3; ++a) for (int c = 0; c < after.n_[static_cast<std::size_t>((a + 2) % 3)]; ++c) {
            const auto row = [&](const Solid& s) -> const std::shared_ptr<Row>& { return (*s.rows_[static_cast<std::size_t>(a)])[static_cast<std::size_t>(c)]; };
            if (row(before) == row(after)) continue; // nothing was cut there
            const double q = after.place((a + 2) % 3, c);
            for (std::size_t b = 0; b < row(after)->size(); ++b) {
                const Ray &r = (*row(after))[b], &old = (*row(before))[b], &whole = (*row(part))[b];
                if (!whole.count) continue;
                for (const End* e = r.begin(); e < r.end(); ++e) {
                    const End* in = whole.begin();
                    while (in < whole.end() && in[1].at <= e->at) in += 2;
                    if (in >= whole.end()) break;
                    const double most = static_cast<double>(std::min(e->at - in->at, in[1].at - e->at));
                    if (most <= least || std::any_of(old.begin(), old.end(), [&](const End& o) { return o.at == e->at; })) continue;
                    const double p = after.place((a + 1) % 3, static_cast<int>(b));
                    f(a == 0 ? Point3{e->at, p, q} : a == 1 ? Point3{q, e->at, p} : Point3{p, q, e->at}, most);
                }
            }
        }
    }
    [[nodiscard]] Solid flipped(double length) const;     // seen from the other spindle
    // The surface is made in blocks, so that only what was changed has to be made again. Several threads can make blocks at
    // the same time. A quarter can be left out for a look inside: x > 0, and y above or below 0.
    enum class Open { No, Above, Below };
    [[nodiscard]] Mesh mesh(int block = -1, Open open = Open::No) const; // -1 = all of it
    [[nodiscard]] int blocks() const { return static_cast<int>(stamps_.size()); }
    [[nodiscard]] std::uint64_t stamp(int block) const { return stamps_[static_cast<std::size_t>(block)]; } // another number after every change
    [[nodiscard]] double volume() const;
    [[nodiscard]] bool contains(Point3 p) const;          // by the nearest ray along Z
    [[nodiscard]] double step() const { return h_; }
    // Every place where a ray goes in or out of the material.
    template <class F> void eachEnd(F&& f) const {
        if (empty()) return;
        for (int a = 0; a < 3; ++a) for (int c = 0; c < n_[static_cast<std::size_t>((a + 2) % 3)]; ++c) for (int b = 0; b < n_[static_cast<std::size_t>((a + 1) % 3)]; ++b) {
            const Ray& r = (*(*rows_[static_cast<std::size_t>(a)])[static_cast<std::size_t>(c)])[static_cast<std::size_t>(b)];
            if (!r.count) continue;
            const double p = place((a + 1) % 3, b), q = place((a + 2) % 3, c);
            for (const End* e = r.begin(); e < r.end(); ++e) f(a == 0 ? Point3{e->at, p, q} : a == 1 ? Point3{q, e->at, p} : Point3{p, q, e->at});
        }
    }
    [[nodiscard]] bool empty() const { return !rows_[0]; }
    [[nodiscard]] bool sameAs(const Solid& s) const;      // the same material, whatever way it was made
    friend struct SolidStore;                             // writes it to a file, and reads it again

private:
    struct End { float at; std::array<std::int8_t, 3> normal; std::uint8_t tag; }; // the normal points out of the material
    struct Ray {
        std::array<End, 2> few{};
        std::uint32_t count{0};
        std::vector<End> many;    // when there are more than two
        [[nodiscard]] const End* begin() const { return many.empty() ? few.data() : many.data(); }
        [[nodiscard]] const End* end() const { return begin() + count; }
        void set(const End* from, std::size_t n);
    };
    using Row = std::vector<Ray>;
    using Rows = std::vector<std::shared_ptr<Row>>;       // shared between copies until one of them is changed
    struct Hit { double t0, t1; Point3 n0, n1; };         // the normals point out of what is removed
    struct Piece;                                         // a part of a sweep that is convex
    static std::vector<Piece> sweep(const Polyline& half, const Frame& f, const std::vector<Point3>& path, double step = 0.02);

    std::array<std::shared_ptr<Rows>, 3> rows_;           // [axis][c][b]; b and c are the two axes that follow
    std::array<double, 3> o_{};
    std::array<int, 3> n_{};
    double h_{1};
    std::vector<std::uint64_t> stamps_;
    std::array<int, 3> m_{};          // blocks along each axis
    static constexpr int kBlock = 32; // nodes along each side

    void grid(const Box3& b, int rays);
    [[nodiscard]] double place(int axis, int i) const { return o_[static_cast<std::size_t>(axis)] + h_ * i; }
    [[nodiscard]] Ray& edit(int axis, int b, int c);
    using Changed = std::vector<char>; // blocks
    void touch(Changed& to, int axis, int b, int c, double at) const; // an end of a ray that came or went
    static std::uint64_t freshStamp();
    void stampAll(const Changed& c);
    // Tells where every end was that came or went.
    template <class F> static bool remove(Ray& ray, const Hit& h, std::uint8_t tag, F&& changed);
    void add(Mesh& to, const std::array<int, 3>& block, Open open) const;
    template <class F> void eachRay(int axis, const Box3& b, F&& f) const;
    void intervals(const Region& r, int axis, int b, int c, const std::vector<std::vector<struct Slice>>& slices, std::vector<Hit>& out) const;
    [[nodiscard]] std::vector<std::vector<struct Slice>> slicesOf(const Region& r) const;
    void own();
};

} // namespace nc
