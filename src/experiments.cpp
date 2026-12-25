#include "experiments.hpp"
#include <cstdio>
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
    std::printf("edge           %+.4f%% of the main bet (se %.4f%%)\n", 100 * r.edge(), 100 * r.edgeSe);
    std::printf("  plain hand   %+.4f%%   insurance %+.4f%%   fee %.3f%%   bonus %+.3f%%\n", 100 * r.base / r.wager, 100 * r.insNet / r.wager, -100 * r.fee / r.wager, 100 * r.boost / r.wager);
    std::printf("per hour       %+.4f units (se %.4f), sd %.2f units\n", r.evHour(), r.hourlySe, r.sdHour());
    if (r.evHour() > 0) std::printf("N0 %.0f hours, bankroll for 5%% risk of ruin %.0f units\n", r.n0Hours(), r.bankroll5());
}

std::string csvHeader() { return ""; }
std::string csvRow(const RunResult&) { return ""; }
int runExperiment(const std::string& n, const Options&) { throw std::invalid_argument("unknown study: " + n); }
std::vector<std::string> experimentNames() { return {}; }

}  // namespace bj
