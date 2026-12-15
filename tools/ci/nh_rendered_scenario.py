# SPDX-License-Identifier: GPL-2.0-or-later
"""Native Linux validation driver for a red human scenario at 1280x720.

Supply this script to linux_playable_snapshot.py validate in a scratch store.
The caller owns a guarded background :191 Xvfb and its XAUTHORITY. The driver
stays in the validator's process group and uses the private launch/input helpers.
Use a fresh disposable profile and an asset directory containing the scenario.
A successful validate promotes the candidate in that store.
"""
import argparse
import json
import os
from pathlib import Path
import re
import runpy
import signal
import subprocess
import sys
import time

CI = Path(__file__).resolve().parent
HELPERS = CI.parent / "tests"
LAUNCH = HELPERS / "nh-private-launch.py"
INPUT = HELPERS / "nh-private-input.py"
CLIENT_ARGS = ("--disable-video", "--savefrequency", "0")
DISPLAY_ENV = {"DISPLAY": ":191", "SDL_VIDEODRIVER": "x11", "SDL_VIDEO_DRIVER": "x11",
               "SDL_AUDIODRIVER": "dummy", "SDL_AUDIO_DRIVER": "dummy",
               "DBUS_SESSION_BUS_ADDRESS": "disabled:"}
REDRAW = "totalRedraw requested!"
READY = ("All game content loaded", r"loading \./config/mainmenu\.json", REDRAW)
SHUTDOWN = ("Main loop termination requested", r"Client stopped\.", r"Ending\.\.\.")


def route(map_uri):
    # Button traces record the widget's top left, not the point clicked.
    def button(origin, owner, *effects):
        return (f"Button clicked at {origin}", rf"Parent is\d*{owner} at \d+x\d+", *effects)

    return (
        ("New Game", (882, 133), button("780x70", "CMenuEntry")),
        ("Single Scenario", (882, 133), button("785x64", "CMenuEntry",
                                               r"Parsing \d+ maps took \d+ ms", REDRAW)),
        ("Begin", (751, 615), button("670x595", "CLobbyScreen", "Open map file: " + re.escape(map_uri),
                                    "Map loaded!", "Server gives turn to red", REDRAW)),
        ("End Turn", (1191, 404), button("1159x388", "AdventureMapInterface", "Server ends turn of red",
                                        "Server gives turn to red", REDRAW)),
        ("System Options", (1207, 308), button("1191x292", "AdventureMapInterface",
                                               "Building widget with name quitButton", REDRAW)),
        ("Quit", (770, 548), button("720x523", "SettingsMainWindow", REDRAW)),
        ("Yes", (600, 410), button("567x395", "CInfoWindow", *SHUTDOWN[:2])),
    )


def ordered(text, patterns):
    """Return only the matched witnesses, never raw log lines or profile paths."""
    evidence = []
    offset = 0
    for pattern in patterns:
        match = re.compile(pattern + r"\r?$", re.MULTILINE).search(text, offset)
        if not match:
            return None
        evidence.append(match.group().rstrip())
        offset = match.end()
    return evidence


def selected_snapshot(requested):
    root = Path(os.environ.get("NH_VALIDATION_SNAPSHOT", ""))
    digest = os.environ.get("NH_VALIDATION_SNAPSHOT_SHA256", "")
    if (not root.is_absolute() or root != root.resolve() or not re.fullmatch("[a-f0-9]{64}", digest)
            or (requested is not None and requested != root)):
        raise ValueError("Expected the exact candidate and digest supplied by validate")
    sys.path.insert(0, str(CI))
    from linux_playable_snapshot import verify_snapshot
    files = verify_snapshot(root, expected_digest=digest)["files"]
    client, = (root / name for name in ("new-horizons", "vcmiclient") if name in files)
    return client, digest


def prepare_profile(profile, map_uri):
    if profile.exists():
        if profile.stat().st_uid != os.getuid() or profile.stat().st_mode & 0o077 or any(profile.iterdir()):
            raise ValueError("Expected an empty private profile")
    else:
        profile.mkdir(mode=0o700)
    settings = {
        "video": {"resolution": {"width": 1280, "height": 720, "scaling": 100},
                  "fullscreen": False, "realFullscreen": False, "driver": "software", "showIntro": False},
        "general": {"playerName": "Player", "lastMap": map_uri, "updateChecks": False},
        "adventure": {"heroReminder": False, "stewardReminder": False},
        "logging": {"console": {"threshold": "debug", "coloredOutputEnabled": False}},
        "server": {"seed": 7331},
    }
    (profile / ".nh-profile").write_text("New Horizons launcher profile v1\n")
    config = profile / "config/vcmi"
    config.mkdir(parents=True)
    (config / "settings.json").write_text(json.dumps(settings) + "\n")
    env = dict(DISPLAY_ENV, PATH=os.environ["PATH"], LC_ALL="C.UTF-8", XAUTHORITY=os.environ["XAUTHORITY"],
               LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", LP_NUM_THREADS="2")
    for variable, suffix in (("HOME", "home"), ("XDG_DATA_HOME", "data"), ("XDG_CONFIG_HOME", "config"),
                             ("XDG_CACHE_HOME", "cache"), ("XDG_STATE_HOME", "state"), ("XDG_RUNTIME_DIR", "xdg"),
                             ("XDG_CONFIG_DIRS", "config-dirs"), ("XDG_DATA_DIRS", "data-dirs"), ("TMPDIR", "tmp")):
        path = profile / suffix
        path.mkdir(mode=0o700, exist_ok=True)
        env[variable] = str(path)
    return env


def children(parent):
    try:
        pids = (parent / "task" / parent.name / "children").read_text().split()
    except (FileNotFoundError, ProcessLookupError):
        return
    for pid in pids:
        yield parent.parent / pid


def descendants(parent):
    for child in children(parent):
        yield child
        yield from descendants(child)


def observed_client(launcher, client, profile, expected):
    matches = []
    for child in descendants(launcher):
        try:
            if (child / "exe").resolve() != client:
                continue
            argv = (child / "cmdline").read_bytes().rstrip(b"\0").split(b"\0")
            entry = Path(os.fsdecode(argv[0]))
            fields = (child / "stat").read_text().rsplit(")", 1)[1].split()
            if (child.stat().st_uid != os.getuid() or fields[0] == "Z" or entry.parent.parent != profile
                    or not re.fullmatch(r"runtime\.[A-Za-z0-9]{8}", entry.parent.name)
                    or entry.name != "new-horizons" or entry.resolve(strict=True) != client
                    or argv[1:] != [b"--nointro", *map(os.fsencode, CLIENT_ARGS)]):
                raise RuntimeError("Unexpected managed client identity")
            raw = (child / "environ").read_bytes().split(b"\0")
            env = dict(os.fsdecode(row).split("=", 1) for row in raw if b"=" in row)
            keys = (*DISPLAY_ENV, "XAUTHORITY", "HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
                    "XDG_CACHE_HOME", "XDG_RUNTIME_DIR", "XDG_STATE_HOME", "XDG_CONFIG_DIRS", "TMPDIR")
            if (any(env.get(key) != expected[key] for key in keys)
                    or env.get("DBUS_SESSION_BUS_ADDRESS") != "disabled:"
                    or "WAYLAND_DISPLAY" in env or "PULSE_SERVER" in env):
                raise RuntimeError("Unexpected display, audio or profile in the live client")
            matches.append((int(child.name), fields[19], {key: env[key] for key in DISPLAY_ENV}))
        except (FileNotFoundError, ProcessLookupError):
            continue
    if len(matches) > 1:
        raise RuntimeError("Ambiguous managed client")
    return matches[0] if matches else None


def owned_window(tree):
    windows = re.findall(r'^\s*(0x[\da-fA-F]+)\s+"New Horizons[^"]*".*?\b(\d+x\d+[+-]\d+[+-]\d+)\s+([+-]\d+[+-]\d+)',
                         tree, re.MULTILINE)
    if len(windows) != 1 or windows[0][1:] != ("1280x720+0+0", "+0+0"):
        raise RuntimeError("Expected one 1280x720 New Horizons window at the origin")
    return windows[0][0]


def helper(script, guard):
    return [sys.executable, "-I", "-B", str(script), "--guard", str(guard)]


def stop_failed_run(process):
    """Ask only the direct managed wrapper to forward TERM. validate owns final group cleanup."""
    if process.poll() is not None:
        return
    parent = Path("/proc") / str(process.pid)
    for child in children(parent):
        try:
            handle = os.pidfd_open(int(child.name))
            try:
                if child in children(parent):
                    signal.pidfd_send_signal(handle, signal.SIGTERM)
            finally:
                os.close(handle)
        except ProcessLookupError:
            continue
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=2)


class Session:
    def __init__(self, args, client, env):
        self.profile = args.profile
        self.client = client
        self.env = env
        self.guard = args.guard
        self.original = self.guard.read_bytes()
        self.verify = runpy.run_path(str(LAUNCH))["verify_owned_xvfb"]
        self.deadline = time.monotonic() + args.timeout
        self.log = self.profile / "cache/vcmi/VCMI_Client_log.txt"
        self.console = self.profile / "scenario-console.log"
        self.identity = None

    def remaining(self, limit):
        seconds = min(limit, self.deadline - time.monotonic())
        if seconds <= 0:
            raise TimeoutError("Scenario deadline exceeded")
        return seconds

    def check_guard(self):
        if self.guard.read_bytes() != self.original:
            raise RuntimeError("The Xvfb guard changed")
        self.verify(self.guard)

    def checked(self, command, limit=5):
        self.check_guard()
        result = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, env=self.env,
                                check=True, timeout=self.remaining(limit))
        self.check_guard()
        return result.stdout.decode(errors="replace")

    def live(self):
        if self.process.poll() is not None:
            raise RuntimeError("The managed launcher exited before confirmation")
        self.remaining(1)

    def observe(self):
        self.live()
        return observed_client(Path("/proc") / str(self.process.pid), self.client, self.profile, self.env)

    def identify(self):
        self.identity = self.observe()
        while not self.identity:
            time.sleep(0.1)
            self.identity = self.observe()
        self.check_guard()
        return self.identity[2]

    def click(self, point):
        # A redraw request precedes presentation of the next frame.
        time.sleep(0.65)
        if not self.identity or self.observe() != self.identity:
            raise RuntimeError("The live client changed")
        window = owned_window(self.checked(["xwininfo", "-display", ":191", "-root", "-tree"]))
        owner = self.checked(["xprop", "-display", ":191", "-id", window, "_NET_WM_PID"])
        if not re.fullmatch(r"_NET_WM_PID\(CARDINAL\) = " + str(self.identity[0]), owner.strip()):
            raise RuntimeError("The game window belongs to another process")
        if self.observe() != self.identity:
            raise RuntimeError("The live client changed before input")
        cursor = self.log.stat().st_size
        self.checked([*helper(INPUT, self.guard), "click", *map(str, point)])
        return cursor

    def witness(self, patterns, cursor=0, final=False):
        while True:
            if not final:
                self.live()
            if self.log.is_file():
                with self.log.open("rb") as stream:
                    stream.seek(cursor)
                    found = ordered(stream.read().decode(errors="replace"), patterns)
                if found:
                    return found
            if final:
                raise RuntimeError("Missing confirmation or shutdown markers")
            time.sleep(0.1)

    def finish(self):
        status = self.process.wait(timeout=self.remaining(35))
        self.check_guard()
        if status or (Path("/proc") / str(self.identity[0])).exists():
            raise RuntimeError("Expected status zero and a reaped client")
        shutdown = ordered(self.console.read_text(errors="replace"), SHUTDOWN)
        if not shutdown:
            raise RuntimeError("Incomplete client shutdown")
        return status, shutdown

    def run(self, assets, map_uri, report):
        command = [*helper(LAUNCH, self.guard), "--snapshot", str(self.client.parent),
                   "--profile", str(self.profile), "--assets", str(assets)]
        self.checked([*command, "--verify-only", "--", *CLIENT_ARGS], limit=15)
        with self.console.open("xb") as stream:
            self.process = subprocess.Popen([*command, "--", *CLIENT_ARGS], env=self.env,
                                            stdin=subprocess.DEVNULL, stdout=stream, stderr=subprocess.STDOUT)
            try:
                play(self, map_uri, report)
            except BaseException:
                stop_failed_run(self.process)
                raise


def play(session, map_uri, report):
    report["child"] = session.identify()
    report["ready"] = session.witness(READY)
    for name, point, patterns in route(map_uri):
        report["stage"] = name
        cursor = session.click(point)
        final = name == "Yes"
        if final:
            report["exit"], report["shutdown"] = session.finish()
        witnesses = session.witness(patterns, cursor, final)
        report["steps"].append({"action": name, "click": point, "observed": witnesses})
    report.update(stage="complete", clean=True)


def arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("guard", "profile", "assets", "evidence"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--snapshot", type=Path, help="Optional additional pin to the validation candidate")
    parser.add_argument("--map", required=True, help="Extensionless map URI, e.g. MAPS/capital-match")
    parser.add_argument("--timeout", type=int, default=210, help="Maximum scenario seconds (1–600)")
    args = parser.parse_args(argv)
    if not 1 <= args.timeout <= 600 or not re.fullmatch(r"MAPS/[\w-]+(?:[ /][\w-]+)*", args.map):
        parser.error("Expected a bounded timeout and an extensionless MAPS/ URI")
    return args


def main(argv=None):
    args = arguments(argv)
    client, digest = selected_snapshot(args.snapshot)
    if os.environ.get("DISPLAY") != ":191" or not Path(os.environ.get("XAUTHORITY", "")).is_file():
        raise ValueError("Expected an authenticated private :191 display")
    for path in (args.guard, args.assets, args.profile, args.evidence):
        if path != path.resolve():
            raise ValueError("Use absolute canonical paths")
    for source in (client.parent, args.assets):
        if (args.profile.is_relative_to(source) or source.is_relative_to(args.profile)
                or args.evidence.is_relative_to(source)):
            raise ValueError("Writable paths overlap the snapshot or assets")
    env = prepare_profile(args.profile, args.map)
    report = dict(snapshot_sha256=digest, screen=[1280, 720], scaling=100, map=args.map,
                  stage="startup", steps=[], clean=False)
    with args.evidence.open("x") as output:
        try:
            Session(args, client, env).run(args.assets, args.map, report)
        finally:
            json.dump(report, output, indent=2)
            output.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
