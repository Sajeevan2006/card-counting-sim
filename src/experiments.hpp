#pragma once
#include "run.hpp"
#include <string>
#include <vector>

namespace bj {
struct Options { double scale = 1; uint64_t seed = 1; std::string outDir = "results"; };
int runExperiment(const std::string& name, const Options& o);
std::vector<std::string> experimentNames();
PlayConfig makePlay(const std::string& mode, const std::string& system);
std::string csvHeader();
std::string csvRow(const RunResult& r);
void printResult(const RunResult& r);
}  // namespace bj
