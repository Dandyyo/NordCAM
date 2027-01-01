// The finished part as a model, to see whether milling and drilling take something of it.
#pragma once
#include "core/solid.hpp"
#include <functional>
#include <mutex>

namespace nc {

// It is made the first time it is needed, on the thread that calculates, and kept from one calculation to the next.
class FinishedModel {
public:
    explicit FinishedModel(std::function<std::shared_ptr<const ModelMesh>()> make) : make_(std::move(make)) {}
    [[nodiscard]] const ModelMesh* mesh() const;          // nothing when it has no surface
    [[nodiscard]] double depth(Point3 p) const;           // how far it is to the surface
private:
    struct Node { std::array<float, 3> low, high; int first{0}, count{0}, next{0}; }; // the first half follows, and the other is at `next`
    void sort() const;
    std::function<std::shared_ptr<const ModelMesh>()> make_;
    mutable std::once_flag made_, sorted_;
    mutable std::shared_ptr<const ModelMesh> mesh_;
    mutable std::vector<Node> nodes_;
    mutable std::vector<int> order_;
};

// The deepest place where the part was cut, and how far along the path it happened.
struct CutInto { double depth{0}; Point3 at; double move{0}; };
// What an operation took of the finished part. `part` has the same rays as the workpiece.
std::optional<CutInto> cutInto(const Operation& op, const Tool& tool, const Toolpath& path, const Solid& before, const Solid& after, const Solid& part, const FinishedModel& model);
// The same for a drill in the centre line, in the plane of turning.
std::optional<CutInto> drilledInto(const Operation& op, const Tool& tool, const Toolpath& path, const Region& before, const Region& after, const Region& part);

} // namespace nc
