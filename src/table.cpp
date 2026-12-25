#include "table.hpp"

namespace bj {

SpotLedger SpotLedger::settle(const Rules& r, double main, double boostFrac, int hands,
                              const double* res, bool doubled, bool natural) {
    // res[i]: +1 win, 0 push, -1 loss for each hand. All money is per spot.
    SpotLedger L;
    const double bet = main * (1 + boostFrac);           // the boosted bet
    L.paid = main + (r.stacker ? r.feeRate * main : 0);
    if (hands == 2) L.paid += bet;                       // matched with the player's own money
    if (doubled) L.paid += bet;
    for (int i = 0; i < hands; ++i) {
        const double stake = doubled ? 2 * bet : bet;
        if (res[i] > 0) L.back += stake + stake * (natural ? r.blackjackPays : 1.0);
        else if (res[i] == 0) L.back += stake;
    }
    return L;
}

Table::Table(const Rules& r, const PopulationParams& pp, const PlayConfig& pc, const SeatConfig& sc,
             const TimeModel& tm, HeroPolicy& hp, uint64_t seed, uint64_t stream)
    : rules_(r), play_(pc), seatCfg_(sc), time_(tm), policy_(hp), g_(seed, stream), shoe_(r),
      pop_(pp, r.seats, g_) {
    for (int& o : owner_) o = -2;
    if (sc.mode == SeatConfig::Holding) owner_[sc.seat >= 0 ? sc.seat : int(g_.below(uint32_t(r.seats)))] = -1;
    if (pp.fixedPlayers >= 0) {
        int need = pp.fixedPlayers, id = 0;
        for (int s = 0; s < r.seats && id < need; ++s) if (owner_[s] == -2) owner_[s] = id++;
    }
}

int Table::reveal(int rank) {
    const int v = valueOf(rank);
    ++seen_[v];
    if (play_.missRate <= 0 || !g_.chance(play_.missRate)) ++perceived_[v];
    lowCards_ += v >= 1 && v <= 5;
    ++cardsThisRound_;
    return v;
}

int Table::heroSeats() const {
    int n = 0; for (int s = 0; s < rules_.seats; ++s) n += owner_[s] == -1; return n;
}

TableView Table::view() const {
    int open = 0;
    for (int s = 0; s < rules_.seats; ++s) open += owner_[s] < 0;
    int seen = 0; for (int x : seen_) seen += x;
    return TableView{perceived_, seen, shoe_.size(), roundInShoe_, others_, open, heroIn_, playedThisShoe_,
                     dBust_, dStand_, tLoss_, tWin_, hLoss_, hWin_, noBonus_, lowShare_};
}

double Table::trueCount() const {
    int seen = 0; for (int x : seen_) seen += x;
    double left = (shoe_.size() - seen) / 52.0;
    if (play_.deckRounding > 0) left = std::max(play_.deckRounding, std::round(left / play_.deckRounding) * play_.deckRounding);
    return play_.system->running(perceived_) / left;
}

void Table::split(Spot& s) {
    const int v = s.h[0].first;
    s.hands = 2;
    for (int i = 0; i < 2; ++i) { s.h[i] = Hand{}; s.h[i].add(v); }
}

void Table::playHero(Spot& s, int up) {
    UpSolution sol;
    auto choose = [&](const Hand& h, bool first) {
        if (play_.mode == PlayConfig::Perfect) {
            Comp c;
            const double per = shoe_.size() / 52.0 * 4;
            for (int v = 0; v < 10; ++v) c[v] = (v == kTen ? 4 * per : per) - perceived_[v];
            for (double& x : c) x = std::max(x, 0.0);
            FastSolver::solveUp(c, up, sol);
            return sol.best(h, first, first);
        }
        const PlayTable& t = play_.mode == PlayConfig::Index ? play_.index->at(trueCount()) : basicStrategy();
        return t.decide(h, up, first, first);
    };
    const Act a = choose(s.h[0], true);
    if (a == Act::Double) { s.doubled = true; s.h[0].add(reveal(shoe_.draw(g_))); return; }
    if (a == Act::Split) {
        split(s);
        for (int i = 0; i < 2; ++i) {
            s.h[i].add(reveal(shoe_.draw(g_)));
            if (s.h[i].first == kAce) continue;                      // one card each
            while (!s.h[i].bust() && choose(s.h[i], false) == Act::Hit) s.h[i].add(reveal(shoe_.draw(g_)));
        }
        return;
    }
    for (Act x = a; x == Act::Hit; x = s.h[0].bust() ? Act::Stand : choose(s.h[0], false))
        s.h[0].add(reveal(shoe_.draw(g_)));
}

void Table::playHuman(Spot& s, int up) {
    const SkillTable& sk = pop_.skill(pop_.at(s.owner).skill);
    const PlayTable& book = basicStrategy();
    static constexpr int activity[4] = {0, 1, 2, 2};
    auto choose = [&](const Hand& h, bool first) {
        const Act a = sk.decide(h, up, first, g_), b = book.decide(h, up, first, first);
        if (a != b && !s.err) {
            s.err = true;
            (activity[int(a)] < activity[int(b)] ? s.passive : s.aggressive) = true;
        }
        return a;
    };
    const Act a = choose(s.h[0], true);
    if (a == Act::Double) { s.doubled = true; s.h[0].add(reveal(shoe_.draw(g_))); return; }
    if (a == Act::Split) {
        split(s);
        for (int i = 0; i < 2; ++i) {
            s.h[i].add(reveal(shoe_.draw(g_)));
            if (s.h[i].first == kAce) continue;
            while (!s.h[i].bust() && choose(s.h[i], false) == Act::Hit) s.h[i].add(reveal(shoe_.draw(g_)));
        }
        return;
    }
    for (Act x = a; x == Act::Hit; x = s.h[0].bust() ? Act::Stand : choose(s.h[0], false))
        s.h[0].add(reveal(shoe_.draw(g_)));
}

RoundResult Table::step(bool heroFree) {
    RoundResult R;
    const double start = now_;
    const int S = rules_.seats;

    if (needShuffle_) {
        shoe_.shuffle(rules_, g_);
        seen_.fill(0); perceived_.fill(0);
        roundInShoe_ = 0;
        playedThisShoe_ = false;
        policy_.onShuffle();
        now_ += time_.shuffle;
        R.shuffled = true;
    }

    // --- people come and go
    pop_.advance(now_, needShuffle_, g_,
        [&] { int f = 0; for (int s = 0; s < S; ++s) f += owner_[s] == -2; return double(f) / S; },
        [&](int id, int seats) {
            int open[16], n = 0;
            for (int s = 0; s < S; ++s) if (owner_[s] == -2) open[n++] = s;
            if (n == 0) return false;
            seats = std::min(seats, n);
            pop_.at(id).seats = seats;
            for (int k = 0; k < seats; ++k) {
                const int j = int(g_.below(uint32_t(n)));
                owner_[open[j]] = id; open[j] = open[--n];
            }
            return true;
        },
        [&](int id) { for (int s = 0; s < S; ++s) if (owner_[s] == id) owner_[s] = -2; });
    needShuffle_ = false;

    others_ = 0;
    int people = 0;
    const double skip = pop_.params().fixedPlayers >= 0 ? 0 : pop_.params().pSkipRound;
    for (int i = 0; i < pop_.slots(); ++i) {
        Human& h = pop_.at(i);
        h.sitting = h.active && !g_.chance(skip);
        if (h.sitting) { others_ += h.seats; ++people; }
    }

    // --- hero decides before betting closes, i.e. before the bonus is known
    const TableView tv = view();
    BetDecision bet = policy_.decide(tv);
    R.metric = bet.metric;
    if (!heroFree) bet.spots = 0;
    const bool holding = seatCfg_.mode == SeatConfig::Holding;
    if (bet.spots == 0 && holding && heroFree && seatCfg_.maxSitOut >= 0 && sitOut_ >= seatCfg_.maxSitOut) {
        bet.spots = 1; bet.units = seatCfg_.forcedUnits; R.forced = true;
    }
    int have = heroSeats();
    while (have < bet.spots) {                                       // take more seats if open
        int open[16], n = 0;
        for (int s = 0; s < S; ++s) if (owner_[s] == -2) open[n++] = s;
        if (n == 0) break;
        const int pick = seatCfg_.seat >= 0 && owner_[seatCfg_.seat] == -2 ? seatCfg_.seat : open[g_.below(uint32_t(n))];
        owner_[pick] = -1; ++have;
    }
    const int keep = std::max(bet.spots, holding ? 1 : 0);
    for (int s = S - 1; s >= 0 && have > keep; --s)
        if (owner_[s] == -1 && !(holding && s == seatCfg_.seat)) { owner_[s] = -2; --have; }
    R.missed = bet.spots > 0 && have == 0;
    const int heroSpots = std::min(bet.spots, have);

    if (others_ + heroSpots == 0) {                                  // nobody bets: dealer waits
        now_ += time_.idle;
        heroIn_ = false;
        R.seconds = now_ - start;
        return R;
    }
    R.dealt = true;
    sitOut_ = heroSpots ? 0 : sitOut_ + 1;
    cardsThisRound_ = lowCards_ = 0;

    // --- expected value of this bet (the insurance part is added when the offer comes)
    R.estimated = heroSpots && estimateEvery > 0 && ++betNo_ % estimateEvery == 0;
    if (R.estimated) {
        Comp c = fullShoe(rules_.decks);
        for (int v = 0; v < 10; ++v) c[v] -= seen_[v];
        const PlayTable* t = play_.mode == PlayConfig::Perfect ? nullptr
                           : play_.mode == PlayConfig::Index ? &play_.index->at(trueCount()) : &basicStrategy();
        R.expected = heroSpots * bet.units * rules_.gameEv(FastSolver::roundEv(c, nullptr, t) + FastSolver::bias(total(c)));
    }

    // --- bonus: uniform rank, uniform value, independent of the shoe
    int bonusRank = -1; double bonusValue = 0;
    if (rules_.stacker) {
        bonusRank = int(g_.below(kRanks));
        double u = g_.uniform();
        size_t i = 0;
        while (i + 1 < rules_.bonusOdds.size() && u >= rules_.bonusOdds[i]) u -= rules_.bonusOdds[i++];
        bonusValue = rules_.bonusValues[i];
    }

    // --- deal
    Spot sp[16]; int n = 0;
    for (int s = 0, h = 0; s < S; ++s) {
        const int o = owner_[s];
        if (o == -1 && h < heroSpots) { sp[n] = Spot{}; sp[n++].owner = -1; ++h; }
        else if (o >= 0 && pop_.at(o).sitting) { sp[n] = Spot{}; sp[n++].owner = o; }
    }
    bool bonusHit = false;
    auto dealTo = [&](Spot& s) {
        const int r = shoe_.draw(g_);
        s.h[0].add(reveal(r));
        if (r == bonusRank) { s.boost += bonusValue; bonusHit = true; }
    };
    for (int i = 0; i < n; ++i) dealTo(sp[i]);
    const int up = reveal(shoe_.draw(g_));
    for (int i = 0; i < n; ++i) dealTo(sp[i]);
    const int hole = shoe_.draw(g_);                                 // face down: not counted yet
    for (int i = 0; i < n; ++i) sp[i].natural = sp[i].h[0].natural();

    Hand dealer; dealer.add(up);
    { Hand t = dealer; t.add(valueOf(hole)); dealer = t; }
    const bool dealerBj = dealer.natural();

    // --- insurance, then peek with an ace only
    if (up == kAce && heroSpots) {
        bool take = false;
        if (play_.insurance == PlayConfig::ByCount) take = trueCount() >= play_.insuranceTc;
        else if (play_.insurance == PlayConfig::PerfectIns) {
            int seen = 0; for (int x : perceived_) seen += x;
            const double tens = rules_.decks * 16.0 - perceived_[kTen];
            take = 3 * tens > shoe_.size() - seen;
        }
        if (take) {
            int seen = 0; for (int x : seen_) seen += x;
            const double pTen = (rules_.decks * 16.0 - seen_[kTen]) / (shoe_.size() - seen);
            R.insNet = heroSpots * bet.units * 0.5 * (dealerBj ? 2 : -1);
            R.expected += heroSpots * bet.units * 0.5 * (3 * pTen - 1);
        }
    }
    const bool ended = up == kAce && dealerBj;

    // --- players act in seat order
    bool live = false;
    if (!ended) for (int i = 0; i < n; ++i) {
        if (sp[i].natural) continue;
        if (sp[i].owner == -1) playHero(sp[i], up); else playHuman(sp[i], up);
        for (int k = 0; k < sp[i].hands; ++k) live |= !sp[i].h[k].bust();
    }

    // --- dealer
    reveal(hole);
    if (live && !dealerBj) while (dealer.total() < 17) dealer.add(reveal(shoe_.draw(g_)));
    const int dt = dealer.total();
    const bool dealerBust = dealer.bust();

    // --- settle
    double tableNet = 0;
    for (int i = 0; i < n; ++i) {
        Spot& s = sp[i];
        double r = 0;                                                // result per unit staked
        for (int k = 0; k < s.hands; ++k) {
            const Hand& h = s.h[k];
            double x;
            if (s.natural) x = dealerBj ? 0 : 1;
            else if (h.bust() || dealerBj) x = -1;
            else if (dealerBust) x = 1;
            else x = h.total() > dt ? 1 : h.total() < dt ? -1 : 0;
            s.res[k] = x;
            r += x * (s.natural ? rules_.blackjackPays : s.doubled ? 2 : 1);
        }
        const double unit = s.owner == -1 ? bet.units : 1.0;
        const SpotLedger L = SpotLedger::settle(rules_, unit, s.boost, s.hands, s.res, s.doubled, s.natural);
        const double net = L.back - L.paid;
        if (s.owner == -1) {
            R.wager += unit;
            R.fee += rules_.stacker ? rules_.feeRate * unit : 0;
            R.boost += unit * s.boost;
            R.base += unit * r;
            R.net += net;
        } else {
            pop_.at(s.owner).net += net;
            tableNet += net;
            ++humans.hands;
            humans.net += net;
            if (s.err) { ++humans.errHands; humans.errWins += r > 0; humans.errLosses += r < 0; humans.passive += s.passive; humans.aggressive += s.aggressive; }
            else { humans.okWins += r > 0; humans.okLosses += r < 0; }
        }
    }
    R.net += R.insNet;
    R.spots = heroSpots;
    R.cards = cardsThisRound_;
    ++humans.occupancy[std::min(others_, 8)];
    ++humans.players[std::min(people, 8)];

    // --- bookkeeping
    dBust_ = dealerBust ? dBust_ + 1 : 0;
    dStand_ = dealerBust ? 0 : dStand_ + 1;
    if (others_) { tLoss_ = tableNet < 0 ? tLoss_ + 1 : 0; tWin_ = tableNet > 0 ? tWin_ + 1 : 0; }
    if (heroSpots) {
        hLoss_ = R.net < 0 ? hLoss_ + 1 : 0;
        hWin_ = R.net > 0 ? hWin_ + 1 : 0;
        playedThisShoe_ = true;
    }
    noBonus_ = bonusHit ? 0 : noBonus_ + 1;
    lowShare_ = cardsThisRound_ ? double(lowCards_) / cardsThisRound_ : lowShare_;
    heroIn_ = heroSpots > 0;
    ++roundInShoe_;
    now_ += time_.round(others_ + heroSpots);
    needShuffle_ = shoe_.cutReached();
    R.seconds = now_ - start;
    return R;
}

}  // namespace bj
