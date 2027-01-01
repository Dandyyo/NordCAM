// Geometry Expert: a shape described row by row, like following it with a tool.
#pragma once
#include "core/sketch.hpp"

namespace nc {

enum class RowType { Line, Chamfer, Fillet, Cw, Ccw, Close };
struct ExpertRow {
    RowType type{RowType::Line};
    std::optional<double> epH, epV;   // end point
    std::optional<double> angle;      // line: degrees; arc and fillet: radius, negative for the long way round
    std::optional<double> length;     // line length or chamfer side
    std::optional<double> lpH, lpV;   // a point on the line, or the centre
    std::optional<int> pick;          // chosen intersection with the next feature
    std::optional<int> pickCentre;    // chosen centre, when it can be in two places
};
enum class RowStatus { Incomplete, Floating, Done };
struct ExpertResult {
    struct Corner { std::size_t segment; double size; bool fillet; }; // at the end of that segment
    Profile base;                     // before fillets and chamfers
    std::vector<Corner> corners;
    bool closed{false};
    std::vector<RowStatus> status;    // one per row
    std::vector<std::string> prompt;  // one per row
    std::optional<std::size_t> askRow; // this row needs a choice between `choices`
    std::vector<Point> choices;
    bool askCentre{false};            // they are centres of the arc, and not where it meets the next feature
};
ExpertResult solveExpert(const std::vector<ExpertRow>& rows);
// Draws the finished part of the result into the sketch; returns the new features.
std::expected<std::vector<int>, std::string> drawExpert(const ExpertResult& r, Sketch& s);
// Loads an existing shape into the table.
std::vector<ExpertRow> toExpert(const OrderedShape& s);

} // namespace nc
