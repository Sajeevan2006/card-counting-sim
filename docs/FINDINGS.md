# Findings

**Bet every round and you lose about 1.2% of your main bet each time. Count cards and bet only in
rich shoes and you get a real edge of about 1%, but it comes up in only 1 round in 20. On a $10,000
bankroll that is worth roughly $1 an hour per table watched.**

All figures use the rules in [RULES.md](RULES.md) and the crowd in [REALISM.md](REALISM.md). "Edge" is
profit as a percentage of the main bet, with the fee and bonus included. "$/hour" is the expected
income on a $10,000 bankroll at the growth-optimal (full Kelly) bet size, so it compares ways of
playing at their own best stakes.

## The house edge

| | % of main bet |
|---|---|
| Blackjack hand by itself, basic strategy | -0.71 |
| Fee | -10.00 |
| Bonus | +9.55 |
| **Total, freshly shuffled shoe** | **-1.16** |
| **Total, betting every round** | **-1.18** |

The hand by itself returns 99.29%, the same figure
[published for this table](https://www.blackjackinfo.com/live-blackjack-game/evolution-gaming/classic-bet-stacker-blackjack/).
The published figure leaves out the fee and the bonus.

**The bonus cannot be counted.** Its rank is drawn evenly from 13, and every card has exactly one rank,
so a two-card hand matches 2/13 of the time on average whatever is left in the shoe. The Bet Stacker is
a flat tax: the hand itself must be worth +0.35% before you break even.

## Other players do not change your odds

| Table | Edge (solver) | Dealt result |
|---|---|---|
| Alone | -1.18% | -1.19% ± 0.02 |
| Realistic, changing crowd | -1.18% | -1.19% ± 0.03 |
| 6 perfect players, you act last | -1.18% | -1.16% ± 0.02 |
| 6 terrible players, you act last | -1.17% | -1.17% ± 0.03 |

A bad player at the last seat changes which card the dealer gets, but helps you as often as it hurts.
Other players matter in two practical ways: they slow the game, and they take seats.

## Choosing rounds without counting does not work

![Results when betting only on certain cues](img/triggers.png)

Streaks, "due" bonuses, hot tables and time in the shoe all stay near -1.2%. The one cue that moves the
result, small cards in the last round, is a crude card count, and it still loses.

## Counting works, barely

![Edge at each true count](img/edge_by_count.png)

| Way of playing, one table | Rounds played | Edge | $/hour |
|---|---|---|---|
| Hi-lo, flat bet at true count 3+ | 1.9% | +0.98% | 0.59 |
| Hi-lo, bet grows with the edge | 4.3% | +0.95% | 0.79 |
| Same, 3 seats | 3.6% | +0.94% | 1.02 |
| Same, all open seats (3.4 on average) | 3.3% | +0.93% | 0.93 |
| Computer-perfect knowledge of the shoe, 1 seat | 5.9% | +1.05% | 1.18 |

The hi-lo rows were rerun for 400 million rounds each on seeds no other study had used. Each dealt
result was more than 20 standard errors above zero.

### What helps

| Change | $/hour | Compared with |
|---|---|---|
| Watch 8 tables, bet at one at a time (3 seats) | 7.40 | 1.02 at one table |
| 60% of the shoe dealt | 1.79 | 0.78 at 50% |
| 75% of the shoe dealt | 5.44 | 0.78 at 50% |
| Same rules at a table without the Bet Stacker | 1.73 | 0.78 |
| Playing by count, not basic strategy | 0.78 | 0.42 |
| 3 seats | 1.02 | 0.79 with 1 seat |
| Wong Halves or Zen count (flat bets at the +3 entry point) | 0.67, 0.66 | 0.60 with hi-lo |

### What hurts

| Change | $/hour | Compared with |
|---|---|---|
| At most 5 skipped rounds in a row, then a bet of 1/20 unit | 0.47 | 0.78 |
| At most 1 skipped round in a row | 0.09 | 0.78 |
| No joining mid-shoe | 0.19 | 0.78 |
| Betting every round, 1/20 unit while waiting | loses | 0.78 |
| Standing behind a busy table, waiting for a seat | 0.49 | 0.78 |
| Missing 10% of the cards | 0.49 | 0.78 |

Rounding the decks left to the nearest half costs nothing.

## The most promising way to play

1. Keep a hi-lo count (2-6 are +1, 10-A are -1) and divide by the decks left to be seen.
2. Sit out until the result is above +2.
3. Bet 1 unit at +3, 2 at +4, 3 at +5.
4. Take two or three seats when they are open. Past three, the extra risk outweighs the extra edge.
5. Take insurance at +3. Stand on 16 v 10 at +1, 12 v 3 at +2, 12 v 2 at +4 and 15 v 10 at +5. Double
   9 v 2 at +1, 11 v A at +2, 10 v A at +4 and 11 v 10 at +4. `bjsim indices` prints the full list.
6. Watch as many tables as you can count, and prefer any that deal deeper than 50%.

![Expected income of the best ways to play](img/income.png)

**What that means in money.** With $10,000, full Kelly at 8 tables is about $21 a seat at +3. That
expects $7.40 an hour with swings of about $270 an hour, and it takes about 1,350 hours before the
expected profit is as large as one standard deviation of luck. At one table with one seat it takes about
12,700 hours. Full Kelly is also rougher than most people can stand; betting half as much halves the
income.

## Limits

- **The odds of the four bonus values are not published.** Equal odds, as on the rule sheet, average
  62.5%. If they average 65%, the bonus pays for the whole fee: betting every round costs 0.79% and one
  table is worth $1.76 an hour. If they average 60%, the figures are 1.56% and $0.35.
- **Eight tables is a stretch by hand.** It means tracking about 400 rounds an hour. Sites usually ban
  software help, and casinos can limit or refuse players they think are counting.
- Table limits, tips and the time to change tables are not included. Neither is Bet Behind, which real
  tables offer but the rule sheet does not mention.
- Rounds per hour rest partly on assumptions (see REALISM.md). They scale $/hour but not the edge.

## Reproducing this

`./run_studies.sh` takes about 10 minutes on 16 threads and writes `results/*.csv`. Then
`uv run --with matplotlib analysis/plots.py` redraws the charts.

The edges come from scoring each bet with the solver on the exact cards left, which removes most of the
luck. As a check, every run also records what the dealt cards paid. Across 144 runs and 7.8 billion
rounds, 7 dealt results were more than 2 standard errors from the solver, about what chance predicts.
