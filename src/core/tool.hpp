#pragma once
#include "core/region.hpp"
#include <string>

namespace nc {

enum class ToolKind { Outside, Inside, Groove, GrooveInside, Thread, ThreadInside, Drill };
enum class Rotation { Cw, Ccw };

struct Tool {
    int number{1};
    int suffix{1};              // Mazak tool ID suffix, e.g. T001.02
    std::string name{"CNMG 120408"};
    ToolKind kind{ToolKind::Outside};
    double noseRadius{0.8};
    double tipAngle{80.0};      // insert corner angle, degrees
    double leadAngle{95.0};     // approach angle, degrees
    double edgeLength{12.0};    // cutting edge length
    double width{3.0};          // grooving width
    double diameter{20.0};      // drills
    double pointAngle{140.0};   // drills
    double bAxis{0.0};          // milling head angle for the main spindle side
    Rotation rotation{Rotation::Cw};
    int tile{0};                // place in the tool list
    std::string comment, holder, material;
    friend bool operator==(const Tool&, const Tool&) = default;

    [[nodiscard]] bool inside() const {
        return kind == ToolKind::Inside || kind == ToolKind::GrooveInside || kind == ToolKind::ThreadInside;
    }
    [[nodiscard]] bool groove() const { return kind == ToolKind::Groove || kind == ToolKind::GrooveInside; }
    // Programmed tip relative to the nose centre.
    [[nodiscard]] Point tipOffset() const;
    // Convex cutting shape around the nose centre, grown by `extra`.
    [[nodiscard]] Polyline shape(double extra = 0.0) const;
    // Empty when the tool can be used, otherwise an error text.
    [[nodiscard]] std::string problem() const;
};

inline constexpr double kTolerance = 0.001;
Polyline circle(double radius, double tolerance = kTolerance);

} // namespace nc
