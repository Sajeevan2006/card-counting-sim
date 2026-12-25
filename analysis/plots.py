"""Draws the charts in docs/FINDINGS.md from results/*.csv.

    uv run --with matplotlib analysis/plots.py
"""
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parent.parent
RES, OUT = ROOT / "results", ROOT / "docs" / "img"
OUT.mkdir(parents=True, exist_ok=True)
BLUE, ORANGE, INK, MUTED, GRID = "#257de0", "#f47230", "#191919", "#666666", "#e6e6e6"
plt.rcParams.update({
    "font.family": "DejaVu Sans", "font.size": 10, "text.color": INK, "axes.edgecolor": GRID,
    "axes.labelcolor": MUTED, "xtick.color": MUTED, "ytick.color": MUTED, "axes.spines.top": False,
    "axes.spines.right": False, "xtick.major.size": 0, "ytick.major.size": 0, "axes.axisbelow": True,
})


def rows(name):
    with open(RES / f"{name}.csv") as f:
        return list(csv.DictReader(f))


def title(ax, head, sub):
    ax.text(0, 1.13, head, transform=ax.transAxes, fontsize=13, fontweight="bold", va="bottom")
    ax.text(0, 1.04, sub, transform=ax.transAxes, fontsize=9.5, color=MUTED, va="bottom")


def save(fig, name):
    fig.savefig(OUT / name, dpi=180, bbox_inches="tight", facecolor="white", pad_inches=0.2)
    plt.close(fig)


def edge_by_count():
    b = [r for r in rows("bycount_bins") if r["play"] == "index" and -4 <= float(r["true_count"]) <= 6]
    x = [float(r["true_count"]) for r in b]
    edge = [100 * float(r["edge"]) for r in b]
    dealt = [100 * float(r["dealt_edge"]) for r in b]
    err = [196 * float(r["dealt_se"]) for r in b]
    share = [100 * float(r["share_of_rounds"]) for r in b]
    fig, (a, c) = plt.subplots(2, 1, figsize=(8, 6.4), sharex=True, height_ratios=[2.4, 1], gridspec_kw={"hspace": 0.28})
    a.grid(axis="y", color=GRID, lw=0.8)
    a.axhline(0, color=MUTED, lw=1.5, dashes=(4, 2.7), zorder=1)
    a.text(-4, 0.12, "Break-even, 0%", color=MUTED, fontsize=9, va="bottom")
    a.plot(x, edge, color=BLUE, lw=2, solid_capstyle="round", label="Expected (solver)", zorder=3)
    a.errorbar(x, dealt, yerr=err, fmt="o", ms=6, color=ORANGE, mec="white", mew=0.6, elinewidth=1.2,
               label="Dealt cards, 95% interval", zorder=2)
    a.set_ylabel("Edge, % of main bet")
    a.legend(frameon=False, loc="lower right", labelcolor=INK)
    title(a, "The edge turns positive a little above a true count of 2",
          "Hi-lo count, index play, one seat, Bet Stacker fee and bonus included")
    good = [xi > 2 for xi in x]
    c.bar(x, share, width=0.42, color=[BLUE if g else "#c9c9c9" for g in good])
    c.grid(axis="y", color=GRID, lw=0.8)
    c.set_ylabel("% of rounds")
    c.set_xlabel("Hi-lo true count before the bet")
    c.set_xticks(range(-4, 7), [f"{t:+d}" if t else "0" for t in range(-4, 7)])
    total = sum(s for s, g in zip(share, good) if g)
    c.text(6.4, max(share) * 0.5, f"Profitable: {total:.0f}% of rounds", fontsize=9.5, ha="right")
    save(fig, "edge_by_count.png")


def triggers():
    r = rows("triggers")
    count = next(q for q in rows("confirm") if q["label"].startswith("hi-lo 3+"))
    items = [(q["label"][0].upper() + q["label"][1:], q) for q in r] + [("Hi-lo true count of 3 or more", count)]
    items = items[::-1]
    fig, a = plt.subplots(figsize=(8, 5.6))
    a.grid(axis="x", color=GRID, lw=0.8)
    a.axvline(0, color=MUTED, lw=1.5, dashes=(4, 2.7))
    a.text(0.03, len(items) - 0.35, "Break-even, 0%", color=MUTED, fontsize=9)
    for i, (_, q) in enumerate(items):
        e, s = 100 * float(q["dealt_edge"]), 196 * float(q["dealt_se"])
        a.errorbar(e, i, xerr=s, fmt="o", ms=8, color=BLUE, mec="white", mew=1.5, elinewidth=1.6)
    a.set_yticks(range(len(items)), [l for l, _ in items], color=INK)
    a.set_ylim(-0.7, len(items) + 0.2)
    a.set_xlabel("Dealt result, % of main bet, with 95% interval")
    a.spines["left"].set_visible(False)
    a.text(-0.62, 1.10, "Picking rounds by streaks or timing does not help; counting does", transform=a.transAxes, fontsize=13, fontweight="bold")
    a.text(-0.62, 1.045, "Betting only when the condition on the left holds", transform=a.transAxes, fontsize=9.5, color=MUTED)
    save(fig, "triggers.png")


def income():
    conf = rows("confirm")
    r = [q for q in conf if float(q["kelly_per_hour_10k"]) > 0]
    r = r[::-1]
    fig, a = plt.subplots(figsize=(8, 2.9))
    v = [float(q["kelly_per_hour_10k"]) for q in r]
    a.barh(range(len(r)), v, height=0.5, color=BLUE)
    for i, x in enumerate(v):
        a.text(x + max(v) * 0.012, i, f"${x:.2f}", va="center", fontsize=10)
    a.set_yticks(range(len(r)), [q["label"][0].upper() + q["label"][1:] for q in r], color=INK)
    a.set_xticks([])
    a.spines["bottom"].set_visible(False)
    a.text(-0.72, 1.18, "The best plays earn very little for the risk", transform=a.transAxes, fontsize=13, fontweight="bold")
    a.text(-0.72, 1.06, "Expected dollars per hour on a $10,000 bankroll at the growth-optimal (full Kelly) bet size", transform=a.transAxes, fontsize=9.5, color=MUTED)
    save(fig, "income.png")


if __name__ == "__main__":
    edge_by_count()
    triggers()
    income()
    print("wrote", OUT)
