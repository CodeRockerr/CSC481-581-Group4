#!/usr/bin/env python3
"""Code-reuse numbers for the Milestone 5 write-up (Sai Sumedh's games).

Counts source lines (.cpp/.h), skipping blank lines and comment-only lines, in:
  * each game's own code, and
  * the shared engine (Engine/), against a git baseline.

For each pair of games it runs a line diff (Python's difflib, whitespace-insensitive)
and reports lines unchanged / removed / added. "Percent unchanged" is
unchanged / lines-in-the-first-game, so it answers: how much of game A survives in game B?

Usage (repo root):
    python3 Tools/reuse_diff.py                  # engine baseline: commit before Milestone 5
    python3 Tools/reuse_diff.py --baseline <rev>
"""
import argparse
import difflib
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]

GAMES = {
    "Cave Ninja (game 1, platformer)": ["Games/skaveti/main.cpp", "Games/skaveti/CaveLevel.h", "Games/skaveti/server.cpp"],
    "Space Invaders (game 2)": ["Games/skaveti/SpaceInvaders/main.cpp", "Games/skaveti/SpaceInvaders/InvadersLevel.h",
                                "Games/skaveti/common/ArcadeKit.h", "Games/skaveti/common/ArcadeArt.h"],
    "Brick Breaker (game 3)": ["Games/skaveti/BrickBreaker/main.cpp", "Games/skaveti/BrickBreaker/BreakerLevel.h",
                               "Games/skaveti/common/ArcadeKit.h", "Games/skaveti/common/ArcadeArt.h"],
}


def code_lines(text):
    out, in_block = [], False
    for raw in text.splitlines():
        line = " ".join(raw.split())  # collapse whitespace
        if in_block:
            if "*/" in line:
                in_block = False
                line = line.split("*/", 1)[1].strip()
            else:
                continue
        if line.startswith("/*") and "*/" not in line:
            in_block = True
            continue
        if not line or line.startswith("//"):
            continue
        out.append(line)
    return out


def game_lines(files):
    lines = []
    for f in files:
        lines += code_lines((ROOT / f).read_text())
    return lines


def compare(a, b):
    matcher = difflib.SequenceMatcher(a=a, b=b, autojunk=False)
    same = sum(block.size for block in matcher.get_matching_blocks())
    return same, len(a) - same, len(b) - same


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout


def engine_files(rev=None):
    if rev:
        names = [n for n in git("ls-tree", "-r", "--name-only", rev, "Engine").split() if n.endswith((".cpp", ".h"))]
        return {n: code_lines(git("show", f"{rev}:{n}")) for n in names}
    return {str(p.relative_to(ROOT)): code_lines(p.read_text())
            for p in sorted((ROOT / "Engine").rglob("*")) if p.suffix in (".cpp", ".h")}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", default="e7133e4",
                        help="engine revision before this milestone's engine changes (default: allocator commit)")
    args = parser.parse_args()

    print("Lines = non-blank, non-comment source lines.\n")
    lines = {name: game_lines(files) for name, files in GAMES.items()}
    for name, l in lines.items():
        print(f"{name:34s} {len(l):5d} lines  ({', '.join(GAMES[name])})")

    print("\nGame A -> Game B          unchanged  removed  added   % of A unchanged")
    names = list(GAMES)
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            a, b = lines[names[i]], lines[names[j]]
            same, removed, added = compare(a, b)
            print(f"{names[i].split(' (')[0]:14s} -> {names[j].split(' (')[0]:15s} {same:6d} {removed:8d} {added:6d}"
                  f"   {100.0 * same / len(a):6.1f}%  (of B: {100.0 * same / len(b):.1f}%)")

    print("\nShared engine (Engine/)")
    try:
        before, after = engine_files(args.baseline), engine_files()
    except subprocess.CalledProcessError:
        print(f"  baseline {args.baseline!r} not found; skipping")
        return 0
    total_before = sum(len(v) for v in before.values())
    total_after = sum(len(v) for v in after.values())
    same_total = 0
    changed = []
    for name, now in after.items():
        old = before.get(name, [])
        same, removed, added = compare(old, now)
        same_total += same
        if removed or added:
            changed.append((name, removed, added))
    print(f"  baseline {args.baseline}: {total_before} lines; now: {total_after} lines")
    print(f"  unchanged: {same_total} ({100.0 * same_total / total_before:.1f}% of the baseline engine)")
    for name, removed, added in changed:
        print(f"    changed {name}: -{removed} +{added}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
