"""Regression cases for the guard that every window says what Escape does."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_window_escape import find_problems, main

BASES = """class WindowBase : public CIntObject
{
};
class CWindowObject : public WindowBase
{
};
"""


def problems(source, configs=None, delegates=None, reviewed=None):
    found, _ = find_problems({"client/Bases.h": BASES, "client/Window.cpp": source},
                             configs or {}, delegates or {}, reviewed or {})
    return found


def window(name, body, bases="CWindowObject"):
    return f"class {name} : public {bases}\n{{\n}};\n\n{name}::{name}()\n{{\n{body}\n}}\n"


class WindowEscapeTest(unittest.TestCase):
    def test_ok_button_bound_to_enter_only_is_rejected(self):
        found = problems(window("COkWindow", "\tok = button(EShortcut::GLOBAL_ACCEPT);"))
        self.assertEqual(len(found), 1)
        self.assertTrue(found[0].startswith("client/Window.cpp: COkWindow ignores Escape."))

    def test_cancel_and_return_are_accepted(self):
        for shortcut in ("GLOBAL_CANCEL", "GLOBAL_RETURN"):
            self.assertEqual(problems(window("CDialog", f"\tb = button(EShortcut::{shortcut});")), [])

    def test_a_comment_or_text_is_not_a_binding(self):
        self.assertEqual(len(problems(window("CDialog", '\t// GLOBAL_CANCEL\n\tlog("GLOBAL_RETURN");'))), 1)

    def test_binding_is_inherited(self):
        source = window("CBase", "\tb = button(EShortcut::GLOBAL_RETURN);") + window("CChild", "", "CBase")
        self.assertEqual(problems(source), [])

    def test_binding_of_another_window_does_not_count(self):
        source = window("CFirst", "\tb = button(EShortcut::GLOBAL_RETURN);") + window("CSecond", "")
        self.assertEqual([text.split()[1] for text in problems(source)], ["CSecond"])

    def test_nested_section_counts_for_its_window_but_a_nested_window_does_not(self):
        source = """class COuter : public CWindowObject
{
	class Section : public CIntObject
	{
	};
	class Details : public CWindowObject
	{
	};
};

COuter::Section::Section()
{
	exit = button(EShortcut::GLOBAL_RETURN);
}

COuter::Details::Details()
{
	ok = button(EShortcut::GLOBAL_ACCEPT);
}
"""
        self.assertEqual([text.split()[1] for text in problems(source)], ["Details"])

    def test_only_an_unconditional_popup_is_exempt(self):
        popup = "class CHint : public CWindowObject\n{\n};\n\nCHint::CHint(bool popup)\n\t: CWindowObject(%s)\n{\n}\n"
        self.assertEqual(problems(popup % "BORDERED | RCLICK_POPUP"), [])
        self.assertEqual(len(problems(popup % "BORDERED | (popup ? RCLICK_POPUP : 0)")), 1)

    def test_widget_pushed_by_type_is_a_window(self):
        source = "class CList : public CIntObject\n{\n};\n\nvoid open()\n{\n\twindows().createAndPushWindow<CList>();\n}\n"
        self.assertEqual([text.split()[1] for text in problems(source)], ["CList"])

    def test_widget_file_hotkey_is_a_binding(self):
        source = window("CConfigured", '\tbuild(JsonPath::builtin("config/widgets/some.json"));')
        self.assertEqual(problems(source, {"config/widgets/some.json": '"hotkey": "globalReturn"'}), [])
        self.assertEqual(len(problems(source, {"config/widgets/some.json": '"hotkey": "globalAccept"'})), 1)

    def test_reviewed_and_delegated_entries_are_used_and_kept_current(self):
        silent = window("CChoice", "")
        self.assertEqual(problems(silent, reviewed={"CChoice": "mandatory"}), [])
        bound = window("CChoice", "\tb = button(EShortcut::GLOBAL_CANCEL);")
        self.assertIn("remove it from REVIEWED", problems(bound, reviewed={"CChoice": "mandatory"})[0])
        self.assertIn("is not a window any more", problems("", reviewed={"CGone": "mandatory"})[0])
        widget = "class CWidget : public CIntObject\n{\n\tint key = GLOBAL_CANCEL;\n};\n"
        self.assertEqual(problems(silent + widget, delegates={"CChoice": "CWidget"}), [])

    def test_repository_is_clean(self):
        self.assertEqual(main(), 0)


if __name__ == "__main__":
    unittest.main()
