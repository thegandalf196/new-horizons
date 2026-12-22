"""Run a two-player capital conquest game with independent player/controller receipts.

Linux / WSL. Positional arguments are the staged Linux client, Heroes III Data
directory and a fresh output directory. --mirror swaps the player colors assigned
to the two physical starts. --red and --blue accept an adventure and combat AI.
--defaults tests the built-in controllers without AI overrides. Current clients
take other controllers only from the command line; the ai settings written here
matter only to clients that predate --neutral-battle-ai.
"""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time

from capital_match_fixture import make_capital_map
from guarded_mines_match import client_receipt, controller_overrides, sha256
from horizons_trace import accepted_actions, battle_receipts, movement_receipt, server_movement_receipt


def stage(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    maps = out / "data/vcmi/Maps"
    maps.mkdir(parents=True)
    (maps.parent / "Data").symlink_to(args.data.resolve(strict=True), target_is_directory=True)
    path = maps / "capital-match.vmap"
    make_capital_map(path, args.scenario, args.mirror)
    cfg = out / "config/vcmi"
    cfg.mkdir(parents=True)
    (cfg / "modSettings.json").write_text(json.dumps({"activePreset": "default", "presets": {
        "default": {"mods": ["vcmi", "core", "new-horizons"], "settings": {}}
    }}))
    settings = {
        # The movement and packet counts below come from trace lines, which the game leaves out by default.
        "logging": {"console": {"threshold": "debug", "coloredOutputEnabled": False},
                    "loggers": [{"domain": "global", "level": "trace"}, {"domain": "rng", "level": "info"},
                                {"domain": "ai", "level": "trace"}]},
        "server": {"seed": args.seed},
    }
    if not args.defaults:
        settings["ai"] = {"adventureEnemyAI": args.red[0], "adventureAlliedAI": args.red[0],
                          "combatEnemyAI": args.red[1], "combatAlliedAI": args.red[1],
                          "combatNeutralAI": args.neutral, "quickCombatAI": args.neutral}
    (cfg / "settings.json").write_text(json.dumps(settings))
    return out, path


def isolated_env(out):
    return dict(os.environ, XDG_DATA_HOME=str(out / "data"), XDG_CONFIG_HOME=str(out / "config"),
                XDG_CACHE_HOME=str(out / "cache"), SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                SDL_VIDEODRIVER="dummy", SDL_VIDEO_DRIVER="dummy", DISPLAY="", WAYLAND_DISPLAY="")


def play(command, out, timeout, days):
    env = isolated_env(out)
    log = out / "console.log"
    completed = {"red": 0, "blue": 0}
    with log.open("wb") as writer, log.open(errors="replace") as reader:
        proc = subprocess.Popen(command, cwd=Path(command[0]).parent, env=env, stdin=subprocess.DEVNULL,
                                stdout=writer, stderr=subprocess.STDOUT, start_new_session=True)
        deadline = time.monotonic() + timeout
        try:
            while time.monotonic() < deadline:
                for line in reader:
                    if "Failed to launch game:" in line or "Failure during parsing command-line options:" in line:
                        return "launch_failed"
                    if "Red player won. Ending game." in line:
                        return "red"
                    if "Red player lost. Ending game." in line:
                        return "blue"
                    if match := re.search(r"Server ends turn of (red|blue)", line):
                        completed[match[1]] += 1
                        if min(completed.values()) >= days:
                            return "day_limit"
                if proc.poll() is not None:
                    return "exit_" + str(proc.returncode)
                time.sleep(0.15)
            return "timeout"
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()


def summarize(args, out, path, status):
    log = (out / "console.log").read_text(errors="replace")
    def matches(pattern):
        return re.findall(pattern, log)

    adventures = dict(matches(r"Player (red|blue) will be lead by (\w+)"))
    participants = {}
    for bid, color in matches(r"Battle (\d+) started for player (red|blue|neutral)"):
        if color != "neutral":  # The neutral callback also receives player-vs-player battles.
            participants.setdefault(int(bid), set()).add(color)
    combat_sides = {}
    for bid, color, choice in matches(r"Battle (\d+) player (red|blue) uses (\w+)"):
        combat_sides.setdefault(int(bid), {})[color] = choice
    resolved = battle_receipts(log)
    movements = movement_receipt(log)
    battles = [{"id": bid, "players": sorted(colors), "controllers": combat_sides.get(bid, {}),
                **resolved.get(bid, {})}
               for bid, colors in sorted(participants.items())]
    combat_factories = matches(r"Creating battle AI (\w+)")
    turns = {color: log.count("Server ends turn of " + color) for color in ("red", "blue")}
    terminal = matches(r"Red player (won|lost)\. Ending game\.")
    server_log = out / "cache/vcmi/VCMI_Client_log.txt"
    server_edges = server_movement_receipt(server_log)
    # Count one authoritative application per packet; network send/receive traces repeat it.
    applied = Counter()
    if server_log.is_file():
        packet = re.compile(r"\[runServer\].*Applied on gameState\(\): \d+(\w+)")
        with server_log.open(errors="replace") as stream:
            for line in stream:
                if match := packet.search(line):
                    applied[match[1]] += 1
    evidence_packets = ("BattleAttack", "BattleStackMoved", "BattleSpellCast", "BattleHeroOrderStateChanged",
                        "GovernorProjectChanged", "GovernorResearchChanged", "SetNewHorizonsSpellPractice",
                        "HeroVisitCastle", "HeroRecruited", "RebalanceStacks", "PlayerEndsGame")
    requested = {"red": args.red, "blue": args.blue}
    evidence = {
        "correct adventures": all(adventures.get(k) == expected[0] for k, expected in requested.items()),
        "combat factories created": all(expected[1] in combat_factories for expected in requested.values()),
        "New Horizons loaded": "Loading mod: OK (new-horizons)" in log,
        "seed and map loaded": re.search(r'"seed"\s*:\s*' + str(args.seed) + r'\b', log) and "Map loaded!" in log,
        "requested Leadership mode": "Leadership mode: " + args.leadership in log,
        "requested Governor setting": "Governors: " + args.governors in log,
        "requested Day's March setting": "Day's March: " + args.march in log,
        "red and blue fought each other": any({"red", "blue"} <= colors for colors in participants.values()),
        "terminal outcome": status in ("red", "blue") and bool(terminal),
        "authoritative battle attack and game end": applied["BattleAttack"] > 0 and applied["PlayerEndsGame"] > 0,
    }
    if args.red == args.blue == ["HorizonsAI", "HorizonsBattleAI"] and args.neutral == "HorizonsBattleAI":
        evidence["independent battle factories only"] = set(combat_factories) == {"HorizonsBattleAI"}
    if args.defaults:
        expected = {"adventureEnemyAI": "HorizonsAI", "adventureAlliedAI": "HorizonsAI",
                    "combatEnemyAI": "HorizonsBattleAI", "combatAlliedAI": "HorizonsBattleAI",
                    "combatNeutralAI": "HorizonsBattleAI", "quickCombatAI": "HorizonsBattleAI"}
        evidence["packaged player and neutral defaults observed"] = all(
            re.search(r'"' + setting + r'"\s*:\s*"' + controller + r'"', log)
            for setting, controller in expected.items())
        evidence["neutral battle interface created"] = bool(combat_factories) and combat_factories[0] == args.neutral
    if any(pair[0] == "HorizonsAI" for pair in requested.values()):
        evidence["no confirmed same-day independent ABAB"] = not movements["same_day_abab"] and not any(
            requested[loop["player"]][0] == "HorizonsAI" for loop in server_edges["same_day_abab"])
    if args.defaults or args.red != args.blue or combat_sides:
        evidence["per-color combat controller assignments"] = bool(battles) and all(
            battle["controllers"].get(color) == requested[color][1]
            for battle in battles for color in battle["players"]
        )
    startup = matches(r"Starting New Horizons client \(VCMI ([^ ]+) engine\)")
    initial_draw = matches(r"Using random seed: (-?\d+)")
    missing = [name for name, value in evidence.items() if not value]
    return {"scenario": args.scenario, "west_player": "blue" if args.mirror else "red",
            "seed": args.seed, "initial_rng_draw": int(initial_draw[0]) if initial_draw else None,
            "leadership": args.leadership, "governors": args.governors, "days_march": args.march,
            "governor_projects_commissioned": len(matches(r"Governor project commissioned day=")),
            "governor_projects_completed": len(matches(r"Governor project completed day=")),
            "days_march_troop_transfer_messages": len(matches(r"Day's March: hero\.[^\n]+ took a stack")),
            "authoritative_packets": {name: applied[name] for name in evidence_packets},
            "requested": requested, "using_packaged_defaults": args.defaults,
            "adventures_observed": adventures, "movement_receipt": movements,
            "server_anchor_movement": server_edges, "accepted_independent_actions": accepted_actions(log),
            "combat_factories": combat_factories, "battles": battles, "completed_turns": turns,
            "result": status, "terminal_day": min(turns.values()) + 1 if status in ("red", "blue") else None,
            "engine": startup[0] if startup else None, "map_sha256": sha256(path),
            "missing_evidence": missing, "passed": not missing}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--scenario", choices=["frontier", "relief", "fog"], default="frontier")
    parser.add_argument("--mirror", action="store_true")
    parser.add_argument("--seed", type=int, default=1337)
    parser.add_argument("--days", type=int, default=28)
    parser.add_argument("--seconds", type=int, default=600)
    parser.add_argument("--leadership", choices=["no", "soft", "hard"], default="hard")
    parser.add_argument("--governors", choices=["on", "off"], default="on")
    parser.add_argument("--march", choices=["on", "off"], default="on")
    parser.add_argument("--red", nargs=2, default=["HorizonsAI", "HorizonsBattleAI"], metavar=("ADVENTURE", "COMBAT"))
    parser.add_argument("--blue", nargs=2, default=["HorizonsAI", "HorizonsBattleAI"], metavar=("ADVENTURE", "COMBAT"))
    parser.add_argument("--neutral", default="HorizonsBattleAI")
    parser.add_argument("--defaults", action="store_true",
                        help="Verify the packaged Horizons controller defaults without AI overrides")
    args = parser.parse_args()
    if args.defaults and (args.red != ["HorizonsAI", "HorizonsBattleAI"] or args.blue != args.red
                          or args.neutral != "HorizonsBattleAI"):
        parser.error("--defaults requires the HorizonsAI / HorizonsBattleAI pair and HorizonsBattleAI neutral")
    if not sys.platform.startswith("linux") or not 0 < args.seed < 2**31 or min(args.days, args.seconds) < 1:
        parser.error("Requires Linux and a positive seed, turn limit and timeout")
    client = args.client.resolve(strict=True)
    binary = client_receipt(client)
    out, path = stage(args)
    command = [str(client), "--headless", "--disable-video", "--savefrequency", "0",
               "--testmap", "Maps/capital-match.vmap", "--leadership-mode", args.leadership,
               "--governors", args.governors, "--days-march", args.march]
    if not args.defaults:
        overrides = controller_overrides(client, isolated_env(out), [args.red[0], args.blue[0]],
                                         [args.red[1], args.blue[1]], args.neutral)
        if overrides is not None:
            command += overrides
        elif args.red != args.blue or args.red[1] != args.neutral:
            command += ["--ai", args.red[0], "--ai", args.blue[0],
                        "--battle-ai", args.red[1], "--battle-ai", args.blue[1]]
    status = play(command, out, args.seconds, args.days)
    result = summarize(args, out, path, status)
    result.update(binary)
    (out / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
