"""Reproducible New Horizons maps with a capital-conquest victory condition."""

import json
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from guarded_mines_match import CABIR_MASTER_ID


def make_capital_map(path, scenario, mirrored):
    terrain = [["rc0_"] * 36 for _ in range(36)]
    # The capitals face each other across one land route. Restrict the walkable
    # area so a quick benchmark exercises enemy contact and town decisions.
    for y in range(10, 18):
        terrain[y][2:34] = ["gr49_"] * 32

    objects = []

    def add(kind, subtype, x, y, animation, mask, options):
        name = f"{kind}_{len(objects)}"
        objects.append({"instanceName": name, "type": kind, "subtype": subtype, "x": x, "y": y,
                        "l": 0, "options": options, "template": {"animation": animation, "mask": mask,
                        "visitableFrom": ["+++" if kind == "hero" else "---", "+-+", "+++"]}})
        return name

    def troops(cabirs, golems=0):
        army = [{"type": CABIR_MASTER_ID, "amount": cabirs}]
        if golems:
            army.append({"type": "core:stoneGolem", "amount": golems})
        return army

    owners = ("blue", "red") if mirrored else ("red", "blue")
    capitals = [(7, 15), (32, 15)]
    player_info = {}
    for index, (owner, (x, y)) in enumerate(zip(owners, capitals)):
        add("town", "tower", x, y, "AVCtowx0",
            ["VVVVVV", "VVVVVV", "VVVVVV", "VVBBBV", "VBBBBB", "VBBABB"],
            {"owner": owner, "customInitialGarrison": True, "army": troops(3),
             "buildings": {"allOf": ["core:fort", "core:dwellingLvl1", "core:tavern"]}})
        hero_type = ("core:solmyr", "core:theodorus")[index]
        hero_x, hero_y = x - 1, y
        army = troops(26, 4)
        if scenario in ("relief", "fog"):
            # The invader and the relief army can both approach the eastern castle.
            hero_x, hero_y = (((28, 17), (26, 14)) if scenario == "relief" else
                              ((24, 17), (28, 10)))[index]
            army = (troops(25, 5), troops(25, 4))[index]
        hero_name = add("hero", "wizard", hero_x, hero_y,
                        "ah05_e", ["VVV", "VAV"],
                        {"owner": owner, "type": hero_type, "army": army,
                         "artifacts": {"spellbook": "core:spellBook"}, "spellBook": ["preset"]})
        player_info[owner] = {"canPlay": "PlayerOrAI" if owner == "red" else "AIOnly",
                              "mainHero": hero_name, "heroes": {hero_name: {"type": hero_type}},
                              "mainTown": {"x": x - 2, "y": y, "l": 0, "generateHero": False}}

    if scenario == "frontier":
        for x in (12, 25):
            add("mine", "orePit", x, 13, "AVMordr0", ["BBB", "BAB"],
                {"army": [{"type": "core:walkingDead", "amount": 3}]})

    header = {
        "versionMajor": 7, "versionMinor": 0, "difficulty": "NORMAL",
        "name": {"message": [2], "stringsTextID": ["header.name"]},
        "mapLevels": {"surface": {"index": 0, "layer": "core:surface", "width": 36, "height": 36}},
        "allowedHeroes": {"anyOf": ["core:solmyr", "core:theodorus", "core:rissa", "core:neela"]},
        "players": player_info,
        "triggeredEvents": {"holdBothCapitals": {"condition": ["control", {"type": "core:town"}],
                                                 "effect": {"type": "victory"}}},
    }
    with ZipFile(path, "w") as archive:
        # Preserve the original Relief map's bytes for the stock fog-loop replay.
        title = "relief" if scenario == "fog" else scenario
        for name, data in (("header", header), ("surface_terrain", terrain), ("objects", objects),
                           ("english", {"header.name": "Capital match - " + title})):
            archive.writestr(ZipInfo(name + ".json"), json.dumps(data), compress_type=ZIP_DEFLATED)
