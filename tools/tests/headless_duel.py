"""Run one authored, adventure-independent battle on the mixed native Linux client."""
import argparse
import collections
import fcntl
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time


COLORS = ("red", "blue")
CONTROLLERS = ("BattleAI", "HorizonsBattleAI")


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def key(identifier):
    return identifier.removeprefix("core:")


def battle_receipt(log, case, selected):
    if "Loading mod: OK (new-horizons)" not in log:
        raise ValueError("missing New Horizons content load receipt")
    rng = re.findall(r"Using random seed: (-?\d+)", log)
    if len(rng) != 1:
        raise ValueError("missing or ambiguous seeded world RNG receipt")
    starts = re.findall(r"Duel start (\d+) terrain (\S+) battlefield (\S+)", log)
    if len(starts) != 1:
        raise ValueError(f"expected one native encounter, observed {len(starts)}")
    bid, terrain, field = starts[0]
    if key(terrain) != key(case["terrain"]):
        raise ValueError(f"expected terrain {case['terrain']}, observed {terrain}")
    chosen = re.findall(rf"Battle {bid} player (red|blue) uses (\w+)", log)
    if len(chosen) != 2 or dict(chosen) != selected:
        raise ValueError(f"controller selection disagrees: {chosen}")
    factories = collections.Counter(re.findall(r"Creating battle AI (\w+)", log))
    if any(not factories[controller] for controller in selected.values()):
        raise ValueError(f"missing native factory construction: {factories}")
    winners = re.findall(rf"Battle {bid} at .*? ended with winner (red|blue|draw)", log)
    ends = re.findall(rf"Duel end {bid} (\d+) (\d+)", log)
    if len(winners) != 1 or len(ends) != 1:
        raise ValueError("missing or ambiguous authoritative terminal receipt")
    sides = {}
    stacks = re.findall(rf"Duel stack {bid} (red|blue) (\d+) (\d+) (\S+) (\d+) (\d+)", log)
    machines = re.findall(rf"Duel machine {bid} (red|blue) (\d+) (\S+) (mach[23]) (\S+)", log)
    treatments = re.findall(rf"Duel tent {bid} (red|blue) (\d+)((?: -?\d+@-?\d+)*)", log)
    surviving = {int(uid): int(n) for uid, n in re.findall(rf"Duel survivor {bid} (\d+) (\d+)", log)}
    actions = re.findall(rf"Duel action {bid} (red|blue) (\d+)", log)
    if not actions:
        raise ValueError("no authoritative action receipts")
    for color, authored in zip(COLORS, case["sides"]):
        before = []
        after = []
        for owner, uid, slot, creature, count, value in stacks:
            if owner != color:
                continue
            initial = dict(unit=int(uid), slot=int(slot), type=creature, count=int(count), ai_value=int(value))
            before.append(initial)
            after.append({**initial, "count": surviving.get(int(uid), 0)})
        observed = [(key(s["type"]), s["count"]) for s in sorted(before, key=lambda s: s["slot"])]
        expected = [(key(s["type"]), s["amount"]) for s in authored["army"]]
        if observed != expected:
            raise ValueError(f"{color} native starting army {observed} differs from authored {expected}")
        deployed = {}
        for owner, uid, creature, slot, artifact in machines:
            if owner == color:
                if slot in deployed:
                    raise ValueError(f"{color} duplicate machine in {slot}")
                deployed[slot] = dict(unit=int(uid), creature=creature, artifact=artifact)
        for slot, artifact in authored.get("artifacts", {}).items():
            if slot in ("mach2", "mach3") and key(deployed.get(slot, {}).get("artifact", "")) != key(artifact):
                raise ValueError(f"{color} expected {slot}={artifact}, observed {deployed.get(slot)}")
        tent_actions = []
        for owner, uid, targets in treatments:
            if owner == color:
                coordinates = [dict(unit=int(u), hex=int(h)) for u, h in re.findall(r"(-?\d+)@(-?\d+)", targets)]
                tent_actions.append(dict(unit=int(uid), targets=coordinates))
        initial_value = sum(s["ai_value"] * s["count"] for s in before)
        remaining = sum(s["ai_value"] * s["count"] for s in after)
        if initial_value <= 0:
            raise ValueError(f"{color} has no starting army value")
        by_kind = collections.Counter(kind for owner, kind in actions if owner == color)
        sides[color] = dict(before=before, after=after, machines=deployed, tent_actions=tent_actions,
                            actions=sum(by_kind.values()), action_types=dict(by_kind),
                            initial_value=initial_value, remaining_value=remaining, remaining_fraction=remaining/initial_value)
    return dict(winner=winners[0], rounds=int(ends[0][0]), engine_result_type=int(ends[0][1]), initial_rng_draw=int(rng[0]),
                terrain=terrain, battlefield=field, controllers=dict(chosen), sides=sides)


def run_one(client, data, case, seed, red_ai, blue_ai, output_dir, timeout_s, map_writer, cache_home=None):
    client, data, root = Path(client).resolve(strict=True), Path(data).resolve(strict=True), Path(output_dir).resolve()
    root.mkdir(parents=True, exist_ok=False)
    selected = dict(zip(COLORS, (red_ai, blue_ai)))
    receipt = dict(scenario=case["id"], seed=seed, controllers=selected, winner=None, sides={}, rounds=None,
                   horizons_seat=next((c for c in COLORS if selected[c] == "HorizonsBattleAI"), None),
                   status="invalid", output_dir=str(root))
    started = time.monotonic()
    try:
        if sys.platform != "linux" or set(selected.values()) - set(CONTROLLERS) or not 0 < seed < 2**31:
            raise ValueError("requires Linux, supported combat controllers and a positive signed seed")
        if timeout_s <= 0:
            raise ValueError("timeout must be positive")
        cache = Path(cache_home or os.environ.get("NH_DUEL_CACHE_HOME", root / "cache")).resolve()
        cache.mkdir(parents=True, exist_ok=True)
        with (cache / ".duel-worker.lock").open("a") as worker:
            fcntl.flock(worker, fcntl.LOCK_EX | fcntl.LOCK_NB)
            maps = root / "data/vcmi/Maps"
            maps.mkdir(parents=True)
            (maps.parent / "Data").symlink_to(data, target_is_directory=True)
            case_file = maps / "duel.vmap"
            map_writer(case_file, case)
            receipt["map_sha256"] = sha256(case_file)
            receipt["client_sha256"] = sha256(client)
            receipt["library_sha256"] = sha256(client.parent / "libvcmi.so")
            config = root / "config/vcmi"
            config.mkdir(parents=True)
            (config / "modSettings.json").write_text(json.dumps({"activePreset": "default", "presets": {
                "default": {"mods": ["vcmi", "core", "new-horizons"], "settings": {}}}}))
            (config / "settings.json").write_text(json.dumps({"server": {"seed": seed}, "logging": {
                "console": {"threshold": "debug", "coloredOutputEnabled": False},
                "loggers": [{"domain": "global", "level": "info"}, {"domain": "network", "level": "debug"}]}}))
            env = dict(os.environ, HOME=str(root), XDG_DATA_HOME=str(root / "data"), XDG_CONFIG_HOME=str(root / "config"),
                       XDG_CACHE_HOME=str(cache), XDG_STATE_HOME=str(root / "state"), LD_LIBRARY_PATH=str(client.parent),
                       DISPLAY="", WAYLAND_DISPLAY="", SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy",
                       SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
            command = ["/usr/bin/prlimit", "--core=0", "--", str(client), "--headless", "--disable-video",
                       "--savefrequency", "0", "--testmap", "Maps/duel.vmap", "--ai", "HorizonsAI",
                       "--ai", "HorizonsAI", "--battle-ai", red_ai, "--battle-ai", blue_ai]
            receipt["command"] = command
            log = root / "console.log"
            with log.open("wb") as stream, log.open(errors="replace") as monitor:
                process = subprocess.Popen(command, cwd=client.parent, env=env, stdout=stream,
                                           stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True)
                deadline = time.monotonic() + timeout_s
                try:
                    while process.poll() is None:
                        content = monitor.read()
                        if re.search(r"Failed to (?:start|launch) game|Unavailable controller|unrecognised option", content):
                            raise ValueError("native game failed to start; see console.log")
                        if time.monotonic() >= deadline:
                            receipt["status"] = "timeout"
                            raise TimeoutError("native process exceeded deadline")
                        time.sleep(0.15)
                finally:
                    if process.poll() is None:
                        os.killpg(process.pid, signal.SIGTERM)
                        try:
                            process.wait(timeout=3)
                        except subprocess.TimeoutExpired:
                            os.killpg(process.pid, signal.SIGKILL)
                            process.wait()
                    receipt["exit_code"] = process.returncode
            if process.returncode != 0:
                raise ValueError(f"native process exited {process.returncode}")
            receipt.update(battle_receipt(log.read_text(errors="replace"), case, selected))
            receipt["status"] = "completed"
    except (OSError, ValueError, TimeoutError) as error:
        receipt["reason"] = str(error)
    receipt["elapsed_s"] = round(time.monotonic() - started, 3)
    (root / "result.json").write_text(json.dumps(receipt, indent=2) + "\n")
    return receipt


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("client", "data", "suite", "map-writer", "output"):
        parser.add_argument("--" + flag, required=True, type=Path)
    parser.add_argument("--id", required=True)
    parser.add_argument("--seed", required=True, type=int)
    parser.add_argument("--red-ai", required=True, choices=CONTROLLERS)
    parser.add_argument("--blue-ai", required=True, choices=CONTROLLERS)
    parser.add_argument("--seconds", type=int, default=120)
    args = parser.parse_args()
    module = importlib.util.spec_from_file_location("duel_map", args.map_writer)
    writer = importlib.util.module_from_spec(module)
    module.loader.exec_module(writer)
    scenario = next(row for row in json.loads(args.suite.read_text()) if row["id"] == args.id)
    outcome = run_one(args.client, args.data, scenario, args.seed, args.red_ai, args.blue_ai,
                      args.output, args.seconds, writer.write_map)
    print(json.dumps(outcome))
    sys.exit(0 if outcome["status"] == "completed" else 1)
