"""Score any seat of a headless game from the engine's own log lines.

Reads client logs written with debug logging and prints, per log, the state of
every player on a given day and what the turns cost. It uses only lines the
engine writes for every controller and for humans (`Standing`, turn hand-overs,
battle packs and the per-battle `side` lines), so two adventure controllers, or
a controller and a person, are scored the same way.

    adventure_ai_scorecard.py --day 41 path/to/VCMI_Client_log.txt [more logs]
"""
import argparse
import datetime
import re
import statistics

STANDING = re.compile(r"Standing day=(\d+) player=(\w+) status=(\d+) towns=(\d+) heroes=(\d+) army=(\d+) "
                      r"level=(\d+) experience=(\d+) income=(\d+) explored=(\d+)")
SIDE = re.compile(r"Battle (\d+) side (\d) owner (\w+) object kind (-?\d+) hero (-?\d+) result (\d+)")
WINNER = re.compile(r"Battle (\d+) at .*? ended with winner (\w+)")
HERO, TOWN = 34, 98


def stamp(line):
    return datetime.datetime.strptime(line[1:24], "%Y-%m-%d %H:%M:%S.%f").timestamp()


def percentile(values, share):
    return sorted(values)[int(share * len(values))]


def score(path, day):
    today, reached = 1, 0
    players, turn, battle, in_battle = {}, None, None, 0.0
    adventure, whole, errors = [], [], 0
    winners, sides = {}, {}
    with open(path, errors="replace") as log:
        for line in log:
            if " ERROR " in line:
                errors += 1
            if found := STANDING.search(line):
                ended = int(found.group(1))
                reached, today = max(reached, ended), ended + 1
                if ended == day:
                    players[found.group(2)] = [int(value) for value in found.groups()[2:]]
            elif found := WINNER.search(line):
                winners[int(found.group(1))] = (found.group(2), today)
            elif found := SIDE.search(line):
                number, side, owner, kind, hero, result = found.groups()
                sides.setdefault(int(number), {})[int(side)] = (owner, int(kind), int(hero), int(result))
            elif "Server gives turn to" in line:
                turn, battle, in_battle = stamp(line), None, 0.0
            elif "Sending to all clients: 11BattleStart" in line and turn is not None:
                battle = stamp(line)
            elif "Sending to all clients: 12BattleResult" in line and battle is not None:
                in_battle += stamp(line) - battle
                battle = None
            elif "Sending to all clients: 14PlayerEndsTurn" in line and turn is not None:
                if today <= day:
                    spent = stamp(line) - turn
                    whole.append(1000 * spent)
                    adventure.append(1000 * (spent - in_battle))
                turn = None
    battles = {"neutral": 0, "hero": 0, "town": 0}
    lost = []
    for number, (winner, fought) in winners.items():
        if fought > day or len(sides.get(number, {})) != 2:
            continue
        attacker, defender = sides[number][0], sides[number][1]
        battles["hero" if defender[1] == HERO else "town" if defender[1] == TOWN else "neutral"] += 1
        for owner, kind, hero, result in (attacker, defender):
            # Result 0 is a fight to the end: the loser's hero is gone. Fleeing and surrender keep the hero.
            if hero >= 0 and owner != winner and result == 0:
                other = defender if (owner, kind, hero, result) == attacker else attacker
                cause = "neutral guard" if other[0] == "neutral" else f"{other[0]}'s {'town' if other[1] == TOWN else 'hero'}"
                lost.append(f"{owner} hero {hero} day {fought} to {cause}")
    return dict(reached=reached, players=players, adventure=adventure, whole=whole, errors=errors, battles=battles, lost=lost)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--day", type=int, default=41)
    parser.add_argument("logs", nargs="+")
    args = parser.parse_args()
    print(f"log | day reached | at day {args.day}: towns | heroes | hero level (mean of players) | experience | army | "
          "gold income | explored % (mean) | players out | adventure ms per turn mean / median / p95 / max | "
          "whole turn ms mean / p95 | battles neutral / hero / town | heroes lost | errors")
    for number, path in enumerate(args.logs, 1):
        row = score(path, args.day)
        rows = list(row["players"].values())
        if not rows or not row["adventure"]:
            print(f"{number} | {row['reached']} | day {args.day} not reached")
            continue
        adventure, whole, battles = row["adventure"], row["whole"], row["battles"]
        print(" | ".join(str(cell) for cell in (
            number, row["reached"], sum(r[1] for r in rows), sum(r[2] for r in rows),
            f"{statistics.mean(r[4] for r in rows):.1f}", sum(r[5] for r in rows), sum(r[3] for r in rows),
            sum(r[6] for r in rows), f"{statistics.mean(r[7] for r in rows):.0f}", sum(1 for r in rows if r[0]),
            f"{statistics.mean(adventure):.0f} / {statistics.median(adventure):.0f} / "
            f"{percentile(adventure, 0.95):.0f} / {max(adventure):.0f}",
            f"{statistics.mean(whole):.0f} / {percentile(whole, 0.95):.0f}",
            f"{battles['neutral']} / {battles['hero']} / {battles['town']}",
            f"{len(row['lost'])}" + (f" ({'; '.join(row['lost'])})" if row["lost"] else ""), row["errors"])))
    for number, path in enumerate(args.logs, 1):
        print(f"{number} = {path}")


if __name__ == "__main__":
    main()
