// Runs a Lua post processor in a sandbox and returns the NC program.
#pragma once
#include "core/simulate.hpp"
#include <expected>

namespace nc {

struct PostResult {
    std::string text;
    std::string extension;
};
std::expected<PostResult, std::string> runPost(const std::string& postSource, const std::string& chunkName, const Job& job,
                                               const std::vector<OperationResult>& results);

} // namespace nc
