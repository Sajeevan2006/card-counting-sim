#include "humans.hpp"
#include <algorithm>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>

namespace bj {

PopulationParams PopulationParams::preset(const std::string& name) {
    PopulationParams p;
    if (name == "typical") return p;
    if (name == "quiet")  { p.arrivals = {0.03, 0.08, 0.18}; return p; }
    if (name == "busy")   { p.arrivals = {0.50, 1.00, 2.00}; return p; }
    if (name == "alone")  { p.fixedPlayers = 0; return p; }
    if (name.rfind("fixed", 0) == 0) { p.fixedPlayers = std::stoi(name.substr(5)); return p; }
    throw std::invalid_argument("unknown population preset: " + name);
}

SkillTable makeSkill(double tau, double inertia, Style style) {
    SkillTable s{};
    const PlayTable& basic = basicStrategy();
    UpSolution u;
    const double k = inertia * tau;
    for (int up = 0; up < 10; ++up) {
        Comp c = fullShoe(8);
        c[up] -= 1;
        FastSolver::solveUp(c, up, u);
        // ev = {stand, hit, double, split}; -9 = not available
        auto cell = [&](std::array<double, 4> ev, Act book) {
            std::array<double, 4> w{};
            if (tau <= 0) w[int(book)] = 1;
            else {
                const double pen[4] = {0, k, 2 * k, 2 * k};
                double m = -99;
                for (int a = 0; a < 4; ++a) if (ev[a] > -5) m = std::max(m, ev[a] - pen[a]);
                for (int a = 0; a < 4; ++a) if (ev[a] > -5) w[a] = std::exp((ev[a] - pen[a] - m) / tau);
            }
            const double z = w[0] + w[1] + w[2] + w[3];
            SkillTable::Cell r;
            r[0] = float(w[0] / z);
            r[1] = float((w[0] + w[1]) / z);
            r[2] = w[3] > 0 ? float((w[0] + w[1] + w[2]) / z) : 2.0f;
            if (w[3] <= 0 && w[2] <= 0) r[1] = 2.0f;
            if (w[3] <= 0 && w[2] <= 0 && w[1] <= 0) r[0] = 2.0f;
            return r;
        };
        auto pure = [&](Act a) { std::array<double, 4> e{-9, -9, -9, -9}; e[int(a)] = 0; return cell(e, a); };
        for (int t = 4; t <= 21; ++t) for (int soft = 0; soft < 2; ++soft) {
            if (soft && t < 12) continue;
            Hand h; h.n = 3; h.hard = soft ? t - 10 : t; h.aces = soft;
            const bool may = PlayTable::mayHit(h);
            // nobody stands on 11 or less, where hitting cannot bust
            const double st = !soft && t <= 11 ? -9 : u.stand[t];
            const double hi = may ? (soft ? u.hitSoft[t] : u.hitHard[t]) : -9;
            const double db = t <= 20 ? (soft ? u.dblSoft[t] : u.dblHard[t]) : -9;
            SkillTable::Cell two, more;
            if (style == Style::Quantal) {
                two = cell({st, hi, db, -9}, basic.decide(h, up, true, false));
                more = cell({st, hi, -9, -9}, basic.decide(h, up, false, false));
            } else if (style == Style::NeverBust) {   // stands on every hard 12+
                const bool hit = may && (soft ? t <= 17 : t <= 11);
                more = pure(hit ? Act::Hit : Act::Stand);
                two = !soft && (t == 10 || t == 11) && up >= 1 && up <= 8 ? pure(Act::Double) : more;
            } else {                                  // hits to 17 like the dealer, never doubles
                two = more = pure(may && t < 17 ? Act::Hit : Act::Stand);
            }
            (soft ? s.soft2 : s.hard2)[t][up] = two;
            (soft ? s.softN : s.hardN)[t][up] = more;
        }
        for (int r = 0; r < 10; ++r) {
            Hand h; h.add(r); h.add(r);
            const int t = h.total();
            if (style != Style::Quantal) {
                const bool split = style == Style::NeverBust && (r == 0 || r == 7);
                s.pair2[r][up] = split ? pure(Act::Split) : (h.soft() ? s.soft2 : s.hard2)[t][up];
                continue;
            }
            const double st = !h.soft() && t <= 11 ? -9 : u.stand[t];
            const double hi = PlayTable::mayHit(h) ? (h.soft() ? u.hitSoft[t] : u.hitHard[t]) : -9;
            const double db = h.soft() ? u.dblSoft[t] : u.dblHard[t];
            s.pair2[r][up] = cell({st, hi, db, u.split[r]}, basic.decide(h, up, true, true));
        }
    }
    return s;
}

// tiers 0..5: quantal tiers at fixed quantiles of the tau distribution; 6 never-bust;
// 7 mimic-dealer; 8 perfect. AllTerrible uses a dedicated table in slot 0.
const std::vector<SkillTable>& skillTables(const PopulationParams& p) {
    static std::mutex m;
    static std::map<std::array<double, 4>, std::vector<SkillTable>> cache;
    std::lock_guard<std::mutex> lock(m);
    const std::array<double, 4> key{p.tauMedian, p.tauSigma, p.inertia, double(p.mix == SkillMix::AllTerrible)};
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    std::vector<SkillTable> v;
    static const double z[6] = {-1.383, -0.674, -0.210, 0.210, 0.674, 1.383};   // mid-sextiles
    for (double q : z) v.push_back(makeSkill(p.tauMedian * std::exp(p.tauSigma * q), p.inertia, Style::Quantal));
    v.push_back(makeSkill(1, 0, Style::NeverBust));
    v.push_back(makeSkill(1, 0, Style::MimicDealer));
    v.push_back(makeSkill(0, 0, Style::Quantal));
    if (p.mix == SkillMix::AllTerrible) v[0] = makeSkill(0.60, 0, Style::Quantal);
    return cache.emplace(key, std::move(v)).first->second;
}

Population::Population(const PopulationParams& p, int maxHumans, Rng& g) : p_(p), tables_(&skillTables(p)) {
    h_.resize(size_t(p.fixedPlayers >= 0 ? p.fixedPlayers : maxHumans));
    if (p.fixedPlayers >= 0) for (auto& h : h_) { spawn(h, 0, g); h.seats = 1; }
    else regimeEnd_ = g.exponential(60.0 * p_.dwell[1]);
}

void Population::spawn(Human& h, double now, Rng& g) {
    h = Human{};
    h.active = true;
    h.seats = g.chance(p_.pTwoSpots) ? 2 : 1;
    h.leaveAt = now + 60.0 * g.lognormal(p_.sessionMedianMin, p_.sessionSigma);
    h.bankroll = std::max(3.0, g.lognormal(p_.buyInMedian, p_.buyInSigma));
    h.winGoal = g.chance(p_.pWinGoal) ? h.bankroll : 1e18;
    if (p_.mix == SkillMix::AllPerfect) h.skill = 8;
    else if (p_.mix == SkillMix::AllTerrible) h.skill = 0;
    else {
        const double u = g.uniform();
        h.skill = u < p_.pNeverBust ? 6 : u < p_.pNeverBust + p_.pMimicDealer ? 7 : int(g.below(6));
    }
}

}  // namespace bj
