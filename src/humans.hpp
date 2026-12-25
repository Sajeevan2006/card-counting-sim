// The other people at the table: how they play, when they arrive, when they leave.
#pragma once
#include "core.hpp"
#include "solver.hpp"
#include <vector>

namespace bj {

// ---------------------------------------------------------------- how they play
// Quantal response: a player picks action a with probability proportional to
//     exp((EV(a) - inertia(a)) / tau)
// so near-toss-up decisions are often misplayed and costly blunders are rare. tau is the
// player's sloppiness. "inertia" makes the more active option (hit > stand, double/split > hit)
// less attractive, which reproduces the omission bias seen at real tables.
struct SkillTable {
    // cumulative probabilities of {Stand, Hit, Double}; the remainder is Split
    using Cell = std::array<float, 3>;
    Cell hard2[22][10], soft2[22][10], pair2[10][10];   // first two cards
    Cell hardN[22][10], softN[22][10];                  // afterwards (hit/stand only)
    Act decide(const Hand& h, int up, bool first, Rng& g) const {
        const int t = h.total();
        const Cell& c = !first ? (h.soft() ? softN[t][up] : hardN[t][up])
                      : h.pair ? pair2[h.first][up]
                      : h.soft() ? soft2[t][up] : hard2[t][up];
        const float u = float(g.uniform());
        return u < c[0] ? Act::Stand : u < c[1] ? Act::Hit : u < c[2] ? Act::Double : Act::Split;
    }
};
enum class Style { Quantal, NeverBust, MimicDealer };
SkillTable makeSkill(double tau, double inertia, Style style);

enum class SkillMix { Realistic, AllPerfect, AllTerrible };

struct PopulationParams {
    // --- skill (defaults calibrated to Carlin & Robinson 2009; see docs/REALISM.md)
    SkillMix mix = SkillMix::Realistic;
    double tauMedian = 0.0205, tauSigma = 0.9, inertia = 0.57;
    double pNeverBust = 0.02, pMimicDealer = 0.02;

    // --- occupancy
    int fixedPlayers = -1;               // >= 0: exactly this many one-spot players, forever
    // demand regimes (quiet, normal, busy): arrivals per minute, mean dwell time in minutes
    std::array<double, 3> arrivals{0.105, 0.255, 0.60};
    std::array<double, 3> dwell{60, 120, 60};
    double sessionMedianMin = 32, sessionSigma = 0.85;   // mean about 46 minutes
    double buyInMedian = 20, buyInSigma = 0.6;           // in units of the player's own bet
    double pWinGoal = 0.35;                              // leaves after doubling the buy-in
    double pTwoSpots = 0.08;
    double pSkipRound = 0.04;                            // misses the betting window
    double pLeaveAtShuffle = 0.03;
    // Newcomers avoid crowded tables: P(sit down) = (free seats / all seats)^crowdAversion
    double crowdAversion = 1.0;

    static PopulationParams preset(const std::string& name);
};

struct Human {
    int seats = 1, skill = 0;
    double leaveAt = 0, bankroll = 0, winGoal = 1e18, net = 0;
    bool active = false, sitting = false;
};

class Population {
public:
    static constexpr int kTiers = 9;
    Population(const PopulationParams& p, int maxHumans, Rng& g);
    // Advance to time `now` (seconds). freeShare() = fraction of seats nobody holds;
    // seat(id, n) tries to seat a newcomer; leave(id) frees the seats of someone who left.
    template <class Free, class Seat, class Leave>
    void advance(double now, bool atShuffle, Rng& g, Free freeShare, Seat seat, Leave leave);
    Human& at(int i) { return h_[i]; }
    int slots() const { return int(h_.size()); }
    const SkillTable& skill(int i) const { return (*tables_)[i]; }
    const PopulationParams& params() const { return p_; }
private:
    void spawn(Human& h, double now, Rng& g);
    PopulationParams p_;
    std::vector<Human> h_;
    const std::vector<SkillTable>* tables_;
    double last_ = 0, regimeEnd_ = 0;
    int regime_ = 1;
};

const std::vector<SkillTable>& skillTables(const PopulationParams& p);

template <class Free, class Seat, class Leave>
void Population::advance(double now, bool atShuffle, Rng& g, Free freeShare, Seat seat, Leave leave) {
    if (p_.fixedPlayers >= 0) return;
    for (int i = 0; i < slots(); ++i) {
        Human& h = h_[i];
        if (!h.active) continue;
        if (now >= h.leaveAt || h.net <= -h.bankroll || h.net >= h.winGoal ||
            (atShuffle && g.chance(p_.pLeaveAtShuffle))) {
            h.active = false;
            leave(i);
        }
    }
    double t = last_;
    while (true) {   // Poisson arrivals, rate set by the current demand regime
        const double gap = g.exponential(60.0 / p_.arrivals[regime_]);
        if (t + gap > regimeEnd_ && regimeEnd_ <= now) {
            t = regimeEnd_;
            // quiet <-> normal <-> busy
            regime_ = regime_ != 1 ? 1 : (g.chance(0.5) ? 0 : 2);
            regimeEnd_ = t + g.exponential(60.0 * p_.dwell[regime_]);
            continue;
        }
        t += gap;
        if (t > now) break;
        if (!g.chance(std::pow(freeShare(), p_.crowdAversion))) continue;   // walks past
        for (int i = 0; i < slots(); ++i) if (!h_[i].active) {
            spawn(h_[i], now, g);
            if (!seat(i, h_[i].seats)) h_[i].active = false;   // table full: tries another table
            break;
        }
    }
    last_ = now;
}

}  // namespace bj
