"""Reference players for the seat bridge: the lower end of the scale, and its test drivers.

    seat_reference.py SEAT greedy
    seat_reference.py SEAT random --seed 7

greedy  builds the first affordable building of a fixed order, recruits everything,
        visits the nearest useful object, fights where its army value is clearly higher,
        fetches waiting troops, explores, and ends the turn. It never sends a command the server refuses.
random  sends seeded random commands with mostly legal fields and answers questions at random.
"""
import argparse
import json
from pathlib import Path
import random
import socket
import os
import sys

USELESS = {"garrison", "borderGate", "borderguard", "shipyard", "boat", "event", "sanctuary", "tavern", "prison",
           "monolithOneWayExit", "monolithOneWayEntrance", "monolithTwoWay", "subterraneanGate", "whirlpool"}
BUILD_ORDER = ("townHall", "tavern", "cityHall", "fort", "dwelling", "dwellingLvl", "marketplace", "blacksmith", "citadel",
               "mageGuild1", "capitol", "castle")


class Over(Exception):
    pass


class Seat:
    """A connection to the runner that keeps the current world."""

    def __init__(self, folder):
        self.stream = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        handle = os.open(folder, os.O_PATH | os.O_DIRECTORY)
        try:
            self.stream.connect(f"/proc/self/fd/{handle}/red.sock")
        finally:
            os.close(handle)
        self.lines = self.stream.makefile("rb")
        self.refused = {}
        self.refresh()

    def exchange(self, request):
        try:
            self.stream.sendall(json.dumps(request).encode() + b"\n")
            data = self.lines.readline()
        except ConnectionError as error:
            raise Over from error
        if not data:
            raise Over
        reply = json.loads(data)
        if "over" in reply or "decision" not in reply:
            raise Over
        self.decision = reply["decision"]
        return reply

    def refresh(self):
        self.world = self.exchange({"op": "status"})["world"]

    def do(self, command, **fields):
        result = self.exchange({"op": "send", "line": {"cmd": command, **fields}})["result"]
        if not result["ok"]:
            key = (command, result["stage"], result["reason"])
            self.refused[key] = self.refused.get(key, 0) + 1
        self.refresh()
        return result

    def ask(self, question, **fields):
        result = self.exchange({"op": "send", "line": {"ask": question, **fields}})["result"]
        return result["answer"] if result["ok"] else {}

    @property
    def question(self):
        return self.decision.get("question")

    @property
    def day(self):
        return self.decision["day"]


def affordable(world, price):
    purse = world["player"]["resources"]
    return all(purse.get(name, 0) >= amount for name, amount in price.items())


class Greedy:
    def __init__(self, seat):
        self.seat = seat
        self.last_visit = {}  # (object, hero) -> day; some objects do not show that they were used

    def settle(self):
        while question := self.seat.question:
            if question["kind"] == "recruitment":
                for row in reversed(question.get("stock", [])):
                    if row["count"] and affordable(self.seat.world, row["cost"]) and self.seat.question:
                        self.seat.do("recruit", **{"from": question["from"], "to": question["to"], "creature": row["creatures"][-1]})
                if not self.seat.question or self.seat.question["query"] != question["query"]:
                    continue
            self.seat.do("answer", query=question["query"], choice=question["default"])

    def build(self, town):
        view = self.seat.world["towns"][town]
        if view["built_today"]:
            return
        offers = [name for name, offer in view["buildable"].items() if not offer.get("lacking")]
        offers.sort(key=lambda name: next((place for place, start in enumerate(BUILD_ORDER) if name.startswith(start)), len(BUILD_ORDER)))
        if offers:
            self.seat.do("build", town=int(town), building=offers[0])

    def recruit(self, town):
        for row in reversed(self.seat.world["towns"][town]["stock"]):
            if row["count"] and affordable(self.seat.world, row["cost"]):
                self.seat.do("recruit", **{"from": int(town), "to": int(town), "creature": row["creatures"][-1]})
        view = self.seat.world["towns"][town]
        if "visitor" in view and view["garrison"] and "garrison_hero" not in view:
            fit = self.seat.ask("army_fit", **{"from": int(town), "to": view["visitor"]})
            if any(row["fits"] for row in fit.get("stacks", [])):
                self.seat.do("army_move", **{"from": int(town), "to": view["visitor"]})

    def hire(self, town):
        if len(self.seat.world["heroes"]) >= 3:
            return
        details = self.seat.ask("town", town=int(town))
        if details.get("heroes_for_hire") and "visitor" not in self.seat.world["towns"][town] \
                and self.seat.world["player"]["resources"].get("gold", 0) >= details["hire_cost"] + 1000:
            self.seat.do("hire", town=int(town), hero=details["heroes_for_hire"][0]["hero"])

    def worth(self, hero, target):
        number = str(target["object"])
        thing = self.seat.world["objects"].get(number) or self.seat.world["enemies"].get(number)
        if not thing or thing.get("owner") == "me" and not any(row["count"] for row in thing.get("stock", [])):
            return False
        if thing.get("visited") or int(hero) in thing.get("visited_by", []) or thing.get("type") in USELESS:
            return False
        if target.get("fight") or "band" in thing or "owner" in thing and "army" in thing:
            foe = thing.get("guard", target["object"])
            odds = self.seat.ask("forecast", hero=int(hero), object=foe)
            return odds.get("known", False) and odds["their_share_percent"][2] <= 60
        return True

    def fetch(self, hero, view, tried):
        """Sends the strongest hero home for troops that wait in a garrison."""
        world = self.seat.world
        if view["army_value"] < max(other["army_value"] for other in world["heroes"].values()):
            return False
        for number, town in world["towns"].items():
            if town["garrison"] and "visitor" not in town and (number, hero) not in tried:
                tried.add((number, hero))
                fit = self.seat.ask("army_fit", **{"from": int(number), "to": int(hero)})
                if any(row["fits"] for row in fit.get("stacks", [])):
                    result = self.seat.do("move", hero=int(hero), object=int(number))
                    if result["ok"] and result["done"]["stopped"] == "arrived":
                        self.recruit(number)
                    return result["ok"]
        return False

    def lead(self, hero, tried):
        """One move of the hero. False when there is nothing left to do today."""
        view = self.seat.world["heroes"][hero]
        if view["move"] < 5 or view.get("garrisoned") or "steward_of" in view:
            return False
        for target in self.seat.ask("paths", hero=int(hero), max_days=4).get("paths", []):
            key = (target["object"], hero)
            if key in tried or self.seat.day - self.last_visit.get(key, -7) < 7 or not self.worth(hero, target):
                continue
            result = self.seat.do("move", hero=int(hero), object=target["object"], fight=True)
            outcome = result.get("done", {}).get("stopped", "") if result["ok"] else result["reason"]
            if outcome.startswith("not enough movement"):
                return False
            if outcome != "a rival came into sight":
                tried.add(key)
            if outcome in ("arrived", "visited", "fought", "question"):
                self.last_visit[key] = self.seat.day
            return True
        if self.fetch(hero, view, tried):
            return True
        for spot in self.seat.ask("frontier", hero=int(hero), max_days=4).get("tiles", []):
            key = (*spot["pos"], hero)
            if key in tried or spot.get("fight"):
                continue
            tried.add(key)
            result = self.seat.do("move", hero=int(hero), to=spot["pos"])
            return result["ok"] and not result["done"]["stopped"].startswith("not enough movement")
        return False

    def turn(self):
        day, tried = self.seat.day, set()
        self.settle()
        for town in list(self.seat.world["towns"]):
            for step in (self.build, self.recruit, self.hire):
                if town in self.seat.world["towns"]:
                    step(town)
                    self.settle()
        for hero in list(self.seat.world["heroes"]):
            for _ in range(25):
                if self.seat.day != day or hero not in self.seat.world["heroes"] or not self.lead(hero, tried):
                    break
                self.settle()
        if self.seat.day == day:
            self.seat.do("end_turn")


class Random:
    def __init__(self, seat, seed):
        self.seat, self.dice = seat, random.Random(seed)

    def pick(self, values):
        values = list(values)
        return self.dice.choice(values) if values else None

    def command(self):
        world, pick = self.seat.world, self.pick
        hero, town = pick(world["heroes"]), pick(world["towns"])
        kind = pick(["move"] * 6 + ["step", "build", "recruit", "gather", "split", "swap", "merge", "dismiss_stack", "trade", "hire",
                                    "upgrade", "artifact", "garrison", "dig", "cast", "steward", "project", "caravan"])
        if kind == "move" and hero:
            target = pick(self.seat.ask("paths", hero=int(hero), max_days=3).get("paths", []))
            return target and ("move", dict(hero=int(hero), object=target["object"], fight=self.dice.random() < 0.3))
        if kind == "step" and hero:
            x, y, z = world["heroes"][hero]["pos"]
            return "move", dict(hero=int(hero), to=[max(0, x + self.dice.randint(-4, 4)), max(0, y + self.dice.randint(-4, 4)), z])
        if kind == "dig" and hero:
            return "dig", dict(hero=int(hero))
        if kind in ("split", "swap", "merge", "dismiss_stack", "upgrade") and hero:
            army = world["heroes"][hero]["army"]
            stack = pick(army)
            if kind == "dismiss_stack":
                return len(army) > 5 and ("army_dismiss", dict(army=int(hero), slot=stack["slot"]))
            if kind == "upgrade":
                return "upgrade", dict(army=int(hero), slot=stack["slot"])
            fields = {"from": int(hero), "slot": stack["slot"], "to_slot": self.dice.randrange(7)}
            return f"army_{kind}", fields | ({"count": self.dice.randint(1, stack["count"])} if kind == "split" else {})
        if kind == "artifact" and hero and world["heroes"][hero]["worn"]:
            return "artifact_move", {"from": int(hero), "slot": int(pick(world["heroes"][hero]["worn"])), "to_slot": self.dice.randrange(19)}
        if kind == "cast" and hero and world["heroes"][hero]["spells"]:
            return "cast", dict(hero=int(hero), spell=pick(world["heroes"][hero]["spells"]))
        if kind == "trade":
            names = ["wood", "mercury", "ore", "sulfur", "crystal", "gems", "gold"]
            return "trade", dict(sell=pick(names), buy=pick(names), units=self.dice.randint(1, 5))
        if not town:
            return None
        view = world["towns"][town]
        if kind == "build":
            return view["buildable"] and ("build", dict(town=int(town), building=pick(view["buildable"])))
        if kind == "recruit":
            row = pick(view["stock"])
            return row and ("recruit", {"from": int(town), "creature": pick(row["creatures"])})
        if kind == "gather":
            return "visitor" in view and ("army_move", {"from": int(town), "to": view["visitor"]})
        if kind == "garrison":
            return "garrison_swap", dict(town=int(town))
        if kind == "steward" and hero:
            return "steward", dict(town=int(town), hero=int(hero))
        if kind in ("hire", "project", "caravan"):
            details = self.seat.ask("town", town=int(town))
            if kind == "hire":
                offer = pick(details.get("heroes_for_hire", []))
                return offer and ("hire", dict(town=int(town), hero=offer["hero"]))
            if kind == "project":
                offer = pick(details.get("projects", []))
                return offer and ("project", {"town": int(town)} | {name: offer[name] for name in ("project", "target", "spell", "tiles") if name in offer})
            source = pick(number for number, thing in world["objects"].items() if thing.get("owner") == "me" and thing.get("stock"))
            if self.dice.random() < 0.5 and view["garrison"]:
                goal, stack = pick(details.get("caravan_to", [])), pick(view["garrison"])
                return goal and ("caravan_send", {"from": int(town), "to": goal["town"], "orders": [{"slot": stack["slot"], "count": 1}]})
            row = source and pick(world["objects"][source]["stock"])
            return row and ("caravan_recruit", {"to": int(town), "orders": [{"from": int(source), "row": row["row"], "creature": pick(row["creatures"]), "count": 1}]})
        return None

    def turn(self):
        if question := self.seat.question:
            self.seat.do("answer", query=question["query"], choice=self.pick(question["replies"])["choice"])
            return
        day, refused = self.seat.day, 0
        for _ in range(self.dice.randint(5, 40)):
            if self.seat.question or self.seat.day != day:
                return
            if refused == 8:  # the bridge ends the turn after ten in a row
                break
            if chosen := self.command():
                refused = 0 if self.seat.do(chosen[0], **chosen[1])["ok"] else refused + 1
        if not self.seat.question and self.seat.day == day:
            self.seat.do("end_turn")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("seat", type=Path)
    parser.add_argument("player", choices=("greedy", "random"))
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()
    seat = None
    try:
        seat = Seat(args.seat)
        player = Greedy(seat) if args.player == "greedy" else Random(seat, args.seed)
        while True:
            player.turn()
    except Over:
        pass
    for (command, stage, reason), count in sorted(seat.refused.items() if seat else [], key=lambda entry: -entry[1]):
        print(f"{count} x {command} refused ({stage}): {reason}")


if __name__ == "__main__":
    sys.exit(main())
