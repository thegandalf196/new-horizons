"""Observations from confirmed hero movement and resolved headless battles."""

from collections import Counter, defaultdict
import re


TILE = r"\(-?\d+ -?\d+ -?\d+\)"


def movement_receipt(log):
    movement = re.compile(r"HorizonsAI traversed player (\w+) day (\d+) hero (\d+) from (" + TILE + ") to (" + TILE + ")")
    return summarize_edges(movement.findall(log))


def server_movement_receipt(trace):
    # A destination is a request. Its appearance as the next authoritative hero
    # anchor proves that the hero reached it. The final request may remain unobserved.
    request = re.compile(r"\[runServer\].*Player \d+ \((red|blue)\) wants to move hero (\d+) from (" +
                         TILE + ") to (" + TILE + ")")
    end_turn = re.compile(r"Server ends turn of (red|blue)")
    day = defaultdict(lambda: 1)
    previous = {}
    confirmed = []
    if trace.is_file():
        with trace.open(errors="replace") as stream:
            for line in stream:
                if "wants to move hero" in line and (match := request.search(line)):
                    player, hero, origin, dest = match.groups()
                    key = player, day[player], hero
                    if key in previous:
                        start, goal = previous[key]
                        if start != goal and goal == origin:
                            confirmed.append((*key, start, goal))
                    previous[key] = origin, dest
                elif "Server ends turn of" in line and (match := end_turn.search(line)):
                    day[match[1]] += 1
    return summarize_edges(confirmed)


def summarize_edges(records):
    counts = Counter()
    endings = defaultdict(list)
    seen = defaultdict(set)
    repeated, loops = [], []
    for player, day_text, hero_text, origin, dest in records:
        day, hero = int(day_text), int(hero_text)
        key = (player, day, hero)
        counts[key] += 1
        edge = (origin, dest)
        context = {"player": player, "day": day, "hero": hero}
        if edge in seen[key]:
            repeated.append(dict(context, tiles=list(edge)))
        seen[key].add(edge)
        previous = endings[key]
        if not previous or previous[-1] != origin:
            previous = [origin]
        previous = (previous + [dest])[-4:]
        endings[key] = previous
        if len(previous) == 4 and previous[:2] == previous[2:] and origin != dest:
            loops.append(dict(context, tiles=previous))
    return {"confirmed_edges": sum(counts.values()), "by_hero_day": [
        {"player": player, "day": day, "hero": hero, "edges": count}
        for (player, day, hero), count in sorted(counts.items())],
        "repeated_directed_edges": repeated, "same_day_abab": loops}


def battle_receipts(log):
    results = {}
    for bid, tile, winner in re.findall(r"Battle (\d+) at (" + TILE + r") ended with winner (\w+)", log):
        results[int(bid)] = {"tile": tile, "winner": winner, "casualties": []}
    for bid, side, creature, count in re.findall(r"Battle (\d+) player (\w+) casualties creature (\d+) count (\d+)", log):
        if int(bid) in results:
            results[int(bid)]["casualties"].append({"player": side, "creature": int(creature), "count": int(count)})
    return results


def accepted_actions(log):
    fields = re.findall(r"HorizonsBattleAI accepted (Order|spell|Gate) battle=(\d+) side=(\d+) "
                        r"(?:command|spell|creature)=([\w:.-]+)", log)
    return [{"kind": kind, "battle": int(bid), "side": int(side), "name": name, "count": count}
            for (kind, bid, side, name), count in sorted(Counter(fields).items())]
