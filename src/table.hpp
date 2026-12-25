// One live table: shoe, dealer, other players, and the hero.
#pragma once
#include "core.hpp"
#include "counting.hpp"
#include "humans.hpp"
#include "solver.hpp"
#include <functional>
#include <memory>

namespace bj {

// What the hero can see before betting closes. The bonus is not in here: it is drawn later.
struct TableView {
    const std::array<int, 10>& seen;   // cards seen this shoe, by value
    int cardsSeen, cardsTotal;
    int roundInShoe;                   // 0 = first round after a shuffle
    int others;                        // spots other players have in action
    int openSeats;                     // seats the hero could take (including those already held)
    bool heroIn;                       // hero played the previous round
    bool playedThisShoe;
    // streak bookkeeping for the superstition tests
    int dealerBustStreak, dealerStandStreak;      // consecutive rounds
    int tableLossStreak, tableWinStreak;          // rounds the other players lost/won overall
    int heroLossStreak, heroWinStreak;            // hero's own last bets
    int roundsSinceBonusHit;                      // rounds since anybody matched the bonus
    double lastRoundLowCards;                     // share of 2-6 among last round's cards
    double decksLeft() const { return (cardsTotal - cardsSeen) / 52.0; }
    double depth() const { return double(cardsSeen) / cardsTotal; }
};

struct BetDecision {
    int spots = 0;          // 0 = sit this round out
    double units = 0;       // main bet per spot
    double metric = 0;      // logged for the EV-by-count histogram
};

class HeroPolicy {
public:
    virtual ~HeroPolicy() = default;
    virtual BetDecision decide(const TableView& v) = 0;
    virtual void onShuffle() {}
};

struct PlayConfig {
    enum Mode { Basic, Index, Perfect } mode = Basic;
    enum Ins { Never, ByCount, PerfectIns } insurance = Never;
    const CountSystem* system = nullptr;              // for Index / ByCount
    std::shared_ptr<const IndexStrategy> index;
    double deckRounding = 0;                          // hero estimates decks left to this step
    double insuranceTc = 3;
    double missRate = 0;                              // chance of missing each card when counting
};

struct SeatConfig {
    enum Mode { Standing,      // watch without a seat; take open seats when betting
                Holding }      // sit all the time and skip rounds
        mode = Holding;
    int seat = -1;             // preferred seat (0 acts first); -1 = random open seat
    int maxSitOut = -1;        // Holding: must bet at least once every maxSitOut+1 rounds
    double forcedUnits = 1;    // the bet made when forced
};

struct TimeModel {   // seconds
    double perRound = 20;      // betting window and bonus draw
    double perSpot = 8.6;      // each spot plus the dealer; fits Kilby's rounds/hour table
    double shuffle = 90, idle = 20;
    double round(int spots) const { return perRound + perSpot * (spots + 1); }
};

struct HumanStats {
    int64_t hands = 0, errHands = 0, passive = 0, aggressive = 0;
    int64_t okWins = 0, okLosses = 0, errWins = 0, errLosses = 0;
    double net = 0;
    int64_t occupancy[9]{};    // rounds by number of human spots in action
    int64_t players[9]{};      // rounds by number of human players in action
};

struct RoundResult {
    bool dealt = false;        // false = nobody bet, the dealer waited
    bool missed = false;       // hero wanted to play but no seat was open
    bool forced = false, shuffled = false;
    int spots = 0;             // hero spots played
    double wager = 0;          // main bets, summed over spots
    double fee = 0, boost = 0, insNet = 0;
    double base = 0;           // sum over spots of units * plain blackjack result
    double net = 0;            // hero profit, everything included
    double metric = 0;
    // Expected profit at the moment of betting, from the solver, for the exact cards left and the
    // strategy in use. Same mean as `net` without the luck of the draw.
    bool estimated = false;
    double expected = 0;
    double seconds = 0;
    int cards = 0;
};

// Cash ledger for one spot, following the rule sheet literally.
struct SpotLedger {
    double paid = 0, back = 0;
    static SpotLedger settle(const Rules& r, double main, double boostFrac, int hands,
                             const double* handResult, bool doubled, bool natural);
};

class Table {
public:
    Table(const Rules&, const PopulationParams&, const PlayConfig&, const SeatConfig&,
          const TimeModel&, HeroPolicy&, uint64_t seed, uint64_t stream);
    // Plays one round (or one idle wait). heroFree=false forces the hero to sit out.
    RoundResult step(bool heroFree = true);
    double now() const { return now_; }
    int estimateEvery = 1;     // score every k-th bet with the solver (0 = never)
    HumanStats humans;
private:
    struct Spot {
        int owner;             // -1 hero, otherwise human index
        Hand h[2];
        int hands = 1;
        bool doubled = false, natural = false;
        bool err = false, passive = false, aggressive = false;
        double boost = 0;
        double res[2]{};
    };
    int reveal(int rank);
    int heroSeats() const;
    TableView view() const;
    double trueCount() const;
    void playHero(Spot&, int up);
    void playHuman(Spot&, int up);
    void split(Spot&);

    Rules rules_;
    PlayConfig play_;
    SeatConfig seatCfg_;
    TimeModel time_;
    HeroPolicy& policy_;
    Rng g_;
    Shoe shoe_;
    Population pop_;
    int owner_[16];                        // per seat: -2 empty, -1 hero, else human index
    std::array<int, 10> seen_{}, perceived_{};
    double now_ = 0;
    int roundInShoe_ = 0, others_ = 0, sitOut_ = 0;
    bool needShuffle_ = true, heroIn_ = false, playedThisShoe_ = false;
    int dBust_ = 0, dStand_ = 0, tLoss_ = 0, tWin_ = 0, hLoss_ = 0, hWin_ = 0, noBonus_ = 0;
    double lowShare_ = 5.0 / 13;
    int lowCards_ = 0, cardsThisRound_ = 0, betNo_ = 0;
};

}  // namespace bj
