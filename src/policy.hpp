// Entry policies: when to bet, how much, and on how many seats.
#pragma once
#include "table.hpp"
#include <functional>
#include <vector>

namespace bj {

struct BetStep { double from; double units; int spots; };   // applies while metric >= from

// Bets by a count. Below the first step the hero sits out.
struct CountPolicyParams {
    CountSystem system;
    std::vector<BetStep> steps;        // ascending thresholds
    double exit = 1e9;                 // keep the first step's bet until the count drops below this
    bool trueCount = true;             // false: raw running count (unbalanced systems)
    double deckRounding = 0;           // 0 = exact decks remaining
    double minDepth = 0;               // only bet after this fraction of the shoe is gone
    bool noMidShoeEntry = false;       // must be in from the first round; once out, out until shuffle
    bool fillWhenLast = false;         // take every open seat when the next round should end the shoe
    int  maxOthers = 99, minOthers = 0;
};

class CountPolicy : public HeroPolicy {
    CountPolicyParams p_;
    bool left_ = false;
public:
    explicit CountPolicy(CountPolicyParams p) : p_(std::move(p)) {}
    void onShuffle() override { left_ = false; }
    double metric(const TableView& v) const {
        const double rc = p_.system.running(v.seen);
        if (!p_.trueCount) return rc + (p_.system.balanced ? 0 : 4 - 4 * v.cardsTotal / 52.0);
        double d = v.decksLeft();
        if (p_.deckRounding > 0) d = std::max(p_.deckRounding, std::round(d / p_.deckRounding) * p_.deckRounding);
        return rc / d;
    }
    BetDecision decide(const TableView& v) override {
        BetDecision b;
        b.metric = metric(v);
        const double m = b.metric + 1e-9;
        if (v.depth() < p_.minDepth || v.others > p_.maxOthers || v.others < p_.minOthers) return b;
        if (p_.noMidShoeEntry && (left_ || (v.roundInShoe > 0 && !v.heroIn))) return b;
        const BetStep* s = nullptr;
        for (const auto& x : p_.steps) if (m >= x.from) s = &x;
        if (!s && v.heroIn && m >= p_.exit) s = &p_.steps.front();
        if (!s) { left_ = left_ || v.heroIn; return b; }
        b.spots = s->spots; b.units = s->units;
        // About 2.7 cards per spot: if this round should pass the cut card, nothing is left to save.
        if (p_.fillWhenLast && v.cardsSeen + 2.7 * (v.others + b.spots + 1) >= 0.5 * v.cardsTotal) b.spots = 7;
        return b;
    }
};

// Bets on the solver's EV for the exact cards left: the ceiling for any counting system.
class PerfectPolicy : public HeroPolicy {
    Rules r_;
    std::vector<BetStep> steps_;       // thresholds in EV per unit bet, e.g. 0.002
public:
    PerfectPolicy(const Rules& r, std::vector<BetStep> s) : r_(r), steps_(std::move(s)) {}
    BetDecision decide(const TableView& v) override {
        Comp c = fullShoe(r_.decks);
        for (int i = 0; i < 10; ++i) c[i] -= v.seen[i];
        double ins = 0;
        const double e = FastSolver::roundEv(c, &ins);
        BetDecision b;
        b.metric = r_.gameEv(e + FastSolver::bias(total(c)), ins);
        for (const auto& x : steps_) if (b.metric >= x.from) { b.spots = x.spots; b.units = x.units; }
        return b;
    }
};

class TriggerPolicy : public HeroPolicy {
    std::function<bool(const TableView&)> f_;
    int spots_;
public:
    explicit TriggerPolicy(std::function<bool(const TableView&)> f, int spots = 1) : f_(std::move(f)), spots_(spots) {}
    BetDecision decide(const TableView& v) override {
        BetDecision b;
        b.metric = CountSystem::get("hilo").running(v.seen) / v.decksLeft();
        if (f_(v)) { b.spots = spots_; b.units = 1; }
        return b;
    }
};

}  // namespace bj
