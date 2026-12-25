// The studies behind docs/FINDINGS.md. Each writes results/<name>.csv.
#include "experiments.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace bj {

PlayConfig makePlay(const std::string& mode, const std::string& system) {
    PlayConfig p;
    p.system = &CountSystem::get(system);
    if (mode == "basic") return p;
    if (mode == "perfect") { p.mode = PlayConfig::Perfect; p.insurance = PlayConfig::PerfectIns; return p; }
    if (mode != "index") throw std::invalid_argument("unknown play mode: " + mode);
    p.mode = PlayConfig::Index;
    p.index = std::make_shared<IndexStrategy>(*p.system);
    p.insurance = PlayConfig::ByCount;
    p.insuranceTc = p.index->insuranceTc();
    return p;
}

void printResult(const RunResult& r) {
    std::printf("rounds watched %.1fM (%.0f per hour), played %.2f%%, spots per played round %.2f, no seat %.2f%%\n",
                r.rounds / 1e6, r.roundsPerHour(), 100 * r.playedShare(), r.played ? double(r.spots) / r.played : 0.0, 100.0 * r.missed / r.rounds);
    std::printf("expected edge  %+.4f%% of the main bet (se %.4f%%)\n", 100 * r.edge(), 100 * r.edgeSe);
    std::printf("dealt result   %+.4f%% (se %.4f%%)\n", 100 * r.dealtEdge(), 100 * r.dealtSe);
    std::printf("  plain hand   %+.4f%%   insurance %+.4f%%   fee %.3f%%   bonus %+.3f%%\n", 100 * r.base / r.wager, 100 * r.insNet / r.wager, -100 * r.fee / r.wager, 100 * r.boost / r.wager);
    std::printf("per hour       %+.4f units, sd %.2f units\n", r.evHour(), r.sdHour());
    if (r.evHour() > 0) std::printf("N0 %.0f hours, bankroll for 5%% risk of ruin %.0f units\n", r.n0Hours(), r.bankroll5());
}

std::string csvHeader() {
    return "study,label,x,rounds,rounds_per_hour,played_share,spots_per_round,no_seat_share,wager_per_hour,"
           "edge,edge_se,dealt_edge,dealt_se,ev_hour,sd_hour,n0_hours,kelly_per_hour_10k,bankroll_5pct_ror,seed";
}
static std::string row(const std::string& study, const RunResult& r, double x, uint64_t seed) {
    std::ostringstream o;
    o.precision(8);
    // Best possible hourly income from a 10,000 bankroll: full-Kelly growth = B * (EV/SD)^2.
    const double k = r.evHour() > 0 ? 10000 / r.n0Hours() : 0;
    o << study << ",\"" << r.label << "\"," << x << ',' << r.rounds << ',' << r.roundsPerHour() << ',' << r.playedShare() << ','
      << (r.played ? double(r.spots) / r.played : 0) << ',' << double(r.missed) / r.rounds << ',' << r.wager / r.hours() << ','
      << r.edge() << ',' << r.edgeSe << ',' << r.dealtEdge() << ',' << r.dealtSe << ',' << r.evHour() << ',' << r.sdHour() << ','
      << (r.evHour() > 0 ? std::to_string(r.n0Hours()) : "") << ',' << k << ','
      << (r.evHour() > 0 ? std::to_string(r.bankroll5()) : "") << ',' << seed;
    return o.str();
}
std::string csvRow(const RunResult& r) { return row("run", r, 0, 0); }

namespace {

// ---------------------------------------------------------------- building blocks
struct Study {
    std::string name;
    const Options& opt;
    std::ofstream csv;
    int k = 0;
    Study(const std::string& n, const Options& o) : name(n), opt(o) {
        std::filesystem::create_directories(o.outDir);
        csv.open(o.outDir + "/" + n + ".csv");
        csv << csvHeader() << "\n";
        std::printf("%-46s %8s %6s %9s %7s %9s %7s %9s %9s %8s %6s\n", n.c_str(), "played%", "spots", "edge%", "se", "dealt%", "se", "EV/hour", "SD/hour", "$/h*10k", "secs");
    }
    RunResult go(RunConfig c, double x = 0) {
        c.rounds = int64_t(double(c.rounds) * opt.scale);
        c.seed = opt.seed * 1000 + uint64_t(++k);            // every configuration has its own stream
        const auto t0 = std::chrono::steady_clock::now();
        RunResult r = run(c);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        csv << row(name, r, x, c.seed) << "\n" << std::flush;
        std::printf("%-46s %8.2f %6.2f %+9.3f %7.3f %+9.3f %7.3f %+9.4f %9.3f %8.3f %6.1f\n", r.label.c_str(), 100 * r.playedShare(),
                    r.played ? double(r.spots) / r.played : 0, 100 * r.edge(), 100 * r.edgeSe, 100 * r.dealtEdge(), 100 * r.dealtSe, r.evHour(), r.sdHour(),
                    r.evHour() > 0 ? 10000 / r.n0Hours() : 0, s);
        std::fflush(stdout);
        return r;
    }
};

RunConfig count(const std::string& label, const std::string& sys, const std::string& play, std::vector<BetStep> steps,
                int64_t rounds, std::function<void(CountPolicyParams&)> tweak = {}) {
    RunConfig c;
    c.label = label;
    c.rounds = rounds;
    if (!steps.empty() && steps.front().from < -1e8) c.estimateEvery = 20;   // bets every round
    c.play = makePlay(play, sys);
    CountPolicyParams p;
    p.system = CountSystem::get(sys);
    p.trueCount = p.system.balanced;
    p.steps = std::move(steps);
    if (tweak) tweak(p);
    c.policy = [p] { return std::make_unique<CountPolicy>(p); };
    return c;
}
RunConfig always(const std::string& label, int64_t rounds, int spots = 1) {
    return count(label, "hilo", "basic", {{-1e9, 1, spots}}, rounds);
}
RunConfig perfect(const std::string& label, std::vector<BetStep> steps, int64_t rounds) {
    RunConfig c;
    c.label = label;
    c.rounds = rounds;
    c.play = makePlay("perfect", "hilo");
    const Rules r;
    c.policy = [r, steps] { return std::make_unique<PerfectPolicy>(r, steps); };
    return c;
}
std::string num(double x, int d = 1) { char b[32]; std::snprintf(b, sizeof b, "%.*f", d, x); return b; }

// Bets proportional to the edge at each hi-lo true count (index play). The edge crosses zero at
// about +2.1 and grows almost linearly (study `bycount`), so 1 unit = the bet at about +3.
std::vector<BetStep> kellyRamp(int spots, double zero = 2.1) {
    std::vector<BetStep> s;
    for (double t = zero + 0.15; t <= 10; t += 0.25) s.push_back({t, t + 0.125 - zero, spots});
    return s;
}

// ---------------------------------------------------------------- studies
// Do the other players change the hero's result?
void neighbours(const Options& o) {
    Study s("neighbours", o);
    const int64_t N = 100'000'000;
    auto with = [&](const std::string& l, const std::string& ppl, SkillMix m, int seat, int spots = 1) {
        RunConfig c = always(l, N, spots);
        c.people = PopulationParams::preset(ppl);
        c.people.mix = m;
        c.seat.seat = seat;
        s.go(c, spots);
    };
    with("alone with the dealer", "alone", SkillMix::Realistic, -1);
    with("realistic crowd", "typical", SkillMix::Realistic, -1);
    with("realistic crowd, busy table", "busy", SkillMix::Realistic, -1);
    with("6 perfect players, act first", "fixed6", SkillMix::AllPerfect, 0);
    with("6 perfect players, act last", "fixed6", SkillMix::AllPerfect, 6);
    with("6 terrible players, act first", "fixed6", SkillMix::AllTerrible, 0);
    with("6 terrible players, act last", "fixed6", SkillMix::AllTerrible, 6);
    with("2 seats every round", "typical", SkillMix::Realistic, -1, 2);
    with("4 seats every round", "typical", SkillMix::Realistic, -1, 4);
    with("7 seats every round", "alone", SkillMix::Realistic, -1, 7);
}

// Choosing rounds without counting cards.
void triggers(const Options& o) {
    Study s("triggers", o);
    using V = const TableView&;
    const std::vector<std::pair<std::string, std::function<bool(V)>>> f{
        {"every round", [](V) { return true; }},
        {"after the dealer busts", [](V v) { return v.dealerBustStreak >= 1; }},
        {"after 2+ dealer busts in a row", [](V v) { return v.dealerBustStreak >= 2; }},
        {"after 4+ rounds without a dealer bust", [](V v) { return v.dealerStandStreak >= 4; }},
        {"table lost 3+ rounds in a row (due)", [](V v) { return v.tableLossStreak >= 3; }},
        {"table won 3+ rounds in a row (hot)", [](V v) { return v.tableWinStreak >= 3; }},
        {"until 2 losses in a row, then skip the shoe", [](V v) { return v.heroLossStreak < 2 || !v.playedThisShoe; }},
        {"bonus has not hit for 5+ rounds (due)", [](V v) { return v.roundsSinceBonusHit >= 5; }},
        {"bonus hit last round (hot)", [](V v) { return v.roundsSinceBonusHit == 0; }},
        {"first round of the shoe only", [](V v) { return v.roundInShoe == 0; }},
        {"last quarter before the shuffle", [](V v) { return v.depth() >= 0.375; }},
        {"at most 2 other spots", [](V v) { return v.others <= 2; }},
        {"at least 5 other spots", [](V v) { return v.others >= 5; }},
        {"last round was mostly small cards (55%+)", [](V v) { return v.roundInShoe > 0 && v.lastRoundLowCards >= 0.55; }},
        {"last round had few small cards (under 25%)", [](V v) { return v.roundInShoe > 0 && v.lastRoundLowCards < 0.25; }},
    };
    for (const auto& [l, t] : f) {
        RunConfig c;
        c.label = l;
        c.rounds = 60'000'000;
        c.estimateEvery = 10;
        c.policy = [t = t] { return std::make_unique<TriggerPolicy>(t); };
        s.go(c);
    }
}

// Edge at every hi-lo true count, betting every round.
void bycount(const Options& o) {
    Study s("bycount", o);
    std::ofstream h(o.outDir + "/bycount_bins.csv");
    h << "play,true_count,share_of_rounds,edge,dealt_edge,dealt_se\n";
    for (const char* play : {"basic", "index"}) {
        RunConfig c = count(std::string("every round, ") + play, "hilo", play, {{-1e9, 1, 1}}, 300'000'000);
        c.estimateEvery = 30;
        c.histScale = 2;                                          // half-count bins
        const RunResult r = s.go(c);
        for (const auto& [k, b] : r.hist) if (b.n > 2000)
            h << play << ',' << k / 2.0 << ',' << double(b.n) / r.rounds << ',' << (b.estWager > 0 ? b.est / b.estWager : 0) << ','
              << b.net / b.wager << ',' << std::sqrt(b.net2 / b.n) / std::sqrt(double(b.n)) << "\n";
    }
}

// Counting systems and entry points, one seat, flat bet.
void systems(const Options& o) {
    Study s("systems", o);
    const int64_t N = 20'000'000;
    for (const char* sys : {"hilo", "hiopt1", "hiopt2", "omega2", "zen", "halves", "ace5", "eor"}) {
        const std::string name = sys;
        const CountSystem& c = CountSystem::get(name);
        const Comp m = fullShoe(1);
        double sq = 0; for (int v = 0; v < 10; ++v) sq += m[v] * c.tag[v] * c.tag[v];
        const double k = std::sqrt(sq / 40);                      // same rarity as the hi-lo entry point
        for (double e : {2.0, 2.5, 3.0, 3.5}) s.go(count(std::string(sys) + " enter " + num(e * k, 2), sys, "index", {{e * k, 1, 1}}, N), e);
    }
    for (double e : {-6.0, -4.0, -2.0, 0.0, 2.0}) s.go(count("ko running count " + num(e, 0) + " (basic play)", "ko", "basic", {{e, 1, 1}}, N), e);
    for (double e : {2.0, 2.5, 3.0, 3.5}) s.go(count("hilo enter " + num(e) + " (basic play)", "hilo", "basic", {{e, 1, 1}}, N), e);
    for (double x : {0.0, 0.0025, 0.005}) s.go(perfect("perfect information, EV over " + num(100 * x, 2) + "%", {{x, 1, 1}}, N), x);
    s.go(count("hilo, bet follows the edge", "hilo", "index", kellyRamp(1), N));
    std::vector<BetStep> st;
    for (double e = 0.0005; e < 0.06; e += 0.001) st.push_back({e, (e + 0.0005) * 200, 1});
    s.go(perfect("perfect information, bet follows the edge", st, N));
}

// How many seats, and how to size bets.
void sizing(const Options& o) {
    Study s("sizing", o);
    const int64_t N = 30'000'000;
    for (int n = 1; n <= 7; ++n) s.go(count(std::to_string(n) + " seats, flat, enter 3", "hilo", "index", {{3, 1, n}}, N), n);
    for (int n : {1, 3, 7}) s.go(count(std::to_string(n) + " seats, bet follows the edge", "hilo", "index", kellyRamp(n), N), n);
    s.go(count("1 seat, all open seats in the last round", "hilo", "index", {{3, 1, 1}}, N, [](auto& p) { p.fillWhenLast = true; }), 1);
    s.go(count("more seats as the count rises (3:1 4:3 5:7)", "hilo", "index", {{3, 1, 1}, {4, 1, 3}, {5, 1, 7}}, N), 0);
    s.go(count("exit only below 2 (enter 3)", "hilo", "index", {{3, 1, 1}}, N, [](auto& p) { p.exit = 2; }), 1);
}

// What if you may not simply watch?
void access(const Options& o) {
    Study s("access", o);
    const int64_t N = 30'000'000;
    const std::vector<BetStep> big = kellyRamp(1);
    auto c = count("hold a seat, skip freely", "hilo", "index", big, N);
    s.go(c);
    c.label = "stand behind, take an open seat"; c.seat.mode = SeatConfig::Standing; s.go(c);
    c.label = "stand behind, busy table"; c.people = PopulationParams::preset("busy"); s.go(c);
    for (int k : {10, 5, 3, 1}) {
        c = count("at most " + std::to_string(k) + " skips, forced bet = 0.05 units", "hilo", "index", big, N);
        c.seat.maxSitOut = k; c.seat.forcedUnits = 0.05; s.go(c, k);
    }
    c = count("no mid-shoe entry: start every shoe, leave below 0", "hilo", "index", {{0, 0.05, 1}}, N, [&](auto& p) {
        for (auto b : big) p.steps.push_back(b);
        p.noMidShoeEntry = true; });
    s.go(c);
    for (double lo : {0.2, 0.1, 0.05, 0.02}) {
        auto st = big; st.insert(st.begin(), {-1e9, lo, 1});
        s.go(count("bet every round, waiting bet = " + num(lo, 2) + " units", "hilo", "index", st, N), lo);
    }
}

// Which tables are worth watching?
void environment(const Options& o) {
    Study s("environment", o);
    const int64_t N = 30'000'000;
    for (double pen : {0.40, 0.45, 0.50, 0.55, 0.60, 0.65, 0.70, 0.75}) {
        auto c = count("penetration " + num(100 * pen, 0) + "%", "hilo", "index", kellyRamp(1), N);
        c.rules.penetration = pen; s.go(c, pen);
    }
    for (int n = 1; n <= 6; ++n) {
        auto c = count(std::to_string(n) + " other players", "hilo", "index", kellyRamp(1), N);
        c.people = PopulationParams::preset("fixed" + std::to_string(n)); s.go(c, n);
    }
    for (const char* p : {"quiet", "typical", "busy"}) {
        auto c = count(std::string("crowd: ") + p, "hilo", "index", kellyRamp(1), N);
        c.people = PopulationParams::preset(p); s.go(c);
    }
    auto c = count("same table without the Bet Stacker", "hilo", "index", kellyRamp(1), N);
    c.rules.stacker = false; s.go(c);
}

// The odds of the four bonus values are not published. What if they are not equal?
void bonus(const Options& o) {
    Study s("bonus", o);
    const int64_t N = 30'000'000;
    for (double m : {0.575, 0.60, 0.625, 0.65, 0.675}) {
        auto c = always("bonus averages " + num(100 * m) + "%, every round", N);
        c.rules.setMeanBonus(m); s.go(c, m);
        // each 2.5 points of average bonus moves the break-even count by about 0.7
        c = count("bonus averages " + num(100 * m) + "%, bet follows the edge", "hilo", "index", kellyRamp(1, 2.1 - (m - 0.625) / 0.025 * 0.7), N);
        c.rules.setMeanBonus(m); s.go(c, m);
    }
}

// Watching several tables, betting at one at a time.
void tables(const Options& o) {
    Study s("tables", o);
    for (int k : {1, 2, 4, 8, 16}) {
        auto c = count(std::to_string(k) + " tables, up to 3 seats", "hilo", "index", kellyRamp(3), 30'000'000);
        c.tables = k; s.go(c, k);
    }
}

// Human counting errors.
void mistakes(const Options& o) {
    Study s("mistakes", o);
    const int64_t N = 30'000'000;
    auto c = count("exact count", "hilo", "index", kellyRamp(1), N);
    s.go(c);
    c = count("decks left rounded to a half", "hilo", "index", kellyRamp(1), N, [](auto& p) { p.deckRounding = 0.5; });
    c.play.deckRounding = 0.5; s.go(c);
    c = count("decks left rounded to a whole", "hilo", "index", kellyRamp(1), N, [](auto& p) { p.deckRounding = 1; });
    c.play.deckRounding = 1; s.go(c);
    for (double m : {0.01, 0.03, 0.10}) {
        c = count("misses " + num(100 * m, 0) + "% of the cards", "hilo", "index", kellyRamp(1), N);
        c.play.missRate = m; s.go(c, m);
    }
    s.go(count("basic strategy, no index plays", "hilo", "basic", kellyRamp(1), N));
}

// Long runs on fresh seeds for the ways of playing that looked best.
void confirm(const Options& o) {
    Study s("confirm", o);
    const int64_t N = 400'000'000;
    auto go = [&](RunConfig c, int tables = 1) { c.tables = tables; c.estimateEvery = 20; s.go(c, tables); };
    go(always("bet every round, basic strategy", N));
    go(count("hi-lo 3+, 1 seat, flat", "hilo", "index", {{3, 1, 1}}, N));
    go(count("hi-lo, 1 seat, bet follows the edge", "hilo", "index", kellyRamp(1), N));
    go(count("hi-lo, 3 seats, bet follows the edge", "hilo", "index", kellyRamp(3), N));
    go(count("hi-lo, 7 seats, bet follows the edge", "hilo", "index", kellyRamp(7), N));
    go(count("hi-lo, 8 tables, 3 seats, bet follows the edge", "hilo", "index", kellyRamp(3), N), 8);
}

struct Entry { const char* name; void (*f)(const Options&); };
constexpr Entry kStudies[] = {
    {"neighbours", neighbours}, {"triggers", triggers}, {"bycount", bycount}, {"systems", systems}, {"sizing", sizing},
    {"access", access}, {"environment", environment}, {"bonus", bonus}, {"tables", tables}, {"mistakes", mistakes}, {"confirm", confirm},
};
}  // namespace

std::vector<std::string> experimentNames() {
    std::vector<std::string> v; for (const auto& e : kStudies) v.push_back(e.name); return v;
}
int runExperiment(const std::string& n, const Options& o) {
    for (const auto& e : kStudies) if (n == e.name) { e.f(o); return 0; }
    throw std::invalid_argument("unknown study: " + n + " (try `bjsim list`)");
}

}  // namespace bj
