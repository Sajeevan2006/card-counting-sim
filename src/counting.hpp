// Card-counting systems and count-indexed playing strategies.
#pragma once
#include "core.hpp"
#include "solver.hpp"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace bj {

struct CountSystem {
    std::string name;
    std::array<double, 10> tag;     // A,2,...,9,T
    bool balanced = true;
    double running(const std::array<int, 10>& seen) const {
        double r = 0; for (int v = 0; v < 10; ++v) r += tag[v] * seen[v]; return r;
    }
    static const std::vector<CountSystem>& all();
    static const CountSystem& get(const std::string& name);
};

// Plays by true count: one optimal table per integer true count, built from the average shoe
// composition that produces that count.
class IndexStrategy {
public:
    explicit IndexStrategy(const CountSystem& s);
    static constexpr int kMin = -12, kMax = 14;
    const PlayTable& at(double tc) const {
        return t_[size_t(std::clamp(int(std::lround(tc)), kMin, kMax) - kMin)];
    }
    double insuranceTc() const { return ins_; }
    static Comp compositionAt(const CountSystem& s, double tc, double decksLeft);
private:
    std::vector<PlayTable> t_;
    double ins_ = 99;
};

}  // namespace bj
