#pragma once
#include "app/viewer.hpp"
#include "core/simulate.hpp"
#include <memory>
#include <vector>

// The workpiece at one place in an operation, and everything else in the picture that takes time to work out.
struct PlayPicture {
    nc::Region stock;
    nc::Threads threads;
    std::shared_ptr<const nc::Solid> solid;
    bool chuckHit{false}, otherHit{false}, holderHit{false}; // otherHit: the chuck of the other spindle, when both hold the part
    SolidBlocks blocks; // the surface of the solid where it is not drawn yet
};

// Cuts the workpiece up to any place in an operation. It needs nothing from the window, so it can work beside it, but only
// one thread at a time can ask.
class Playback {
public:
    // `moves` of the operation have been run, the last of them maybe only in part.
    [[nodiscard]] PlayPicture at(const nc::Job& job, const std::vector<nc::OperationResult>& results, std::size_t operation, double moves);
    void forget() { kept_.clear(); } // there are new results

private:
    struct Kept { double moves{0}; nc::Region stock; nc::Threads threads; std::shared_ptr<const nc::Solid> solid; };
    std::size_t operation_{0};
    std::vector<Kept> kept_; // with whole moves: the start, some places along the operation, and last the newest one
};
