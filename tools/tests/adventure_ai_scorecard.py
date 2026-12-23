"""Score any seat of a headless game from the engine's own log lines.

Reads client logs written with debug logging and prints, per log, the state of
every player on a given day and what the turns cost. It uses only lines the
engine writes for every controller and for humans (`Standing`, turn hand-overs,
battle packs and the per-battle `side` lines), so two adventure controllers, or
a controller and a person, are scored the same way.

    adventure_ai_scorecard.py --day 41 path/to/VCMI_Client_log.txt [more logs]
    adventure_ai_scorecard.py --day 28 --seats path/to/VCMI_Client_log.txt

`--seats` prints one line per player instead of one per game.

Lost heroes are counted three ways: to neutral guards, in a fight the loser began
against another player, and as the defender in a fight another player began.

What those losses cost is printed by seat. "army lost" is the strength of the
armies beaten while defending or fleeing, and the casualties of the defences that
held. It is given as the heroes' losses over the heroes' armies on the given day, and
with the garrisons on both sides of the division, each over all seats together and for
the median seat still playing. The old figure, all losses over the heroes' armies
alone as a mean of seats, stands beside them to compare with earlier reports. "costly" counts the heroes lost or fled, for whatever cause, whose
army was at least a tenth of the seat's army on the evening before. The strength
of an army comes from HorizonsAI's own lines, everything else from the engine's.

For seats played by HorizonsAI it adds, from that controller's own lines: mines,
the share of the heroes' daily movement that was used,
idle hero-turns with their reason, days on which a seat moved nobody, gold left
at the end of a turn by week, and the projected against the actual loss of the
fights it chose. A hero-turn is idle when the hero ends the turn where it began
it with at least nine tenths of its movement.
"""
import argparse
import collections
import datetime
import re
import statistics

STANDING = re.compile(r"Standing day=(\d+) player=(\w+) status=(\d+) towns=(\d+) heroes=(\d+) army=(\d+) "
                      r"level=(\d+) experience=(\d+) income=(\d+) explored=(\d+)"
                      r"(?: mines=(\d+) gold=(\d+) moved=(\d+))?")
SIDE = re.compile(r"Battle (\d+) side (\d) owner (\w+) object kind (-?\d+) hero (-?\d+) result (\d+)")
WINNER = re.compile(r"Battle (\d+) at .*? ended with winner (\w+)")
KINGDOM = re.compile(r"HorizonsAI kingdom (start|end) player (\w+) day (\d+) .*?resources \[([^\]]*)\].*? mines (\d+)")
ROSTER = re.compile(r"HorizonsAI kingdom (start|end) hero (\d+) level \d+ at (\([^)]*\)) movement (\d+)/(\d+).*? garrisoned (\d)")
IDLE = re.compile(r"HorizonsAI idle player (\w+) day (\d+) hero \d+ power \d+ reason ([\w-]+)")
GARRISONS = re.compile(r"HorizonsAI kingdom end player (\w+) day (\d+) .*? garrisons (\d+)")
FIGHT = re.compile(r"HorizonsAI battle player (?P<seat>\w+) day (?P<day>\d+) hero (?P<hero>-?\d+) objective -?\d+ strength (?P<strength>\d+) "
                   r"projected loss (?P<projected>\w+) actual loss (?P<casualties>\d+) (?P<outcome>\w+) hero (?P<fate>\w+)")
HERO, TOWN = 34, 98
COSTLY_SHARE = 0.1
UNSPENT_LIMIT = 15000


def stamp(line):
    return datetime.datetime.strptime(line[1:24], "%Y-%m-%d %H:%M:%S.%f").timestamp()


def percentile(values, share):
    return sorted(values)[int(share * len(values))]


def score(path, day):
    today, reached = 1, 0
    players, turn, battle, in_battle = {}, None, None, 0.0
    adventure, whole, errors = [], [], 0
    winners, sides = {}, {}

    def close(now):
        """Ends the running turn. A log without trace lines shows only what follows it."""
        nonlocal turn
        if turn is not None and today <= day:
            whole.append(1000 * (now - turn))
            adventure.append(1000 * (now - turn - in_battle))
        turn = None

    with open(path, errors="replace") as log:
        for line in log:
            if " ERROR " in line:
                errors += 1
            if found := STANDING.search(line):
                close(stamp(line) if turn is not None else 0)
                ended = int(found.group(1))
                reached, today = max(reached, ended), ended + 1
                if ended == day:
                    players[found.group(2)] = [None if value is None else int(value) for value in found.groups()[2:]]
            elif found := WINNER.search(line):
                winners[int(found.group(1))] = (found.group(2), today)
                if battle is not None:
                    in_battle += stamp(line) - battle
                    battle = None
            elif found := SIDE.search(line):
                number, side, owner, kind, hero, result = found.groups()
                sides.setdefault(int(number), {})[int(side)] = (owner, int(kind), int(hero), int(result))
            elif "Server gives turn to" in line:
                close(stamp(line) if turn is not None else 0)
                turn, battle, in_battle = stamp(line), None, 0.0
            elif turn is not None and battle is None and ("Sending to all clients: 11BattleStart" in line or "Next round starts" in line):
                battle = stamp(line)
            elif "Sending to all clients: 14PlayerEndsTurn" in line:
                close(stamp(line) if turn is not None else 0)
    battles = {"neutral": 0, "hero": 0, "town": 0}
    lost, losses = [], {"neutral": 0, "chosen": 0, "defending": 0, "fled": 0}
    for number, (winner, fought) in winners.items():
        if fought > day or len(sides.get(number, {})) != 2:
            continue
        attacker, defender = sides[number][0], sides[number][1]
        battles["hero" if defender[1] == HERO else "town" if defender[1] == TOWN else "neutral"] += 1
        for owner, kind, hero, result in (attacker, defender):
            # Result 0 is a fight to the end: the loser's hero is gone. One that fled (1) lost its army.
            # Surrender keeps both.
            if hero >= 0 and owner != winner and result == 0:
                other = defender if (owner, kind, hero, result) == attacker else attacker
                cause = "neutral guard" if other[0] == "neutral" else f"{other[0]}'s {'town' if other[1] == TOWN else 'hero'}"
                losses["neutral" if other[0] == "neutral" else "chosen" if hero == attacker[2] else "defending"] += 1
                lost.append(f"{owner} hero {hero} day {fought} to {cause}")
            elif hero >= 0 and owner != winner and result == 1:
                losses["fled"] += 1
    return dict(reached=reached, players=players, adventure=adventure, whole=whole, errors=errors, battles=battles, lost=lost, losses=losses)


def controller(path, day):
    """What HorizonsAI's own lines say about its seats up to `day`."""
    mines, gold = {}, collections.defaultdict(list)
    available, used = collections.Counter(), collections.Counter()
    turns, idle = collections.Counter(), collections.Counter()
    moved, reasons, fights = collections.defaultdict(bool), collections.Counter(), []
    seat, today, dawn = None, 0, {}
    with open(path, errors="replace") as log:
        for line in log:
            if "HorizonsAI " not in line:
                continue
            if found := KINGDOM.search(line):
                moment, seat, today = found.group(1), found.group(2), int(found.group(3))
                if moment == "start":
                    dawn = {}
                elif today <= day:
                    gold[seat, (today - 1) // 7 + 1].append(int(found.group(4).split(",")[-1]))
                    mines[seat] = int(found.group(5))
                    moved[seat, today] |= False
            elif (found := ROSTER.search(line)) and seat and today <= day:
                moment, hero, place, movement, limit, garrisoned = found.groups()
                if moment == "start":
                    dawn[hero] = place, int(movement)
                elif garrisoned == "0" and hero in dawn:
                    turns[seat] += 1
                    available[seat] += dawn[hero][1]
                    used[seat] += max(0, dawn[hero][1] - int(movement))
                    if dawn[hero][0] == place and int(movement) >= 0.9 * int(limit):
                        idle[seat] += 1
            elif "HorizonsAI traversed player" in line and today <= day:
                moved[seat, today] = True
            elif (found := IDLE.search(line)) and int(found.group(2)) <= day:
                reasons[found.group(3)] += 1
            elif (found := FIGHT.search(line)) and int(found.group(2)) <= day:
                fights.append(found.groupdict())
    return dict(available=available, used=used, mines=mines, gold=gold, turns=turns, idle=idle, reasons=reasons, fights=fights,
                still=collections.Counter(who for (who, _), any_move in moved.items() if not any_move))


def losses_by_value(path, day):
    """Per HorizonsAI seat: army lost while defending or fleeing, its army on `day` and its costly hero losses."""
    armies, attackers, seats = collections.defaultdict(dict), {}, {}
    walls = {}
    battle, out = None, set()
    with open(path, errors="replace") as log:
        for line in log:
            if found := STANDING.search(line):
                ended, seat = int(found.group(1)), found.group(2)
                armies[seat][ended] = int(found.group(6))
                if ended == day and found.group(3) != "0":
                    out.add(seat)
            elif found := SIDE.search(line):
                battle = found.group(1)
                if found.group(2) == "0":
                    attackers[battle] = found.group(3)
            elif (found := GARRISONS.search(line)) and int(found.group(2)) == day:
                walls[found.group(1)] = int(found.group(3))
            elif (found := FIGHT.search(line)) and int(found.group(2)) <= day:
                seat, hero, outcome, fate = found["seat"], found["hero"], found["outcome"], found["fate"]
                entry = seats.setdefault(seat, dict(lost=0, fallen=0, costly=0))
                fought, strength = int(found["day"]), int(found["strength"])
                defending = attackers.get(battle) != seat
                cause = "fallen" if hero == "-1" else "lost"
                if fate == "escaped" or (defending and outcome != "won"):
                    entry[cause] += strength
                elif defending:
                    entry[cause] += int(found["casualties"])
                if fate in ("lost", "escaped") and strength >= COSTLY_SHARE * armies[seat].get(fought - 1, strength):
                    entry["costly"] += 1
    result = {}
    for seat, by_day in armies.items():
        entry = seats.get(seat, dict(lost=0, fallen=0, costly=0))
        result[seat] = dict(entry, army=by_day.get(day, 0), walls=walls.get(seat, 0), out=seat in out or day not in by_day)
    return result


def loss_shares(seats):
    """The three figures of the losses by value; `seats` are the rows of one or more games."""
    standing = [row for row in seats if not row["out"] and row["army"]]
    if not standing:
        return None
    logged = any(row["walls"] for row in seats)  # Older builds do not log the garrisons.
    figures = []
    for name, lost, held in (("heroes", ("lost",), ("army",)), ("with garrisons", ("lost", "fallen"), ("army", "walls"))):
        def share(rows):
            return 100 * sum(row[key] for row in rows for key in lost) / max(1, sum(row[key] for row in rows for key in held))
        if name == "heroes" or logged:
            figures.append(f"{name} {share(seats):.0f}% (median seat {statistics.median(share([row]) for row in standing):.0f}%)")
    old = statistics.mean(100 * (row["lost"] + row["fallen"]) / row["army"] for row in standing)
    return "; ".join(figures) + f"; old figure {old:.0f}%"


def value_rows(number, seats):
    shares = loss_shares(seats.values())
    if shares:
        yield (f"{number} | army lost defending or fleeing: {shares} | "
               f"costly heroes lost per seat: {sum(row['costly'] for row in seats.values()) / len(seats):.2f} | " + ", ".join(
                   f"{seat} {row['lost']}+{row['fallen']}/{'out' if row['out'] else str(row['army']) + '+' + str(row['walls'])} {row['costly']}" for seat, row in sorted(seats.items())))


def controller_rows(number, path, day):
    seats = controller(path, day)
    if seats["mines"] and not seats["turns"]:
        yield f"{number} | no line per hero: play the game with the `ai` logger at `trace` (the driver's --trace) for these rows"
    for seat in sorted(seats["turns"]):
        weeks = {week: statistics.mean(values) for (who, week), values in seats["gold"].items() if who == seat}
        high = [f"week {week}: {mean:.0f}" for week, mean in sorted(weeks.items()) if mean > UNSPENT_LIMIT]
        turns, idle = seats["turns"][seat], seats["idle"][seat]
        yield " | ".join(str(cell) for cell in (
            number, seat, seats["mines"].get(seat, 0), f"{idle}/{turns} ({100 * idle / turns:.0f}%)", seats["still"][seat],
            f"{100 * seats['used'][seat] / max(1, seats['available'][seat]):.0f}%",
            " ".join(f"{mean:.0f}" for _, mean in sorted(weeks.items())), "; ".join(high) or "none"))
    if seats["reasons"]:
        yield f"{number} | idle by reason | " + ", ".join(f"{name} {count}" for name, count in seats["reasons"].most_common())
    chosen = [fight for fight in seats["fights"] if fight['projected'] != "none"]
    if chosen:
        strength = max(1, sum(int(fight['strength']) for fight in chosen))
        projected, actual = sum(int(fight['projected']) for fight in chosen), sum(int(fight['casualties']) for fight in chosen)
        yield (f"{number} | chosen fights {len(chosen)} | projected loss {100 * projected / strength:.0f}% of strength | "
               f"actual {100 * actual / strength:.0f}% | beaten {sum(fight['outcome'] != 'won' for fight in chosen)} | "
               f"hero lost {sum(fight['fate'] == 'lost' for fight in chosen)}")


def print_seats(number, row):
    for player, values in row["players"].items():
        status, towns, heroes, army, level, experience, income, explored, *later = values
        # Logs of older builds have no mines, gold and movement.
        print(" | ".join(str(cell) for cell in (
            number, player, "out" if status else "playing", towns, heroes, level, experience, army, income, explored,
            *("-" if value is None else value for value in later), row["errors"])))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--day", type=int, default=41)
    parser.add_argument("--seats", action="store_true", help="one line per player")
    parser.add_argument("logs", nargs="+")
    args = parser.parse_args()
    if args.seats:
        print(f"log | player | status on day {args.day} | towns | heroes | hero level | experience | army | gold income | "
              "explored % | mines | gold | movement used so far | errors in the log")
        for number, path in enumerate(args.logs, 1):
            print_seats(number, score(path, args.day))
        for number, path in enumerate(args.logs, 1):
            print(f"{number} = {path}")
        return
    print(f"log | day reached | at day {args.day}: towns | heroes | hero level (mean of players) | experience | army | "
          "gold income | explored % (mean) | players out | adventure ms per turn mean / median / p95 / max | "
          "whole turn ms mean / p95 | battles neutral / hero / town | heroes lost to guards / in chosen fights / defending / fled without their army | errors")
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
            " / ".join(str(count) for count in row["losses"].values()) + (f" ({'; '.join(row['lost'])})" if row["lost"] else ""), row["errors"])))
    print("\nHorizonsAI seats: log | seat | mines | idle hero-turns | days nobody moved | movement used | gold left at turn end, mean by week | "
          f"weeks above {UNSPENT_LIMIT}")
    for number, path in enumerate(args.logs, 1):
        for line in controller_rows(number, path, args.day):
            print(line)
    print("\nlog | losses by value | by seat: heroes + garrisons lost / heroes + garrisons on the day, costly heroes")
    every = []
    for number, path in enumerate(args.logs, 1):
        seats = losses_by_value(path, args.day)
        every.extend(seats.values())
        for line in value_rows(number, seats):
            print(line)
    if shares := loss_shares(every):
        print(f"all {len(args.logs)} | army lost defending or fleeing: {shares}")
    for number, path in enumerate(args.logs, 1):
        print(f"{number} = {path}")


if __name__ == "__main__":
    main()
