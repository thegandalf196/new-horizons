# SPDX-License-Identifier: GPL-2.0-or-later
"""Asset-free source and refusal checks for the guarded native scenario driver."""
from contextlib import redirect_stderr
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ci"))
try:
    import nh_rendered_scenario as driver
finally:
    sys.path.pop(0)

MAP = "MAPS/capital-match"
TREE = '  0x123 "New Horizons": ("new-horizons" "new-horizons") 1280x720+0+0  +0+0\n'
READY = "All game content loaded\nloading ./config/mainmenu.json\ntotalRedraw requested!\n"
END = "Main loop termination requested\nClient stopped.\nEnding...\n"
EVENTS = (
    "Button clicked at 780x70\nParent is10CMenuEntry at 240x60",
    "Button clicked at 785x64\nParent is10CMenuEntry at 240x60\nParsing 1 maps took 14 ms\ntotalRedraw requested!",
    "Button clicked at 670x595\nParent is12CLobbyScreen at 240x60\nOpen map file: MAPS/capital-match\n"
    "Map loaded!\nServer gives turn to red\ntotalRedraw requested!",
    "Button clicked at 1159x388\nParent is21AdventureMapInterface at 0x0\nServer ends turn of red\n"
    "Server gives turn to blue\nServer ends turn of blue\nServer gives turn to red\ntotalRedraw requested!",
    "Button clicked at 1191x292\nParent is21AdventureMapInterface at 0x0\nBuilding widget with name quitButton\n"
    "totalRedraw requested!",
    "Button clicked at 720x523\nParent is18SettingsMainWindow at 340x101\ntotalRedraw requested!",
    "Button clicked at 567x395\nParent is11CInfoWindow at 494x279\nMain loop termination requested\nClient stopped.",
)
POINTS = [(882, 133), (882, 133), (751, 615), (1191, 404), (1207, 308), (770, 548), (600, 410)]


def items(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8"))["items"]


class MenuSources(unittest.TestCase):
    def test_active_module_layout_at_720(self):
        layout = items("Mods/new-horizons/Content/config/widgets/adventureMap.json")
        for label, key in (("End Turn", "adventureEndTurn"), ("System Options", "globalOptions")):
            with self.subTest(action=label):
                group, button = next((group, button) for group in layout
                                     if group.get("exists", {}).get("heightMin", 0) <= 720
                                     <= group.get("exists", {}).get("heightMax", 9999)
                                     for button in group.get("items", []) if button.get("hotkey") == key)
                outer, inner = group["area"], button["area"]
                x = 1280 - outer["right"] - outer["width"] + inner["left"]
                y = outer["top"] + inner["top"]
                point, patterns = next((where, trace) for name, where, trace in driver.route(MAP) if name == label)
                self.assertEqual(point, (x + inner["width"] // 2, y + inner["height"] // 2))
                self.assertEqual(patterns[0], f"Button clicked at {x}x{y}")

    def test_quit_widget_callback_and_yes_path(self):
        widgets = {row["name"]: row for row in items("config/widgets/settings/settingsMainContainer.json")}
        quit_button = widgets["quitButton"]
        self.assertEqual(quit_button["callback"], "quitGame")
        self.assertNotEqual(quit_button["callback"], widgets["mainMenuButton"]["callback"])
        size = widgets["background"]["rect"]
        x = (1280 - size["w"]) // 2 + quit_button["position"]["x"]
        y = (720 - size["h"]) // 2 + quit_button["position"]["y"]
        self.assertEqual(driver.route(MAP)[-2][2][0], f"Button clicked at {x}x{y}")
        shortcuts = (ROOT / "client/adventureMap/AdventureMapShortcuts.cpp").read_text(encoding="utf-8")
        self.assertRegex(shortcuts, r"GLOBAL_OPTIONS,[^\n]*this->systemOptions\(\)")
        self.assertRegex(shortcuts, r"systemOptions\(\)\s*\{\s*ENGINE->windows\(\).createAndPushWindow<SettingsMainWindow>")
        window = (ROOT / "client/windows/settings/SettingsMainWindow.cpp").read_text(encoding="utf-8")
        self.assertRegex(window, r'addCallback\("quitGame",[^\n]*quitGameButtonCallback\(')
        callback = window.split("void SettingsMainWindow::quitGameButtonCallback()", 1)[1].split("\n}", 1)[0]
        self.assertRegex(callback, r"(?s)showYesNoDialog\(.*?onShutdownRequested\(false\).*?nullptr")
        dialog = (ROOT / "client/windows/InfoWindows.cpp").read_text(encoding="utf-8")
        self.assertIn("buttons[0]->addCallback(onYes)", dialog)
        self.assertIn("buttons[1]->addCallback(onNo)", dialog)


class RenderedScenario(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.session = session = driver.Session.__new__(driver.Session)
        session.guard = self.root / "guard"
        session.console = self.root / "console"
        session.console.write_text(END)
        session.log = self.root / "log"
        session.log.write_text(READY)
        session.check_guard = Mock()
        session.process = Mock()
        session.process.poll.return_value = None
        session.process.wait.return_value = 0
        session.identity = (999999999, "101", driver.DISPLAY_ENV)
        session.deadline = driver.time.monotonic() + 5

    def test_ordered_human_turn_and_confirmed_zero_exit(self):
        session = self.session
        session.identify = Mock(return_value=session.identity[2])
        actions = []

        def click(point):
            position = session.log.stat().st_size
            with session.log.open("a") as stream:
                stream.write(EVENTS[len(actions)] + "\n")
            actions.append(point)
            return position

        session.click = click
        report = {"steps": [], "clean": False}
        driver.play(session, MAP, report)
        self.assertTrue(report["clean"])
        self.assertEqual(report["exit"], 0)
        self.assertEqual(actions, POINTS)
        self.assertEqual([step["action"] for step in report["steps"]][-3:], ["System Options", "Quit", "Yes"])
        self.assertEqual(report["shutdown"], END.splitlines())
        self.assertNotIn(str(self.root), json.dumps(report))

    def test_missing_or_stale_turn_wrong_scenario_and_wrong_dialog_are_rejected(self):
        route = driver.route(MAP)
        for i, old, replacement in ((2, MAP, MAP + "-different"), (3, "Server ends turn of red", ""),
                                    (3, "Server gives turn to red", ""), (4, "quitButton", "mainMenuButton"),
                                    (5, "SettingsMainWindow", "CInfoWindow"), (6, "567x395", "641x395"),
                                    (6, "Main loop termination requested", "")):
            with self.subTest(missing=old):
                self.assertIsNone(driver.ordered(EVENTS[i].replace(old, replacement), route[i][2]))
        self.session.log.write_text(EVENTS[6] + "\n")
        with self.assertRaises(RuntimeError):
            self.session.witness(route[6][2], self.session.log.stat().st_size, final=True)

    def test_early_exit_deadline_and_incomplete_shutdown(self):
        session = self.session
        session.process.poll.return_value = 0
        with self.assertRaises(RuntimeError):
            session.witness(driver.READY)
        session.process.poll.return_value = None
        session.process.wait.return_value = 7
        with self.assertRaises(RuntimeError):
            session.finish()
        session.process.wait.return_value = 0
        for missing in END.splitlines():
            with self.subTest(missing=missing), self.assertRaises(RuntimeError):
                session.console.write_text(END.replace(missing, ""))
                session.finish()
        session.deadline = 0
        with self.assertRaises(TimeoutError):
            session.witness(driver.READY)

    @patch.object(driver.time, "sleep")
    def test_window_and_process_must_match_before_guarded_input(self, _sleep):
        session = self.session
        pid = "_NET_WM_PID(CARDINAL) = 999999999\n"
        session.observe = Mock(return_value=session.identity)
        session.checked = Mock(side_effect=[TREE, pid, ""])
        session.click((770, 548))
        self.assertEqual(session.checked.call_args.args[0],
                         [sys.executable, "-I", "-B", str(driver.INPUT), "--guard", str(session.guard),
                          "click", "770", "548"])
        for tree, owner in ((TREE + TREE, pid), (TREE.replace("1280x720", "1280x800"), pid),
                            (TREE.replace("+0+0", "+1+0"), pid), (TREE, pid.replace("999999999", "42"))):
            with self.subTest(tree=tree, owner=owner):
                session.checked = Mock(side_effect=[tree, owner])
                with self.assertRaises(RuntimeError):
                    session.click((600, 410))
                self.assertLessEqual(session.checked.call_count, 2)
        session.observe.return_value = (999999999, "102", driver.DISPLAY_ENV)
        session.checked = Mock()
        with self.assertRaises(RuntimeError):
            session.click((600, 410))
        session.checked.assert_not_called()

    def test_launch_and_preflight_share_guarded_helper_and_human_args(self):
        session = self.session
        session.client = self.root / "snapshot/new-horizons"
        session.profile = self.root / "profile"
        session.env = driver.DISPLAY_ENV.copy()
        session.checked = Mock()
        session.console.unlink()
        assets = self.root / "assets"
        with patch.object(driver.subprocess, "Popen") as launch, patch.object(driver, "play") as play:
            session.run(assets, MAP, {})
        command = [sys.executable, "-I", "-B", str(driver.LAUNCH), "--guard", str(session.guard),
                   "--snapshot", str(session.client.parent), "--profile", str(session.profile), "--assets", str(assets)]
        args = ["--", "--disable-video", "--savefrequency", "0"]
        session.checked.assert_called_once_with(command + ["--verify-only"] + args, limit=15)
        self.assertEqual(launch.call_args.args[0], command + args)
        self.assertFalse(launch.call_args.kwargs.get("start_new_session"))
        play.assert_called_once()

    def test_candidate_binding_and_map_admission(self):
        with patch.dict(os.environ, {}, clear=True), self.assertRaises(ValueError):
            driver.selected_snapshot(None)
        with patch.dict(os.environ, {"NH_VALIDATION_SNAPSHOT": str(self.root),
                                     "NH_VALIDATION_SNAPSHOT_SHA256": "1" * 64}), self.assertRaises(ValueError):
            driver.selected_snapshot(self.root / "other")
        args = ["--profile", "fresh", "--assets", "assets", "--evidence", "report", "--guard", "guard", "--map"]
        self.assertEqual(driver.arguments(args + [MAP]).map, MAP)
        for invalid in ("../escape", "MAPS/../escape", MAP + ".vmap", "/MAPS/absolute"):
            with self.subTest(invalid=invalid), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                driver.arguments(args + [invalid])

    def test_real_child_environment_is_checked_independently_of_launcher(self):
        profile = self.root / "fresh"
        with patch.dict(os.environ, {"XAUTHORITY": str(self.root / "authority")}):
            env = driver.prepare_profile(profile, MAP)
        self.assertEqual(env["SDL_AUDIODRIVER"], "dummy")
        self.assertEqual(env["SDL_AUDIO_DRIVER"], "dummy")
        self.assertNotIn("WAYLAND_DISPLAY", env)
        self.assertEqual(env["DBUS_SESSION_BUS_ADDRESS"], "disabled:")
        cfg = json.loads((profile / "config/vcmi/settings.json").read_text())
        self.assertEqual(cfg["video"]["resolution"], {"width": 1280, "height": 720, "scaling": 100})
        self.assertEqual(cfg["video"]["driver"], "software")
        self.assertEqual(cfg["general"]["lastMap"], MAP)
        self.assertFalse(cfg["adventure"]["heroReminder"] or cfg["adventure"]["stewardReminder"])
        with self.assertRaises(ValueError):
            driver.prepare_profile(profile, MAP)

        parent, child = self.root / "101", self.root / "102"
        (parent / "task/101").mkdir(parents=True)
        (parent / "task/101/children").write_text("102\n")
        child.mkdir()
        binary = self.root / "client"
        binary.touch()
        (child / "exe").symlink_to(binary)
        entry = profile / "runtime.0000ABcd/new-horizons"
        entry.parent.mkdir()
        entry.symlink_to(binary)
        (child / "cmdline").write_bytes(os.fsencode(entry) + b"\0--nointro\0--disable-video\0--savefrequency\0" b"0\0")
        (child / "stat").write_text("102 (new-horizons) S " + "0 " * 18 + "23")

        def observed(**changes):
            raw = "".join(f"{k}={v}\0" for k, v in {**env, **changes}.items())
            (child / "environ").write_bytes(os.fsencode(raw))
            return driver.observed_client(parent, binary, profile, env)

        self.assertEqual(observed(), (102, "23", driver.DISPLAY_ENV))
        for key in ("DISPLAY", "SDL_AUDIODRIVER", "SDL_AUDIO_DRIVER", "HOME", "XDG_DATA_HOME", "WAYLAND_DISPLAY"):
            with self.subTest(key=key), self.assertRaises(RuntimeError):
                observed(**{key: "unexpected"})
        with self.assertRaises(RuntimeError):
            observed(DBUS_SESSION_BUS_ADDRESS="unix:abstract=unexpected-bus")
        with self.assertRaises(RuntimeError):
            observed(DBUS_SESSION_BUS_ADDRESS="")
        (parent / "task/101/children").write_text("")
        self.assertIsNone(observed())


if __name__ == "__main__":
    unittest.main()
