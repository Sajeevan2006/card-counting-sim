# How the other players are modelled

Run `./build/bjsim people --seats 6` to see the crowd next to the casino data (that study used
six-seat tables).

## How well they play

Each player picks an action with probability proportional to `exp((EV - inertia) / sloppiness)`.
Close decisions are often misplayed and expensive blunders are rare. Sloppiness varies between
players. "Inertia" makes hitting less attractive than standing, and doubling or splitting less
attractive than hitting. A further 2% never risk busting and 2% copy the dealer.

Two parameters were fitted to Carlin & Robinson (2009), who recorded 4,394 hands at Las Vegas tables:

| | Real tables | Simulated |
|---|---|---|
| Hands misplayed | 9.6% (423 of 4,394) | 9.5% |
| Errors that are too passive | about 80% | 80% |
| Win rate, hands played by the book (not fitted) | 48.1% | 49.1% |
| Win rate, misplayed hands (not fitted) | 36.6% (about ±5) | 31.0% |

Win rates leave out pushes. The last two rows were not used in the fit. Misplayed hands do
somewhat worse in the simulation than at the real tables, so the simulated errors may fall on
slightly worse hands than real ones do.

## How many there are

Players arrive at random at a rate that drifts between quiet, normal and busy spells, and are less
likely to sit down at a crowded table. They leave when their time is up, when they go broke, when
they reach a win goal, or sometimes at a shuffle. A few play two seats or miss a betting window.

| Players in the round | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Real tables (1,393 rounds, 6 seats) | 8% | ~24% | ~24% | ~24% | 16% | 4% |
| Simulated, 6 seats | 8.5% | 19% | 28% | 26% | 15% | 4% |

The paper gives exact counts for 1, 5 and 6 players and says only that 2, 3 and 4 were each "a little
more than 300" rounds.

The studies use 7 seats. The `quiet` and `busy` presets average 2.1 and 5.5 players; `typical`
averages 3.6.

## Speed

A round takes 20 seconds for betting and the bonus draw, plus 8.6 seconds for each spot and for the
dealer. The 8.6 fits the widely quoted table from Kilby's *Casino Operations Management* (209 rounds
an hour with one player, 52 with seven). I only found that table in secondary sources. Changing the
shoe takes 90 seconds.

## What is assumed rather than measured

- Session length: median 32 minutes, mean 46. One industry blog reports 40 minutes for blackjack, and
  Tangam Systems shows 80 minutes at a four-player table in a worked example.
- Buy-ins, win goals, skipped rounds, two-seat players, and how fast demand drifts.
- The 20-second betting window, the 90-second shoe change, and the 2% spread in where the cut card goes.

These affect rounds per hour and how often a seat is open. They do not affect the edge on a bet: see
the `neighbours` and `environment` studies in [FINDINGS.md](FINDINGS.md).

## Sources

- Carlin & Robinson, [Fear and loathing in Las Vegas: Evidence from blackjack tables](https://www.cambridge.org/core/product/A59038264979AC8C6A6B7D2436F958DA/core-reader), *Judgment and Decision Making*, 2009
- Tangam Systems, [4 steps to finding the optimal number of betting positions](https://tangamsystems.com/post/4-steps-to-finding-the-optimal-number-of-betting-positions-at-a-gaming-table)
- CDC Gaming, [Tangam study of 19 casinos](https://cdcgaming.com/table-game-hold-percentages-on-the-rise-tangam-study-shows/): rounds per hour can more than double going from six players to two or three
- Kilby's rounds-per-hour table, quoted by [Tunica Travel](https://tunicatravel.com/blog/maintaining-an-empty-high-limit-table-when-5-or-10-tables-are-overflowing)
- [Session lengths by game](https://blueprint.ng/?p=848284) (industry blog, original data not shown)
- [Bet Stacker Blackjack review](https://www.casinos.com/games/bet-stacker-blackjack), which confirms the 10% fee, the 25-100% bonus, 8 decks and 7 seats
