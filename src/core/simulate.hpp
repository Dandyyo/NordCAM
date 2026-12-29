// Removes material in the lathe plane and reports collisions and gouges.
#pragma once
#include "core/operation.hpp"

namespace nc {

struct Simulation {
    Region stock;                 // after the operation
    std::vector<std::string> problems;
    double removed{0};            // mm3
    double cuttingTime{0};        // minutes, without tool changes
};

// `moves` limits the simulation to the first N moves (for playback).
Simulation simulate(const Operation& op, const Tool& tool, const Toolpath& path, const Region& part, const Region& stock,
                    std::size_t moves = static_cast<std::size_t>(-1));

double revolvedVolume(const Region& r);

struct OperationResult {
    Toolpath path;
    Workpiece before;             // setup frame of the operation
    Region stockAfter;            // setup frame of the operation
    std::vector<std::string> problems;
    std::string error;
    double cuttingTime{0};
};
// Calculates every operation in order; each one sees the stock left by the previous.
std::vector<OperationResult> calculate(const Job& job);
const Tool* findTool(const Job& job, const Operation& op);

} // namespace nc
