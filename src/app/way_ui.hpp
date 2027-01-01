// The way of a turning tool to the cut and away from it, in the dialog of the process.
#pragma once
#include "core/operation.hpp"
#include <array>
#include <functional>
#include <vector>

class QComboBox;
class QGroupBox;

// The corners of the quick moves in and out in the toolpath that is calculated, for the one who wants to go on from there.
using WaysNow = std::function<std::array<std::vector<nc::Point>, 2>()>;
struct WayBox {
    QGroupBox* box{nullptr};
    std::function<void(bool)> finishing; // the entry and the exit belong to the finish cut, and there is not always one
    std::function<void(nc::Operation&)> read;
};
WayBox wayBox(const nc::Operation& op, const WaysNow& now);
