# card-counting-sim

Monte Carlo simulator for **Classic Bet Stacker Blackjack**: an 8-deck live table with a mandatory
10% fee and a random rank bonus ([rules](docs/RULES.md)). It models a full 7-seat table with
imperfect human players who come and go, and a hero who chooses when to bet, how much, and on how
many seats.

**Result:** betting every round loses about 1.2% of the main bet. Counting cards and betting only in
rich shoes has a real edge of about 1%, but in only 1 round in 20, worth roughly $1 an hour per table on
a $10,000 bankroll. Details and charts are in [docs/FINDINGS.md](docs/FINDINGS.md); how the other players
are modelled is in [docs/REALISM.md](docs/REALISM.md).

    make -j8                                  # needs g++ with C++20
    make -j3 test
    ./build/bjsim solve                       # exact house edge and basic strategy
    ./build/bjsim people                      # how the simulated crowd behaves
    ./build/bjsim run                         # bet every round with basic strategy
    ./build/bjsim run --enter 3 --play index  # bet only at a hi-lo true count of 3 or more
    ./build/bjsim help
    ./run_studies.sh                          # every study, about 10 minutes on 16 threads

## Layout

| Path | What it does |
|---|---|
| `src/core.hpp` | RNG, cards, rules, shoe |
| `src/solver.*` | exact and fast expected-value solvers; basic strategy comes from here |
| `src/humans.*` | how the other players play, arrive, and leave |
| `src/table.*` | deals and settles rounds, following the rule sheet |
| `src/counting.*` | counting systems and count-indexed strategies |
| `src/policy.hpp` | when to bet, how much, how many seats |
| `src/run.*` | multithreaded runner; results do not depend on the thread count |
| `src/experiments.*` | the studies; results land in `results/` |
| `analysis/plots.py` | charts |
| `tests/` | rule-sheet examples, solver checks, and Monte Carlo vs. exact solver |
