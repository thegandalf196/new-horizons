"""Run a New Horizons controller on two guarded mines, headlessly on Linux/WSL.

Pass a staged client, Heroes III Data directory, and fresh result directory.
Repeat with different --adventure / --combat settings to compare controllers.
The layout, hero, defenders and initial server seed are fixed for paired runs.
The combat controller applies to both armies in a battle. Current clients take
controllers only from the command line; the ai settings written here matter
only to clients that predate --neutral-battle-ai.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from horizons_trace import TILE, accepted_actions, battle_receipts, movement_receipt, server_movement_receipt


CABIR_MASTER_ID = "core:masterGremlin"  # New Horizons replaces the original roster entry in place.
TOWER_CREATURES = Path("Mods/new-horizons/Content/config/creatures/tower.json")
# Map version 7 assigns object IDs in objects.json array order. Tiles are visit coordinates.
MINE_OBJECTS = {"(5 12 0)": 1, "(12 12 0)": 2}


def make_map(path):
    def stack(unit, amount):
        return {"type": unit, "amount": amount}

    def obj(name, kind, subtype, position, animation, mask, options):
        return {
            "instanceName": name, "type": kind, "subtype": subtype,
            "x": position[0], "y": position[1], "l": 0, "options": options,
            "template": {"animation": animation, "mask": mask,
                         "visitableFrom": ["+++" if kind == "hero" else "---", "+-+", "+++"]},
        }

    # Red can approach either mine. The blue town is isolated in rock.
    terrain = [["rc0_"] * 36 for _ in range(36)]
    for left, right, top, bottom in ((3, 15, 11, 13), (29, 35, 23, 29)):
        for y in range(top, bottom + 1):
            terrain[y][left:right + 1] = ["gr49_"] * (right - left + 1)
    objects = [
        obj("hero_0", "hero", "wizard", (10, 12), "ah05_e", ["VVV", "VAV"],
            {"owner": "red", "type": "core:solmyr", "army": [stack(CABIR_MASTER_ID, 32)],
             "artifacts": {"spellbook": "core:spellBook"}, "spellBook": ["preset"]}),
        obj("mine_1", "mine", "orePit", (6, 12), "AVMordr0", ["BBB", "BAB"],
            {"army": [stack("core:walkingDead", 4)]}),
        obj("mine_2", "mine", "orePit", (13, 12), "AVMordr0", ["BBB", "BAB"],
            {"army": [stack("core:orc", 6)]}),
        obj("town_3", "town", "castle", (35, 28), "AVCcasx0",
            ["VVVVVV", "VVVVVV", "VVVVVV", "VVBBBV", "VBBBBB", "VBBABB"],
            {"owner": "blue", "customInitialGarrison": True}),
    ]
    header = {
        "versionMajor": 7, "versionMinor": 0, "difficulty": "NORMAL",
        "name": {"message": [2], "stringsTextID": ["header.name"]},
        "mapLevels": {"surface": {"index": 0, "layer": "core:surface", "width": 36, "height": 36}},
        "allowedHeroes": {"anyOf": ["core:solmyr"]},
        "players": {"red": {"canPlay": "PlayerOrAI", "heroes": {"hero_0": {"type": "core:solmyr"}}},
                    "blue": {"canPlay": "AIOnly"}},
        "triggeredEvents": {"holdBothMines": {"condition": ["control", {"type": "core:mine"}],
                                              "effect": {"type": "victory"}}},
    }
    with ZipFile(path, "w", compression=ZIP_DEFLATED) as archive:
        for name, value in (("header", header), ("surface_terrain", terrain), ("objects", objects),
                            ("english", {"header.name": "Two guarded mines"})):
            # Pin ZIP metadata as well as contents so all four arms get identical map bytes.
            archive.writestr(ZipInfo(name + ".json"), json.dumps(value), compress_type=ZIP_DEFLATED)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def client_receipt(client):
    linked = subprocess.check_output(["ldd", str(client)], cwd=client.parent, text=True, timeout=15)
    match = re.search(r"^\s*libvcmi\.so\s*=>\s*(/.+?)\s+\(0x", linked, flags=re.MULTILINE)
    if not match:
        raise ValueError(f"Cannot identify the resolved libvcmi.so for {client}")
    runtime = Path(match[1]).resolve(strict=True)
    return {"client_sha256": sha256(client), "libvcmi_sha256": sha256(runtime),
            "libvcmi_resolved_path": str(runtime)}


def controller_overrides(client, env, adventure, combat, neutral):
    """Command-line controllers in player color order, or None for a client that reads them from settings."""
    help_text = subprocess.check_output([str(client), "--help"], env=env, cwd=client.parent,
                                        stderr=subprocess.STDOUT, timeout=15)
    if b"--neutral-battle-ai" not in help_text:
        return None
    command = []
    for name in adventure:
        command += ["--ai", name]
    for name in combat:
        command += ["--battle-ai", name]
    return command + ["--neutral-battle-ai", neutral]


def run(args):
    if not sys.platform.startswith("linux"):
        raise ValueError("Run against a Linux client in Linux or WSL")
    client = args.client.resolve(strict=True)
    binary = client_receipt(client)
    roster = (client.parent / TOWER_CREATURES).read_text(encoding="utf-8")
    creature = json.loads(re.sub(r"(?m)^\s*//[^\n]*", "", roster))[CABIR_MASTER_ID]
    if creature["name"]["singular"] != "Cabir Master":
        raise ValueError(f"Expected a New Horizons roster with {CABIR_MASTER_ID} mapped to Cabir Master")
    data = args.data.resolve(strict=True)
    if not data.is_dir():
        raise ValueError("Expected a Heroes III Data directory")
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    user = out / "data/vcmi"
    maps = user / "Maps"
    maps.mkdir(parents=True)
    (user / "Data").symlink_to(data, target_is_directory=True)
    map_path = maps / "guarded-mines.vmap"
    make_map(map_path)
    cfg = out / "config/vcmi"
    cfg.mkdir(parents=True)
    (cfg / "modSettings.json").write_text(json.dumps({"activePreset": "default", "presets": {
        "default": {"mods": ["vcmi", "core", "new-horizons"], "settings": {}}
    }}))
    (cfg / "settings.json").write_text(json.dumps({
        "ai": {"adventureEnemyAI": args.adventure, "adventureAlliedAI": args.adventure,
               "combatAlliedAI": args.combat, "combatEnemyAI": args.combat,
               "combatNeutralAI": args.combat, "quickCombatAI": args.combat},
        # The movement and packet counts below come from trace lines, which the game leaves out by default.
        "logging": {"console": {"threshold": "debug", "coloredOutputEnabled": False},
                    "loggers": [{"domain": "global", "level": "trace"}, {"domain": "rng", "level": "info"},
                                {"domain": "ai", "level": "trace"}]},
        "server": {"seed": args.seed},
    }))
    env = dict(os.environ, XDG_DATA_HOME=str(out / "data"), XDG_CONFIG_HOME=str(out / "config"),
               XDG_CACHE_HOME=str(out / "cache"), SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               SDL_VIDEODRIVER="dummy", SDL_VIDEO_DRIVER="dummy", DISPLAY="", WAYLAND_DISPLAY="")
    command = [str(client), "--headless", "--disable-video", "--savefrequency", "0",
               "--testmap", "Maps/guarded-mines.vmap"]
    # Red and blue, then the neutral guards.
    command += controller_overrides(client, env, [args.adventure] * 2, [args.combat] * 2, args.combat) or []
    if args.leadership != "default":
        help_text = subprocess.check_output([str(client), "--help"], env=env, cwd=client.parent,
                                            stderr=subprocess.STDOUT, timeout=15)
        if b"--leadership-mode" not in help_text:
            raise ValueError("Client predates --leadership-mode. Use --leadership default for historical runs.")
        command.extend(["--leadership-mode", args.leadership])
    log = out / "console.log"
    status = execute(command, env, log, args.seconds)
    result = summarize(log, args, status)
    result["map_sha256"] = sha256(map_path)
    result.update(binary)
    (out / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result))
    return 0 if result["passed"] else 1


def execute(command, env, log, timeout):
    with log.open("wb") as writer, log.open("r", errors="replace") as reader:
        proc = subprocess.Popen(command, env=env, cwd=Path(command[0]).parent, stdin=subprocess.DEVNULL,
                                stdout=writer, stderr=subprocess.STDOUT, start_new_session=True)
        deadline = time.monotonic() + timeout
        red_turns = 0
        try:
            while time.monotonic() < deadline:
                for line in reader:
                    if "Failed to launch game:" in line or "Failure during parsing command-line options:" in line:
                        return "launch_failed"
                    if "Red player won. Ending game." in line or "AIGateway: Player 0 (red) won. I won!" in line:
                        return "both_mines"
                    if "Red player lost. Ending game." in line or "AIGateway: Player 0 (red) lost. It's me." in line:
                        return "red_lost"
                    if "Server ends turn of red" in line:
                        red_turns += 1
                    if red_turns >= 7 or "Player 0 (red) starting turn, day 8" in line:
                        return "day_limit"
                if proc.poll() is not None:
                    return "exit_" + str(proc.returncode)
                time.sleep(0.2)
            return "timeout"
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()


def summarize(log, args, status):
    # Re-read completed lines after process exit, including the last flushed callbacks.
    text = log.read_text(errors="replace")
    turns, battles, counts, forecasts, choices = [], [], [], [], []
    positions, repeating_steps = [], []
    last_forecasts = {}
    red_combat_timing = []
    counting_cabirs = False
    red_day = 1
    battle_days = {}
    for line in text.splitlines():
        if "Server ends turn of red" in line:
            red_day += 1
        if match := re.search(r"Battle (\d+) at " + TILE + r" ended with winner \w+", line):
            battle_days[int(match[1])] = red_day
        if match := re.search(r"HorizonsAI hero (\d+) objective (-?\d+) at (" + TILE +
                              r"), utility ([\d.-]+) estimated loss (\d+)", line):
            hero, obj, tile, utility, loss = match.groups()
            if int(hero) == 0:
                if red_day not in turns:
                    turns.append(red_day)
                if MINE_OBJECTS.get(tile) == int(obj):
                    estimate = {"hero": int(hero), "object": int(obj), "loss": int(loss)}
                    forecasts.append(estimate)
                    choices.append({"day": red_day, "tile": tile, "utility": float(utility),
                                    "latest_forecast": estimate})
        if day := re.search(r"Player 0 \(red\) starting turn, day (\d+)", line):
            turns.append(int(day[1]))
            last_forecasts.clear()
            positions.clear()
        movement = re.search(r"Hero hero\.core\.solmyr\.name moved from \((\d+) (\d+) 0\) "
                             r"to \((\d+) (\d+) 0\)", line)
        if movement:
            x, y, x2, y2 = map(int, movement.groups())
            origin, dest = (x, y), (x2, y2)
            if not positions or positions[-1] != origin:
                positions = [origin]
            if max(abs(x - x2), abs(y - y2)) == 1:
                positions = (positions + [dest])[-4:]
                if len(positions) == 4 and positions[:2] == positions[2:]:
                    repeating_steps.append({"day": turns[-1] if turns else None, "tiles": positions[:]})
            elif origin != dest:
                positions = [dest]  # Multi-tile route reports do not expose intermediate steps.
        if match := re.search(r"Player 0 \(red\): I (won|lost) the Starting battle .* at (.+)!", line):
            battles.append({"day": turns[-1] if turns else None, "outcome": match[1], "tile": match[2]})
        timing = re.search(r"BattleAI callback wall battle=(\d+) player=red battle_us=\d+ "
                           r"calls=(\d+) total_us=(\d+)", line)
        if timing:
            red_combat_timing.append({"battle": int(timing[1]), "calls": int(timing[2]),
                                      "callback_total_us": int(timing[3])})
        if match := re.search(r"Performing task .*ExecuteHeroChain [^\s(]*(\(\d+ \d+ 0\)) by hero\.core\.solmyr\.name", line):
            if match[1] in MINE_OBJECTS:
                choices.append({"day": turns[-1] if turns else None, "tile": match[1],
                                "latest_forecast": last_forecasts.get(MINE_OBJECTS[match[1]])})
        forecast = re.search(r"Horizons capture hero (\d+) object (\d+) guard (-?\d+) "
                             r"estimated army value lost (\d+) of (\d+)", line)
        if forecast:
            estimate = dict(zip(("hero", "object", "guard", "loss", "army"), map(int, forecast.groups())))
            last_forecasts[estimate["object"]] = estimate
            forecasts.append(estimate)
        if "Calculating casualties for " in line:
            counting_cabirs = "red battle stack" in line and f" of {CABIR_MASTER_ID} from slot " in line
        if counting_cabirs and (count := re.search(r"Count: (\d+); base count: (\d+); Mending: (\d+)", line)):
            counts.append({"before": int(count[2]), "after": int(count[1]) + int(count[3])})
            counting_cabirs = False

    # The server's 'Using random seed' message contains its first RNG draw, not the input seed.
    configured = re.search(r'"seed"\s*:\s*(-?\d+)', text)
    first_draw = re.search(r"Using random seed: (-?\d+)", text)
    mode = re.search(r"Leadership mode: (no|soft|hard)", text)
    factories = re.findall(r"Creating battle AI (\w+)", text)
    confirmed = f"Player red will be lead by {args.adventure}" in text
    mod_loaded = "Loading mod: OK (new-horizons)" in text
    trace = log.parent / "cache/vcmi/VCMI_Client_log.txt"
    roster_loaded = trace.exists() and any(
        f"loading ./{TOWER_CREATURES.as_posix()}" in line
        for line in trace.read_text(errors="replace").splitlines()
    )
    tiles = set(MINE_OBJECTS)
    movements = movement_receipt(text)
    server_edges = server_movement_receipt(trace)
    resolved = battle_receipts(text)
    if resolved:
        battles = [{"id": bid, "day": battle_days.get(bid), "outcome": "won" if battle["winner"] == "red" else "lost",
                    **battle} for bid, battle in resolved.items()]
    evidence = {
        "red adventure controller": confirmed,
        "combat controller": args.combat in factories[1:],  # first factory prepares neutral outside battle
        "New Horizons mod loaded": mod_loaded,
        "Cabir Master roster override loaded": roster_loaded,
        "seed configured and RNG initialized": configured and int(configured[1]) == args.seed and first_draw,
        "requested Leadership mode": args.leadership == "default" or mode and mode[1] == args.leadership,
        "experimental guard forecast": args.adventure != "HorizonsAI" or bool(forecasts),
        "both mine visits selected": {choice["tile"] for choice in choices} == tiles,
        "both guard battles won": {battle["tile"] for battle in battles if battle["outcome"] == "won"} == tiles,
        "surviving army observed": len(counts) == 2,
        "red mine victory": status == "both_mines",
    }
    if resolved and args.adventure == "HorizonsAI":
        evidence["confirmed independent movement"] = movements["confirmed_edges"] > 0
        evidence["no confirmed same-day ABAB"] = not movements["same_day_abab"] and not server_edges["same_day_abab"]
    missing = [key for key, value in evidence.items() if not value]
    return {"adventure": args.adventure, "combat_requested": args.combat, "seed": args.seed,
            "seed_observed": int(configured[1]) if configured else None,
            "initial_rng_draw": int(first_draw[1]) if first_draw else None,
            "leadership_requested": args.leadership, "leadership_observed": mode[1] if mode else None,
            "adventure_confirmed": confirmed, "mod_loaded": mod_loaded, "battle_factories": factories,
            "red_days": turns, "mine_visits_selected": choices, "red_battles": battles,
            "red_combat_timing": red_combat_timing,
            "observed_same_day_abab": movements["same_day_abab"] if movements["confirmed_edges"] else repeating_steps,
            "movement_receipt": movements,
            "server_anchor_movement": server_edges, "accepted_independent_actions": accepted_actions(text),
            "red_creature": {"id": CABIR_MASTER_ID, "name": "Cabir Master", "override_loaded": roster_loaded},
            "red_cabir_master_stacks": counts, "capture_forecasts": forecasts,
            "outcome": status, "missing_evidence": missing, "passed": not missing}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--adventure", choices=["Nullkiller2", "HorizonsAI"], default="Nullkiller2")
    parser.add_argument("--combat", choices=["BattleAI", "HorizonsBattleAI"], default="BattleAI")
    parser.add_argument("--leadership", choices=["default", "no", "soft", "hard"], default="hard")
    parser.add_argument("--seed", type=int, default=1337)
    parser.add_argument("--seconds", type=int, default=240)
    args = parser.parse_args()
    if not (0 < args.seed < 2**31 and args.seconds > 0):
        parser.error("Expected positive seed (signed 32-bit) and timeout")
    sys.exit(run(args))
