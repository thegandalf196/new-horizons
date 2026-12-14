"""Regression cases for the damage-producer classification guard."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_damage_producers import ATTACK, CALLER, MAGIC, SPELL, UNCLASSIFIED, file_issues, main

PATH = "server/Example.cpp"
LITERAL = "battle::DamageKind::%s"
HIT = "CStack::prepareAttacked(hit, handler.getRandomGenerator(), target->acquireState(),\n\t%s, false, false);\n"
MAGICAL = "const battle::DamageContext context{battle::DamageClass::MAGICAL, battle::DamageOrigin::PERIODIC};\n"
POISON = "const battle::DamageContext context{battle::DamageClass::PHYSICAL, battle::DamageOrigin::PERIODIC};\n"
DERIVED = HIT % "battle::damageKind(context)"
WHY = "a reviewed reason"
CALL = "nativeEvents::damage(context, *unit, amount, source%s);\n"
RULE = "const auto kind = damageContext ? battle::damageKind(*damageContext) : battle::spellDamageKind(magical || spell);\n"


def issues(source, producers=None, callers=None, direct=None, path=PATH):
    return file_issues(path, source, producers, callers, direct)


class DamageProducerTest(unittest.TestCase):
    def test_accepts_a_listed_literal_past_nested_calls_and_line_breaks(self):
        self.assertEqual(issues(HIT % LITERAL % MAGIC, [(MAGIC, WHY)]), [])

    def test_a_new_producer_must_be_listed(self):
        found = issues(HIT % LITERAL % MAGIC)
        self.assertEqual(len(found), 1)
        self.assertIn("update PRODUCERS", found[0])

    def test_a_reclassified_producer_must_be_listed(self):
        self.assertTrue(issues(HIT % LITERAL % UNCLASSIFIED, [(MAGIC, WHY)]))

    def test_a_removed_producer_must_leave_the_list(self):
        self.assertTrue(issues("int unrelated; // prepareAttacked\n", [(MAGIC, WHY)]))

    def test_unclassified_damage_must_say_why(self):
        self.assertTrue(issues(HIT % LITERAL % UNCLASSIFIED, [(UNCLASSIFIED, "")]))

    def test_a_derived_kind_is_pinned_by_the_class_of_its_context(self):
        self.assertEqual(issues(MAGICAL + DERIVED, [(MAGIC, WHY)]), [])
        self.assertEqual(issues(POISON + DERIVED, [(UNCLASSIFIED, WHY)]), [])
        self.assertTrue(issues(POISON + DERIVED, [(MAGIC, WHY)]))

    def test_a_context_changed_after_its_declaration_cannot_be_pinned(self):
        changed = MAGICAL.replace("const ", "") + "context.damageClass = battle::DamageClass::PHYSICAL;\n" + DERIVED
        self.assertTrue(any("can pin" in issue for issue in issues(changed, [(MAGIC, WHY)])))

    def test_the_spell_and_attack_rules_are_named(self):
        spell = "const auto context = mechanics->spellDamageContext(unit);\n" + DERIVED
        self.assertEqual(issues(spell, [(SPELL, WHY)]), [])
        attack = "auto context = battleConsecratedArms::damageContext(arms, *target, battle::strikeDamageClass(bai));\n" + DERIVED
        self.assertEqual(issues(attack, [(ATTACK, WHY)]), [])

    def test_rejects_a_kind_hidden_behind_another_expression(self):
        self.assertTrue(any("can pin" in issue for issue in issues(HIT % "chooseSomething()", [("?", WHY)])))

    def test_a_local_named_kind_is_only_the_reviewed_caller_rule(self):
        self.assertEqual(issues(RULE + HIT % "kind", [(CALLER, WHY)]), [])
        self.assertTrue(issues("const auto kind = battle::DamageKind::UNCLASSIFIED;\n" + HIT % "kind", [(CALLER, WHY)]))
        self.assertTrue(issues(RULE + "kind = battle::DamageKind::UNCLASSIFIED;\n" + HIT % "kind", [(CALLER, WHY)]))

    def test_rejects_the_convenience_overload_in_production(self):
        self.assertTrue(any("static" in issue for issue in issues("unit->prepareAttacked(hit, rng);\n")))

    def test_spacing_and_line_breaks_do_not_hide_a_call(self):
        for call in ("CStack::prepareAttacked (", "CStack::\n\tprepareAttacked(", "CStack ::prepareAttacked\n("):
            source = (HIT % LITERAL % MAGIC).replace("CStack::prepareAttacked(", call)
            self.assertEqual(issues(source, [(MAGIC, WHY)]), [], call)
            self.assertTrue(issues(source), call)

    def test_rejects_a_pointer_an_alias_and_a_foreign_definition(self):
        for source in ("auto prepare = &CStack::prepareAttacked;\n", "auto prepare = CStack::prepareAttacked;\n",
                       "using S = CStack;\n" + (HIT % LITERAL % MAGIC).replace("CStack::", "S::"),
                       "using CStack::prepareAttacked;\n",
                       "void Other::prepareAttacked(BattleStackAttacked & hit)\n{\n}\n"):
            self.assertTrue(issues(source), source)

    def test_comments_and_strings_are_not_code(self):
        self.assertEqual(issues("// CStack::prepareAttacked(a, b, c, d);\nconst char * name = \"prepareAttacked(\";\n"), [])

    def test_callers_of_native_damage_are_listed_with_the_kind_they_select(self):
        self.assertEqual(issues(CALL % ", true", callers=[(MAGIC, WHY)]), [])
        self.assertEqual(issues(CALL % ", false", callers=[(UNCLASSIFIED, WHY)]), [])
        self.assertEqual(issues(CALL % ", false, spell", callers=[(MAGIC, WHY)]), [])
        self.assertTrue(issues(CALL % ", true"))
        self.assertTrue(issues(CALL % ", false", callers=[(MAGIC, WHY)]))

    def test_a_caller_may_not_rely_on_the_default_argument(self):
        self.assertTrue(any("magical" in issue for issue in issues(CALL % "", callers=[(UNCLASSIFIED, WHY)])))
        self.assertTrue(any("magical" in issue for issue in issues(CALL % ", isMagical", callers=[(MAGIC, WHY)])))

    def test_a_caller_with_a_context_follows_the_context(self):
        source = POISON + CALL % ", true, nullptr, false, false, nullptr, &context"
        self.assertEqual(issues(source, callers=[(UNCLASSIFIED, WHY)]), [])
        self.assertTrue(issues(CALL % ", true, nullptr, false, false, nullptr, contextFromElsewhere()", callers=[(MAGIC, WHY)]))

    def test_unqualified_calls_inside_the_namespace_and_aliases_count(self):
        inside = "namespace nativeEvents\n{\nvoid f()\n{\n\tdamage(context, *unit, amount, source, true);\n}\n}\n"
        self.assertTrue(issues(inside))
        self.assertEqual(issues(inside, callers=[(MAGIC, WHY)]), [])
        self.assertEqual(issues("int total = tactics.damage(a, b);\nint64_t x = other::damage(a);\n", path="AI/Example.cpp"), [])
        for alias in ("using nativeEvents::damage;\n", "namespace events = nativeEvents;\n", "using namespace nativeEvents;\n",
                      "auto call = &nativeEvents::damage;\n"):
            self.assertTrue(issues(alias), alias)

    def test_direct_state_damage_is_recorded(self):
        source = "state->damage(amount);\ncopy . damageWithContext(amount, false, provenance, context);\n"
        self.assertTrue(issues(source))
        self.assertEqual(issues(source, direct=(2, WHY)), [])
        self.assertEqual(issues(source, path="AI/Example.cpp"), [])

    def test_the_tree_matches_the_reviewed_list(self):
        self.assertEqual(main(), 0)


if __name__ == "__main__":
    unittest.main()
