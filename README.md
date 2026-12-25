# card-counting-sim

Monte Carlo simulator for **Classic Bet Stacker Blackjack**: an 8-deck live table with a mandatory
10% fee and a random rank bonus ([rules](docs/RULES.md)). It models a full 7-seat table with
imperfect human players who come and go, and a hero who chooses when to bet, how much, and on how
many seats.

    make -j8                                  # needs g++ with C++20
    make -j2 test
    ./build/bjsim solve                       # exact house edge and basic strategy
    ./build/bjsim people                      # how the simulated crowd behaves
    ./build/bjsim run                         # bet every round with basic strategy
    ./build/bjsim run --enter 3 --play index  # bet only at a hi-lo true count of 3 or more
    ./build/bjsim help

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
| `src/experiments.*` | the studies |
| `tests/` | rule-sheet examples, solver checks, and Monte Carlo vs. exact solver |
