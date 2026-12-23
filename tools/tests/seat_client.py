"""Play one seat of a headless game from a shell, one command at a time.

    seat_client.py SEAT status              the world as this seat sees it, and what is to be decided
    seat_client.py SEAT do COMMAND k=v ...  act; prints the result, what changed and what happened
    seat_client.py SEAT ask QUESTION k=v ...look something up; costs nothing
    seat_client.py SEAT answer CHOICE       reply to the open question
    seat_client.py SEAT raw JSON            send one request exactly as written
    seat_client.py SEAT help                all commands and questions with their fields, and the rules

SEAT is the seat folder that seat_bridge.py printed. Values: numbers, x,y,z for a
position, true/false, or JSON ('orders=[{"creature":"pikeman","count":5}]').
Objects, heroes and towns are named by the numbers `status` shows.
Add --json before SEAT for the reply as JSON.
"""
import argparse
import json
import os
from pathlib import Path
import re
import socket
import sys

COMMANDS = """\
move hero= to=x,y,z | object= [fight=true] [careful=true]
    Walks the shortest path as far as today's movement allows. Attacks only with fight=true.
    Stops when a rival comes into sight; with careful=true also when anything new does.
build town= building=
recruit from= creature= [count=] [to=] [row=]     from: town or dwelling; to: army that takes the troops
upgrade army= slot= [creature=]
hire town= hero=                                  names: ask town
dismiss_hero hero=
trade sell= buy= units= [market=]                 rates: ask market
army_move from= to= [keep_slot=]                  as many troops as fit; from/to: hero or town
army_split from= slot= to_slot= count= [to=]
army_merge from= slot= to_slot= [to=]
army_swap from= slot= to_slot= [to=]
army_dismiss army= slot=
garrison_swap town=                               visiting hero <-> garrison
artifact_move from= slot= [to=] [to_slot=]
artifact_buy hero= artifact=
cast hero= spell= [to=x,y,z]
dig hero=
build_boat shipyard=
caravan_recruit to= orders=[...]                  from dwellings outside towns; orders: {"from":...,"row":...,"creature":...,"count":...}
caravan_send from= to= orders=[...]               orders: {"slot":...,"count":...}
caravan_redirect caravan= to=
steward town= [hero=]                             no hero: dismiss the steward
project town= project= [target=] [spell=] [tiles=[[x,y,z]]] [focus=]   offers: ask town
research town= spell= [accept=false]
nexus_mode town= mode=rainbow|air|water|fire|earth
muster hero= at= creature=
end_turn
"""
QUESTIONS = """\
paths hero= [max_days=2]              what the hero can reach, nearest first
path hero= to=x,y,z | object=         the way there, day by day
frontier hero= [max_days=3] [limit=]  places from which most hidden land comes into sight
town town=                            buildings, stock, heroes for hire, guild, projects, caravans
market [market=]                      exchange rates
object object= [hero=]                what the map popup says
forecast hero= object=                army values, low/middle/high for shown count bands; no battle is simulated
creature creature=                    base statistics
hero hero=                            specialty, luck, morale, perks, adventure spells, possible upgrades
army_fit from= to=                    how many troops of each stack the other army takes
terrain from=x,y,z [width=] [height=] the map as text
"""
RULES = """\
- One building per town and day. New creatures arrive on the first day of a week.
- `leadership_mode`: hard = a hero's stack holds at most the number after the slash; soft = more
  is allowed but fights at lower efficiency; no = no limit. OVER LIMIT stacks are kept but take
  in no more troops.
- `days_march`: troops that already marched today limit how far the hero who receives them can go.
- `caravans`: garrison troops can be sent between own towns, and recruits from own dwellings
  outside towns to a town; they travel by themselves.
- `town_development`: a hero may be steward of a town, and towns can run projects.
- Orders and everything else in a battle belong to the battle controller; you choose only
  whether to fight.
- A hidden object is refused exactly like one that does not exist.
"""


class Problem(Exception):
    pass


def call(seat, request):
    """One request to the runner; returns its one-line answer."""
    stream = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        # A socket address holds about 107 characters, so go through the folder.
        folder = os.open(seat, os.O_PATH | os.O_DIRECTORY)
        try:
            stream.connect(f"/proc/self/fd/{folder}/red.sock")
        finally:
            os.close(folder)
        stream.sendall(json.dumps(request).encode() + b"\n")
        data = bytearray()
        while not data.endswith(b"\n"):
            chunk = stream.recv(1 << 20)
            if not chunk:
                raise Problem("the game ended before it answered")
            data += chunk
    except (FileNotFoundError, ConnectionError) as error:
        raise Problem("no game is running for this seat") from error
    finally:
        stream.close()
    return json.loads(data)


def value_of(text):
    if re.fullmatch(r"-?\d+", text):
        return int(text)
    if re.fullmatch(r"\d+,\d+,\d+", text):
        return [int(part) for part in text.split(",")]
    if text in ("true", "false"):
        return text == "true"
    if text[:1] in "[{":
        try:
            return json.loads(text)
        except ValueError as error:
            raise Problem(f"not valid JSON: {text}") from error
    return text


def fields_of(words):
    fields = {}
    for word in words:
        name, equals, text = word.partition("=")
        if not equals:
            raise Problem(f"write fields as name=value, not {word!r}")
        fields[name] = value_of(text)
    return fields


# ---- Text ------------------------------------------------------------------------------------

def short(value):
    """Compact text for any value: k=v pairs, lists in brackets."""
    if isinstance(value, dict):
        return " ".join(f"{name}={short(entry)}" if not isinstance(entry, dict) else f"{name}({short(entry)})"
                        for name, entry in value.items())
    if isinstance(value, list):
        if len(value) == 3 and all(isinstance(entry, int) and entry < 256 for entry in value):
            return ",".join(map(str, value))
        return "[" + "; ".join(short(entry) for entry in value) + "]"
    if isinstance(value, bool):
        return "yes" if value else "no"
    return "gone" if value is None else str(value)


def army(stacks):
    if not stacks:
        return "none"
    parts = []
    for stack in stacks:
        amount = stack.get("count", stack.get("band", "?"))
        slot = f"{stack['slot']}:" if "slot" in stack else ""
        room = f"/{stack['max']}" if "max" in stack else ""
        if "full_efficiency_up_to" in stack:
            room = f" ({stack['efficiency_percent']}% of full, up to {stack['full_efficiency_up_to']})"
        parts.append(f"{slot}{amount}{room} {stack['creature']}" + (" OVER LIMIT" if stack.get("over_limit") else ""))
    return ", ".join(parts)


def cost(resources):
    return " ".join(f"{amount} {name}" for name, amount in resources.items() if amount) or "nothing"


def stock_text(rows):
    return "; ".join(f"row {row['row']}: {row['count']} {'/'.join(row['creatures'])} ({cost(row['cost'])} each)"
                     for row in rows if row["count"]) or "empty"


def status_text(hello, world):
    player = world["player"]
    lines = [f"Day {player['day']} (week {player['week']}, day {player['day_of_week']}), seat {hello['seat']}, "
             f"explored {player['explored_percent']}%",
             f"Resources: {cost(player['resources'])}",
             f"Daily income: {cost(player['income'])}",
             f"Match: {short(hello['options'])}"]
    if player.get("caravans"):
        lines += ["Caravans:"] + [f"  {number} {short(row)}" for number, row in player["caravans"].items()]
    lines.append("Heroes:")
    for number, hero in world.get("heroes", {}).items():
        extra = [name for name in ("garrisoned", "in_boat") if hero.get(name)]
        extra += [f"{name} {hero[name]}" for name in ("town", "steward_of") if name in hero]
        lines += [f"  {number} {hero['name']} ({hero['class']}, level {hero['level']}) at {short(hero['pos'])}, "
                  f"movement {hero['move']}/{hero['move_max']}, mana {hero['mana']}/{hero['mana_max']}"
                  + (f" [{', '.join(extra)}]" if extra else ""),
                  f"     army {hero['army_value']}: {army(hero['army'])}",
                  f"     primary {'/'.join(map(str, hero['primary']))}, leadership {hero['leadership']}, "
                  f"skills {short(hero['skills']) or 'none'}, perks {', '.join(hero['perks']) or 'none'}"]
        if hero["spells"] or hero["worn"] or hero["backpack"]:
            lines.append(f"     spells {', '.join(hero['spells']) or 'none'}; worn {short(hero['worn']) or 'nothing'}; "
                         f"backpack {', '.join(hero['backpack']) or 'empty'}")
    lines.append("Towns:")
    for number, town in world.get("towns", {}).items():
        people = [f"{name.replace('_', ' ')} {town[name]}" for name in ("visitor", "garrison_hero", "steward") if name in town]
        lines += [f"  {number} {town['name']} ({town['faction']}) at {short(town['pos'])}, hall {town['hall']}, fort {town['fort']}, "
                  f"income {cost(town['income'])}" + (f", {', '.join(people)}" if people else ""),
                  f"     garrison: {army(town['garrison'])}",
                  f"     for hire: {stock_text(town['stock'])}"]
        if town["built_today"]:
            lines.append("     built today already")
        else:
            offers = [f"{name} ({cost({k: v for k, v in offer.items() if k != 'lacking'})}{', cannot afford' if offer.get('lacking') else ''})"
                      for name, offer in town["buildable"].items()]
            lines.append(f"     can build: {', '.join(offers) or 'nothing'}")
        if "project" in town:
            lines.append(f"     project: {short(town['project'])}")
    rivals = world.get("enemies", {})
    lines.append("Rivals seen:" if rivals else "Rivals seen: none")
    for number, rival in rivals.items():
        old = f", last seen day {rival['seen_day']}" if "seen_day" in rival else ""
        gone = ", no longer there" if rival.get("gone_from_there") else ""
        lines.append(f"  {number} {rival['owner']} {rival['kind']} {rival.get('name', '')} at {short(rival['pos'])}{old}{gone}: "
                     f"{army(rival.get('army'))}")
    objects = world.get("objects", {})
    lines.append(f"Objects known ({len(objects)}):")
    groups = {}
    for number, thing in objects.items():
        details = []
        for name, value in thing.items():
            if name in ("type", "name", "pos"):
                continue
            details.append(stock_text(value) if name == "stock" else name if value is True else f"{name.replace('_', ' ')} {short(value)}")
        groups.setdefault(thing["name"], []).append(f"{number}@{short(thing['pos'])}" + (f" ({', '.join(details)})" if details else ""))
    for name in sorted(groups):
        lines.append(f"  {name}: {' | '.join(groups[name])}")
    return lines


def changes(patch, trail=""):
    """The merge patch as one line per changed thing."""
    for name, value in patch.items():
        path = f"{trail}{name}"
        if value is None:
            yield f"{path} gone"
        elif isinstance(value, dict) and trail.count(" ") < 1:
            yield from changes(value, path + " ")
        else:
            yield f"{path} {army(value) if name in ('army', 'garrison') else short(value)}"


def decision_text(reply):
    if "over" in reply:
        return [f"GAME OVER: {short(reply['over'])}"]
    decision = reply.get("decision")
    if not decision:
        return []
    if decision["kind"] == "turn":
        return [f"Day {decision['day']}: your turn."]
    question = decision["question"]
    lines = [f"QUESTION {question['query']} ({question['kind']}), default {question['default']}:"]
    for name, value in question.items():
        if name in ("query", "kind", "default"):
            continue
        if isinstance(value, list) and value and isinstance(value[0], dict) and "slot" not in value[0]:
            lines += [f"  {name}:"] + [f"    {short(row)}" for row in value]
        else:
            lines.append(f"  {name}: {army(value) if name.endswith('army') else short(value)}")
    return lines + ["Reply with: answer CHOICE"]


def reply_text(reply, whole=False):
    lines = []
    if "problem" in reply:
        lines.append(f"PROBLEM: {reply['problem']}")
    if result := reply.get("result"):
        if result["type"] == "answer" and result["ok"]:
            return answer_text(result["answer"])
        if result["ok"]:
            lines.append("OK " + short(result.get("done", "")))
        else:
            lines.append(f"REFUSED ({result['stage']}): {result['reason']}")
            lines += [f"  server: {words}" for words in result.get("server_says", [])]
    if whole:
        lines += status_text(reply["hello"], reply["world"])
    if reply["events"]:
        lines += ["Events:"] + [f"  {entry['event']}: {short({k: v for k, v in entry.items() if k != 'event'})}" for entry in reply["events"]]
    used = reply.get("result", {}).get("next") == "new_decision"
    if used and (patch := reply.get("decision", {}).get("delta")):
        lines += ["Changed:"] + [f"  {line}" for line in changes(patch)]
    return lines + decision_text(reply)


def answer_text(answer):
    lines = []
    for name, value in answer.items():
        if name == "rows" and value and isinstance(value[0], str):
            lines += value
        elif isinstance(value, list) and value and isinstance(value[0], dict):
            lines += [f"{name}:"] + [f"  {short(row)}" for row in value]
        elif isinstance(value, dict) and value and isinstance(next(iter(value.values())), dict):
            lines += [f"{name}:"] + [f"  {key}: {short(row)}" for key, row in value.items()]
        else:
            lines.append(f"{name}: {short(value)}")
    return lines or ["nothing"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--json", action="store_true", help="print the reply as JSON")
    parser.add_argument("seat", type=Path)
    parser.add_argument("action", choices=("status", "do", "ask", "answer", "raw", "help"))
    parser.add_argument("words", nargs="*")
    args = parser.parse_args()
    if args.action == "help":
        print("do:\n" + COMMANDS + "\nask:\n" + QUESTIONS + "\nrules:\n" + RULES, end="")
        return 0
    try:
        if args.action == "status":
            reply = call(args.seat, {"op": "status"})
        else:
            if not args.words:
                raise Problem(f"'{args.action}' needs more; see help")
            if args.action == "raw":
                line = json.loads(args.words[0])
            elif args.action == "answer":
                question = call(args.seat, {"op": "peek"}).get("decision", {}).get("question")
                if not question:
                    raise Problem("no question is open")
                line = {"cmd": "answer", "query": question["query"], "choice": int(args.words[0])}
            else:
                line = {"cmd" if args.action == "do" else "ask": args.words[0], **fields_of(args.words[1:])}
            reply = call(args.seat, {"op": "send", "line": line})
    except (Problem, ValueError) as problem:
        print(f"PROBLEM: {problem}")
        return 2
    print(json.dumps(reply) if args.json else "\n".join(reply_text(reply, args.action == "status" and "world" in reply)))
    return 0 if reply.get("result", {"ok": "problem" not in reply})["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
