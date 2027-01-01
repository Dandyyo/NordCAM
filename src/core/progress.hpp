// How far a long calculation has come. The calculation tells it, and a window can look at it from another thread, or stop
// the calculation. The code that tells does not have to know who looks, or if anyone does.
#pragma once
#include <atomic>
#include <functional>
#include <vector>

namespace nc {

class Progress {
public:
    struct Stopped {};            // thrown out of the calculation after stop()
    // Seconds for the two halves of an operation: finding the path, and trying it on the workpiece.
    struct Effort { double path{0}, trying{0}; [[nodiscard]] double all() const { return path + trying; } };

    std::vector<Effort> expected; // for each operation, from the last time. What is not known is guessed.
    std::vector<Effort> took;     // for each operation that is finished; only to be read when the calculation is over

    [[nodiscard]] double done() const { return done_; }        // from 0 to 1, and never back
    [[nodiscard]] int operation() const { return operation_; } // the one that is calculated now, or -1 before the first
    [[nodiscard]] bool trying() const { return trying_; }      // its path is found, and it is tried on the workpiece
    [[nodiscard]] bool stopped() const { return stop_; }
    void stop() { stop_ = true; }
    // For the calculation.
    void begin(int operation) { trying_ = false; operation_ = operation; }
    void beginTrying() { trying_ = true; }
    void reach(double done);
private:
    std::atomic<double> done_{0};
    std::atomic<int> operation_{-1};
    std::atomic<bool> trying_{false}, stop_{false};
};

// Where a piece of work tells how far it is, and how much of the whole it makes up. The other threads of the same work can
// use a copy of it. Without a Progress nothing is told.
struct Teller {
    Progress* to{nullptr};
    double from{0}, size{1};
    [[nodiscard]] static Teller here(); // the one of this thread
    [[nodiscard]] Teller part(double a, double b) const { return {to, from + size * a, size * (b - a)}; }
    [[nodiscard]] bool stopped() const { return to && to->stopped(); }
    void reach(double part) const { if (to) to->reach(from + size * part); }
};
// While it lives, this is the teller of this thread. When it ends, all of its part is done.
class Telling {
public:
    explicit Telling(const Teller& t);
    Telling(double from, double to) : Telling(Teller::here().part(from, to)) {} // a part of what the caller does
    ~Telling();
    Telling(const Telling&) = delete;
    Telling& operator=(const Telling&) = delete;
private:
    Teller before_;
};
// How much of the work is done, from 0 to 1. Throws Progress::Stopped when no one wants the answer any more.
void tell(double part);

// The work is shared by the processors. Every item is on its own, so the answer does not depend on how many there are.
// It tells how many of them are done, so give it a part of the work when there is more to do than this.
void inParallel(int count, const std::function<void(int)>& f);

} // namespace nc
