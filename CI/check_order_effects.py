#!/usr/bin/env python3

"""Keep every stance's and Order's battlefield animation and sound its own.

The rows of `orderEffects` in `client/battle/BattleOrderPresentation.cpp` name
the resources. An Order that borrows a spell's effect looks like that spell on
the battlefield, and nothing in the compiler or the engine notices. This check
fails when an Order's animation or sound:

* appears in any configuration file, where spells name their resources;
* belongs to another Order;
* is missing from the art pack or from the sounds folder.

It also fails when a stance or an Order has no row, or a row cannot be read.
`ORIGINAL` and `GENERATED` list the agreed exceptions with their reasons.
"""

from __future__ import annotations

from pathlib import Path
import json
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
MAPPING = "client/battle/BattleOrderPresentation.cpp"
PACK = "Mods/new-horizons/NewHorizons.nhart"
SOUNDS = "Mods/new-horizons/Content/Sounds"
CONFIG_ROOTS = ("config", "Mods/new-horizons")

ORDERS = {"HOLD_THE_LINE", "PRESS_THE_ATTACK", "SPREAD_OUT", "VOLLEY",
          "SECOND_WIND", "FOCUS_FIRE", "FEINT", "STAND_READY"}

# Resources of the original game that one command may use, and why nothing else looks like it.
ORIGINAL = {
    ("SPREAD_OUT", "SP09_"): "the shield of a resisted spell; no new battle shows it, as resistance is now a percentage",
    ("SPREAD_OUT", "MAGICRES"): "the sound of the same shield",
    ("VOLLEY", "WELFSHOT"): "the bow of the elves; it belongs to an attack, not to a spell or another command",
}
# Animations that the client draws at start from the installed game, so the pack cannot hold them.
GENERATED = {
    "NH_ORDER_VOLLEY": "client/render/AssetGeneratorOrderEffects.cpp",
    "NH_ORDER_VOLLEY_MIRRORED": "client/render/AssetGeneratorOrderEffects.cpp",
}

ROW = re.compile(r'OrderEffect\{HeroCommand::(\w+),\s*"([^"]+)",\s*(?:nullptr|"([^"]+)"),\s*"([^"]+)",')
STRING = re.compile(r'"((?:\\.|[^"\\\n])*)"')


def resource_name(text: str) -> str:
    """The engine ignores case, the folder prefix and the extension."""
    name = re.sub(r"^(?:SPRITES|SOUNDS)/", "", text.upper())
    return re.sub(r"\.(?:DEF|JSON|WAV|OGG|MP3|FLAC)$", "", name)


def find_problems(mapping: str, configs: dict[str, str], pack: dict[str, bytes], sounds: set[str]) -> list[str]:
    """`pack` maps each packed resource to its bytes; `sounds` holds file names."""
    rows = ROW.findall(mapping)
    commands = [row[0] for row in rows]
    problems = []
    if len(rows) != mapping.count("OrderEffect{HeroCommand::"):
        problems.append(f"{MAPPING}: an orderEffects row cannot be read")
    if sorted(commands) != sorted(ORDERS):
        problems.append(f"{MAPPING}: orderEffects must hold each Order once, and holds {', '.join(commands) or 'none'}")

    used: dict[str, str] = {}
    # Name the spell file first when several files hold the same resource.
    for path, text in sorted(configs.items(), key=lambda item: ("/spells/" not in item[0], item[0])):
        for value in STRING.findall(text):
            used.setdefault(resource_name(value), path)
    packed = {name.upper(): data for name, data in pack.items()}
    known_sounds = {resource_name(name) for name in sounds}

    owner: dict[tuple[str, str], str] = {}
    for command, animation, mirrored, sound in rows:
        resources = [("animation", name) for name in (animation, mirrored) if name] + [("sound", sound)]
        for kind, resource in resources:
            name = resource_name(resource)
            original = (command, name) in ORIGINAL
            if name in used and not original:
                problems.append(f"{command}: {kind} {resource} is also used by {used[name]}")
            first = owner.setdefault((kind, name), command)
            if first != command:
                problems.append(f"{command}: {kind} {resource} is also used by {first}")
            if original or (kind == "animation" and name in GENERATED):
                continue
            if kind == "sound":
                if name not in known_sounds:
                    problems.append(f"{command}: {resource} is not in {SOUNDS}")
                continue
            descriptor = packed.get(f"SPRITES/{name}.JSON")
            if descriptor is None:
                problems.append(f"{command}: {resource} is not in {PACK}")
                continue
            definition = json.loads(descriptor)
            frames = [frame for group in definition.get("sequences", []) for frame in group["frames"]]
            frames += [image["file"] for image in definition.get("images", [])]
            missing = [frame for frame in frames
                       if ("SPRITES/" + definition.get("basepath", "") + frame).upper() not in packed]
            if missing or not frames:
                problems.append(f"{command}: {resource} has missing frames: {', '.join(missing) or 'all'}")
    return problems


def read_pack(path: Path) -> dict[str, bytes]:
    sys.path.insert(0, str(ROOT / "tools"))
    import nhart

    with path.open("rb") as stream:
        result = {}
        for entry in nhart.verify(path)["entries"]:
            wanted = entry["resource"].upper().startswith("SPRITES/") and entry["resource"].upper().endswith(".JSON")
            stream.seek(entry["offset"])
            result[entry["resource"]] = stream.read(entry["size"]) if wanted else b""
        return result


def main() -> int:
    configs = {path.relative_to(ROOT).as_posix(): path.read_text(encoding="utf-8")
               for folder in CONFIG_ROOTS for path in sorted((ROOT / folder).rglob("*.json"))}
    sounds = {path.name for path in (ROOT / SOUNDS).iterdir()}
    problems = [f"{name}: {path} does not make this animation" for name, path in GENERATED.items()
                if f'"SPRITES/{name}"' not in (ROOT / path).read_text(encoding="utf-8").upper()]
    problems += find_problems((ROOT / MAPPING).read_text(encoding="utf-8"), configs, read_pack(ROOT / PACK), sounds)
    if problems:
        print("Hero Orders need their own animations and sounds:", *problems, sep="\n", file=sys.stderr)
        return 1
    print(f"Hero Order effects passed: {len(ORDERS)} stances and Orders have their own effects in {len(configs)} configuration files")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
