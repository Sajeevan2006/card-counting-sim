// Two independent expected-value solvers for the plain blackjack hand.
//
//  FastSolver  - treats draws as made at the current shoe densities. ~microseconds, so it can be
//                run on the live shoe before every bet and every decision ("computer-perfect"
//                play) and to generate count-indexed strategies.
//  ExactSolver - removes every card as it is drawn. Used to derive basic strategy and to check
//                the Monte Carlo against an exact number.
//
// Both follow the house rules: S17, double any two cards, one split, no double after split,
// one card to split aces, no surrender, dealer peeks with an ace but NOT with a ten.
#pragma once
#include "core.hpp"
#include "strategy.hpp"
#include <memory>
#include <unordered_map>

namespace bj {

struct DealerDist {
    double p[5]{};         // 17..21 (21 excludes naturals)
    double bj = 0, bust = 0;
    double stand(int t) const {   // EV of standing on t with a non-natural hand, 1 unit
        if (t > 21) return -1;
        double win = bust, lose = bj;
        for (int i = 0; i < 5; ++i) { if (17 + i < t) win += p[i]; else if (17 + i > t) lose += p[i]; }
        return win - lose;
    }
};

// Action values against one upcard, per unit staked before doubling/splitting.
struct UpSolution {
    DealerDist d;
    double stand[22]{};
    double hitHard[22]{}, hitSoft[22]{};   // EV of hitting, then playing on optimally
    double dblHard[22]{}, dblSoft[22]{};
    double split[10]{};
    double bestHS(const Hand& h) const {
        const int t = h.total();
        const double s = stand[t];
        if (!PlayTable::mayHit(h)) return s;
        return std::max(s, h.soft() ? hitSoft[t] : hitHard[t]);
    }
    Act best(const Hand& h, bool canDouble, bool canSplit) const;
};

class FastSolver {
public:
    // unseen: every card the player has not seen, including the dealer's hole card but
    // excluding the upcard. For an ace up the hole card is known not to be a ten (peek).
    static void solveUp(const Comp& unseen, int up, UpSolution& out, const PlayTable* tbl = nullptr);
    // EV of one plain blackjack round from this shoe, playing by `tbl` (null = optimally).
    // insEv (optional) gets the EV of taking insurance only when it is favourable, per unit of
    // main bet.
    static double roundEv(const Comp& unseen, double* insEv = nullptr, const PlayTable* tbl = nullptr);
    // Exact minus fast EV. The fast solver does not remove the player's own cards, which costs
    // 0.054% on a full shoe and grows as 1/cards left (0.107% with half the shoe gone). The same
    // correction fits at every count (see the tests). Added wherever fast EVs serve as estimates.
    static double bias(double cardsLeft);
    static PlayTable table(const Comp& unseen);   // optimal table for this composition
};

class ExactSolver {
public:
    explicit ExactSolver(const Comp& shoe);
    ~ExactSolver();
    double evaluate(const PlayTable& t);          // exact EV of a total-dependent table
    double optimal();                             // exact EV of composition-dependent play
    PlayTable optimizeTable(PlayTable start);     // best total-dependent table (coordinate ascent)
private:
    struct Up;
    std::array<std::unique_ptr<Up>, 10> ups_;
    Comp shoe_;
};

DealerDist exactDealer(const Comp& unseen, int up, bool holeNotTen);

}  // namespace bj
