// Core types: RNG, cards, rules, shoe, hands.
#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <utility>

namespace bj {

// ---------------------------------------------------------------- RNG
// xoshiro256++ (Blackman & Vigna), seeded through splitmix64.
class Rng {
    uint64_t s_[4];
    static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
public:
    static uint64_t splitmix(uint64_t& x) {
        uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    explicit Rng(uint64_t seed, uint64_t stream = 0) {
        uint64_t x = seed;
        x = splitmix(x) ^ (stream * 0xd1342543de82ef95ULL + 0x2545f4914f6cdd1dULL);
        for (auto& v : s_) v = splitmix(x);
    }
    uint64_t next() {
        const uint64_t r = rotl(s_[0] + s_[3], 23) + s_[0];
        const uint64_t t = s_[1] << 17;
        s_[2] ^= s_[0]; s_[3] ^= s_[1]; s_[1] ^= s_[2]; s_[0] ^= s_[3];
        s_[2] ^= t; s_[3] = rotl(s_[3], 45);
        return r;
    }
    // Unbiased integer in [0, n) (Lemire).
    uint32_t below(uint32_t n) {
        uint64_t m = (next() >> 32) * uint64_t(n);
        uint32_t lo = uint32_t(m);
        if (lo < n) {
            const uint32_t t = uint32_t(-n) % n;
            while (lo < t) { m = (next() >> 32) * uint64_t(n); lo = uint32_t(m); }
        }
        return uint32_t(m >> 32);
    }
    double uniform() { return double(next() >> 11) * 0x1.0p-53; }
    bool chance(double p) { return p > 0 && uniform() < p; }
    double exponential(double mean) { return -mean * std::log1p(-uniform()); }
    double normal() {
        const double u = 1.0 - uniform(), v = uniform();
        return std::sqrt(-2.0 * std::log(u)) * std::cos(6.283185307179586 * v);
    }
    double lognormal(double median, double sigma) { return median * std::exp(sigma * normal()); }
};

// ---------------------------------------------------------------- cards
// rank:  0=A 1=2 ... 8=9 9=10 10=J 11=Q 12=K   (13 ranks; the bonus matches on these)
// value: 0=A 1=2 ... 8=9 9=ten-value           (10 values; play depends only on these)
constexpr int kRanks = 13, kValues = 10, kTen = 9, kAce = 0;
constexpr int valueOf(int rank) { return rank < 9 ? rank : 9; }

using Comp = std::array<double, kValues>;   // number of unseen cards of each value

inline Comp fullShoe(int decks) {
    Comp c{};
    for (int v = 0; v < kValues; ++v) c[v] = decks * (v == kTen ? 16.0 : 4.0);
    return c;
}
inline double total(const Comp& c) { double s = 0; for (double x : c) s += x; return s; }

// ---------------------------------------------------------------- rules
struct Rules {
    int    decks       = 8;
    double penetration = 0.50;   // reshuffle after the round in which this fraction is reached
    double cutSd       = 0.02;   // "about 50%": the cut card is placed by hand
    int    seats       = 7;
    double blackjackPays = 1.5;

    bool   stacker     = true;   // Bet Stacker fee + bonus (false = the same table without it)
    double feeRate     = 0.10;   // of the main bet, never returned
    std::array<double, 4> bonusValues{0.25, 0.50, 0.75, 1.00};
    std::array<double, 4> bonusOdds{0.25, 0.25, 0.25, 0.25};
    // Tilt the odds so the bonus averages m (0.625 = the rule sheet's equal odds).
    void setMeanBonus(double m) {
        for (int i = 0; i < 4; ++i) bonusOdds[i] = 0.25 + (m - 0.625) / 0.3125 * (bonusValues[i] - 0.625);
    }

    int cards() const { return decks * 52; }
    double meanBonusValue() const {
        double s = 0; for (int i = 0; i < 4; ++i) s += bonusValues[i] * bonusOdds[i]; return s;
    }
    // Fraction of the main bet the casino adds on average. The bonus rank is uniform over
    // 13 ranks, and exactly one rank equals any given card, so E[matches] = 2/13 for EVERY
    // shoe composition. No count can predict the bonus.
    double meanBoost() const { return stacker ? 2.0 / 13.0 * meanBonusValue() : 0.0; }
    // Player EV per unit of main bet, given e = EV of the plain blackjack hand per unit staked
    // and ins = EV of insurance per unit of main bet.
    //   -fee + boost*(1+e) + e + ins      (boost money is a gift: keep it on a push or a win)
    double gameEv(double e, double ins = 0) const {
        return (stacker ? -feeRate : 0.0) + meanBoost() * (1 + e) + e + ins;
    }
};

// ---------------------------------------------------------------- shoe
// Lazy Fisher-Yates: the array always holds a permutation of the shoe, so starting a new shoe
// is O(1) and randomness is only spent on cards that are actually dealt.
class Shoe {
    std::array<uint8_t, 8 * 52 * 2> c_{};
    int n_ = 0, pos_ = 0, cut_ = 0;
public:
    explicit Shoe(const Rules& r) : n_(r.cards()) {
        for (int i = 0; i < n_; ++i) c_[i] = uint8_t(i % kRanks);
    }
    void shuffle(const Rules& r, Rng& g) {
        pos_ = 0;
        double p = r.penetration + r.cutSd * std::max(-3.0, std::min(3.0, g.normal()));
        cut_ = int(std::lround(std::min(p, 0.85) * n_));
        if (cut_ < 1) cut_ = 1;
    }
    int draw(Rng& g) {
        const int j = pos_ + int(g.below(uint32_t(n_ - pos_)));
        std::swap(c_[pos_], c_[j]);
        return c_[pos_++];
    }
    bool cutReached() const { return pos_ >= cut_; }
    int dealt() const { return pos_; }
    int size() const { return n_; }
};

// ---------------------------------------------------------------- hand
struct Hand {
    int hard = 0;      // aces as 1
    int aces = 0;
    int n = 0;
    int first = -1;    // value of the first card (for pairs)
    bool pair = false;
    void add(int value) {
        if (n == 0) first = value;
        pair = (n == 1 && value == first);
        hard += value + 1;
        aces += (value == kAce);
        ++n;
    }
    bool soft() const { return aces > 0 && hard + 10 <= 21; }
    int  total() const { return soft() ? hard + 10 : hard; }
    bool bust() const { return hard > 21; }
    bool natural() const { return n == 2 && total() == 21; }
};

}  // namespace bj
