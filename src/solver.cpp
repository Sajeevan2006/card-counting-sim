#include "solver.hpp"
#include <algorithm>
#include <thread>
#include <vector>

namespace bj {

Act UpSolution::best(const Hand& h, bool canDouble, bool canSplit) const {
    const int t = h.total();
    const bool soft = h.soft();
    Act a = Act::Stand;
    double v = stand[t];
    if (PlayTable::mayHit(h)) {
        const double x = soft ? hitSoft[t] : hitHard[t];
        if (x > v) { v = x; a = Act::Hit; }
    }
    if (canDouble) {
        const double x = soft ? dblSoft[t] : dblHard[t];
        if (x > v) { v = x; a = Act::Double; }
    }
    if (canSplit && h.pair && split[h.first] > v) a = Act::Split;
    return a;
}

// ================================================================= FastSolver
namespace {
struct Out { double p[6]; };   // 17..21, bust

inline void axpy(Out& o, double w, const Out& x) { for (int i = 0; i < 6; ++i) o.p[i] += w * x.p[i]; }
inline Out leaf(int t) { Out o{}; o.p[t > 21 ? 5 : t - 17] = 1; return o; }
}  // namespace

void FastSolver::solveUp(const Comp& unseen, int up, UpSolution& out, const PlayTable* tbl) {
    const double N = total(unseen);
    double p[10];
    for (int v = 0; v < 10; ++v) p[v] = unseen[v] / N;

    // --- dealer: distribution from every (total, soft) state, S17
    Out hard[27], soft[22];
    for (int t = 17; t <= 26; ++t) hard[t] = leaf(t);
    for (int t = 17; t <= 21; ++t) soft[t] = leaf(t);
    auto hardState = [&](int t) {
        Out o{};
        for (int v = 1; v < 10; ++v) axpy(o, p[v], hard[t + v + 1]);
        axpy(o, p[0], t + 11 <= 21 ? soft[t + 11] : hard[t + 1]);
        return o;
    };
    for (int t = 16; t >= 11; --t) hard[t] = hardState(t);
    for (int t = 16; t >= 12; --t) {
        Out o{};
        for (int v = 0; v < 10; ++v) axpy(o, p[v], t + v + 1 <= 21 ? soft[t + v + 1] : hard[t + v - 9]);
        soft[t] = o;
    }
    for (int t = 10; t >= 2; --t) hard[t] = hardState(t);

    DealerDist d;
    Out o{};
    if (up == kAce) {                       // peeked: hole card is not a ten
        const double q = N - unseen[kTen];
        for (int v = 0; v < 9; ++v) axpy(o, q > 0 ? unseen[v] / q : 0.0, soft[12 + v]);
    } else if (up == kTen) {                // no peek: hole ace is a natural
        for (int v = 1; v < 10; ++v) axpy(o, p[v], hard[10 + v + 1]);
        d.bj = p[0];
    } else {
        o = hard[up + 1];
    }
    for (int i = 0; i < 5; ++i) d.p[i] = o.p[i];
    d.bust = o.p[5];
    out.d = d;

    // --- player
    double w[10];                           // draw probabilities given what the peek revealed
    if (up == kAce && N > 1 && N > unseen[kTen]) {
        const double nT = unseen[kTen];
        for (int v = 0; v < 9; ++v) w[v] = unseen[v] * (N - nT - 1) / ((N - nT) * (N - 1));
        w[kTen] = nT / (N - 1);
    } else {
        for (int v = 0; v < 10; ++v) w[v] = p[v];
    }
    double st[32];
    for (int t = 0; t < 32; ++t) st[t] = t < 17 ? d.bust - (1 - d.bust) : 0;
    for (int t = 17; t <= 21; ++t) st[t] = d.stand(t);
    for (int t = 22; t < 32; ++t) st[t] = -1;
    for (int t = 0; t <= 21; ++t) out.stand[t] = st[t];

    double vh[32], vs[22];                  // value of playing on (hit/stand) from each state
    for (int t = 17; t < 32; ++t) vh[t] = st[t];
    auto hitH = [&](int t) {
        double e = w[0] * (t + 11 <= 21 ? vs[t + 11] : vh[t + 1]);
        for (int v = 1; v < 10; ++v) e += w[v] * vh[t + v + 1];
        return e;
    };
    auto hitS = [&](int t) {
        double e = 0;
        for (int v = 0; v < 10; ++v) e += w[v] * (t + v + 1 <= 21 ? vs[t + v + 1] : vh[t + v - 9]);
        return e;
    };
    auto setH = [&](int t) {
        const double x = out.hitHard[t] = hitH(t);
        vh[t] = tbl && t >= 4 ? (tbl->hitHard[t][up] ? x : st[t]) : std::max(st[t], x);
    };
    for (int t = 16; t >= 11; --t) setH(t);
    vs[21] = st[21];
    for (int t = 20; t >= 12; --t) {
        const double x = out.hitSoft[t] = hitS(t);
        vs[t] = tbl ? (tbl->hitSoft[t][up] ? x : st[t]) : std::max(st[t], x);
    }
    for (int t = 10; t >= 2; --t) setH(t);

    for (int t = 4; t <= 20; ++t) {
        double e = w[0] * st[t + 11 <= 21 ? t + 11 : t + 1];
        for (int v = 1; v < 10; ++v) e += w[v] * st[t + v + 1];
        out.dblHard[t] = 2 * e;
    }
    for (int t = 12; t <= 20; ++t) {
        double e = 0;
        for (int v = 0; v < 10; ++v) e += w[v] * st[t + v + 1 <= 21 ? t + v + 1 : t + v - 9];
        out.dblSoft[t] = 2 * e;
    }
    out.dblHard[21] = out.dblSoft[21] = -2;
    // one split, no double afterwards; aces get one card each
    for (int r = 1; r < 10; ++r) out.split[r] = 2 * hitH(r + 1);
    double e = 0;
    for (int v = 0; v < 10; ++v) e += w[v] * st[12 + v];   // A+T = 21, not a natural
    out.split[0] = 2 * e;
}

double FastSolver::roundEv(const Comp& unseen, double* insEv, const PlayTable* tbl) {
    const double N0 = total(unseen);
    double ev = 0, ins = 0;
    UpSolution s;
    for (int up = 0; up < 10; ++up) {
        if (unseen[up] < 1) continue;
        const double pu = unseen[up] / N0;
        Comp c = unseen;
        c[up] -= 1;
        const double N = N0 - 1, pT = c[kTen] / N;
        solveUp(c, up, s, tbl);
        const double dbj = up == kAce ? pT : up == kTen ? c[0] / N : 0;
        double e = 0;
        for (int a = 0; a < 10; ++a) for (int b = a; b < 10; ++b) {
            const double q = (a == b ? c[a] * (c[a] - 1) : 2 * c[a] * c[b]) / (N * (N - 1));
            if (q <= 0) continue;
            if (a == kAce && b == kTen) { e += q * 1.5 * (1 - dbj); continue; }
            Hand h; h.add(a); h.add(b);
            const int t = h.total();
            const bool so = h.soft();
            double v;
            if (tbl) {
                const Act x = tbl->decide(h, up, true, true);
                v = x == Act::Split ? s.split[a] : x == Act::Double ? (so ? s.dblSoft[t] : s.dblHard[t])
                  : x == Act::Hit ? (so ? s.hitSoft[t] : s.hitHard[t]) : s.stand[t];
            } else {
                v = std::max(s.bestHS(h), so ? s.dblSoft[t] : s.dblHard[t]);
                if (a == b) v = std::max(v, s.split[a]);
            }
            e += q * (up == kAce ? -dbj + (1 - dbj) * v : v);
        }
        ev += pu * e;
        if (up == kAce) ins += pu * std::max(0.0, 0.5 * (3 * pT - 1));
    }
    if (insEv) *insEv = ins;
    return ev;
}

double FastSolver::bias(double cardsLeft) {
    static const double b = [] {
        const Comp c = fullShoe(8);
        return (ExactSolver(c).evaluate(basicStrategy()) - roundEv(c, nullptr, &basicStrategy())) * total(c);
    }();
    return b / cardsLeft;
}

PlayTable FastSolver::table(const Comp& unseen) {
    PlayTable t;
    UpSolution s;
    for (int up = 0; up < 10; ++up) {
        Comp c = unseen;
        if (c[up] >= 1) c[up] -= 1;
        solveUp(c, up, s);
        for (int h = 4; h <= 21; ++h) {
            const bool canHit = h < 17;
            t.hitHard[h][up] = canHit && s.hitHard[h] > s.stand[h];
            t.dblHard[h][up] = h <= 20 && s.dblHard[h] > std::max(s.stand[h], canHit ? s.hitHard[h] : -9);
        }
        for (int h = 12; h <= 20; ++h) {
            t.hitSoft[h][up] = s.hitSoft[h] > s.stand[h];
            t.dblSoft[h][up] = s.dblSoft[h] > std::max(s.stand[h], s.hitSoft[h]);
        }
        for (int r = 0; r < 10; ++r) {
            Hand h; h.add(r); h.add(r);
            t.split[r][up] = s.best(h, true, true) == Act::Split;
        }
    }
    return t;
}

// ================================================================= ExactSolver
namespace {
void dealerRec(Comp& c, double N, int hard, bool ace, double pr, DealerDist& d) {
    const int t = (ace && hard + 10 <= 21) ? hard + 10 : hard;
    if (t >= 17) { if (t > 21) d.bust += pr; else d.p[t - 17] += pr; return; }
    for (int v = 0; v < 10; ++v) {
        if (c[v] <= 0) continue;
        const double q = c[v] / N;
        c[v] -= 1;
        dealerRec(c, N - 1, hard + v + 1, ace || v == 0, pr * q, d);
        c[v] += 1;
    }
}
}  // namespace

DealerDist exactDealer(const Comp& unseen, int up, bool holeNotTen) {
    DealerDist d;
    Comp c = unseen;
    const double N = total(c), M = holeNotTen ? N - c[kTen] : N;
    for (int v = 0; v < 10; ++v) {
        if (c[v] <= 0 || (holeNotTen && v == kTen)) continue;
        const double q = c[v] / M;
        if ((up == kAce && v == kTen) || (up == kTen && v == kAce)) { d.bj += q; continue; }
        c[v] -= 1;
        dealerRec(c, N - 1, up + v + 2, up == kAce || v == kAce, q, d);
        c[v] += 1;
    }
    return d;
}

struct ExactSolver::Up {
    int up;
    Comp c0;       // unseen after the upcard, including the hole card
    double N0;
    bool peek;
    std::unordered_map<uint64_t, DealerDist> dist;   // keyed by the player cards removed
    std::unordered_map<uint64_t, double> memo;
    const PlayTable* tbl = nullptr;                  // null = optimal composition-dependent play

    static uint64_t bit(int v) { return 1ULL << (5 * v); }

    const DealerDist& dealer(uint64_t key, const Comp& c) {
        auto it = dist.find(key);
        if (it != dist.end()) return it->second;
        return dist.emplace(key, exactDealer(c, up, peek)).first->second;
    }
    double draw(const Comp& c, double N, int v) const {
        if (!peek) return c[v] / N;
        const double nT = c[kTen];
        return v == kTen ? nT / (N - 1) : c[v] * (N - nT - 1) / ((N - nT) * (N - 1));
    }
    // Value of playing on with hit/stand only.
    double play(Comp& c, double N, uint64_t key, const Hand& h, uint64_t tag) {
        if (h.bust()) return -1;
        const uint64_t mk = key | tag;
        auto it = memo.find(mk);
        if (it != memo.end()) return it->second;
        const bool may = PlayTable::mayHit(h);
        double v;
        if (tbl) v = tbl->decide(h, up, false, false) == Act::Hit ? hit(c, N, key, h, tag)
                                                                  : dealer(key, c).stand(h.total());
        else {
            v = dealer(key, c).stand(h.total());
            if (may) v = std::max(v, hit(c, N, key, h, tag));
        }
        memo[mk] = v;
        return v;
    }
    double hit(Comp& c, double N, uint64_t key, const Hand& h, uint64_t tag) {
        double e = 0;
        for (int v = 0; v < 10; ++v) {
            if (c[v] <= 0) continue;
            const double q = draw(c, N, v);
            Hand g = h; g.add(v);
            c[v] -= 1;
            e += q * play(c, N - 1, key + bit(v), g, tag);
            c[v] += 1;
        }
        return e;
    }
    double oneCard(Comp& c, double N, uint64_t key, const Hand& h) {
        double e = 0;
        for (int v = 0; v < 10; ++v) {
            if (c[v] <= 0) continue;
            const double q = draw(c, N, v);
            Hand g = h; g.add(v);
            c[v] -= 1;
            e += q * (g.bust() ? -1.0 : dealer(key + bit(v), c).stand(g.total()));
            c[v] += 1;
        }
        return e;
    }
    // Both split hands have the same expectation, so the pair is worth twice one of them with
    // both pair cards removed.
    double splitEv(Comp& c, double N, uint64_t key, int r) {
        Hand h; h.add(r);
        return 2 * (r == kAce ? oneCard(c, N, key, h) : hit(c, N, key, h, uint64_t(r + 1) << 52));
    }
    double startHand(Comp& c, double N, uint64_t key, const Hand& h) {
        if (tbl) {
            switch (tbl->decide(h, up, true, true)) {
                case Act::Split:  return splitEv(c, N, key, h.first);
                case Act::Double: return 2 * oneCard(c, N, key, h);
                default:          return play(c, N, key, h, 0);
            }
        }
        double v = std::max(play(c, N, key, h, 0), 2 * oneCard(c, N, key, h));
        if (h.pair) v = std::max(v, splitEv(c, N, key, h.first));
        return v;
    }
    double value(const PlayTable* t) {
        tbl = t;
        memo.clear();
        Comp c = c0;
        double ev = 0;
        for (int a = 0; a < 10; ++a) for (int b = a; b < 10; ++b) {
            const double q = (a == b ? c0[a] * (c0[a] - 1) : 2 * c0[a] * c0[b]) / (N0 * (N0 - 1));
            if (q <= 0) continue;
            c[a] -= 1; c[b] -= 1;
            const double N = N0 - 2;
            const double dbj = up == kAce ? c[kTen] / N : up == kTen ? c[kAce] / N : 0;
            Hand h; h.add(a); h.add(b);
            double v;
            if (h.natural()) v = 1.5 * (1 - dbj);
            else {
                v = startHand(c, N, bit(a) + bit(b), h);
                if (peek) v = -dbj + (1 - dbj) * v;
            }
            ev += q * v;
            c[a] += 1; c[b] += 1;
        }
        return ev;
    }
};

ExactSolver::ExactSolver(const Comp& shoe) : shoe_(shoe) {
    for (int u = 0; u < 10; ++u) {
        ups_[u] = std::make_unique<Up>();
        ups_[u]->up = u;
        ups_[u]->c0 = shoe;
        ups_[u]->c0[u] -= 1;
        ups_[u]->N0 = total(shoe) - 1;
        ups_[u]->peek = u == kAce;
    }
}
ExactSolver::~ExactSolver() = default;


double ExactSolver::evaluate(const PlayTable& t) {
    double part[10];
    std::vector<std::thread> th;
    for (int u = 0; u < 10; ++u) th.emplace_back([&, u] { part[u] = ups_[u]->value(&t); });
    for (auto& x : th) x.join();
    double ev = 0;
    for (int u = 0; u < 10; ++u) ev += shoe_[u] / total(shoe_) * part[u];
    return ev;
}

double ExactSolver::optimal() {
    double part[10];
    std::vector<std::thread> th;
    for (int u = 0; u < 10; ++u) th.emplace_back([&, u] { part[u] = ups_[u]->value(nullptr); });
    for (auto& x : th) x.join();
    double ev = 0;
    for (int u = 0; u < 10; ++u) ev += shoe_[u] / total(shoe_) * part[u];
    return ev;
}

PlayTable ExactSolver::optimizeTable(PlayTable t) {
    // Upcards are independent columns, so each is optimised on its own thread.
    std::vector<PlayTable> col(10, t);
    std::vector<std::thread> th;
    for (int u = 0; u < 10; ++u) th.emplace_back([&, u] {
        PlayTable& x = col[u];
        double best = ups_[u]->value(&x);
        auto flip = [&](bool& cell) {
            cell = !cell;
            const double v = ups_[u]->value(&x);
            if (v > best + 1e-12) { best = v; return true; }
            cell = !cell;
            return false;
        };
        for (bool again = true; again;) {
            again = false;
            for (int h = 4; h <= 16; ++h) again |= flip(x.hitHard[h][u]);
            for (int h = 12; h <= 20; ++h) again |= flip(x.hitSoft[h][u]);
            for (int h = 4; h <= 20; ++h) again |= flip(x.dblHard[h][u]);
            for (int h = 12; h <= 20; ++h) again |= flip(x.dblSoft[h][u]);
            for (int r = 0; r < 10; ++r) again |= flip(x.split[r][u]);
        }
    });
    for (auto& x : th) x.join();
    for (int u = 0; u < 10; ++u) {
        for (int h = 0; h < 22; ++h) {
            t.hitHard[h][u] = col[u].hitHard[h][u]; t.hitSoft[h][u] = col[u].hitSoft[h][u];
            t.dblHard[h][u] = col[u].dblHard[h][u]; t.dblSoft[h][u] = col[u].dblSoft[h][u];
        }
        for (int r = 0; r < 10; ++r) t.split[r][u] = col[u].split[r][u];
    }
    return t;
}

}  // namespace bj
