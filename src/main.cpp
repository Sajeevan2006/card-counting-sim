// Command line front end. `bjsim help` lists the commands.
#include "experiments.hpp"
#include <cstdio>
#include <map>
#include <stdexcept>

using namespace bj;

static const char* kHelp = R"(bjsim - Monte Carlo simulator for Classic Bet Stacker Blackjack

  bjsim solve                       exact house edge and basic strategy
  bjsim indices [--system hilo]     true counts at which basic strategy changes
  bjsim people  [--people typical]  behaviour of the simulated crowd vs. real tables
  bjsim run     [options]           simulate one way of playing
  bjsim exp NAME [--scale 1] [--seed 1] [--out results]     run a study, write CSV
  bjsim list                        list the studies

options for run:
  --enter X      bet when the true count is at least X    (omit: bet every round)
  --exit X       once in, keep betting until it drops below X
  --spots N      seats to play at once (1-7)              [1]
  --system S     hilo ko hiopt1 hiopt2 omega2 zen halves ace5 eor   [hilo]
  --play P       basic | index | perfect                  [basic]
  --people P     quiet | typical | busy | alone | fixedN  [typical]
  --stand        watch without a seat and take open seats (default: hold a seat, skip rounds)
  --sitout N     holding a seat: at most N skipped rounds in a row
  --pen X        fraction of the shoe dealt               [0.5]
  --nostacker    same table without the fee and the bonus
  --tables K     watch K tables at once                   [1]
  --rounds N --seed N --threads N
)";

int main(int argc, char** argv) try {
    const std::string cmd = argc > 1 ? argv[1] : "help";
    std::map<std::string, std::string> a;
    std::string word;
    for (int i = 2; i < argc; ++i) {
        const std::string s = argv[i];
        if (s.rfind("--", 0) != 0) { word = s; continue; }
        const bool val = i + 1 < argc && std::string(argv[i + 1]).rfind("--", 0) != 0;
        a[s.substr(2)] = val ? argv[++i] : "1";
    }
    auto num = [&](const std::string& k, double d) { return a.count(k) ? std::stod(a[k]) : d; };
    auto str = [&](const std::string& k, const std::string& d) { return a.count(k) ? a[k] : d; };

    if (cmd == "solve") {
        const Rules r;
        ExactSolver ex(fullShoe(r.decks));
        const PlayTable t = ex.optimizeTable(FastSolver::table(fullShoe(r.decks)));
        const double e = ex.evaluate(t), o = ex.optimal(), f = FastSolver::roundEv(fullShoe(r.decks));
        std::printf("%s\n", formatTable(t).c_str());
        std::printf("plain blackjack hand, basic strategy   %+.4f%%\n", 100 * e);
        std::printf("  perfect play for the cards in hand   %+.4f%%   (fast solver: %+.4f%%)\n", 100 * o, 100 * f);
        std::printf("Bet Stacker: fee %.3f%%, bonus worth %+.3f%% x (1 + e)\n", -100 * r.feeRate, 100 * r.meanBoost());
        std::printf("full game, basic strategy              %+.4f%% of the main bet\n", 100 * r.gameEv(e));
        std::printf("the plain hand must be worth           %+.4f%% to break even\n", 100 * (r.feeRate - r.meanBoost()) / (1 + r.meanBoost()));
        std::printf("\nserialized table (src/basic_table.inc):\n%s\n", serialize(t).c_str());
    } else if (cmd == "indices") {
        const std::string name = str("system", "hilo");
        const CountSystem& s = CountSystem::get(name);
        const IndexStrategy ix(s);
        std::printf("%s: take insurance at true count >= %.1f\n\n", s.name.c_str(), ix.insuranceTc());
        static const char* up[10] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "T"};
        static const char* act[4] = {"stand", "hit", "double", "split"};
        auto scan = [&](const std::string& name, const Hand& h, bool first) {
            for (int u = 0; u < 10; ++u) for (int t = -4; t < 8; ++t) {
                const Act x = ix.at(t).decide(h, u, first, first), y = ix.at(t + 1).decide(h, u, first, first);
                if (x != y) std::printf("%-5s v %s   below %+d: %-7s at %+d or more: %s\n", name.c_str(), up[u], t + 1, act[int(x)], t + 1, act[int(y)]);
            }
        };
        for (int t = 8; t <= 16; ++t) { Hand h; h.n = 2; h.hard = t; h.first = 1; scan(std::to_string(t), h, true); }
        for (int t = 13; t <= 20; ++t) { Hand h; h.n = 2; h.hard = t - 10; h.aces = 1; scan("A" + std::to_string(t - 11), h, true); }
        for (int r = 0; r < 10; ++r) { Hand h; h.add(r); h.add(r); scan(std::string(up[r]) + up[r], h, true); }
    } else if (cmd == "people" || cmd == "run") {
        RunConfig c;
        c.label = "run";
        c.people = PopulationParams::preset(str("people", "typical"));
        c.rounds = int64_t(num("rounds", 1e8));
        c.seed = uint64_t(num("seed", 1));
        c.rules.penetration = num("pen", 0.5);
        c.rules.seats = int(num("seats", 7));
        c.rules.stacker = !a.count("nostacker");
        c.tables = int(num("tables", 1));
        c.people.tauMedian = num("tau", c.people.tauMedian);
        c.people.tauSigma = num("tausd", c.people.tauSigma);
        c.people.inertia = num("inertia", c.people.inertia);
        c.people.crowdAversion = num("aversion", c.people.crowdAversion);
        const double am = num("arrmul", 1);
        for (double& x : c.people.arrivals) x *= am;
        c.play = makePlay(str("play", "basic"), str("system", "hilo"));
        if (a.count("stand")) c.seat.mode = SeatConfig::Standing;
        c.seat.maxSitOut = int(num("sitout", -1));
        CountPolicyParams p;
        p.system = CountSystem::get(str("system", "hilo"));
        p.trueCount = p.system.balanced;
        const int spots = int(num("spots", 1));
        if (cmd == "people") { c.seat.mode = SeatConfig::Standing; p.steps = {{1e9, 1, 1}}; }
        else p.steps = {{num("enter", -1e9), 1, spots}};
        if (a.count("exit")) p.exit = num("exit", 0);
        c.policy = [p] { return std::make_unique<CountPolicy>(p); };
        const RunResult r = run(c, int(num("threads", 0)));
        if (cmd == "run") printResult(r);
        const HumanStats& h = r.humans;
        if (cmd == "people" && h.hands) {
            std::printf("hands %.0fM   misplayed %.2f%%   passive share of errors %.1f%%\n", h.hands / 1e6,
                        100.0 * h.errHands / h.hands, 100.0 * h.passive / h.errHands);
            std::printf("win rate without pushes: played by the book %.1f%%   misplayed %.1f%%\n",
                        100.0 * h.okWins / (h.okWins + h.okLosses), 100.0 * h.errWins / (h.errWins + h.errLosses));
            std::printf("average result per hand %.2f%% of the main bet\n", 100 * h.net / h.hands);
            for (int k = 0; k < 2; ++k) {
                const int64_t* v = k ? h.players : h.occupancy;
                double n = 0, m = 0;
                for (int i = 0; i < 9; ++i) { n += v[i]; m += double(i) * v[i]; }
                std::printf("%s in action per round: mean %.2f  |", k ? "players" : "spots  ", m / n);
                for (int i = 1; i <= 7; ++i) std::printf(" %d:%4.1f%%", i, 100 * v[i] / n);
                std::printf("\n");
            }
            std::printf("rounds per hour %.0f, rounds per shoe %.1f, cards per round %.1f\n", r.roundsPerHour(), double(r.rounds) / r.shoes, double(r.cards) / r.rounds);
        }
    } else if (cmd == "exp") {
        Options o;
        o.scale = num("scale", 1); o.seed = uint64_t(num("seed", 1)); o.outDir = str("out", "results");
        return runExperiment(word, o);
    } else if (cmd == "list") {
        for (const auto& n : experimentNames()) std::printf("%s\n", n.c_str());
    } else {
        std::fputs(kHelp, stdout);
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
