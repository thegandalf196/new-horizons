"""Regression cases for the guard against results that depend on memory addresses."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_pointer_order import find_problems, main


def problems(source, lookup=None, iterated=None, **files):
    sources = {"lib/Rule.cpp": source, **{f"lib/{name}.{'h' if name[0].isupper() else 'cpp'}": text for name, text in files.items()}}
    found, _ = find_problems(sources, lookup or {}, iterated or {})
    return found


class PointerOrderTest(unittest.TestCase):
    def test_pointer_keys_are_found(self):
        for declaration in ("std::set<const CGHeroInstance *> found;", "std::map<Quest*, si32> found;",
                            "std::unordered_map<const Bonus *, int> found;", "std::set<std::shared_ptr<Zone>> found;",
                            "std::map<std::pair<CGDwelling *, int>, int> found;", "std::set<const CStack *> found{one};",
                            "std::map<\n\tconst CStack *,\n\tint> found;"):
            with self.subTest(declaration):
                self.assertEqual([text.split()[1] for text in problems(declaration)], ["found"])

    def test_other_keys_and_own_comparators_are_accepted(self):
        for declaration in ("std::set<ObjectInstanceID> found;", "std::map<int, const CStack *> found;",
                            "std::map<const CGHeroInstance *, int, HeroPointerComparator> found;",
                            "std::set<std::shared_ptr<Zone>, ZoneIdLess> found;", "std::vector<const CStack *> found;",
                            "// std::set<const CStack *> found;"):
            with self.subTest(declaration):
                self.assertEqual(problems(declaration), [])

    def test_an_alias_is_followed(self):
        for alias in ("using Nodes = std::set<const Node *>;", "typedef std::set<const Node *> Nodes;"):
            with self.subTest(alias):
                self.assertEqual([text.split()[1] for text in problems("Nodes next;", Types=alias)], ["next"])

    def test_a_searched_container_passes_until_something_iterates_over_it(self):
        declaration = "std::set<const CStack *> seen;\n"
        lookup = {"lib/Rule.cpp": {"seen"}}
        self.assertEqual(problems(declaration + "if(seen.contains(stack)) return;", lookup), [])
        for loop in ("for(const auto * stack : seen) use(stack);", "std::vector<const CStack *> all(seen.begin(), seen.end());"):
            with self.subTest(loop):
                found = problems(declaration + loop, lookup)
                self.assertEqual(len(found), 1)
                self.assertIn("iterated over in lib/Rule.cpp", found[0])

    def test_a_member_is_checked_in_the_files_that_include_its_header(self):
        header = "class Rule\n{\n\tstd::map<const CStack *, int> rows;\n};"
        loop = "for(const auto & [stack, value] : rows) use(value);"
        lookup = {"lib/Data.h": {"rows"}}
        self.assertEqual(problems(loop, lookup, Data=header), [])
        self.assertIn("lib/Rule.cpp", problems('#include "../lib/Data.h"\n' + loop, lookup, Data=header)[0])

    def test_a_reviewed_iteration_passes(self):
        source = "std::set<const CStack *> all;\nfor(const auto * stack : all) heal(stack);"
        self.assertEqual(problems(source, iterated={"lib/Rule.cpp": {"all": "each stack on its own"}}), [])

    def test_a_stale_entry_is_reported(self):
        self.assertIn("remove its entry", problems("int none;", {"lib/Rule.cpp": {"gone"}})[0])
        self.assertIn("remove its entry", problems("int none;", iterated={"lib/Rule.cpp": {"gone": "why"}})[0])

    def test_repository_is_reviewed(self):
        self.assertEqual(main(), 0)


if __name__ == "__main__":
    unittest.main()
