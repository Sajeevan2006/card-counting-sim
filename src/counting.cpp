#include "counting.hpp"
#include <stdexcept>

namespace bj {

const std::vector<CountSystem>& CountSystem::all() {
    //                             A    2    3    4    5    6    7    8    9    T
    static const std::vector<CountSystem> v{
        {"hilo",      {-1,  1,   1,   1,   1,   1,   0,   0,   0,   -1}, true},
        {"ko",        {-1,  1,   1,   1,   1,   1,   1,   0,   0,   -1}, false},
        {"hiopt1",    { 0,  0,   1,   1,   1,   1,   0,   0,   0,   -1}, true},
        {"hiopt2",    { 0,  1,   1,   2,   2,   1,   1,   0,   0,   -2}, true},
        {"omega2",    { 0,  1,   1,   2,   2,   2,   1,   0,  -1,   -2}, true},
        {"zen",       {-1,  1,   1,   2,   2,   2,   1,   0,   0,   -2}, true},
        {"halves",    {-1,  0.5, 1,   1,   1.5, 1,   0.5, 0,  -0.5, -1}, true},
        {"ace5",      {-1,  0,   0,   0,   1,   0,   0,   0,   0,    0}, true},
        {"tens",      { 4,  4,   4,   4,   4,   4,   4,   4,   4,   -9}, true},
    };
    return v;
}

const CountSystem& CountSystem::get(const std::string& name) {
    for (const auto& s : all()) if (s.name == name) return s;
    if (name == "eor") {
        // Tags proportional to the effect of removing one card on this game's EV, scaled so the
        // tags have the same spread as hi-lo. The best possible linear betting count.
        static const CountSystem eor = [] {
            CountSystem s{"eor", {}, true};
            const Comp full = fullShoe(8);
            const double e0 = FastSolver::roundEv(full);
            double mean = 0, sq = 0;
            for (int v = 0; v < 10; ++v) {
                Comp c = full; c[v] -= 1;
                s.tag[v] = FastSolver::roundEv(c) - e0;
                mean += s.tag[v] * full[v] / 416;
            }
            for (int v = 0; v < 10; ++v) { s.tag[v] -= mean; sq += s.tag[v] * s.tag[v] * full[v] / 416; }
            const double k = std::sqrt((40.0 / 52) / sq);
            for (auto& t : s.tag) t *= k;
            return s;
        }();
        return eor;
    }
    throw std::invalid_argument("unknown count system: " + name);
}

Comp IndexStrategy::compositionAt(const CountSystem& s, double tc, double decks) {
    // Least-squares composition: with running count R over the seen cards, each remaining deck
    // holds m_v * (1 - tag_v * tc / S) cards of value v, where S = sum m_v tag_v^2.
    Comp m = fullShoe(1);
    double mean = 0, S = 0;
    for (int v = 0; v < 10; ++v) mean += m[v] * s.tag[v] / 52;
    for (int v = 0; v < 10; ++v) S += m[v] * (s.tag[v] - mean) * (s.tag[v] - mean);
    Comp c;
    for (int v = 0; v < 10; ++v) c[v] = std::max(0.05, decks * m[v] * (1 - (s.tag[v] - mean) * tc / S));
    return c;
}

IndexStrategy::IndexStrategy(const CountSystem& s) {
    for (int t = kMin; t <= kMax; ++t) t_.push_back(FastSolver::table(compositionAt(s, t, 5.5)));
    for (double t = -10; t < 30; t += 0.05) {
        Comp c = compositionAt(s, t, 5.5);
        c[kAce] -= 1;
        if (c[kTen] / total(c) > 1.0 / 3) { ins_ = t; break; }
    }
}

}  // namespace bj
