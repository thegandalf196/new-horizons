#!/usr/bin/env python3

"""Require every client window to say what Escape does.

Escape sends `EShortcut::GLOBAL_CANCEL` and `EShortcut::GLOBAL_RETURN`; Enter
sends `GLOBAL_ACCEPT` and `GLOBAL_RETURN`. A window whose only button is bound
to `GLOBAL_ACCEPT` therefore ignores Escape, and nothing in the compiler or the
tests notices. A window here is a class that derives from `WindowBase`, or one
that the client pushes on the window stack by type. It passes when it, or a
class it derives from, does one of these:

* it names `GLOBAL_CANCEL` or `GLOBAL_RETURN` in its own code;
* it builds a widget file whose configuration has one of the two hotkeys;
* it is a right-click popup, which closes when the mouse button is released.

Anything else must be in `REVIEWED` below with the reason, or in `DELEGATES`
with the widget that holds the binding. Entries that are no longer needed are
errors too. The check reads each class as a whole: when a window builds several
layouts, it does not prove that every one of them has the binding.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path
import re
import sys


ROOTS = {"WindowBase"}
# Base classes that are never shown themselves.
ABSTRACT = {"CWindowObject", "CStatusbarWindow", "CWindowWithArtifacts", "CRClickPopup", "AdventureMapPopup"}

# Window -> the widget class it shows, which holds the binding.
DELEGATES = {
    "GlobalLobbyWindow": "GlobalLobbyWidget",
    "TeamAlignments": "TeamAlignmentsWidget",
}

# Windows that Escape deliberately leaves open.
REVIEWED = {
    "CLevelWindow": "mandatory level-up choice; the server waits for the answer",
    "HeroMasteryWindow": "mandatory mastery choice; the server waits for the answer",
    "CommandEnhancementWindow": "mandatory Command enhancement choice; the server waits for the answer",
    "KeyBindingsEditWindow": "records the next key pressed, and Escape is a key that can be assigned",
    "CHighScoreInputScreen": "any key, Escape included, continues to the name entry",
    "CMenuScreen": "main menu page; its Back and Quit entries have their own shortcuts, which include Escape",
    "CLoadingScreen": "progress display; closes when loading ends",
    "RadialMenu": "touch gesture menu; closes when the finger is lifted",
}

BINDING = re.compile(r"\bGLOBAL_(?:CANCEL|RETURN)\b")
CONFIG_BINDING = re.compile(r'"hotkey"\s*:\s*"global(?:Cancel|Return)"')
CONFIG_PATH = re.compile(r'"(config/widgets/[^"]+\.json)"')
CLASS = re.compile(
    r"^(?P<indent>[ \t]*)(?:class|struct)[ \t]+(?:DLL_LINKAGE[ \t]+)?(?P<name>\w+(?:::\w+)*)"
    r"(?:[ \t]+final)?\s*(?::(?!:)(?P<bases>[^{};]*))?\{", re.MULTILINE)
METHOD = re.compile(r"^(?![ \t#}])[^\n;={}()]*?(?P<owner>\w+(?:::\w+)*)::~?\w+[ \t]*\(", re.MULTILINE)
PUSHED = re.compile(r"\bcreateAndPushWindow<([\w:]+)>|\bpushWindow\(std::make_shared<([\w:]+)>")
LITERALS = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.DOTALL)


@dataclass
class Window:
    path: str = ""
    bases: set[str] = field(default_factory=set)
    code: list[str] = field(default_factory=list)
    configs: set[str] = field(default_factory=set)

    @property
    def binds(self) -> bool:
        return any(BINDING.search(part) for part in self.code)

    @property
    def popup(self) -> bool:
        """The constructor passes RCLICK_POPUP whatever its arguments are."""
        return any(re.search(r"\((?:[\w |]*\|)?\s*RCLICK_POPUP\b(?=[\w |]*[,)])", part) for part in self.code)


def without_literals(text: str) -> str:
    """Blank comments and literals, keeping every offset and line."""
    return LITERALS.sub(lambda match: re.sub(r"[^\n]", " ", match[0]), text)


def base_names(text: str | None) -> set[str]:
    names = set()
    for base in re.sub(r"<[^<>]*>", "", text or "").split(","):
        words = [word for word in re.findall(r"\w+", base) if word not in {"public", "protected", "private", "virtual"}]
        if words:
            names.add(words[-1])
    return names


def read_sources(sources: dict[str, str]) -> tuple[dict[str, Window], set[str]]:
    """Return every class by its unqualified name, and the names pushed by type."""
    classes: dict[str, Window] = {}
    pushed: set[str] = set()
    parsed = []
    for path, original in sorted(sources.items()):
        original = original.replace("\r\n", "\n")
        text = without_literals(original)
        parsed.append((original, text))
        pushed.update((first or second).split("::")[-1] for first, second in PUSHED.findall(text))
        for match in CLASS.finditer(text):
            window = classes.setdefault(match["name"].split("::")[-1], Window())
            if match["bases"] or not window.path:
                window.path = path
            window.bases |= base_names(match["bases"])

    for original, text in parsed:
        regions = []
        for match in CLASS.finditer(text):
            end = re.compile(rf"^{re.escape(match['indent'])}\}}", re.MULTILINE).search(text, match.end())
            regions.append((match.start(), end.end() if end else len(text), [match["name"].split("::")[-1]]))
        for match in METHOD.finditer(text):
            end = re.compile(r"^\}", re.MULTILINE).search(text, match.end())
            regions.append((match.start(), end.end() if end else len(text), match["owner"].split("::")))
        for start, end, owner in regions:
            # A nested class keeps its own code; an enclosing class sees it only
            # when the nested class is not a window (a section of the window).
            names = [name for name in owner if name in classes]
            if not names:
                continue
            target = next((name for name in reversed(names) if descends(name, classes)), names[-1])
            code = text[start:end]
            for inner_start, inner_end, inner in regions:
                if start < inner_start and inner_end < end and descends(inner[-1], classes):
                    code = code.replace(text[inner_start:inner_end], "")
            classes[target].code.append(code)
            classes[target].configs.update(CONFIG_PATH.findall(original[start:end]))
    return classes, pushed


def descends(name: str, classes: dict[str, Window]) -> bool:
    return bool(ROOTS & lineage(name, classes))


def lineage(name: str, classes: dict[str, Window]) -> set[str]:
    seen: set[str] = set()
    pending = [name]
    while pending:
        current = pending.pop()
        if current not in seen:
            seen.add(current)
            pending.extend(classes[current].bases if current in classes else ())
    return seen


def find_problems(sources: dict[str, str], configs: dict[str, str],
                  delegates: dict[str, str], reviewed: dict[str, str]) -> tuple[list[str], int]:
    classes, pushed = read_sources(sources)
    bound_configs = {path.lower() for path, text in configs.items() if CONFIG_BINDING.search(text)}

    def answers(name: str) -> bool:
        for ancestor in lineage(name, classes) & set(classes):
            window = classes[ancestor]
            if window.binds or window.popup or ancestor in {"CRClickPopup", "AdventureMapPopup"}:
                return True
            if any(path.lower() in bound_configs for path in window.configs):
                return True
        return False

    windows = {name for name in classes if name not in ROOTS | ABSTRACT and descends(name, classes)}
    windows |= pushed & set(classes)
    problems = []
    for name in sorted(windows):
        handled = answers(name) or (name in delegates and answers(delegates[name]))
        if not handled and name not in reviewed:
            problems.append(
                f"{classes[name].path}: {name} ignores Escape. Bind its cancel button to EShortcut::GLOBAL_CANCEL, "
                "or a button that is the only way out to EShortcut::GLOBAL_RETURN. If the player must answer, "
                "add the window to REVIEWED in CI/check_window_escape.py with the reason.")
        elif name in reviewed and answers(name):
            problems.append(f"{classes[name].path}: {name} answers Escape; remove it from REVIEWED.")
        elif name in delegates and answers(name):
            problems.append(f"{classes[name].path}: {name} answers Escape itself; remove it from DELEGATES.")
    for name in sorted((set(reviewed) | set(delegates)) - windows):
        problems.append(f"CI/check_window_escape.py: {name} is not a window any more; remove its entry.")
    return problems, len(windows)


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    sources = {
        path.relative_to(root).as_posix(): path.read_text(encoding="utf-8", errors="replace")
        for path in sorted((root / "client").rglob("*"))
        if path.suffix in {".h", ".cpp"} and "tests" not in path.relative_to(root).parts
    }
    configs = {
        path.relative_to(root).as_posix(): path.read_text(encoding="utf-8")
        for path in sorted((root / "config/widgets").rglob("*.json"))
    }
    problems, count = find_problems(sources, configs, DELEGATES, REVIEWED)
    for problem in problems:
        print(problem, file=sys.stderr)
    if problems:
        return 1
    print(f"Escape is answered or reviewed in {count} windows.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
