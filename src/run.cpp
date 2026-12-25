#include "run.hpp"
#include <atomic>
#include <mutex>
#include <thread>

namespace bj {

namespace {
void addHumans(HumanStats& a, const HumanStats& b) {
    a.hands += b.hands; a.errHands += b.errHands; a.passive += b.passive; a.aggressive += b.aggressive;
    a.okWins += b.okWins; a.okLosses += b.okLosses; a.errWins += b.errWins; a.errLosses += b.errLosses; a.net += b.net;
    for (int i = 0; i < 9; ++i) { a.occupancy[i] += b.occupancy[i]; a.players[i] += b.players[i]; }
}

RunResult runBatch(const RunConfig& c, int64_t rounds, uint64_t batch) {
    RunResult o;
    std::vector<std::unique_ptr<HeroPolicy>> pol;
    std::vector<std::unique_ptr<Table>> tab;
    for (int t = 0; t < c.tables; ++t) {
        pol.push_back(c.policy());
        tab.push_back(std::make_unique<Table>(c.rules, c.people, c.play, c.seat, c.time, *pol.back(),
                                              c.seed, batch * 64 + uint64_t(t)));
    }
    for (auto& t : tab) {                              // let the crowd reach its steady state
        t->estimateEvery = 0;
        for (int i = 0; i < 400; ++i) t->step();
        t->humans = HumanStats{};
        t->estimateEvery = c.estimateEvery;
    }
    std::vector<double> start;
    for (auto& t : tab) start.push_back(t->now());
    double busyUntil = 0;
    auto clock = [&](size_t i) { return tab[i]->now() - start[i]; };
    while (o.rounds < rounds) {
        size_t k = 0;
        for (size_t i = 1; i < tab.size(); ++i) if (clock(i) < clock(k)) k = i;
        const RoundResult r = tab[k]->step(clock(k) >= busyUntil);
        o.shoes += r.shuffled;
        if (!r.dealt) continue;
        ++o.rounds;
        o.cards += r.cards;
        o.missed += r.missed;
        if (r.spots) {
            busyUntil = clock(k);
            ++o.played; o.forced += r.forced;
            o.spots += r.spots; o.wager += r.wager; o.fee += r.fee; o.boost += r.boost;
            o.insNet += r.insNet; o.base += r.base; o.net += r.net; o.net2 += r.net * r.net;
            Bin& b = o.hist[int(std::lround(r.metric * c.histScale))];
            ++b.n; b.wager += r.wager; b.net += r.net; b.net2 += r.net * r.net;
            if (r.estimated) { o.est += r.expected; o.estWager += r.wager; b.est += r.expected; b.estWager += r.wager; }
        } else {
            ++o.hist[int(std::lround(r.metric * c.histScale)) + 100000].n;   // sat out
        }
    }
    double s = 0;
    for (size_t i = 0; i < tab.size(); ++i) { s += clock(i); addHumans(o.humans, tab[i]->humans); }
    o.seconds = s / double(tab.size());
    return o;
}
}  // namespace

RunResult run(const RunConfig& c, int threads) {
    if (threads <= 0) threads = int(std::max(1u, std::thread::hardware_concurrency()));
    const int B = 256;
    std::vector<RunResult> part(B);
    std::atomic<int> next{0};
    std::vector<std::thread> th;
    for (int t = 0; t < threads; ++t) th.emplace_back([&] {
        for (int b; (b = next++) < B;) part[size_t(b)] = runBatch(c, std::max<int64_t>(1, c.rounds / B), uint64_t(b));
    });
    for (auto& t : th) t.join();

    RunResult o;
    o.label = c.label;
    for (const auto& p : part) {
        o.rounds += p.rounds; o.played += p.played; o.spots += p.spots; o.missed += p.missed;
        o.forced += p.forced; o.shoes += p.shoes; o.cards += p.cards;
        o.wager += p.wager; o.fee += p.fee; o.boost += p.boost; o.insNet += p.insNet;
        o.base += p.base; o.net += p.net; o.net2 += p.net2; o.seconds += p.seconds;
        o.est += p.est; o.estWager += p.estWager;
        for (const auto& [k, b] : p.hist) { Bin& x = o.hist[k]; x.n += b.n; x.wager += b.wager; x.net += b.net; x.net2 += b.net2; x.est += b.est; x.estWager += b.estWager; }
        addHumans(o.humans, p.humans);
    }
    // Ratio-estimator standard errors from the 256 independent batches.
    double se = 0, sh = 0;
    for (const auto& p : part) {
        const double d = p.net - o.dealtEdge() * p.wager, h = p.est - o.edge() * p.estWager;
        se += d * d; sh += h * h;
    }
    o.dealtSe = o.wager > 0 ? std::sqrt(se * B / (B - 1.0)) / o.wager : 0;
    o.edgeSe = o.estWager > 0 ? std::sqrt(sh * B / (B - 1.0)) / o.estWager : o.dealtSe;
    return o;
}

}  // namespace bj
