// Multithreaded, reproducible Monte Carlo runner. Results do not depend on the thread count.
#pragma once
#include "policy.hpp"
#include "table.hpp"
#include <map>
#include <string>

namespace bj {

struct RunConfig {
    std::string label;
    Rules rules;
    PopulationParams people;
    PlayConfig play;
    SeatConfig seat;
    TimeModel time;
    std::function<std::unique_ptr<HeroPolicy>()> policy;
    int64_t rounds = 100'000'000;      // dealt rounds observed, over all tables
    uint64_t seed = 1;
    int tables = 1;                    // tables watched at once; the hero bets at one at a time
    double histScale = 1;              // histogram bin = round(metric * histScale)
    int estimateEvery = 1;             // score every k-th bet with the solver
};

struct Bin { int64_t n = 0; double wager = 0, net = 0, net2 = 0, est = 0, estWager = 0; };

struct RunResult {
    std::string label;
    int64_t rounds = 0, played = 0, spots = 0, missed = 0, forced = 0, shoes = 0, cards = 0;
    double wager = 0, fee = 0, boost = 0, insNet = 0, base = 0, net = 0, net2 = 0;
    double seconds = 0;                // clock time at the tables (wall time when tables > 1)
    double est = 0, estWager = 0;      // solver-expected profit and the bets it covers
    double dealtSe = 0, edgeSe = 0;    // standard errors of dealtEdge() and edge()
    std::map<int, Bin> hist;
    HumanStats humans;

    // Edge per unit of main bet: what the dealt cards paid, and the low-noise solver estimate.
    double dealtEdge() const { return wager > 0 ? net / wager : 0; }
    double edge() const { return estWager > 0 ? est / estWager : dealtEdge(); }
    double playedShare() const { return double(played) / double(rounds); }
    double hours() const { return seconds / 3600; }
    double roundsPerHour() const { return double(rounds) / hours(); }
    double evHour() const { return edge() * wager / hours(); }
    double sdHour() const { return std::sqrt(net2 / hours()); }
    double n0Hours() const { const double e = evHour(); return e > 0 ? sdHour() * sdHour() / (e * e) : INFINITY; }
    // Bankroll (units) for a 5% risk of ruin when playing forever at these stakes.
    double bankroll5() const { const double e = evHour(); return e > 0 ? 2.995732 * sdHour() * sdHour() / (2 * e) : INFINITY; }
    double sdPerSpot() const { return spots ? std::sqrt(net2 / spots) : 0; }
};

RunResult run(const RunConfig& c, int threads = 0);

}  // namespace bj
