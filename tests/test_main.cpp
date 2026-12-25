// Unit and cross-validation tests. Run with `make test`.
#include "run.hpp"
#include <cstdio>
#include <cstdlib>

using namespace bj;
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, tol) do { ++checks; const double x_ = (a), y_ = (b); if (!(std::fabs(x_ - y_) <= (tol))) { \
    ++fails; std::printf("FAIL %s:%d  %s = %.6f, expected %.6f +- %.6f\n", __FILE__, __LINE__, #a, x_, y_, double(tol)); } } while (0)

static Hand hand(std::initializer_list<int> v) { Hand h; for (int x : v) h.add(x); return h; }
static double net(const SpotLedger& l) { return l.back - l.paid; }

static void rulesSheet() {
    // The worked example on the rule sheet: $10 bet, $1 fee, 50% bonus, one match.
    const Rules r;
    const double win[2] = {1, 0}, push[2] = {0, 0}, loss[2] = {-1, 0}, two[2] = {1, 1}, split[2] = {1, -1};
    SpotLedger l = SpotLedger::settle(r, 10, 0.5, 1, win, false, false);
    NEAR(l.back, 30, 1e-9); NEAR(net(l), 19, 1e-9);
    l = SpotLedger::settle(r, 10, 0.5, 1, push, false, false);
    NEAR(l.back, 15, 1e-9); NEAR(net(l), 4, 1e-9);
    l = SpotLedger::settle(r, 10, 0.5, 1, loss, false, false);
    NEAR(l.back, 0, 1e-9); NEAR(net(l), -11, 1e-9);
    // No bonus: $10 costs $11.
    NEAR(net(SpotLedger::settle(r, 10, 0, 1, loss, false, false)), -11, 1e-9);
    // Double on a boosted $15: match $15 with own money, no extra fee.
    l = SpotLedger::settle(r, 10, 0.5, 1, win, true, false);
    NEAR(l.paid, 26, 1e-9); NEAR(l.back, 60, 1e-9);
    NEAR(net(SpotLedger::settle(r, 10, 0.5, 1, loss, true, false)), -26, 1e-9);
    // Split a boosted $15 and win both / win one.
    NEAR(net(SpotLedger::settle(r, 10, 0.5, 2, two, false, false)), 34, 1e-9);
    NEAR(net(SpotLedger::settle(r, 10, 0.5, 2, split, false, false)), 4, 1e-9);
    // Blackjack pays 3:2 on the boosted bet: 15 + 22.5 back.
    NEAR(net(SpotLedger::settle(r, 10, 0.5, 1, win, false, true)), 26.5, 1e-9);
    // Without the stacker it is plain blackjack.
    Rules p; p.stacker = false;
    NEAR(net(SpotLedger::settle(p, 10, 0, 1, win, false, true)), 15, 1e-9);
    NEAR(net(SpotLedger::settle(p, 10, 0, 1, loss, false, false)), -10, 1e-9);
}

static void hands() {
    CHECK(hand({0, 9}).natural()); CHECK(hand({9, 0}).natural());
    CHECK(hand({0, 0}).total() == 12); CHECK(hand({0, 0}).pair);
    CHECK(hand({0, 5}).total() == 17); CHECK(hand({0, 5}).soft());
    CHECK(hand({0, 5, 9}).total() == 17); CHECK(!hand({0, 5, 9}).soft());
    CHECK(!hand({9, 5, 5}).natural()); CHECK(hand({9, 9, 1}).bust());
    CHECK(!hand({4, 4, 4}).pair);
    CHECK(!PlayTable::mayHit(hand({9, 6})));          // hard 17
    CHECK(PlayTable::mayHit(hand({0, 5})));           // soft 17
    CHECK(PlayTable::mayHit(hand({9, 5})));           // hard 16
    CHECK(valueOf(0) == 0 && valueOf(9) == 9 && valueOf(12) == 9 && valueOf(8) == 8);
}

static void shoe() {
    Rules r; r.cutSd = 0;
    Rng g(5);
    Shoe s(r);
    for (int rep = 0; rep < 3; ++rep) {
        s.shuffle(r, g);
        int cnt[13] = {};
        for (int i = 0; i < 416; ++i) { ++cnt[s.draw(g)]; CHECK(s.cutReached() == (i + 1 >= 208)); }
        for (int c : cnt) CHECK(c == 32);
    }
    // First card uniform
    int64_t c[13] = {};
    for (int i = 0; i < 1300000; ++i) { s.shuffle(r, g); ++c[s.draw(g)]; }
    for (int64_t x : c) NEAR(double(x), 100000, 1600);
}

static void solver() {
    // Dealer bust chances for 8 decks, S17 are published in many places (6 up: ~42.3%).
    Comp c = fullShoe(8); c[5] -= 1;
    NEAR(exactDealer(c, 5, false).bust, 0.423, 0.002);
    c = fullShoe(8); c[9] -= 1;
    const DealerDist t = exactDealer(c, 9, false);
    NEAR(t.bj, 32.0 / 415, 1e-12);
    double s = t.bj + t.bust; for (double x : t.p) s += x;
    NEAR(s, 1, 1e-12);
    // Fast and exact dealer agree closely on a full shoe.
    for (int up = 0; up < 10; ++up) {
        c = fullShoe(8); c[up] -= 1;
        UpSolution u; FastSolver::solveUp(c, up, u);
        const DealerDist e = exactDealer(c, up, up == 0);
        NEAR(u.d.bust, e.bust, 0.002);
        for (int i = 0; i < 5; ++i) NEAR(u.d.p[i], e.p[i], 0.002);
    }
    // The fast solver's correction holds at every depth and count.
    static const std::string hiloName = "hilo";
    const CountSystem& hl = CountSystem::get(hiloName);
    const IndexStrategy ix(hl);
    for (double tc : {-2.0, 0.0, 3.0, 5.0}) for (double decks : {8.0, 5.0, 4.0}) {
        const Comp q = IndexStrategy::compositionAt(hl, tc, decks);
        const PlayTable& pt = ix.at(tc);
        NEAR(FastSolver::roundEv(q, nullptr, &pt) + FastSolver::bias(total(q)), ExactSolver(q).evaluate(pt), 0.00004);
    }
    // The shipped basic strategy is the best total-dependent table.
    ExactSolver ex(fullShoe(8));
    const PlayTable best = ex.optimizeTable(FastSolver::table(fullShoe(8)));
    CHECK(best == basicStrategy());
    CHECK(ex.optimal() >= ex.evaluate(best));
    CHECK(deserialize(serialize(best)) == best);
}

static void bonusIsUncountable() {
    // E[matches] = 2/13 for any composition, so the Bet Stacker is a constant tax.
    const Rules r;
    NEAR(r.meanBoost(), 0.625 * 2 / 13, 1e-12);
    NEAR(r.gameEv(0), -0.1 + 0.625 * 2 / 13, 1e-12);
    Rules t; t.setMeanBonus(0.65);
    NEAR(t.meanBoost(), 0.1, 1e-12);                 // at a 65% average the bonus pays for the fee
    NEAR(t.bonusOdds[0] + t.bonusOdds[1] + t.bonusOdds[2] + t.bonusOdds[3], 1, 1e-12);
}

static RunConfig base(int64_t rounds) {
    RunConfig c;
    c.rounds = rounds;
    c.estimateEvery = 0;
    c.policy = [] { return std::make_unique<TriggerPolicy>([](const TableView&) { return true; }); };
    return c;
}

static void monteCarloMatchesExact() {
    // Shuffle after every round, one player: the MC must reproduce the exact solver.
    ExactSolver ex(fullShoe(8));
    const double e = ex.evaluate(basicStrategy());
    RunConfig c = base(300'000'000);
    c.rules.penetration = 0.001; c.rules.cutSd = 0;
    c.people = PopulationParams::preset("alone");
    const RunResult r = run(c);
    const double plain = r.base / r.wager;       // plain blackjack result (stake-weighted by 1)
    std::printf("  plain hand: MC %.5f%%  exact %.5f%%\n", 100 * plain, 100 * e);
    std::printf("  full game:  MC %.5f%% (se %.5f%%)  exact %.5f%%\n", 100 * r.dealtEdge(), 100 * r.dealtSe, 100 * c.rules.gameEv(e));
    NEAR(plain, e, 4 * 1.15 / std::sqrt(3e8));
    NEAR(r.dealtEdge(), c.rules.gameEv(e), 4 * r.dealtSe);
    NEAR(r.fee / r.wager, 0.1, 1e-9);
    NEAR(r.boost / r.wager, 0.625 * 2 / 13, 1e-4);
    // Same thing with the hero as the last of 7 players.
    c.people = PopulationParams::preset("fixed6"); c.seat.seat = 6; c.rounds = 100'000'000;
    const RunResult f = run(c);
    NEAR(f.dealtEdge(), c.rules.gameEv(e), 4 * f.dealtSe);
}

static void estimateMatchesDealtCards() {
    // The solver's estimate at the moment of betting must agree with what the cards then pay,
    // for a counter who only bets in rich shoes and plays by index.
    CountPolicyParams p;
    p.system = CountSystem::get("hilo");
    p.steps = {{2, 1, 1}};
    RunConfig c = base(400'000'000);
    c.play.mode = PlayConfig::Index; c.play.system = &CountSystem::get("hilo");
    c.play.index = std::make_shared<IndexStrategy>(*c.play.system);
    c.play.insurance = PlayConfig::ByCount; c.play.insuranceTc = c.play.index->insuranceTc();
    c.policy = [p] { return std::make_unique<CountPolicy>(p); };
    c.estimateEvery = 20;
    const RunResult r = run(c);
    std::printf("  counter:    dealt %+.4f%% (se %.4f%%)  solver %+.4f%% (se %.4f%%)\n", 100 * r.dealtEdge(), 100 * r.dealtSe, 100 * r.edge(), 100 * r.edgeSe);
    NEAR(r.dealtEdge(), r.edge(), 4 * r.dealtSe);
}

static void runnerIsReproducible() {
    RunConfig c = base(2'000'000);
    const RunResult a = run(c, 3), b = run(c, 16);
    CHECK(a.net == b.net && a.rounds == b.rounds && a.seconds == b.seconds);
}

static void seatRules() {
    // Holding with maxSitOut = 2 forces a bet every third round.
    RunConfig c = base(3'000'000);
    c.policy = [] { return std::make_unique<TriggerPolicy>([](const TableView&) { return false; }); };
    c.people = PopulationParams::preset("fixed3");
    c.seat.maxSitOut = 2;
    RunResult r = run(c);
    NEAR(r.playedShare(), 1.0 / 3, 1e-3);
    // Standing at a full table: never gets a seat.
    c.policy = [] { return std::make_unique<TriggerPolicy>([](const TableView&) { return true; }); };
    c.people = PopulationParams::preset("fixed7");
    c.seat = SeatConfig{}; c.seat.mode = SeatConfig::Standing;
    r = run(c);
    CHECK(r.played == 0 && r.missed == r.rounds);
    // Asks for 5 seats with 4 players there: gets 3.
    c.people = PopulationParams::preset("fixed4");
    c.policy = [] { return std::make_unique<TriggerPolicy>([](const TableView&) { return true; }, 5); };
    r = run(c);
    NEAR(double(r.spots) / double(r.played), 3, 1e-9);
}

int main(int argc, char** argv) {
    const std::string part = argc > 1 ? argv[1] : "all";     // unit | mc | counter | all
    if (part == "unit" || part == "all") {
        rulesSheet(); hands(); shoe(); solver(); bonusIsUncountable(); runnerIsReproducible(); seatRules();
    }
    if (part == "mc" || part == "all") monteCarloMatchesExact();
    if (part == "counter" || part == "all") estimateMatchesDealtCards();
    std::printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
