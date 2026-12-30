"""Regression cases for the guard against file-scope names that clash in a merged build."""
# SPDX-License-Identifier: GPL-2.0-or-later

import contextlib
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "CI"))

from check_unity_name_clashes import clashes, main, standalone_sources, unity_targets


def private(text, namespace=""):
    body = f"namespace\n{{\n{text}\n}}\n"
    return f"namespace {namespace}\n{{\n{body}}}\n" if namespace else body


class UnityNameClashesTest(unittest.TestCase):
    def found(self, **files):
        """Clashing names; `name_h` stands for name.h, every other file is a source of the target."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            for name, text in files.items():
                (root / (name[:-2] + ".h" if name.endswith("_h") else name + ".cpp")).write_text(text)
            sources = [str(root / f"{name}.cpp") for name in files if not name.endswith("_h")]
            return sorted({"::".join(scope + (name,)) for scope, name, _, _ in clashes(sources, root)})

    def test_a_private_name_in_two_files_is_found(self):
        for text in ("constexpr int WIDTH = 3;", "const PlayerColor WIDTH(0);", "struct WIDTH { int value; };",
                     "enum class WIDTH { ONE };", "int WIDTH(int value) { return value; }"):
            with self.subTest(text):
                self.assertEqual(self.found(first=private(text), second=private(text)), ["WIDTH"])
        for text in ("static int helper(int value) { return value; }", "static constexpr int helper = 3;"):
            with self.subTest(text):
                self.assertEqual(self.found(first=text, second=text), ["helper"])

    def test_every_pair_of_the_target_counts_not_only_neighbours(self):
        files = {f"file{index}": private(f"int only{index}() {{ return 0; }}") for index in range(20)}
        files["file0"] += private("constexpr int GAP = 1;")
        files["file19"] += private("constexpr int GAP = 2;")
        self.assertEqual(self.found(**files), ["GAP"])

    def test_the_enclosing_named_namespace_separates_names(self):
        text = "constexpr int WIDTH = 3;"
        self.assertEqual(self.found(first=private(text, "one"), second=private(text, "two")), [])
        self.assertEqual(self.found(first=private(text, "one"), second=private(text, "one")), ["one::WIDTH"])

    def test_names_inside_classes_and_functions_are_ignored(self):
        first = "void Window::show()\n{\n\tconst int width = 3;\n}\nstruct Window::State\n{\n\tint width;\n};\n"
        second = "void Panel::show()\n{\n\tconst int width = 4;\n}\nstruct Window::State\n{\n\tint width;\n};\n"
        self.assertEqual(self.found(first=first, second=second), [])

    def test_a_private_overload_is_found(self):
        self.assertEqual(self.found(first=private("int rank(int value) { return value; }"),
            second=private("int rank(const Hero & hero) { return 0; }")), ["rank"])

    def test_a_private_overload_of_another_files_public_function_is_found(self):
        # The town converts to a number, so the merged build called the private function for it.
        self.assertEqual(self.found(program=private("int power(int rank) { return rank; }", "governors"),
            Town_h="namespace governors\n{\nint power(const Town & town);\n}\n",
            town='#include "Town.h"\nnamespace governors\n{\nint use(const Town & town) { return power(town); }\n}\n'),
            ["governors::power"])

    def test_a_private_name_that_hides_an_outer_name_is_found(self):
        user = private("int limit() { return 1; }") + "namespace rules\n{\nint use() { return limit(); }\n}\n"
        self.assertEqual(self.found(first=private("int limit() { return 2; }", "rules"), second=user), ["rules::limit"])
        self.assertEqual(self.found(first=private("int limit() { return 2; }", "rules"),
            second=user.replace("return limit()", "return Other::limit()")), [])

    def test_a_private_name_that_is_a_namespace_elsewhere_is_found(self):
        header = "#pragma once\nnamespace rules::status\n{\nint read();\n}\n"
        self.assertEqual(self.found(first=private("int status() { return 1; }", "rules"), Status_h=header,
            second='#include "Status.h"\n'), ["rules::status"])
        self.assertEqual(self.found(first=private("int status() { return 1; }", "other"), Status_h=header,
            second='#include "Status.h"\n'), [])

    def test_a_nested_namespace_that_hides_an_outer_one_is_found(self):
        muster = "#pragma once\nnamespace muster\n{\nint week();\n}\n"
        user = '#include "Muster.h"\nnamespace planner\n{\nint use() { return muster::week(); }\n}\n'
        nested = "namespace planner\n{\nnamespace muster\n{\nint plan() { return 1; }\n}\n}\n"
        self.assertEqual(self.found(first=nested, second=user, Muster_h=muster), ["planner::muster"])
        self.assertEqual(self.found(first=nested, second=user.replace("return muster", "return ::muster"),
            Muster_h=muster), [])

    def test_a_directive_inside_a_function_is_found(self):
        layout = "#pragma once\nnamespace layout\n{\nconstexpr int CELL = 3;\nconstexpr int ROW = 4;\n}\n"
        user = '#include "Layout.h"\nint use()\n{\n\tusing namespace layout;\n\treturn CELL;\n}\n'
        self.assertEqual(self.found(first=private("constexpr int CELL = 5;"), second=user, Layout_h=layout), ["CELL"])
        self.assertEqual(self.found(first=private("constexpr int ROW = 5;"), second=user, Layout_h=layout), [])

    def test_two_directives_that_offer_the_same_name_are_found(self):
        card = "#pragma once\nnamespace card\n{\ninline constexpr int HEIGHT = 3;\n}\n"
        window = card.replace("card", "window")
        user = '#include "Window.h"\nint use()\n{\n\tusing namespace window;\n\treturn HEIGHT;\n}\n'
        leaking = '#include "Card.h"\nusing namespace card;\nint one() { return 1; }\n'
        inside = '#include "Card.h"\nint one()\n{\n\tusing namespace card;\n\treturn HEIGHT;\n}\n'
        headers = {"Card_h": card, "Window_h": window}
        self.assertEqual(self.found(first=leaking, second=user, **headers), ["window::HEIGHT"])
        self.assertEqual(self.found(first=inside, second=user, **headers), [])
        self.assertEqual(self.found(first=leaking, second=user.replace("return HEIGHT", "return window::HEIGHT"),
            **headers), [])
        # The first file that leaves the namespace open need not see the name.
        blind = '#include "Early.h"\nusing namespace card;\n'
        self.assertEqual(self.found(early=blind, first=leaking, second=user,
            Early_h="#pragma once\nnamespace card\n{\nint early();\n}\n", **headers), ["window::HEIGHT"])

    def test_a_directive_beside_a_using_declaration_of_the_same_name_is_accepted(self):
        detail = "#pragma once\nnamespace rules\n{\nnamespace detail\n{\nint read(int value);\n}\n}\n"
        self.assertEqual(self.found(Detail_h=detail,
            first='#include "Detail.h"\nnamespace rules\n{\nusing detail::read;\nint one() { return read(1); }\n}\n',
            second='#include "Detail.h"\nnamespace rules\n{\nusing namespace detail;\nint two() { return read(2); }\n}\n'), [])

    def test_a_private_header_name_clashes_with_a_source_that_does_not_see_it(self):
        self.assertEqual(self.found(Panel_h="#pragma once\nstatic constexpr int LINE = 30;\n",
            panel='#include "Panel.h"\n', other=private("constexpr int LINE = 20;")), ["LINE"])
        self.assertEqual(self.found(Panel_h="#pragma once\nstatic constexpr int LINE = 30;\n",
            panel='#include "Panel.h"\n', other='#include "Panel.h"\n'), [])

    def test_repeatable_definitions_must_be_identical(self):
        for same, changed in (("using Rows = std::vector<int>;", "using Rows = std::vector<long>;"),
                              ("using rules::Rows;", "using texts::Rows;"),
                              ("namespace Rows = rules::rows;", "namespace Rows = texts::rows;"),
                              ("#define Rows 1", "#define Rows 2")):
            with self.subTest(same):
                self.assertEqual(self.found(first=same + "\n", second=same + "\n"), [])
                self.assertEqual(self.found(first=same + "\n", second=changed + "\n"), ["Rows"])
        self.assertEqual(self.found(first="#define Rows 1\n#undef Rows\n", second="#define Rows 2\n"), [])

    def test_a_reviewed_exception_needs_a_reason(self):
        marked = private("constexpr int WIDTH = 3; // unity-name-checked: the other file is Windows only")
        bare = private("constexpr int WIDTH = 3; // unity-name-checked:")
        self.assertEqual(self.found(first=marked, second=private("constexpr int WIDTH = 4;")), [])
        self.assertEqual(self.found(first=bare, second=private("constexpr int WIDTH = 4;")), ["WIDTH"])

    def test_statements_that_continue_after_a_brace_keep_the_scope(self):
        case = "INSTANTIATE_TEST_SUITE_P(All, Case, Values(Row{1}, Row{2}), [](const auto & info) { return info.name; });\n"
        constructor = "Match::Match(int first)\n\t: sides{first}\n\t, days(first)\n{\n\tvalidate();\n}\n"
        for text in (case, constructor):
            with self.subTest(text):
                body = f"namespace one\n{{\n{text}namespace\n{{\nint after() {{ return 0; }}\n}}\n}}\n"
                self.assertEqual(self.found(first=body, second=private("int after() { return 1; }")), [])
                self.assertEqual(self.found(first=body, second=private("int after() { return 1; }", "one")), ["one::after"])


class UnityTargetsTest(unittest.TestCase):
    def result(self, directory):
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            return main([directory])

    def project(self, directory, second):
        root = Path(directory)
        (root / "lib").mkdir()
        (root / "cmake_modules").mkdir()
        (root / "cmake_modules/NewHorizonsUnityBuild.cmake").write_text(
            'if(target STREQUAL "game")\n\tset(standalone\n\t\talone.cpp)\nendif()\n')
        (root / "lib/CMakeLists.txt").write_text("set(game_SRCS\n\tfirst.cpp\n\talone.cpp # comment (with a bracket\n)\n"
            "if(NOT MINIMAL)\n\tlist(APPEND game_SRCS second.cpp ${CMAKE_BINARY_DIR}/Version.cpp)\nendif()\n"
            "add_library(game OBJECT ${game_SRCS})\nadd_library(other alone.cpp)\nnh_enable_unity_build(game)\n")
        (root / "lib/first.cpp").write_text(private("constexpr int WIDTH = 3;"))
        (root / "lib/alone.cpp").write_text(private("constexpr int WIDTH = 4;"))
        (root / "lib/second.cpp").write_text(second)
        subprocess.run(["git", "init", "-q", directory], check=True)
        subprocess.run(["git", "-C", directory, "add", "."], check=True)
        return root.resolve()

    def test_sources_come_from_the_build_files_without_the_standalone_ones(self):
        with tempfile.TemporaryDirectory() as directory:
            root = self.project(directory, "")
            [(target, sources)] = unity_targets(root)
            self.assertEqual((target, [Path(source).name for source in sources]), ("game", ["first.cpp", "second.cpp"]))
            self.assertEqual(self.result(directory), 0)

    def test_a_clash_fails_the_check(self):
        with tempfile.TemporaryDirectory() as directory:
            self.project(directory, private("constexpr int WIDTH = 5;"))
            self.assertEqual(self.result(directory), 1)

    def test_no_unity_target_fails_the_check(self):
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run(["git", "init", "-q", directory], check=True)
            self.assertEqual(self.result(directory), 1)

    def test_this_repository_lists_its_unity_targets(self):
        targets = dict(unity_targets(ROOT))
        self.assertEqual(set(targets), {"vcmiMain", "vcmiclientcommon", "vcmiservercommon", "Nullkiller2", "vcmitest"})
        for target, sources in targets.items():
            self.assertGreater(len(sources), 50, target)
        self.assertIn("CBonusTypeHandler.cpp", standalone_sources(ROOT)["vcmiMain"])
        self.assertFalse([source for source in targets["vcmiMain"] if source.endswith("AIFactory.cpp")])


if __name__ == "__main__":
    unittest.main()
