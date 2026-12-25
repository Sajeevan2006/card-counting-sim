# Classic Bet Stacker Blackjack: rules as simulated

**Setup.** 8 decks (416 cards), 7 seats. The shoe is reshuffled after the round in which about 50% of
it has been dealt. The cut card lands at 50% with a standard deviation of 2% of the shoe.

**Round.** Main bet and fee, betting closes, bonus drawn, cards dealt (player, dealer up, player,
dealer down), bonus added to matching bets, insurance and dealer check with an ace up, players act,
dealer acts, bets settle.

**Bet Stacker.** The fee is 10% of the main bet, every round, never returned. The bonus is one of 13
ranks (10, J, Q and K are different) with a value of 25%, 50%, 75% or 100% of the main bet, all
equally likely. Each of the player's first two cards that matches adds the bonus value to the bet.
The hand then plays out on the boosted bet.

**Player.** Hit or stand (a hard 17 or more cannot be hit). Double any first two cards for one card,
not after a split. Split two cards of equal value once; split aces get one card each; ace-ten after a
split is 21. No surrender. Doubles and splits match the boosted bet and pay no extra fee.

**Dealer.** Stands on all 17s. Checks for blackjack with an ace up but not with a ten up, so a
blackjack under a ten beats doubles and splits for the full amount.

**Payouts.** Win 1:1, blackjack 3:2, push returns the bet. Insurance costs half the original main bet
and pays 2:1.

**Playing several seats** is allowed, limited by the seats that are open. Each seat pays its own fee.
All seats share the round's bonus rank and value.
