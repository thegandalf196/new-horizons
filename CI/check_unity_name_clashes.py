#!/usr/bin/env python3

"""Reject file-scope names that clash when a unity build merges two source files.

Windows releases and the hosted builds compile several .cpp files as one
translation unit. A name that is private to its file in an ordinary build then
meets the same name of another file. That is a redefinition, an ambiguous name
or, worst, a call that silently selects the other file's function. Which files
share a batch changes whenever a source is added or removed, so this check
compares every source of a target with every other one, not only today's batches.

The targets are those passed to `nh_enable_unity_build` or
`nh_enable_test_unity_build`. Their sources, and the standalone sources that
never join a batch, are read from the CMake files; nothing is configured or
compiled. In each target, and in the project headers its sources include, the
check reports:

* a file-private name (a function, variable or type in an unnamed namespace, a
  `static`, `inline`, `const` or `constexpr` function or object, a type, an alias
  or a using-declaration) that two files define in the same enclosing named
  namespace. Copies that are identical clash too. Functions with different
  parameters count as well: the overload that a call selects would depend on the
  batch. Only identical aliases, using-declarations and macros may repeat;
* the same macro defined differently in two files without an `#undef`;
* a file-private function beside a public function of the same name and
  namespace in another file, for the same reason;
* a file-private name that is also the name of a namespace beside it in a header
  or source that its own file does not include;
* a file-private name that hides an outer name which another file uses from
  inside the same namespace;
* a nested namespace that hides an outer namespace of the same name which another
  source uses from inside the enclosing one;
* a `using namespace X;`, also inside a function, when X and another file's
  private names, or another file's `using namespace Y;`, both provide a name that
  is used there.

Mark a reviewed case that is safe with `// unity-name-checked: <reason>` on the
line that defines the name; that definition is then left out.

Limits. The scan is lexical (it shares `tools/ci/unity_private_names.py`) and is
not a compiler:

* conditional compilation is ignored, so all branches count as present;
* only headers included with quotes are read, not `<vcmi/...>` ones;
* a second declarator (`int a, b;`), a name built by a macro, and a declaration
  that a macro hides are not seen;
* a macro that changes an identifier in another file, a name found only through
  argument-dependent lookup or a base class, and an identical alias that means
  another type in another file are not seen;
* a missing `#include` that another file of the batch supplies is a different
  defect; the ordinary build finds it.
"""

from __future__ import annotations

from collections import defaultdict
import functools
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/ci"))

import unity_private_names as scan


EXCEPTION = re.compile(r"//.*\bunity-name-checked:\s*\S")
ENABLERS = {"nh_enable_unity_build", "nh_enable_test_unity_build"}
UNITY_MODULES = ("cmake_modules/NewHorizonsUnityBuild.cmake", "cmake_modules/NewHorizonsTestUnityStandalone.cmake")
TEST_LIST_PREFIX = "NH_TEST_UNITY_STANDALONE_"
CMAKE_COMMAND = re.compile(r"(\w+)\s*\(((?:[^()\"]|\"[^\"]*\"|\((?:[^()]|\([^()]*\))*\))*)\)")
# GoogleTest macros look like function definitions to the scan.
TEST_MACRO = re.compile(r"(?:TYPED_)?TEST(?:_\w+)?|INSTANTIATE_\w+|REGISTER_\w+|MATCHER(?:_\w+)?|ACTION(?:_\w+)?")
TOKEN = re.compile(r"[{};]|\bnamespace\b|(?<![\w.:>])[A-Za-z_]\w*|(?<=[^-]>)[A-Za-z_]\w*|(?<=[^:]:)[A-Za-z_]\w*")
LOCAL_DIRECTIVE = re.compile(r"\busing\s+namespace\s+((?:::)?\w+(?:\s*::\s*\w+)*)\s*;")


def cmake_commands(path):
    """Yield (command, arguments) in order; quoting and generator expressions stay as written."""
    text = re.sub(r"#.*", "", path.read_text(encoding="utf-8"))
    for match in CMAKE_COMMAND.finditer(text):
        yield match.group(1).lower(), [word.strip('"') for word in match.group(2).split()]


def standalone_sources(repo):
    """Sources, by target, that the unity modules keep outside every batch."""
    found = defaultdict(set)
    for module in UNITY_MODULES:
        if not (repo / module).is_file():
            continue
        target = None
        for command, words in cmake_commands(repo / module):
            if command in {"if", "elseif"}:
                target = words[2] if words[:2] == ["target", "STREQUAL"] else None
            elif command == "set" and words[0] == "standalone" and target:
                found[target].update(words[1:])
            elif command == "set" and words[0].startswith(TEST_LIST_PREFIX):
                found[words[0].removeprefix(TEST_LIST_PREFIX)].update(words[1:])
    return found


def target_sources(cmake_file, target, standalone):
    """The .cpp files of `target` that can join a batch. Conditions are ignored: every branch counts."""
    variables, listed, skipped = defaultdict(list), [], set(standalone)

    def expanded(words):
        for word in words:
            variable = re.fullmatch(r"\$\{(\w+)\}", word)
            yield from variables[variable.group(1)] if variable else (word,)

    for command, words in cmake_commands(cmake_file):
        if command == "set" and words:
            variables[words[0]] = list(expanded(words[1:]))
        elif command == "list" and words[0] == "APPEND":
            variables[words[1]] += list(expanded(words[2:]))
        elif command in {"add_library", "add_executable", "target_sources"} and words[0] == target:
            listed += expanded(words[1:])
        elif command in {"set_property", "set_source_files_properties"} and "SKIP_UNITY_BUILD_INCLUSION" in words:
            skipped.update(words)
    sources = []
    for name in dict.fromkeys(listed):
        # A remaining variable names a generated or external source.
        if not name.endswith(".cpp") or "$" in name or name in skipped:
            continue
        path = cmake_file.parent / name
        if not path.is_file():
            raise FileNotFoundError(f"{cmake_file}: {target} lists {name}, which does not exist")
        sources.append(str(path.resolve()))
    return sources


def unity_targets(repo):
    """Yield (target, sources) for every target that a tracked CMakeLists.txt builds with unity."""
    standalone = standalone_sources(repo)
    tracked = subprocess.check_output(["git", "-C", str(repo), "ls-files", "--", "CMakeLists.txt", "**/CMakeLists.txt"],
        text=True).splitlines()
    for relative in tracked:
        if relative.startswith("dependencies/") or not (repo / relative).is_file():
            continue
        for command, words in cmake_commands(repo / relative):
            if command in ENABLERS:
                yield words[0], target_sources(repo / relative, words[0], standalone[words[0]])


@functools.lru_cache(maxsize=None)
def raw_lines(path):
    return scan.raw_text(path).split("\n")


def defining_line(path, name, line):
    """The line that holds the name; the scan reports where the definition's body or `;` is."""
    lines, word = raw_lines(path), re.compile(r"\b" + re.escape(name) + r"\b")
    for candidate in range(min(line, len(lines)), max(0, line - 12), -1):
        if word.search(lines[candidate - 1].split("//")[0]):
            return candidate
    return line


@functools.lru_cache(maxsize=None)
def definitions(path):
    """(private, public) entries (path, named scope, kind, name, signature, line) of a file."""
    def entries(rows):
        found = []
        for scope, kind, name, signature, line in rows:
            if kind == "using" or kind == "function" and TEST_MACRO.fullmatch(name):
                continue
            line = defining_line(path, name, line)
            if not EXCEPTION.search(raw_lines(path)[line - 1]):
                found.append((path, () if kind == "macro" else scan.named(scope), kind, name, signature, line))
        return found

    private = scan.scan_source(path)
    known = set(private)
    return entries(private), entries(row for row in scan.scan_source(path, True) if row not in known)


@functools.lru_cache(maxsize=None)
def usage(path):
    """({name: named scopes it is used in without qualification}, [(scope, nominated, line)] local directives)."""
    text = "\n".join("" if line.lstrip().startswith("#") else line for line in scan.stripped_text(path).split("\n"))
    names, blocks, head = defaultdict(set), [], 0
    local = {match.start(): match for match in LOCAL_DIRECTIVE.finditer(text)}
    directives = []

    def scope():
        return tuple(part for block in blocks if block for part in block)

    current = ()
    for match in TOKEN.finditer(text):
        token = match.group(0)
        if token == "{":
            opened = re.search(r"\bnamespace\s*([\w:\s]*)$", text[head:match.start()])
            # None is a body; an unnamed namespace adds no name but is not a body either.
            blocks.append(tuple(part.strip() for part in opened.group(1).split("::") if part.strip()) if opened else None)
            current = scope()
        elif token == "}":
            if blocks:
                blocks.pop()
            current = scope()
        elif token == "using" and match.start() in local and None in blocks:
            directive = local[match.start()]
            directives.append((current, directive.group(1).replace(" ", ""), text.count("\n", 0, match.start()) + 1))
        elif token not in {";", "namespace"}:
            names[token].add(current)
        if token in {"{", "}", ";"}:
            head = match.end()
    return names, directives


@functools.lru_cache(maxsize=None)
def seen_names(source):
    """{name: entries} of a source and every project header it sees."""
    found = defaultdict(list)
    for path in scan.visible_files(source, ROOT[0]):
        for entry in definitions(path)[0] + definitions(path)[1]:
            if entry[2] != "macro":
                found[entry[3]].append(entry)
    return found


def within(scope, outer):
    return scope[:len(outer)] == outer


def is_header(entry):
    return not entry[0].endswith(".cpp")


def same_entity(entry, namespace):
    """Whether a using-declaration names the member that a using-directive for `namespace` also finds."""
    if entry[2] != "import":
        return False
    written = tuple(entry[4].split("::"))[:-1]
    return written[-len(namespace):] == namespace[-len(written):]


def private_pairs(private):
    """Names that two files define privately in the same namespace."""
    for entries in private.values():
        clashing = {}
        for index, first in enumerate(entries):
            for second in entries[index + 1:]:
                overloads = first[2] == second[2] == "function" and first[4] != second[4]
                if first[0] == second[0] or overloads and is_header(first) and is_header(second):
                    continue  # inline functions of two headers are an ordinary overload set
                repeatable = first[2] == second[2] and first[2] in {"alias", "import", "macro"}
                if not repeatable or first[4] != second[4]:
                    clashing[first] = clashing[second] = None
        if clashing:
            yield "defined privately in several files", list(clashing)


def hidden_names(private, public, files):
    """A private name beside a public overload, or hiding the outer name that another source uses."""
    outer = defaultdict(list)
    for entry in public:
        outer[entry[3]].append(entry)
    for (scope, name, is_macro), entries in private.items():
        if is_macro:
            continue
        for entry in entries:
            if entry[2] in {"alias", "import"}:
                continue
            beside = [other for other in outer[name] if other[0] != entry[0] and other[1] == scope
                and other[2] == entry[2] == "function"]
            if beside and not is_header(entry):
                yield "a private overload of a public function", [entry] + beside
            spaces = [other for other in outer[name] if other[1] == scope and other[2] == "namespace"
                and other[0] not in scan.visible_files(entry[0], ROOT[0])]
            if spaces:
                yield "also the name of a namespace", [entry] + spaces[:1]
            if not scope:
                continue
            for source in files:
                if source == entry[0] or not any(within(used, scope) for used in usage(source)[0].get(name, ())):
                    continue
                visible = seen_names(source).get(name, ())
                if any(within(other[1], scope) and other[2] != "namespace" for other in visible):
                    continue
                hidden = [other for other in visible if within(scope, other[1]) and other[2] != "namespace"]
                if hidden:
                    yield f"hides the outer name that {Path(source).name} uses", [entry] + hidden


def hidden_namespaces(public, files):
    """A nested namespace that captures `name::` in another source, which means the outer namespace."""
    nested = defaultdict(list)
    for entry in public:
        if entry[2] == "namespace" and entry[1]:
            nested[entry[1], entry[3]].append(entry)
    for (scope, name), entries in nested.items():
        for source in files:
            if not any(within(used, scope) for used in usage(source)[0].get(name, ())):
                continue
            visible = [other for other in seen_names(source).get(name, ()) if other[2] == "namespace"]
            hidden = [other for other in visible if within(scope, other[1]) and other[1] != scope]
            if hidden and not any(within(other[1], scope) for other in visible):
                yield f"a namespace that hides the outer one {Path(source).name} uses", entries[:1] + hidden[:1]


def reaches_user(here, entry, sources):
    """Whether a directive at namespace scope `here` also covers another file's use of `entry`."""
    users = (source for source in sources if entry[0] in scan.visible_files(source, ROOT[0])) \
        if is_header(entry) else (entry[0],)
    return any(within(scope, here) for user in users for scope in usage(user)[0].get(entry[3], ()))


def directive_clashes(private, sources):
    """Names that a using-directive and another file's private definitions both provide, once per file."""
    reported = set()
    by_name = defaultdict(list)
    for (_, name, is_macro), entries in private.items():
        if not is_macro:
            by_name[name] += entries
    for source in sources:
        for here, nominated, line, leaks, lookup, namespace, members in directives(source):
            for name in sorted({member[4] for member in members} & set(by_name)):
                used = name in usage(source)[0]
                own = [other for other in definitions(source)[0] if other[3] == name and within(other[1], lookup)]
                visible = scan.visible_files(source, ROOT[0])
                rivals = [entry for entry in by_name[name] if entry[0] not in visible
                    and within(here, entry[1]) and within(entry[1], lookup)
                    and (used and not own or leaks and entry[1] == lookup and reaches_user(here, entry, sources))
                    and not same_entity(entry, namespace)]
                if rivals and (source, namespace, name) not in reported:
                    reported.add((source, namespace, name))
                    provided = [(path, namespace, kind, name, signature, member_line)
                        for path, member_line, kind, signature, member in members if member == name]
                    yield (f"also provided by `using namespace {nominated}` in {Path(source).name}:{line}",
                        rivals + provided[:1])


@functools.lru_cache(maxsize=None)
def directives(source):
    """[(scope, nominated, line, leaks, lookup scope, namespace, members)] for each using-directive of a source.

    `leaks` marks one at namespace scope, which stays in force for the files merged after it."""
    rows = [(scan.named(scope), scope, nominated, line, True)
        for scope, kind, nominated, _, line in scan.scan_source(source) if kind == "using"]
    rows += [(scope, "::".join(scope), nominated, line, False) for scope, nominated, line in usage(source)[1]]
    found = []
    for here, scope, nominated, line, leaks in rows:
        resolved = None if EXCEPTION.search(raw_lines(source)[line - 1]) else \
            scan.nominated_members(source, scope, nominated, ROOT[0])
        if resolved:
            found.append((here, nominated, line, leaks) + resolved)
    return found


def competing_directives(sources):
    """A name that a file takes from one namespace while another file's directive offers it from a second one."""
    leaking = defaultdict(dict)
    for source in sources:
        for here, nominated, line, leaks, lookup, namespace, members in directives(source):
            for member in members if leaks else ():
                # Each source sees only the part of a namespace that its includes declare.
                leaking[here, lookup, member[4]].setdefault(namespace, (source, nominated, line, member))
    reaches = {(here, lookup) for here, lookup, _ in leaking}
    for user in sources:
        names, _ = usage(user)
        for _, nominated, _, _, lookup, namespace, members in directives(user):
            own = {entry[3] for entry in definitions(user)[0] if within(entry[1], lookup)}
            offered = {member[4]: member for member in members if member[4] in names and member[4] not in own}
            for reach in (here for here, other_lookup in reaches if other_lookup == lookup):
                for name, first in offered.items():
                    rivals = leaking.get((reach, lookup, name), {})
                    if not rivals or not any(within(used, reach) for used in names[name]):
                        continue
                    for other, (source, title, line, (path, member_line, kind, signature, _)) in rivals.items():
                        if other == namespace or source == user:
                            continue
                        yield (f"used in {Path(user).name}, offered by `using namespace {nominated}` there and by "
                            f"`using namespace {title}` in {Path(source).name}:{line}",
                            [(first[0], namespace, first[2], name, first[3], first[1]),
                             (path, other, kind, name, signature, member_line)])


# The repository root that quoted includes may start from; set once by clashes().
ROOT = [None]


def clashes(sources, repo):
    """Yield (named scope, name, reason, entries) for one target's batchable sources."""
    ROOT[0] = repo.resolve()
    files = dict.fromkeys(sources)
    for source in sources:
        files.update(dict.fromkeys(scan.visible_files(source, ROOT[0])))
    private, public = defaultdict(list), []
    for path in files:
        own, visible = definitions(path)
        for entry in own:
            private[(entry[1], entry[3], entry[2] == "macro")].append(entry)
        public += visible
    merged = {}
    for reasons in (private_pairs(private), hidden_names(private, public, files), hidden_namespaces(public, files),
        directive_clashes(private, sources), competing_directives(sources)):
        for reason, entries in reasons:
            merged.setdefault((entries[0][1], entries[0][3]), {}).setdefault(reason, dict.fromkeys(entries))
    for (scope, name), reasons in sorted(merged.items()):
        for reason, entries in reasons.items():
            yield scope, name, reason, sorted(entries, key=lambda entry: (entry[0], entry[5]))


def main(argv=None):
    arguments = sys.argv[1:] if argv is None else argv
    repo = Path(arguments[0]).resolve() if arguments else Path(__file__).resolve().parents[1]
    found, targets = 0, 0
    for target, sources in unity_targets(repo):
        targets += 1
        for scope, name, reason, entries in clashes(sources, repo):
            found += 1
            print(f"{target}: {'::'.join(scope + (name,))}: {reason}")
            for path, _, kind, _, signature, line in entries:
                shown = Path(path).relative_to(repo) if Path(path).is_relative_to(repo) else path
                detail = f"({', '.join(signature)})" if kind == "function" else ""
                print(f"  {shown}:{line}: {kind}{detail}")
    if not targets:
        print("No unity target found; the check no longer reads the build configuration", file=sys.stderr)
        return 1
    if found:
        print("Give the name a file-specific prefix, move it into a named namespace, or share one definition in a header.")
    print(f"Unity name clashes: {found} in {targets} targets")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
