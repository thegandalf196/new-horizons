#!/usr/bin/env python3

"""Reject a class-key that differs from the key of the type's definition.

MSVC encodes the class-key in decorated names: `class Bonus` mangles as `V` and
`struct Bonus` as `U`. A translation unit that only sees `class Bonus;` imports
a different symbol from the one exported by the unit that saw
`struct DLL_LINKAGE Bonus`, and the Windows link fails. GCC and Clang do not
encode the key, so the Linux build passes. This check compares, by name and
enclosing namespace or class:

* a forward declaration (`class X;`, `template<...> struct X;`), at namespace
  scope or nested in a class, with X's definition in the same scope;
* a friend declaration (`friend class X;`) with the definition found by looking
  outward from the befriending class;
* an explicit or partial specialization or explicit instantiation with the
  primary template's definition in the same scope.

Names are compared only when every repository definition in that scope agrees
on its key. Function bodies are skipped, `VCMI_LIB_NAMESPACE_BEGIN` and other
macros are transparent, and both branches of a preprocessor conditional are read.
"""

from __future__ import annotations

from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
import bisect
import re
import subprocess
import sys


SOURCE_SUFFIXES = {".h", ".hpp", ".hh", ".cpp", ".cc", ".cxx", ".inl", ".tpp", ".mm"}
EXCLUDED_PREFIXES = ("dependencies/", "test/googletest/")
CLASS_KEYS = {"class", "struct", "union"}
ATTRIBUTE_CALLS = {"alignas", "__declspec", "__attribute__"}
TOKEN = re.compile(r"""
    \s*(?:
    (?P<token>[A-Za-z_]\w*+(?!["'])|::|->|[^\s\w"'/\#.]|/(?![/*])|\.(?!\d))
    |//[^\n]*|/\*.*?\*/
    |\#(?:\\\n|[^\n])*
    |(?:u8|u|U|L)?R"(?P<delim>[^()\\ \t\n]{0,16})\(.*?\)(?P=delim)"
    |(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*"
    |(?:u8|u|U|L)?'(?:\\.|[^'\\\n])*'
    |\.?\d(?:[eEpP][+-]|[\w.'])*
    |\S|\Z)
""", re.VERBOSE | re.DOTALL)
STATEMENT_ENDS = {"{", "}", ";"}
MACRO = re.compile(r"[A-Z][A-Z0-9_]*\Z")
IDENT = re.compile(r"[A-Za-z_]\w*\Z")


@dataclass(frozen=True)
class Declaration:
    path: str
    line: int
    key: str
    name: str
    kind: str  # forward, definition, friend or specialization
    scopes: tuple[tuple[str, ...], ...]  # where the definition is looked up, in order


def tokenize(text: str) -> list[tuple[str, int]]:
    """Return (token, offset) pairs without comments, literals and preprocessor lines."""
    return [(match[1], match.start(1)) for match in TOKEN.finditer(text) if match[1]]


def is_name(token: str | None) -> bool:
    return bool(token) and IDENT.match(token) is not None


class _Scanner:
    """Walk one file's tokens, keeping a stack of namespace, class and block scopes."""

    def __init__(self, path: str, text: str):
        self.path = path
        self.source = text
        self.tokens = tokenize(text)
        self.newlines: list[int] | None = None
        self.blocks = 0
        self.stack: list[tuple[str, tuple[str, ...]]] = []  # (ns | class | block, path parts)
        self.pending: tuple[str, tuple[str, ...]] | None = None
        self.template: str | None = None  # empty, params or instantiation
        self.prev: str | None = None
        self.found: list[Declaration] = []

    def text(self, index: int) -> str | None:
        return self.tokens[index][0] if index < len(self.tokens) else None

    def scope(self) -> tuple[str, ...]:
        return tuple(part for _, parts in self.stack for part in parts)

    def line(self, index: int) -> int:
        if self.newlines is None:
            self.newlines = [match.start() for match in re.finditer("\n", self.source)]
        return bisect.bisect_right(self.newlines, self.tokens[index][1]) + 1

    def in_class(self) -> bool:
        return bool(self.stack) and self.stack[-1][0] == "class"

    def skip_balanced(self, index: int, opening: str, closing: str) -> int:
        """Return the index after the token closing the bracket opened at index."""
        depth, parens = 0, 0
        while index < len(self.tokens):
            token = self.tokens[index][0]
            if opening != "(" and token == "(":
                parens += 1
            elif opening != "(" and token == ")":
                parens -= 1
            elif parens == 0 and token == opening:
                depth += 1
            elif parens == 0 and token == closing:
                depth -= 1
                if depth == 0:
                    return index + 1
            elif token in STATEMENT_ENDS and opening == "<":
                return index  # not a template argument list after all
            index += 1
        return index

    def run(self) -> list[Declaration]:
        index, tokens = 0, self.tokens
        while index < len(tokens):
            if self.blocks:  # only braces and statement ends matter inside a function body
                token = tokens[index][0]
                if token in STATEMENT_ENDS:
                    self.end_statement(token)
                index += 1
            else:
                index = self.step(index)
        return self.found

    def step(self, index: int) -> int:
        token = self.text(index)
        if token in STATEMENT_ENDS:
            self.end_statement(token)
            return index + 1
        if token == "(":
            self.prev = ")"
            return self.skip_balanced(index, "(", ")")
        handler = HANDLERS.get(token)
        if handler:
            return handler(self, index)
        if token in CLASS_KEYS and self.at_statement_start():
            return self.class_head(index)
        self.prev = token
        return index + 1

    def end_statement(self, token: str) -> None:
        if token == "{":
            entry = self.pending if self.pending and not self.blocks else ("block", ())
            self.stack.append(entry)
            self.blocks += entry[0] == "block"
        elif token == "}" and self.stack:
            self.blocks -= self.stack.pop()[0] == "block"
        self.pending, self.template, self.prev = None, None, token

    def at_statement_start(self) -> bool:
        prev = self.prev
        return (prev in (None, ";", "{", "}", ":", "<template>")
                or (prev is not None and MACRO.match(prev) is not None))

    def namespace(self, index: int) -> int:
        index += 1
        parts: list[str] = []
        while self.text(index) not in (None, "{", ";", "="):
            token = self.text(index)
            if is_name(token) and token != "inline":
                parts.append(token)
            index += 1
        if self.text(index) == "{":
            self.pending = ("ns", tuple(parts) or (f"<anonymous {self.path}>",))
            return index
        while self.text(index) not in (None, ";"):
            index += 1  # namespace alias
        return index

    def extern_block(self, index: int) -> int:
        if self.text(index + 1) == "{":
            self.pending = ("ns", ())
        self.prev = "extern"
        return index + 1

    def enum_head(self, index: int) -> int:
        self.prev = "enum"
        return index + (2 if self.text(index + 1) in ("class", "struct") else 1)

    def template_head(self, index: int) -> int:
        if self.text(index + 1) != "<":
            self.template, self.prev = "instantiation", "<template>"
            return index + 1
        end = self.skip_balanced(index + 1, "<", ">")
        self.template = "empty" if end == index + 3 else "params"
        self.prev = "<template>"
        return end

    def read_head(self, index: int) -> tuple[list[str], int]:
        """Read the identifiers and `::` after a class-key, skipping attributes."""
        words: list[str] = []
        while index < len(self.tokens):
            token = self.text(index)
            if token == "[" and self.text(index + 1) == "[":
                index = self.skip_balanced(index, "[", "]")
            elif token in ATTRIBUTE_CALLS and self.text(index + 1) == "(":
                index = self.skip_balanced(index + 1, "(", ")")
            elif token == "::" or is_name(token):
                words.append(token)
                index += 1
            else:
                break
        return words, index

    @staticmethod
    def split_name(words: list[str]) -> tuple[list[str], list[str]] | None:
        """Split [macros..., qualified name] and reject heads that declare a variable."""
        if words and words[-1] == "final":
            words = words[:-1]
        if not words or words[-1] == "::":
            return None
        start = len(words) - 1
        while start >= 2 and words[start - 1] == "::" and is_name(words[start - 2]):
            start -= 2
        if start >= 1 and words[start - 1] == "::":
            start -= 1
        macros, name = words[:start], [word for word in words[start:] if word != "::"]
        if words[start] == "::":
            name.insert(0, "")
        if any(MACRO.match(word) is None for word in macros):
            return None
        return macros, name

    def class_head(self, index: int) -> int:
        key, line = self.text(index), self.line(index)
        words, index = self.read_head(index + 1)
        split = self.split_name(words)
        terminator = self.text(index)
        template, self.template = self.template, None
        if split is None:
            self.prev = words[-1] if words else key
            return index
        name = split[1]
        specialized = terminator == "<"
        if specialized:
            index = self.skip_balanced(index, "<", ">")
            terminator = self.text(index)
        if terminator == ":":
            while self.text(index) not in (None, "{", ";"):
                index += 1
            terminator = self.text(index)
        if terminator not in ("{", ";"):
            self.prev = name[-1]
            return index
        if terminator == "{":
            self.pending = ("class", tuple(name) if name[0] else tuple(name[1:]))
        if key != "union":
            self.record(key, name, line, terminator, specialized or template == "instantiation")
        return index

    def record(self, key: str, name: list[str], line: int, terminator: str, specialized: bool) -> None:
        qualified = len(name) > 1
        scope = (tuple(name[1:-1]) if name[0] == "" else self.scope() + tuple(name[:-1]))
        if specialized:
            kind = "specialization"
        elif terminator == "{":
            kind = "definition"
        elif qualified:
            return  # `class A::B;` is not a valid forward declaration
        else:
            kind = "forward"
        self.found.append(Declaration(self.path, line, key, name[-1], kind, (scope,)))

    def friend(self, index: int) -> int:
        self.prev = "friend"
        key = self.text(index + 1)
        if not self.in_class() or key not in ("class", "struct"):
            return index + 1
        words, end = self.read_head(index + 2)
        split = self.split_name(words)
        if split is None or self.text(end) != ";" or split[0]:
            return index + 2
        name = split[1]
        scope = self.scope()
        if name[0] == "":
            scopes = (tuple(name[1:-1]),)
        else:
            scopes = tuple(scope[:length] + tuple(name[:-1]) for length in range(len(scope), -1, -1))
        self.found.append(Declaration(self.path, self.line(index), key, name[-1], "friend", scopes))
        self.template = None
        return end


HANDLERS = {
    "namespace": _Scanner.namespace,
    "template": _Scanner.template_head,
    "enum": _Scanner.enum_head,
    "friend": _Scanner.friend,
    "extern": _Scanner.extern_block,
}


def scan_source(path: str, text: str) -> list[Declaration]:
    return _Scanner(path, text).run()


def find_mismatches(sources: dict[str, str]) -> list[str]:
    """Return one message per declaration whose class-key differs from its definition."""
    return check_declarations([declaration for path, text in sources.items()
                               for declaration in scan_source(path, text)])


def check_declarations(declarations: list[Declaration]) -> list[str]:
    definitions: dict[tuple[tuple[str, ...], str], list[Declaration]] = defaultdict(list)
    declared: set[tuple[tuple[str, ...], str]] = set()
    for declaration in declarations:
        if declaration.kind == "definition":
            definitions[(declaration.scopes[0], declaration.name)].append(declaration)
        if declaration.kind in ("definition", "forward"):
            declared.add((declaration.scopes[0], declaration.name))
    messages = []
    for declaration in declarations:
        if declaration.kind == "definition":
            continue
        for scope in declaration.scopes:
            if (scope, declaration.name) not in declared:
                continue
            found = definitions.get((scope, declaration.name), [])
            keys = {definition.key for definition in found}
            if len(keys) == 1 and declaration.key not in keys:
                definition = found[0]
                messages.append(
                    f"{declaration.path}:{declaration.line}: {declaration.kind} uses "
                    f"'{declaration.key} {declaration.name}' but {definition.path}:{definition.line} "
                    f"defines '{definition.key} {declaration.name}'; MSVC encodes the class-key "
                    f"in symbols, so use '{definition.key}'")
            break
    return messages


def tracked_sources(repo: Path) -> dict[str, str]:
    output = subprocess.check_output(["git", "-C", str(repo), "ls-files", "-z"], text=True)
    sources = {}
    for relative in output.split("\0"):
        path = repo / relative
        if (Path(relative).suffix.lower() in SOURCE_SUFFIXES and not relative.startswith(EXCLUDED_PREFIXES)
                and path.is_file()):
            sources[relative] = path.read_text(encoding="utf-8", errors="replace")
    return sources


def main(repo: Path | None = None) -> int:
    repo = repo or Path(__file__).resolve().parents[1]
    messages = find_mismatches(tracked_sources(repo))
    for message in messages:
        print(message)
    print(f"Class-key mismatches: {len(messages)}")
    return 1 if messages else 0


if __name__ == "__main__":
    sys.exit(main())
