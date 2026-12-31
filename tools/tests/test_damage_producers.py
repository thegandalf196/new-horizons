"""Regression cases for the damage-producer classification guard."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_damage_producers import ATTACK, AUTHOR, CALLER, MAGIC, PRODUCERS, RANGED, SPELL, UNCLASSIFIED, file_issues, main
import check_magic_resistance_sources
import check_resistance_sources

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

    def test_rain_records_magic_then_ranged_in_source_order(self):
        path = "server/battles/BattleActionProcessor.cpp"
        rain = [pair for pair in PRODUCERS[path] if pair[1].startswith("Rain of Arrows")]
        self.assertEqual([kind for kind, _ in rain], [MAGIC, RANGED])
        magic, ranged = HIT % LITERAL % MAGIC, HIT % LITERAL % RANGED
        self.assertEqual(issues(magic + ranged, rain, path=path), [])
        for wrong in (ranged + magic, ranged + ranged, magic, ranged):
            self.assertTrue(issues(wrong, rain, path=path))

    def test_a_new_producer_must_be_listed(self):
        found = issues(HIT % LITERAL % MAGIC)
        self.assertEqual(len(found), 1)
        self.assertIn("update PRODUCERS", found[0])

    def test_a_reclassified_producer_must_be_listed(self):
        self.assertTrue(issues(HIT % LITERAL % UNCLASSIFIED, [(MAGIC, WHY)]))

    def test_a_new_way_for_a_spell_to_deal_damage_must_say_how_it_meets_the_stance(self):
        way = "const auto damage = spell.adjustRawDamage(caster, target, raw);\nreturn %s;\n"
        through = way % "newHorizonsMetamagic::deferredSpellDamage(damage, captured, author, battle, target, owner)"
        self.assertTrue(issues(way % "damage"))
        self.assertEqual(file_issues(PATH, through, None, stance=(1, AUTHOR, WHY)), [])
        self.assertTrue(file_issues(PATH, way % "damage", None, stance=(1, AUTHOR, WHY)))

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


class PhysicalProtectionSourcesTest(unittest.TestCase):
    """What reduces a producer's physical damage: CI/check_resistance_sources.py."""

    def test_every_protection_in_the_tree_is_migrated_or_recorded(self):
        self.assertEqual(check_resistance_sources.main(), 0)

    def test_an_unrecorded_and_a_stale_source_are_both_reported(self):
        report = check_resistance_sources.Report()
        both = report.compare("payload field", {"known", "newShieldReductionPercent"}, {"known", "gone"},
                              "is not recorded", "no longer exists")
        self.assertEqual(both, ["known"])
        self.assertEqual(report.errors, ["payload field newShieldReductionPercent is not recorded",
                                         "payload field gone no longer exists"])

    def test_a_record_needs_its_reason(self):
        report = check_resistance_sources.Report()
        self.assertEqual(report.status("data file", "a.json", {"status": "outside"}), "outside")
        self.assertEqual(report.status("data file", "b.json", {"status": "notYet", "missing": "the cast marker"}), "notYet")
        self.assertIsNone(report.status("data file", "c.json", {"status": "done"}))
        self.assertEqual(len(report.errors), 2)
        self.assertEqual(len(report.pending), 1)

    FACTORS = ("std::array<double, 3> factors(const DamageAttackInfo & info, const Facts & facts)\n{\n"
               "\tstd::array<double, 3> result{};\n\tresult[0] = attackDefenseFactor(info, facts);\n"
               "\tif(info.shooting)\n\t\tresult[1] = rangeFactor(info, facts);\n"
               "\tresult[2] = defender.has(X) && !usesResistance(info) ? -facts.petrification / 100 : 0;\n\treturn result;\n}\n")
    SLOTS = {"factorSlots": {"count": 3, "slots": {"0": {"class": "attackDefense", "token": "attackDefenseFactor"},
                                                   "1": {"class": "attacker", "token": "rangeFactor"},
                                                   "2": {"class": "neutralised", "token": "petrification"}}}}

    def slot_errors(self, source, record=None):
        report = check_resistance_sources.Report()
        check_resistance_sources.check_factor_slots(record or self.SLOTS, report, source)
        return report.errors

    def test_every_slot_of_the_factor_array_is_counted_and_classified(self):
        self.assertEqual(self.slot_errors(self.FACTORS), [])
        grown = self.FACTORS.replace("double, 3>", "double, 4>").replace("\treturn", "\tresult[3] = -newShield / 100;\n\treturn")
        errors = self.slot_errors(grown)
        self.assertTrue(any("4 slots, 3 are recorded" in error for error in errors), errors)
        self.assertTrue(any("factor slot 3 is written and not classified" in error for error in errors), errors)
        self.assertTrue(any("cannot read" in error for error in self.slot_errors(self.FACTORS.replace("result[1]", "result[index]"))))

    def test_a_slot_that_changes_what_it_holds_or_stops_asking_the_rules_fails(self):
        repurposed = self.slot_errors(self.FACTORS.replace("rangeFactor(info, facts)", "-info.newWardPercent / 100.0"))
        self.assertTrue(any("slot 1 no longer names rangeFactor" in error for error in repurposed), repurposed)
        always = self.slot_errors(self.FACTORS.replace(" && !usesResistance(info)", ""))
        self.assertTrue(any("slot 2 is recorded as neutralised" in error for error in always), always)

    GRANT = "bonus.type = BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;\n"
    BRIDGE = 'BridgeRule{"new-horizons:family:core:hero:ward", bridgeUpTo10},\n'

    def code_errors(self, texts, entry, bridge=""):
        report = check_resistance_sources.Report()
        check_resistance_sources.check_code_files({"codeFiles": {"lib/Perk.cpp": entry}}, report, texts, bridge)
        return report.errors

    def test_a_recorded_code_file_may_change_how_often_it_names_a_type(self):
        entry = {"status": "migrated", "count": 1}
        self.assertEqual(self.code_errors({"lib/Perk.cpp": self.GRANT}, entry), [])
        self.assertEqual(self.code_errors({"lib/Perk.cpp": self.GRANT * 2}, entry), [])

    def test_a_bridge_key_is_matched_whole_and_its_parts_must_still_be_spelled(self):
        key = {"key": "new-horizons:family:core:hero:ward",
               "parts": [{"literal": "new-horizons:family:"}, {"literal": "core:hero"}, {"runtime": ":"}, {"literal": "ward"}]}
        entry = {"status": "migrated", "count": 1, "stackingKeys": [key]}
        source = self.GRANT + 'prefix("new-horizons:family:" + key); if(key == "core:hero") name("ward");\n'
        self.assertEqual(self.code_errors({"lib/Perk.cpp": source}, entry, self.BRIDGE), [])
        renamed = self.code_errors({"lib/Perk.cpp": source.replace("new-horizons:family:", "new-horizons:kin:")}, entry, self.BRIDGE)
        self.assertTrue(any("no longer spells" in error for error in renamed), renamed)
        short = dict(entry, stackingKeys=[{"key": "ward", "parts": [{"literal": "ward"}]}])
        errors = self.code_errors({"lib/Perk.cpp": source}, short, self.BRIDGE)
        self.assertTrue(any("no rule with the full key ward" in error for error in errors), errors)
        self.assertTrue(any("claimed by no recorded code file" in error for error in errors), errors)
        partial = dict(entry, stackingKeys=[dict(key, parts=key["parts"][:2])])
        self.assertTrue(any("do not spell it whole" in error for error in self.code_errors({"lib/Perk.cpp": source}, partial, self.BRIDGE)))

    def test_a_code_file_granting_resistance_beside_an_older_bonus_fails(self):
        both = self.GRANT + "bonus.type = BonusType::RESISTANCE;\n"
        errors = self.code_errors({"lib/Perk.cpp": both}, {"status": "migrated", "count": 1})
        self.assertTrue(any("must not grant both" in error.replace("\n", " ") for error in errors), errors)
        reader = {"status": "outside", "reason": "reads", "count": 1, "alsoNamesResistance": "Lists tracked types."}
        self.assertEqual(self.code_errors({"lib/Perk.cpp": both}, reader), [])
        # RESISTANCE_PENETRATION is another type and no double grant.
        self.assertEqual(self.code_errors({"lib/Perk.cpp": self.GRANT + "BonusType::RESISTANCE_PENETRATION;\n"},
                                          {"status": "migrated", "count": 1}), [])

    def test_a_data_entry_granting_resistance_beside_an_older_bonus_is_found(self):
        data = ('{\n\t"wardedGolem":\n\t{\n\t\t"a": {"type": "RESISTANCE"},\n\t\t"b": {"type": "GENERAL_DAMAGE_REDUCTION"}\n\t},\n'
                '\t"plainGolem":\n\t{\n\t\t"b": {"type": "GENERAL_DAMAGE_REDUCTION"}\n\t},\n'
                '\t"newGolem":\n\t{\n\t\t"a": {"type": "RESISTANCE"}\n\t}\n}\n')
        self.assertEqual(check_resistance_sources.data_double_grants(data), ["wardedGolem"])

    def test_the_older_type_named_as_a_string_is_recorded_with_its_count(self):
        site = 'if(type == "PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS")\n'
        record = {"stringSites": {"lib/Timed.cpp": {"status": "outside", "reason": "reads", "count": 1}}}
        report = check_resistance_sources.Report()
        check_resistance_sources.check_string_sites(record, report, {"lib/Timed.cpp": site})
        self.assertEqual(report.errors, [])
        check_resistance_sources.check_string_sites(record, report, {"lib/Timed.cpp": site * 2, "scripts/new.lua": site})
        self.assertTrue(any("2 string sites found, 1 recorded" in error for error in report.errors), report.errors)
        self.assertTrue(any("scripts/new.lua names an older" in error for error in report.errors), report.errors)

    def test_an_attacker_field_names_the_protections_it_holds(self):
        record = {"other": [{"name": "academy.hardened"}],
                  "attackerFields": {"specialtyMultiplier": {"reason": "Attacker output.", "protections": ["academy.hardened", "new.ward"]},
                                     "goneMultiplier": {"reason": "Attacker output."}}}
        report = check_resistance_sources.Report()
        check_resistance_sources.check_attacker_fields(record, report, {"specialtyMultiplier"})
        self.assertEqual(report.errors, ["attacker field specialtyMultiplier: protection new.ward has no record of its own",
                                         "attacker field goneMultiplier is recorded but no longer exists"])

    def test_a_resolved_protection_of_an_attacker_field_needs_its_own_guard_that_exists(self):
        field = {"reason": "Attacker output.", "protections": ["academy.hardened", "sylvan.startle"]}
        record = {"other": [{"name": "academy.hardened", "status": "migrated"}, {"name": "sylvan.startle", "status": "outside"}],
                  "attackerFields": {"specialtyMultiplier": field}}
        real = {"file": "CI/check_resistance_sources.py", "token": "def check_attacker_fields(record, report, every):"}

        def errors():
            report = check_resistance_sources.Report()
            check_resistance_sources.check_attacker_fields(record, report, {"specialtyMultiplier"})
            return report.errors

        self.assertEqual(len(errors()), 2)
        # One guard does not serve two protections.
        field["guards"] = {"academy.hardened": [real]}
        found = errors()
        self.assertEqual(len(found), 1, found)
        self.assertIn("sylvan.startle is recorded as resolved", found[0])
        field["guards"]["sylvan.startle"] = [real]
        self.assertEqual(errors(), [])
        # An empty or short token, a token nobody wrote, a list in place of the mapping, a protection the field does not hold.
        for token in ("", "   ", "if("):
            field["guards"]["sylvan.startle"] = [{"file": "CI/check_resistance_sources.py", "token": token}]
            self.assertTrue(any("needs a token of at least" in error for error in errors()), token)
        field["guards"]["sylvan.startle"] = [{"file": "CI/check_resistance_sources.py", "token": "a guard nobody wrote " + "anywhere"}]
        self.assertTrue(any("no longer contains the guard of sylvan.startle" in error for error in errors()))
        field["guards"] = {"academy.hardened": [real], "sylvan.startle": [real], "other.ward": [real]}
        self.assertTrue(any("which the field does not hold" in error for error in errors()))
        field["guards"] = [real]
        self.assertTrue(any("must map each resolved protection" in error for error in errors()))

    def test_payload_fields_of_any_type_are_read(self):
        found = check_resistance_sources.FIELD.findall("\tint16_t wardReductionPercent = 0;\n\tint32_t x{0};\n\tstd::vector<int> list;\n")
        self.assertEqual(found, ["wardReductionPercent", "x", "list"])



class MagicResistanceSourcesTests(unittest.TestCase):
    """What reduces magical damage or rolls to resist a spell: CI/check_magic_resistance_sources.py."""

    NAME = {"status": "notYet", "missing": "magical cutover", "files": {"lib/Ward.cpp": 2}}

    def issues(self, texts, bonuses):
        record = {group: {name: {"status": "outside", "reason": "test"} for name in names}
                  for group, names in check_magic_resistance_sources.GROUPS.items()}
        record["bonuses"].update(bonuses)
        return check_magic_resistance_sources.compare(check_magic_resistance_sources.scan(texts), record)

    def test_the_repository_matches_its_record(self):
        self.assertEqual(check_magic_resistance_sources.main(), 0)

    def test_magic_shot_grants_require_the_shipped_resistance_object(self):
        module = check_magic_resistance_sources.MODULE
        texts = {
            "config/commanders.json": '[\n ["core:bonus.MAGIC_SHOT", 1, 0, 0]]',
            "Mods/new-horizons/Content/config/creatures.json":
                '{// "type":"MAGIC_SHOT"\n "abilities":{"shot":{"type": /* bearer */\n"MAGIC_SHOT"}}}',
            "config/newHorizonsMagic.json": '{"resistance":{}}',
            "config/gameConfig.json": '{"settings":{"magic":{"newHorizons":{"resistance":{}}}}}',
        }
        for rules in (None, '{}', '{"resistance":false}', '{"resistance":[]}', '{"resistance":null}', 'null'):
            with self.subTest(rules=rules):
                if rules is not None:
                    texts[module] = '{"settings":{"magic":{"newHorizons":' + rules + '}}}'
                issues = check_magic_resistance_sources.magic_shot_issues(texts)
                self.assertEqual(len(issues), 2)
                self.assertIn("Mods/new-horizons/Content/config/creatures.json:3:", issues[0])
                self.assertIn("config/commanders.json:2:", issues[1])
                self.assertIn("settings.magic.newHorizons.resistance", issues[0])

    def test_magic_shot_grant_with_shipped_resistance_passes(self):
        texts = {"config/creatures.json": '{"shot":{"type":"MAGIC_SHOT"}}'}
        self.assertEqual(len(check_magic_resistance_sources.magic_shot_issues(texts)), 1)
        texts[check_magic_resistance_sources.MODULE] = '{"settings":{"magic":{"newHorizons":{"resistance":{}}}}}'
        self.assertEqual(check_magic_resistance_sources.magic_shot_issues(texts), [])

    def test_magic_shot_testdata_and_declarations_are_exempt(self):
        texts = {"test/testdata/vcmi-test/content/config/creatures.json": '{"type":"MAGIC_SHOT"}',
                 "Mods/another/mod.json": '{"type":"MAGIC_SHOT"}',
                 "config/bonuses.json": '{"MAGIC_SHOT":{"description":"Magic Shot"}}',
                 "config/example.json": r'{"text":"\"type\":\"MAGIC_SHOT\"", "enum":["MAGIC_SHOT","OTHER"],'
                                        r'"type":"MAGIC_SHOT_EXTRA" /* "type":"MAGIC_SHOT" */}'}
        self.assertEqual(check_magic_resistance_sources.magic_shot_issues(texts), [])

    def test_a_recorded_use_passes_and_counts_as_not_yet_migrated(self):
        text = "a(BonusType::MAGIC_RESISTANCE); b(BonusType::MAGIC_RESISTANCE);"
        self.assertEqual(self.issues({"lib/Ward.cpp": text}, {"MAGIC_RESISTANCE": self.NAME}), ([], 1))

    def test_a_use_in_a_new_file_fails_and_a_recorded_code_file_may_change_its_count(self):
        text = "a(BonusType::MAGIC_RESISTANCE); b(BonusType::MAGIC_RESISTANCE);"
        grown, _ = self.issues({"lib/Ward.cpp": text * 2}, {"MAGIC_RESISTANCE": self.NAME})
        self.assertEqual(grown, [])
        added, _ = self.issues({"lib/Ward.cpp": text, "config/creatures/new.json": '"type": "MAGIC_RESISTANCE"'}, {"MAGIC_RESISTANCE": self.NAME})
        self.assertEqual(len(added), 1)
        self.assertIn("config/creatures/new.json holds 1 use(s), recorded None", added[0])
        added, _ = self.issues({"lib/Ward.cpp": text, "lib/New.cpp": text}, {"MAGIC_RESISTANCE": self.NAME})
        self.assertEqual(len(added), 1)
        self.assertIn("lib/New.cpp holds 2 use(s), recorded None", added[0])
        gone, _ = self.issues({}, {"MAGIC_RESISTANCE": self.NAME})
        self.assertEqual(gone, [])

    def test_a_longer_name_is_not_a_use_of_a_shorter_one_and_data_holds_no_calls(self):
        found = check_magic_resistance_sources.scan({"lib/A.cpp": "SPELL_DAMAGE_REDUCTION_BASIS_POINTS adjustRawDamageNow wouldResistSpell",
                                                     "config/a.json": "adjustRawDamage MAGIC_MIRROR"})
        self.assertEqual(found["bonuses"]["SPELL_DAMAGE_REDUCTION"], {})
        self.assertEqual(found["bonuses"]["SPELL_DAMAGE_REDUCTION_BASIS_POINTS"], {"lib/A.cpp": 1})
        self.assertEqual(found["bonuses"]["MAGIC_MIRROR"], {"config/a.json": 1})
        self.assertEqual(found["folds"]["adjustRawDamage"], {})
        self.assertEqual(found["rolls"]["wouldResist"], {"lib/A.cpp": 1})

    def test_the_mirror_the_ward_and_the_chance_arithmetic_are_enumerated_whole(self):
        names = ("isReflected", "unshakableResistanceBP", "resistanceBP", "debuffRetryChance",
                 "effectiveResistanceFailureProbability", "combinedMagicResistance", "uncertainResistanceReroll",
                 "ResistanceCondition")
        for name in names:
            self.assertIn(name, check_magic_resistance_sources.ROLL_NAMES)
        self.assertIn("MAGIC_MIRROR", check_magic_resistance_sources.BONUS_TYPES)
        found = check_magic_resistance_sources.scan({
            "lib/Mirror.cpp": "if(isReflected(server, unit, rng)) {} isReflectedTwice(); "
                              "creatureAbility::unshakableResistanceBP(effect, target); value.resistanceBP; "
                              "class ResistanceConditionItem; battle::combinedMagicResistance(a, b, c, d);",
            "config/a.json": "isReflected debuffRetryChance"})
        self.assertEqual(found["rolls"]["isReflected"], {"lib/Mirror.cpp": 1})
        self.assertEqual(found["rolls"]["unshakableResistanceBP"], {"lib/Mirror.cpp": 1})
        self.assertEqual(found["rolls"]["resistanceBP"], {"lib/Mirror.cpp": 1})
        self.assertEqual(found["rolls"]["ResistanceCondition"], {})
        self.assertEqual(found["rolls"]["combinedMagicResistance"], {"lib/Mirror.cpp": 1})
        self.assertEqual(found["rolls"]["magicResistance"], {})
        self.assertEqual(found["rolls"]["debuffRetryChance"], {})

    def test_a_recorder_that_stamps_without_resisting_and_an_unclassed_timed_site_are_refused(self):
        table = '{"effects": {"core:slow": {"kind": "onOff"}}} // comment'
        stamp_home = "void stampSpellEffectOrigins(a) { resistAppliedEffects(a); }"
        texts = {"config/newHorizonsResistanceEffects.json": table, "lib/spells/SpellBonusProvenance.cpp": stamp_home,
                 "lib/spells/NewRecorder.cpp": "stampSpellEffectOrigins(m, b, c, d, e, pack);",
                 "lib/battle/Hex.cpp": "bonus.turnsRemain = 2; bonus.statusTags = {BonusStatusTag::DEBUFF};"}
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, {})
        self.assertTrue(any("NewRecorder.cpp stamps a cast's effects without resistAppliedEffects" in i for i in issues), issues)
        self.assertTrue(any("lib/battle/Hex.cpp holds 2 site(s)" in i for i in issues), issues)
        record = {"hostileTimedEffects": {
            "sites": {"lib/battle/Hex.cpp": {"count": 2, "status": "migrated", "rows": ["core:slow"]}},
            "recorders": {"lib/spells/NewRecorder.cpp": {"status": "outside", "reason": "the stamp resists"}}}}
        self.assertEqual(check_magic_resistance_sources.hostile_timed_issues(texts, record), ([], 0))
        texts["lib/spells/SpellBonusProvenance.cpp"] = "void stampSpellEffectOrigins(a) {}"
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, record)
        self.assertTrue(any("no longer resists" in i for i in issues), issues)
        record["hostileTimedEffects"]["sites"]["lib/battle/Hex.cpp"]["rows"] = ["core:blind"]
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, record)
        self.assertTrue(any("the row core:blind is not in" in i for i in issues), issues)

    def test_every_file_naming_the_effect_packet_is_classified(self):
        texts = {"server/battles/NewChill.cpp": "SetStackEffect sse; sse.toAdd.push_back(chill);",
                 "client/battle/Show.cpp": "void visitSetStackEffect(const SetStackEffect & pack);",
                 "lib/battle/Other.cpp": "struct MySetStackEffectHelper {};"}
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, {})
        self.assertEqual([i for i in issues if "packets" in i],
                         ["hostileTimedEffects.packets: server/battles/NewChill.cpp names SetStackEffect; classify it in "
                          "CI/magic_resistance_sources.json: status must be migrated, outside or notYet"])
        record = {"hostileTimedEffects": {"packets": {"server/battles/NewChill.cpp": {"status": "outside"}}}}
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, record)
        self.assertTrue(any("status outside needs a non-empty 'reason'" in i for i in issues), issues)
        record["hostileTimedEffects"]["packets"]["server/battles/NewChill.cpp"] = {"status": "notYet", "missing": "a row"}
        record["hostileTimedEffects"]["packets"]["lib/battle/Gone.cpp"] = {"status": "outside", "reason": "removed"}
        issues, pending = check_magic_resistance_sources.hostile_timed_issues(texts, record)
        self.assertEqual(issues, ["hostileTimedEffects.packets: lib/battle/Gone.cpp is recorded but names no SetStackEffect"])
        self.assertEqual(pending, 1)

    def test_statuses_built_from_descriptors_and_native_event_bonuses_are_sites(self):
        texts = {"config/newHorizonsResistanceEffects.json": '{"effects": {}}',
                 "lib/spells/effects/native/Status.cpp": 'record["duration"].String() = "N_TURNS"; tags.push_back("DEBUFF");',
                 "lib/combatScripts/nativeEvents/Chill.cpp": "nativeEvents::addBonus(context, unit, chill); addBonus(context, unit, b);",
                 "lib/combatScripts/nativeEvents/Other.cpp": "unit.addBonusLater(b); x->addBonus(b); a::b::addBonus(c);",
                 "server/Elsewhere.cpp": 'record["duration"].String() = "N_TURNS";'}
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, {})
        self.assertTrue(any("lib/spells/effects/native/Status.cpp holds 2 site(s)" in i for i in issues), issues)
        self.assertTrue(any("lib/combatScripts/nativeEvents/Chill.cpp holds 2 site(s)" in i for i in issues), issues)
        self.assertFalse(any("Other.cpp" in i for i in issues), issues)
        self.assertFalse(any("Elsewhere.cpp" in i for i in issues), issues)

    def test_a_negative_timed_spell_or_a_producer_spell_without_a_row_is_refused(self):
        texts = {"config/newHorizonsResistanceEffects.json": '{"effects": {}}',
                 "config/spells/timed.json": '{"slow": {"flags": {"negative": true}, // the spell\n'
                                             ' "levels": {"base": {"effects": {"x": {"duration": "N_TURNS",}}}}}}',
                 "lib/battle/NewHorizonsDebuffStatuses.cpp": 'ProducerComponent{"new-horizons:doom", BonusType::MORALE},'}
        issues, _ = check_magic_resistance_sources.hostile_timed_issues(texts, {})
        self.assertTrue(any("negative timed spell core:slow has no row" in i for i in issues), issues)
        self.assertTrue(any("producer component spell new-horizons:doom has no row" in i for i in issues), issues)

    def test_a_file_may_resolve_its_own_use_and_a_status_needs_its_text(self):
        resolved = dict(self.NAME, files={"lib/Ward.cpp": {"count": 2, "status": "migrated"}})
        self.assertEqual(self.issues({"lib/Ward.cpp": "MAGIC_RESISTANCE MAGIC_RESISTANCE"}, {"MAGIC_RESISTANCE": resolved}), ([], 0))
        silent = dict(self.NAME, files={"lib/Ward.cpp": {"count": 2, "status": "outside"}})
        issues, _ = self.issues({"lib/Ward.cpp": "MAGIC_RESISTANCE MAGIC_RESISTANCE"}, {"MAGIC_RESISTANCE": silent})
        self.assertIn("status outside needs a non-empty 'reason'", issues[0])
        issues, _ = self.issues({}, {"MAGIC_RESISTANCE": {"status": "notYet", "missing": " "}})
        self.assertIn("status notYet needs a non-empty 'missing'", issues[0])

    def test_a_qualified_fold_is_found_by_its_namespace_and_a_hand_filled_hit_fails(self):
        texts = {"server/Arms.cpp": "x = newHorizonsMagicalAbilityDamage::adjustDamage(a); y = other::adjustDamage(b); adjustDamage(c);",
                 "lib/spells/Seam.cpp": "resistance::MagicHit hit; hit.target = unit;",
                 "lib/spells/Fine.cpp": "auto hit = resistance::magicHitFor(battle, caster, target); MagicHitter h;",
                 "lib/spells/CSpell.h": "resistance::MagicHitRecord * hit = nullptr",
                 "lib/spells/CSpell.cpp": "if(hit) ret = resistance::applyResolvedMagicHit(*hit, ret); breakdown.usedBasisPoints = 0;",
                 "lib/spells/Reach.cpp": "resistance::MagicHitRecord record; record.hit.situationalBasisPoints = 5000;",
                 "lib/spells/Typed.cpp": "resistance::MagicHitRecord record; decltype(record.hit) mine;",
                 "lib/spells/Forged.cpp": "resistance::MagicHitRecord record; record.usedBasisPoints = 5000;",
                 "lib/battle/resistance/ResistanceAbility.cpp": "MagicHit hit;",
                 "lib/battle/resistance/ResistanceMath.h": "result.usedBasisPoints = used; if(a.usedBasisPoints == 0) return;",
                 "lib/spells/MagicHitForCast.cpp": "MagicHit hit;",
                 "lib/battle/resistance/ResistanceMagic.cpp": "MagicHit hit; MagicHitRecord record; record.usedBasisPoints = *used;"}
        found = check_magic_resistance_sources.scan(texts)
        self.assertEqual(found["folds"]["newHorizonsMagicalAbilityDamage::adjustDamage"], {"server/Arms.cpp": 1})
        self.assertEqual(found["resolver"]["magicHitFor"], {"lib/spells/Fine.cpp": 1})
        self.assertEqual(found["resolver"]["applyResolvedMagicHit"], {"lib/spells/CSpell.cpp": 1})
        issues = check_magic_resistance_sources.hand_filled_hits(texts)
        self.assertEqual([issue.split(":")[0] for issue in issues],
                         ["lib/battle/resistance/ResistanceAbility.cpp", "lib/spells/Forged.cpp", "lib/spells/Reach.cpp",
                          "lib/spells/Seam.cpp", "lib/spells/Typed.cpp"])

    def test_a_record_held_through_auto_is_not_written_to_and_none_is_built_by_position(self):
        held = "auto hit = resistance::magicHitForDelayed(battle, spell, captured, target); "
        refused = {"Used": "hit->usedBasisPoints = 0;", "Compound": "hit->usedBasisPoints -= 1000;",
                   "Level": "hit->hit.spellLevel = 9;", "Grounded": "(*hit).grounded = false;",
                   "Prevented": "hit->prevented += 5;", "Counted": "++hit->prevented;",
                   "Remainder": "auto r = resistance::magicHitForCastRemainder(b, s, t); r->grounded = false;",
                   "Share": "auto r = resistance::magicHitForShare(b, s, t); r->usedBasisPoints = 5000;",
                   "Designated": "resistance::MagicHitRecord record{.usedBasisPoints = 0};",
                   "Positional": "resistance::MagicHitRecord record{{}, 0};",
                   "Temporary": "use(resistance::MagicHitRecord{{}, 0, 0, false});",
                   "Optional": "std::optional<resistance::MagicHitRecord> record{{{}, 0}};",
                   "Empty": "resistance::MagicHitRecord record{};", "Plain": "resistance::MagicHitRecord record;",
                   "Unset": "std::optional<resistance::MagicHitRecord> record;"}
        allowed = {"Passed": "return hit ? &*hit : nullptr;", "Asked": "if(hit.has_value() && unit.spellLevel == 3) return;",
                   "Other": "packet.attack.flags |= 1; if(other.grounded == true) return;",
                   "Sentence": "// Ends the cast.\n\thit.reset();", "Passing": "void f(resistance::MagicHitRecord * hit = nullptr); int grounded = 0;",
                   "Taking": "int64_t g(resistance::MagicHitRecord & record, std::vector<int> & all) { all.emplace_back(1); return 0; }"}
        texts = {f"lib/spells/{name}.cpp": (text if "MagicHit" in text or "magicHit" in text else held + text)
                 for name, text in (refused | allowed).items()}
        texts["lib/spells/Elsewhere.cpp"] = "breakdown.usedBasisPoints = 0; damage.prevented += 5;"
        issues = check_magic_resistance_sources.hand_filled_hits(texts)
        self.assertEqual([issue.split(":")[0] for issue in issues], sorted(f"lib/spells/{name}.cpp" for name in refused))

    def test_magic_shot_gates_count_only_whole_code_names(self):
        gate = "BonusType::SPELL_LIKE_ATTACK; attack.magicShot || copy.magicShot"
        paths = {"AI/BattleAI/A.cpp": gate, "lib/B.h": "magicShotValue my_magicShot SPELL_LIKE_ATTACKER",
                 "config/data.json": gate, "client/C.cpp": "physicalDamage"}
        found = check_magic_resistance_sources.scan(paths)["magicShotGates"]
        self.assertEqual(found, {"SPELL_LIKE_ATTACK": {"AI/BattleAI/A.cpp": 1},
                                 "magicShot": {"AI/BattleAI/A.cpp": 2}, "spellLike()": {}})

    def test_public_magic_mode_is_counted_only_for_shot_gates(self):
        path = "include/vcmi/spells/Magic.h"
        found = check_magic_resistance_sources.scan({path: "SPELL_LIKE_ATTACK, MAGIC_MIRROR, magicResistance"})
        self.assertEqual(found["magicShotGates"]["SPELL_LIKE_ATTACK"], {path: 1})
        self.assertFalse(found["bonuses"]["MAGIC_MIRROR"])
        self.assertFalse(found["rolls"]["magicResistance"])

    def test_spell_like_requires_the_packet_scope_and_an_empty_argument_list(self):
        inside = ("server/battles/A.cpp", "lib/gameState/B.cpp", "lib/networkPacks/C.h")
        outside = ("AI/BattleAI/A.cpp", "client/battle/C.cpp", "server/battlesOther/D.cpp", "lib/gameState/I.json")
        source = "bool spellLike() const; a->spellLike \n( ); spellLike; _spellLike(); spellLike(1); spellLikeFlag()"
        found = check_magic_resistance_sources.scan({p: source for p in inside + outside})
        self.assertEqual(found["magicShotGates"]["spellLike()"], {p: 2 for p in inside})

    def test_each_shot_gate_file_needs_a_count_and_an_explicit_decision(self):
        path = "lib/Battle.cpp"
        checker = check_magic_resistance_sources
        found = checker.scan({path: "info.magicShot"})
        record = {group: {name: {"status": "migrated"} for name in names}
                  for group, names in checker.GROUPS.items()}

        def report(row):
            record["magicShotGates"]["magicShot"]["files"] = {path: row}
            return checker.compare(found, record)[0]

        self.assertFalse(report({"count": 1, "status": "migrated", "decision": "Classify the attack"}))
        self.assertFalse(report({"count": 1, "status": "outside", "reason": "Declaration"}))
        for bad in (1,
                    {"count": 1, "status": "notYet", "missing": "later"},
                    {"count": 1, "status": "migrated", "decision": " "}, {"count": 1, "status": "outside"}):
            with self.subTest(row=bad):
                self.assertTrue(report(bad))

    def test_a_name_without_a_record_and_a_pending_entry_without_text_fail(self):
        record = {group: {name: {"status": "outside", "reason": "test"} for name in names}
                  for group, names in check_magic_resistance_sources.GROUPS.items()}
        del record["rolls"]["wouldResist"]
        record["pending"] = [{"name": "accessors", "missing": "enumerate them"}, {"name": "magicTable"}]
        issues, pending = check_magic_resistance_sources.compare(check_magic_resistance_sources.scan({}), record)
        self.assertEqual(issues, ["rolls.wouldResist: no record", "pending[1]: needs a name and what is missing"])
        self.assertEqual(pending, 2)


if __name__ == "__main__":
    unittest.main()
