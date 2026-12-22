"""Run a headless game in which another program plays one seat, or replay such a game.

    seat_bridge.py run --out RUN --snapshot DIR --assets DIR [--seed N] [--days N]
    seat_bridge.py replay --out RUN --of EARLIER_RUN --snapshot DIR --assets DIR

The build must have ENABLE_BRIDGE_AI on. The bridge takes the first seat (red).

RUN/seat     what the player of the seat may see: red.sock and transcript.jsonl.
RUN/private  the game's profile, logs and run.json. Never hand this to the player:
             the logs show what the other seats do.

Play through RUN/seat with seat_client.py, or with a program such as
seat_reference.py. This process owns the game and the connection to it, so single
commands from a shell can take turns; when it ends, the game ends.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import signal
import socket
import subprocess
import sys
import time

SERVER_ERROR = re.compile(r"^\[[^\]]*\] +ERROR +\[runServer\] +\S+ - (.*)$")


def sha256(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def merge(target, patch):
    """RFC 7396: a null in the patch removes the field."""
    if not isinstance(patch, dict):
        return patch
    result = dict(target) if isinstance(target, dict) else {}
    for name, value in patch.items():
        if value is None:
            result.pop(name, None)
        else:
            result[name] = merge(result.get(name), value)
    return result


class Lines:
    """Newline-delimited JSON over a stream socket."""

    def __init__(self, stream):
        self.stream = stream
        self.buffer = b""

    def fileno(self):
        return self.stream.fileno()

    def read(self):
        """Every complete line now available, or None when the other side is gone."""
        try:
            chunk = self.stream.recv(1 << 20)
        except ConnectionError:
            return None
        if not chunk:
            return None
        self.buffer += chunk
        *lines, self.buffer = self.buffer.split(b"\n")
        return lines

    def write(self, value):
        data = value if isinstance(value, bytes) else json.dumps(value, separators=(",", ":")).encode()
        self.stream.sendall(data + b"\n")


class Game:
    """The headless client, started through the project's launcher in a private profile."""

    def __init__(self, options, private):
        self.private = private
        profile = private / "profile"
        config = profile / "config/vcmi"
        config.mkdir(parents=True)
        (profile / ".nh-profile").write_text("New Horizons launcher profile v1\n")
        settings = {"server": {"seed": options["seed"]},
                    "logging": {"console": {"threshold": "debug", "coloredOutputEnabled": False}}}
        (config / "settings.json").write_text(json.dumps(settings))
        self.log = profile / "cache/vcmi/VCMI_Client_log.txt"
        snapshot = Path(options["snapshot"])
        root = Path(__file__).resolve().parents[2]
        command = [str(root / "tools/new-horizons-launch.sh"), "--assets", options["assets"], "--profile", str(profile),
                   "--client", str(snapshot / "new-horizons"), "--resources", str(snapshot), "--",
                   "--headless", "--disable-video", "--savefrequency", "0", "--testmap", options["map"]]
        for name in ["BridgeAI", *options["rivals"]]:
            command += ["--ai", name]
        for name, value in options["match"].items():
            command += [f"--{name}", value]
        environment = {name: os.environ[name] for name in ("HOME", "USER", "LOGNAME") if name in os.environ}
        environment.update(PATH="/usr/bin:/bin", LANG="C.UTF-8", XDG_STATE_HOME=str(private / "state"),
                           SDL_AUDIO_DRIVER="dummy", SDL_AUDIODRIVER="dummy", SDL_VIDEO_DRIVER="dummy",
                           SDL_VIDEODRIVER="dummy", NH_BRIDGE_DIR=str(private),
                           NH_BRIDGE_DECISION_SECONDS=str(options["decision_seconds"]),
                           NH_BRIDGE_TURN_COMMANDS=str(options["turn_commands"]), NH_BRIDGE_ON_LOST=options["on_lost"])
        self.children = {}
        with open(private / "console.log", "xb") as console:
            self.process = subprocess.Popen(command, cwd=private, env=environment, stdin=subprocess.DEVNULL,
                                            stdout=console, stderr=subprocess.STDOUT)

    def track(self, pid=None):
        pid = pid or self.process.pid
        try:
            for word in Path(f"/proc/{pid}/task/{pid}/children").read_text().split():
                child = int(word)
                if child not in self.children:
                    self.children[child] = os.pidfd_open(child)
                self.track(child)
        except (FileNotFoundError, ProcessLookupError):
            pass

    def ended(self):
        return self.process.poll() is not None

    def stop(self):
        self.track()
        for step in (signal.SIGTERM, signal.SIGKILL):
            if self.ended():
                break
            for handle in self.children.values():
                try:
                    signal.pidfd_send_signal(handle, step)
                except ProcessLookupError:
                    pass
            self.process.send_signal(step)
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                continue
        for handle in self.children.values():
            os.close(handle)
        return self.process.returncode

    def log_size(self):
        return self.log.stat().st_size if self.log.exists() else 0

    def complaints(self, since):
        """What the server wrote about a request it has just refused; shown to a person as a chat line."""
        if not self.log.exists():
            return []
        with open(self.log, "rb") as stream:
            stream.seek(since)
            text = stream.read().decode(errors="replace")
        found = [SERVER_ERROR.match(line) for line in text.splitlines()]
        return [match.group(1).strip() for match in found if match][-3:]


class Bridge:
    """Keeps the open decision and the known world, and passes requests on one at a time."""

    def __init__(self, options, out):
        self.options = options
        self.seat, self.private = out / "seat", out / "private"
        out.mkdir(mode=0o700)
        self.seat.mkdir(mode=0o700)
        self.private.mkdir(mode=0o700)
        self.started = time.monotonic()
        self.transcript = open(self.seat / "transcript.jsonl", "x", buffering=1)
        self.selector = selectors.DefaultSelector()
        self.listener = self.listen(self.seat, "red.sock")
        self.game_listener = self.listen(self.private, "game.sock")
        self.selector.register(self.listener, selectors.EVENT_READ, "listen")
        self.selector.register(self.game_listener, selectors.EVENT_READ, "game_listen")
        self.connection = None
        self.world, self.hello, self.decision, self.events = {}, None, None, []
        self.over, self.stopping = None, None
        self.waiting = []   # requests that arrived while no decision was open
        self.running = None  # the request the game is working on
        self.sizes = {}
        self.refusals = {"bridge": 0, "not_sent": 0, "server": 0}
        self.record("runner", {"type": "header", **{name: options[name] for name in
                    ("seed", "map", "rivals", "match", "days", "revision", "client_sha256", "library_sha256",
                     "decision_seconds", "turn_commands")}})
        self.game = Game(options, self.private)

    @staticmethod
    def listen(folder, name):
        # A socket address holds about 107 characters, so bind relative to the folder.
        listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        handle = os.open(folder, os.O_PATH | os.O_DIRECTORY)
        try:
            listener.bind(f"/proc/self/fd/{handle}/{name}")
        finally:
            os.close(handle)
        listener.listen(4)
        return listener

    def record(self, source, line, size=None):
        entry = {"t": round(time.monotonic() - self.started, 3), "from": source}
        if size is not None:
            entry["bytes"] = size
        self.transcript.write(json.dumps({**entry, "line": line}, separators=(",", ":")) + "\n")

    def ask_game(self, line, client):
        if self.decision is not None:
            line.setdefault("id", self.decision["id"])
        self.record("controller", line)
        self.running = {"client": client, "log": self.game.log_size(), "result": None}
        self.connection.write(line)

    def from_game(self, raw):
        line = json.loads(raw)
        kind = line["type"]
        label = kind
        if kind == "decision":
            label = "snapshot" if "observation" in line else "delta"
        elif kind == "answer":
            label = f"ask {line.get('ask')}"
        self.sizes.setdefault(label, []).append(len(raw) + 1)
        if kind == "result" and not line["ok"]:
            self.refusals[line["stage"]] += 1
            if line["stage"] == "server" and self.running:
                line["server_says"] = self.game.complaints(self.running["log"])
        self.record("game", line, len(raw) + 1)
        if kind == "hello":
            self.hello = line
        elif kind == "decision":
            self.decision = line
            if "observation" in line:
                self.world = line["observation"]
            elif "delta" in line:
                self.world = merge(self.world, line["delta"])
            self.events += line["events"]
            if self.options["days"] and line["day"] > self.options["days"]:
                self.stopping = "day_reached"
            if self.running and self.running["result"]:
                self.reply(self.running["result"])
        elif kind == "answer":
            self.reply(line)
        elif kind == "result":
            if line.get("next") == "new_decision":
                self.decision = None
                self.running["result"] = line
            else:
                self.reply(line)
        elif kind in ("game_over", "broken"):
            self.over = line
            self.stopping = kind
        if self.stopping:
            self.finish_requests()

    def view(self, peek=False):
        """What a player of this seat may be told now, with the events since the last call."""
        events = [] if peek else self.events
        if not peek:
            self.events = []
        state = {"events": events}
        if self.over or self.stopping:
            state["over"] = {"reason": self.stopping, **{name: value for name, value in (self.over or {}).items() if name != "events"}}
            state["events"] += (self.over or {}).get("events", [])
        elif self.decision:
            state["decision"] = {name: value for name, value in self.decision.items()
                                 if name in ("id", "kind", "day", "question", "delta", "hash")}
        return state

    def reply(self, result=None, client=None, peek=False, **more):
        client = client or (self.running or {}).get("client")
        if self.running and client is self.running["client"]:
            self.running = None
        if client is None:
            return
        try:
            client.write({**({"result": result} if result else {}), **more, **self.view(peek)})
        except OSError:
            self.drop(client)

    def finish_requests(self):
        if self.running:
            self.reply(self.running["result"])
        for client, _ in self.waiting:
            self.reply(client=client)
        self.waiting = []

    def drop(self, client):
        self.waiting = [entry for entry in self.waiting if entry[0] is not client]
        if self.running and self.running["client"] is client:
            self.running["client"] = None
        try:
            self.selector.unregister(client)
        except (KeyError, ValueError):
            pass
        client.stream.close()

    def from_client(self, client, raw):
        try:
            request = json.loads(raw)
            operation = request["op"]
            line = dict(request["line"]) if operation == "send" else operation
        except (ValueError, KeyError, TypeError):
            self.reply(client=client, problem="a request is {\"op\":\"status\"} or {\"op\":\"send\",\"line\":{...}}")
            return
        if operation not in ("status", "peek", "send"):
            self.reply(client=client, problem=f"unknown operation {operation!r}")
        elif self.stopping:
            self.reply(client=client)
        else:
            self.waiting.append((client, line))

    def serve_waiting(self):
        while self.waiting and self.decision and not self.running and not self.stopping:
            client, line = self.waiting.pop(0)
            if line == "status":
                self.reply(client=client, hello=self.hello, world=self.world)
            elif line == "peek":  # only what is to be decided; keeps the events for the next call
                self.reply(client=client, peek=True)
            else:
                self.ask_game(line, client)

    def step(self, timeout=0.5):
        for key, _ in self.selector.select(timeout):
            if key.data == "listen":
                client = Lines(self.listener.accept()[0])
                self.selector.register(client, selectors.EVENT_READ, "client")
            elif key.data == "game_listen":
                self.connection = Lines(self.game_listener.accept()[0])
                self.selector.unregister(self.game_listener)
                self.selector.register(self.connection, selectors.EVENT_READ, "game")
            else:
                source = key.fileobj
                lines = source.read()
                if lines is None:
                    if key.data == "game":
                        self.selector.unregister(source)
                        self.stopping = self.stopping or "game_closed_the_connection"
                        self.finish_requests()
                    else:
                        self.drop(source)
                    continue
                for raw in lines:
                    if key.data == "game":
                        self.from_game(raw)
                    else:
                        self.from_client(source, raw)
        self.serve_waiting()
        self.game.track()
        if self.game.ended() and not self.stopping:
            self.stopping = "game_exit"
            self.finish_requests()
        if self.options["seconds"] and time.monotonic() - self.started > self.options["seconds"]:
            self.stopping = self.stopping or "wall_clock"
            self.finish_requests()

    def close(self):
        # Give a client that has just been told about the end time to read it.
        exit_code = self.game.stop()
        (self.seat / "red.sock").unlink(missing_ok=True)
        (self.private / "game.sock").unlink(missing_ok=True)
        fallbacks = sum(1 for entry in self.entries() if entry["from"] == "game"
                        for event in entry["line"].get("events", []) if event.get("event") == "decided_by_bridge")
        sizes = {label: {"count": len(values), "mean": round(sum(values) / len(values)), "max": max(values)}
                 for label, values in sorted(self.sizes.items())}
        report = {"ended": self.stopping, "valid": self.stopping in ("day_reached", "game_over") and not fallbacks,
                  "decided_by_bridge": fallbacks, "refusals": self.refusals, "seconds": round(time.monotonic() - self.started, 1),
                  "exit": exit_code, "bytes": sizes, "options": self.options}
        self.record("runner", {"type": "end", "ended": self.stopping})
        self.transcript.close()
        (self.private / "run.json").write_text(json.dumps(report, indent=2) + "\n")
        return report

    def entries(self):
        with open(self.seat / "transcript.jsonl") as stream:
            return [json.loads(line) for line in stream]


def revision_of(library):
    found = re.search(rb"\d+\.\d+\.\d+\.([0-9a-f]{40})", library.read_bytes())
    return found.group(1).decode() if found else "unknown"


def options_from(args):
    snapshot = args.snapshot.resolve(strict=True)
    return {"seed": args.seed, "map": args.map, "rivals": args.rival or ["HorizonsAI", "HorizonsAI"],
            "match": dict(entry.split("=", 1) for entry in args.match), "days": args.days, "seconds": args.seconds,
            "decision_seconds": args.decision_seconds, "turn_commands": args.turn_commands, "on_lost": args.on_lost,
            "snapshot": str(snapshot), "assets": str(args.assets.resolve(strict=True)),
            "revision": revision_of(snapshot / "libvcmi.so"), "client_sha256": sha256(snapshot / "new-horizons"),
            "library_sha256": sha256(snapshot / "libvcmi.so")}


def run(args):
    bridge = Bridge(options_from(args), args.out.absolute())
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    print(f"seat: {bridge.seat}", flush=True)
    try:
        while not bridge.stopping:
            bridge.step()
    finally:
        bridge.stopping = bridge.stopping or "runner_stopped"
        report = bridge.close()
        print(json.dumps({name: report[name] for name in ("ended", "valid", "decided_by_bridge", "refusals", "seconds")}))
    return 0 if report["valid"] else 1


def replay(args):
    """Sends the recorded requests again and stops at the first observation that differs."""
    earlier = args.of / "seat/transcript.jsonl"
    with open(earlier) as stream:
        entries = [json.loads(line) for line in stream]
    header = entries[0]["line"]
    args.seed, args.map, args.rival, args.days = header["seed"], header["map"], header["rivals"], 0
    args.match = [f"{name}={value}" for name, value in header["match"].items()]
    options = options_from(args)
    for name in ("client_sha256", "library_sha256"):
        if options[name] != header[name]:
            print(f"warning: {name} differs from the recorded game", flush=True)
    requests = [entry["line"] for entry in entries if entry["from"] == "controller"]
    hashes = {entry["line"]["id"]: (entry["line"]["hash"], entry["line"]["day"]) for entry in entries
              if entry["from"] == "game" and entry["line"]["type"] == "decision"}
    bridge = Bridge(options, args.out.absolute())
    matched, difference, checked = 0, None, 0
    try:
        while not bridge.stopping and not difference:
            bridge.step(0.05)
            decision = bridge.decision
            if not decision or bridge.running:
                continue
            number = decision["id"]
            if number > checked:
                expected = hashes.get(number)
                if expected is None:
                    break
                checked = number
                if expected[0] != decision["hash"]:
                    difference = {"decision": number, "day": decision["day"], "recorded_day": expected[1]}
                    break
                matched += 1
            if not requests:
                break
            if requests[0].get("id") != number:
                difference = {"decision": number, "day": decision["day"], "next_request_is_for": requests[0].get("id")}
                break
            bridge.ask_game(requests.pop(0), None)
    finally:
        bridge.stopping = bridge.stopping or ("diverged" if difference else "replayed")
        bridge.close()
    print(json.dumps({"decisions_recorded": len(hashes), "decisions_equal": matched, "last_day": (bridge.decision or {}).get("day"),
                      "difference": difference, "ended": bridge.stopping}))
    return 1 if difference or matched < len(hashes) else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    modes = parser.add_subparsers(dest="mode", required=True)
    for name, action in (("run", run), ("replay", replay)):
        mode = modes.add_parser(name)
        mode.set_defaults(action=action)
        mode.add_argument("--out", type=Path, required=True, help="new folder for this game")
        mode.add_argument("--snapshot", type=Path, required=True, help="folder with new-horizons, libvcmi.so and the resources")
        mode.add_argument("--assets", type=Path, required=True, help="folder with the original game data")
        mode.add_argument("--seconds", type=int, default=0, help="end the game after this wall-clock time")
        mode.add_argument("--decision-seconds", type=int, default=3600, help="time for one decision before the default is taken")
        mode.add_argument("--turn-commands", type=int, default=512)
        mode.add_argument("--on-lost", choices=("abort", "end_turn"), default="abort")
        if name == "run":
            mode.add_argument("--seed", type=int, default=196)
            mode.add_argument("--map", default="Maps/All for One.h3m")
            mode.add_argument("--days", type=int, default=0, help="end after this day; 0 plays to the end")
            mode.add_argument("--rival", action="append", help="controller of the next seat; repeat (default: HorizonsAI twice)")
            mode.add_argument("--match", action="append", default=[], metavar="OPTION=VALUE",
                              help="match option of the client, such as leadership-mode=soft or caravans=off")
        else:
            mode.add_argument("--of", type=Path, required=True, help="folder of the recorded game")
    args = parser.parse_args()
    raise SystemExit(args.action(args))


if __name__ == "__main__":
    main()
