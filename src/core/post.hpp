// Runs a Lua post processor in a sandbox and returns the NC program.
#pragma once
#include "core/simulate.hpp"
#include <expected>

namespace nc {

struct PostResult {
    std::string text;
    std::string extension;
    // What is written before the operations, for each operation of the job (nothing when it is off), and after them.
    // A subprogram belongs to the operation that calls it. The numbers that come from the other operations are left out, such
    // as the one of the tool change, so that only the operation that was changed looks changed.
    std::vector<std::string> parts;
    std::string frame; // the line ending, and what goes around the subprograms
};
std::expected<PostResult, std::string> runPost(const std::string& postSource, const std::string& chunkName, const Job& job,
                                               const std::vector<OperationResult>& results);

} // namespace nc
