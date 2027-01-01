#include "core/progress.hpp"
#include <algorithm>
#include <thread>

namespace nc {

namespace { thread_local Teller current; }

void Progress::reach(double done) {
    double was = done_;
    while (done > was && !done_.compare_exchange_weak(was, std::min(done, 1.0))) {}
}
Teller Teller::here() { return current; }
Telling::Telling(const Teller& t) : before_(current) { current = t; }
Telling::~Telling() { current.reach(1); current = before_; }
void tell(double part) {
    if (current.stopped()) throw Progress::Stopped{};
    current.reach(part);
}

void inParallel(int count, const std::function<void(int)>& f) {
    static thread_local bool busy = false; // what is shared already is not shared again
    const Teller all = current;
    std::atomic<int> next{0}, ready{0};
    const auto work = [&] {
        const Telling quiet(Teller{}); // the items are counted here, and tell nothing themselves
        for (int i = next++; i < count && !all.stopped(); i = next++) { f(i); all.reach(static_cast<double>(++ready) / count); }
    };
    if (const int n = busy ? 1 : std::min(count, static_cast<int>(std::max(1u, std::thread::hardware_concurrency()))); n < 2) work();
    else {
        std::vector<std::thread> threads;
        for (int k = 0; k < n; ++k) threads.emplace_back([&] { busy = true; work(); });
        for (std::thread& t : threads) t.join();
    }
    if (all.stopped()) throw Progress::Stopped{}; // the answer is not whole
}

} // namespace nc
