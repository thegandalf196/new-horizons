"""Play one headless AI-only match on a real map and report each player's standing.

Linux. Controllers are ADVENTURE:BATTLE pairs (for example HorizonsAI:HorizonsBattleAI
Nullkiller2:BattleAI) indexed by player colour: red, blue, tan, green, orange, purple,
teal, pink. Give one for every colour up to the last one the map uses. The match stops
when red wins or loses (the headless client ends a test game only then) or when the
requested day has been recorded. Standings come from the engine's per-day "Standing"
log lines and are also summed per adventure controller, so play each map twice with
the controllers' seats exchanged.
"""

import argparse
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time

COLORS = ("red", "blue", "tan", "green", "orange", "purple", "teal", "pink")
STANDING = re.compile(r"Standing day=(\d+) player=(\w+) status=(-?\d+) towns=(\d+) heroes=(\d+) army=(-?\d+) "
                      r"level=(\d+) experience=(-?\d+) income=(-?\d+) explored=(\d+)")
FIELDS = ("day", "player", "status", "towns", "heroes", "army", "level", "experience", "income", "explored")


def standings(log):
    """Latest standing of every player, and the standing of each at every recorded day."""
    days = {}
    for match in STANDING.finditer(log):
        row = {name: (value if name == "player" else int(value)) for name, value in zip(FIELDS, match.groups())}
        days.setdefault(row["day"], {})[row["player"]] = row
    return days


def alive(row):
    return row["status"] != 1 and bool(row["towns"] or row["heroes"])


def by_controller(final, led):
    """Sum the final standing of the seats each adventure controller played."""
    totals = {}
    for color, row in final.items():
        total = totals.setdefault(led.get(color, "?"), dict(seats=0, alive=0, towns=0, heroes=0, army=0,
                                                              level=0, experience=0, income=0))
        total["seats"] += 1
        total["alive"] += alive(row)
        for name in ("towns", "heroes", "army", "experience", "income"):
            total[name] += row[name] if alive(row) else 0
        total["level"] = max(total["level"], row["level"] if alive(row) else 0)
    return totals


def decide(totals):
    """The only controller with a surviving seat, else None."""
    surviving = [name for name, total in totals.items() if total["alive"]]
    return surviving[0] if len(surviving) == 1 and len(totals) > 1 else None


def play(command, env, log_path, seconds, days):
    started = time.monotonic()
    with log_path.open("wb") as writer, log_path.open(errors="replace") as reader:
        process = subprocess.Popen(command, cwd=Path(command[0]).parent, env=env, stdin=subprocess.DEVNULL,
                                   stdout=writer, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            while time.monotonic() - started < seconds:
                for line in reader:
                    if "Failed to launch game" in line or "Unavailable controller" in line:
                        return "launch_failed", None
                    if match := re.search(r"Red player (won|lost)\. Ending game\.", line):
                        return "finished", match[1]
                    if (match := STANDING.search(line)) and int(match[1]) >= days:
                        time.sleep(0.5)  # let the remaining players' lines of that day arrive
                        return "day_limit", None
                if process.poll() is not None:
                    return f"exit_{process.returncode}", None
                time.sleep(0.2)
            return "timeout", None
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGTERM)
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()


def run(args):
    client, data, game_map = (path.resolve(strict=True) for path in (args.client, args.data, args.map))
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    pairs = [pair.split(":") for pair in args.controllers]
    if any(len(pair) != 2 for pair in pairs):
        raise SystemExit("Each controller is ADVENTURE:BATTLE")
    maps = out / "data/vcmi/Maps"
    maps.mkdir(parents=True)
    (maps.parent / "Data").symlink_to(data, target_is_directory=True)
    (maps / ("match" + game_map.suffix)).symlink_to(game_map)
    config = out / "config/vcmi"
    config.mkdir(parents=True)
    (config / "modSettings.json").write_text(json.dumps({"activePreset": "default", "presets": {
        "default": {"mods": ["vcmi", "core", "new-horizons"], "settings": {}}}}))
    (config / "settings.json").write_text(json.dumps({"server": {"seed": args.seed}, "logging": {
        "console": {"threshold": "debug", "coloredOutputEnabled": False},
        "loggers": [{"domain": "global", "level": "trace" if args.trace else "debug"}, {"domain": "ai", "level": "trace" if args.trace else "info"},
                    {"domain": "network", "level": "trace" if args.trace else "debug"}, {"domain": "bonus", "level": "info"}]}}))
    cache = (args.cache or out / "cache").resolve()
    cache.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, HOME=str(out), XDG_DATA_HOME=str(out / "data"), XDG_CONFIG_HOME=str(out / "config"),
               XDG_CACHE_HOME=str(cache), XDG_STATE_HOME=str(out / "state"), LD_LIBRARY_PATH=str(client.parent),
               DISPLAY="", WAYLAND_DISPLAY="", SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
               SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
    command = ["/usr/bin/prlimit", "--core=0", "--", str(client), "--headless", "--disable-video",
               "--savefrequency", "0", "--testmap", "Maps/match" + game_map.suffix]
    for adventure, _ in pairs:
        command += ["--ai", adventure]
    for _, battle in pairs:
        command += ["--battle-ai", battle]
    command += ["--neutral-battle-ai", args.neutral]
    started = time.monotonic()
    status, terminal = play(command, env, out / "console.log", args.seconds, args.days)
    elapsed = time.monotonic() - started
    log = (out / "console.log").read_text(errors="replace")
    by_day = standings(log)
    last = max(by_day, default=0)
    final = {}
    for day in sorted(by_day):
        final.update(by_day[day])
    led = dict(re.findall(r"Player (\w+) will be lead by (\w+)", log))
    seats = [color for color in COLORS if color in led]
    requested = dict(zip(COLORS, pairs))
    totals = by_controller({color: final[color] for color in seats if color in final}, led)
    errors = [line for line in log.splitlines() if re.search(r"\bERROR\b|Disaster|Segmentation", line)
              and "Failed to load map format support" not in line]
    result = {"map": game_map.name, "seed": args.seed, "days_requested": args.days, "status": status,
              "red_terminal": terminal, "winner": decide(totals), "last_day": last,
              "controllers": {color: ":".join(requested[color]) for color in seats if color in requested},
              "adventures_observed": {color: led.get(color) for color in seats},
              "by_controller": totals, "final": {color: final.get(color) for color in seats},
              "checkpoints": {str(day): by_day[day] for day in sorted(by_day) if day % 7 == 0},
              "elapsed_s": round(elapsed, 1), "errors": len(errors), "first_errors": errors[:5],
              "valid": status in ("finished", "day_limit") and
                       all(color in requested and led[color] == requested[color][0] for color in seats)}
    (out / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("map", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--controllers", nargs="+", required=True, metavar="ADVENTURE:BATTLE")
    parser.add_argument("--neutral", default="HorizonsBattleAI")
    parser.add_argument("--seed", type=int, default=1337)
    parser.add_argument("--days", type=int, default=56)
    parser.add_argument("--seconds", type=int, default=900)
    parser.add_argument("--trace", action="store_true", help="Log the adventure controllers' decisions")
    parser.add_argument("--cache", type=Path, help="Private disk cache reused by one match at a time")
    arguments = parser.parse_args()
    if sys.platform != "linux" or not 0 < arguments.seed < 2**31 or min(arguments.days, arguments.seconds) < 1:
        parser.error("Requires Linux and a positive seed, day limit and timeout")
    outcome = run(arguments)
    print(json.dumps({key: outcome[key] for key in ("map", "seed", "status", "winner", "last_day", "by_controller", "elapsed_s", "errors")}))
    sys.exit(0 if outcome["valid"] else 1)
