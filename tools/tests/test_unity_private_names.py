"""Fixture checks for the lexical Unity-batch private-name collision scan."""
# SPDX-License-Identifier: GPL-2.0-or-later

from pathlib import Path
import sys
import tempfile
import textwrap
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/ci'))
import unity_private_names as scan


FIRST = '''
#include "StdInc.h"
#define SAME_MACRO(x) ((x) + 1)
#define OTHER_MACRO 1
// void commented(int) {}
namespace outer
{
namespace
{
using detail::shared;
using Bundle = std::vector<int>;
using Changed = int;
struct Helper { int value; };
constexpr int LIMIT = 3;
int scaled(const JsonNode & row, const char * key = "a{")
{
	return row[key].Integer();
}
int overload(int value) { return value; }
void declaredOnly(int);
}
static bool isHero(const Hero & hero) { return true; }
void Visible::method(int) {}
}
'''

SECOND = '''
#define SAME_MACRO(x) ((x) + 1)
#define OTHER_MACRO 2
namespace outer
{
namespace
{
using detail::shared;
using Bundle = std::vector<int>;
using Changed = long;
struct Helper { int other; };
constexpr int LIMIT = 4;
int scaled(const JsonNode & node, const char * name)
{
	return 1;
}
int overload(const char * value) { return 0; }
void declaredOnly(int) {}
}
static bool isHero(const Hero & other) { return false; }
void Visible::method(int) {}
}
'''


# The 2026-12-09 Windows test-build failure: GovernorOnlyStewardsTest.cpp shared a
# Unity group with NewHorizonsDiplomacyTest.cpp, and its using-directive made
# Diplomacy's file-private PLAYER and creature() ambiguous.
ESTATES_FIXTURE = '''
#pragma once
namespace estatesTest
{
inline const PlayerColor PLAYER(0);
inline const std::string ESTATES = "new-horizons:estates";
inline CreatureID creature(const char * name) { return CreatureID(CreatureID::decode(name)); }
class Fixture : public TinyMapGameTest {};
}
'''

STEWARDS = '''
#include "StdInc.h"
#include "RevisedEstatesFixture.h"
namespace
{
using namespace estatesTest;
class GovernorOnlyStewardsFixture : public Fixture {};
}
'''

DIPLOMACY = '''
namespace
{
constexpr PlayerColor PLAYER(0);
CreatureID creature(const char * id)
{
	return CreatureID(CreatureID::decode(id));
}
CreatureID creature(int index) { return CreatureID(index); }
}
'''


class UnityPrivateNamesTest(unittest.TestCase):
    def collide(self, first, second, headers=None):
        with tempfile.TemporaryDirectory() as directory:
            for name, text in (headers or {}).items():
                (Path(directory) / name).write_text(textwrap.dedent(text))
            paths = []
            for index, text in enumerate((first, second)):
                path = Path(directory) / f'source{index}.cpp'
                path.write_text(textwrap.dedent(text))
                paths.append(str(path))
            scan.stripped_text.cache_clear()
            scan.raw_text.cache_clear()
            scan.scan_source.cache_clear()
            scan.quoted_includes.cache_clear()
            scan.visible_files.cache_clear()
            return {(scope, name) for scope, name, _ in scan.collisions(paths)}

    def test_reports_only_definitions_that_clash_in_one_unit(self):
        self.assertEqual(self.collide(FIRST, SECOND), {
            ('#', 'OTHER_MACRO'),
            ('outer::(anonymous)', 'Changed'),
            ('outer::(anonymous)', 'Helper'),
            ('outer::(anonymous)', 'LIMIT'),
            ('outer::(anonymous)', 'scaled'),
            ('outer', 'isHero'),
        })

    def test_a_file_never_collides_with_itself(self):
        self.assertEqual(self.collide(FIRST, 'int unrelated() { return 0; }\n'), set())

    def test_undefined_macros_and_pointer_overloads_are_independent(self):
        first = '#define LOCAL 1\n#undef LOCAL\nnamespace { int level(const Hero & h) { return 1; } }\n'
        second = '#define LOCAL 2\nnamespace { int level(const Hero * h) { return 2; } }\n'
        self.assertEqual(self.collide(first, second), set())

    def test_direct_initialized_constants_clash_but_function_declarations_do_not(self):
        first = 'namespace\n{\nconst PlayerColor PLAYER(0);\nvoid declared(Hero hero);\nvoid named(const Hero & hero);\n}\n'
        second = 'namespace\n{\nconstexpr PlayerColor PLAYER(PlayerColor::NEUTRAL);\nvoid declared(Hero other);\nvoid named(const Hero & other);\n}\n'
        self.assertEqual(self.collide(first, second), {('(anonymous)', 'PLAYER')})

    def test_using_directive_makes_another_sources_private_names_ambiguous(self):
        headers = {'RevisedEstatesFixture.h': '#include "NewHorizonsEstatesFixture.h"\n',
                   'NewHorizonsEstatesFixture.h': ESTATES_FIXTURE}
        expected = {('(global) via using namespace estatesTest', 'PLAYER'),
                    ('(global) via using namespace estatesTest', 'creature')}
        self.assertEqual(self.collide(STEWARDS, DIPLOMACY, headers), expected)
        self.assertEqual(self.collide(DIPLOMACY, STEWARDS, headers), expected)
        # A named namespace around the directive only helps while no clashing source precedes it.
        wrapped = STEWARDS.replace('namespace\n{', 'namespace stewardsTest\n{\nnamespace\n{') + '}\n'
        self.assertEqual(self.collide(DIPLOMACY, wrapped, headers), expected)

    def test_tests_inside_the_fixture_namespace_or_with_unique_names_are_safe(self):
        headers = {'RevisedEstatesFixture.h': ESTATES_FIXTURE}
        inside = STEWARDS.replace('namespace\n{\nusing namespace estatesTest;', 'namespace estatesTest\n{\nnamespace\n{') + '}\n'
        self.assertEqual(self.collide(inside, DIPLOMACY, headers), set())
        unique = DIPLOMACY.replace('PLAYER', 'DIPLOMACY_PLAYER').replace('creature(const char', 'diplomacyCreature(const char')
        self.assertEqual(self.collide(STEWARDS, unique, headers), set())
        unresolved = STEWARDS.replace('estatesTest;', 'std::chrono_literals;')
        self.assertEqual(self.collide(unresolved, DIPLOMACY, headers), set())

    def test_a_using_declaration_of_the_name_that_a_directive_offers_is_the_same_entity(self):
        headers = {'Detail.h': 'namespace rules\n{\nnamespace detail\n{\nint read(int value);\n}\n}\n'}
        source = '#include "Detail.h"\nnamespace rules\n{\nusing %s;\n}\n'
        directive = source % 'namespace detail'
        for spelling in ('detail::read', 'rules::detail::read', '::rules::detail::read'):
            self.assertEqual(self.collide(source % spelling, directive, headers), set(), spelling)
        self.assertEqual(self.collide(source % 'other::read', directive, headers),
            {('rules via using namespace rules::detail', 'read')})

    def test_a_nested_namespace_that_a_directive_offers_is_left_to_the_whole_target_check(self):
        headers = {'Spells.h': 'namespace spells\n{\nnamespace effects\n{\nint cast();\n}\nint mana();\n}\n'}
        directive = '#include "Spells.h"\nnamespace test\n{\nusing namespace ::spells;\n}\n'
        self.assertEqual(self.collide('namespace\n{\nint effects(int bonus) { return bonus; }\n}\n', directive, headers), set())

    def test_generic_lambda_calling_a_capture_named_like_a_private_function(self):
        ledger = '''
            void MarkerLedger::endAction(const std::function<bool(uint32_t)> & markerFollowUpPending)
            {
            	std::erase_if(marked, [&markerFollowUpPending](const auto & entry)
            	{
            		return !markerFollowUpPending(entry.second);
            	});
            }
            namespace
            {
            bool markerFollowUpPending(BattleInfo & battle, uint32_t actor) { return true; }
            }
            '''
        self.assertEqual(self.collide(ledger, ''), {('generic lambda capture', 'markerFollowUpPending')})
        typed = ledger.replace('const auto & entry', 'const MarkedEntry & entry')
        self.assertEqual(self.collide(typed, ''), set())
        read_only = ledger.replace('!markerFollowUpPending(entry.second)', 'markerFollowUpPending != nullptr')
        self.assertEqual(self.collide(read_only, ''), set())


if __name__ == '__main__':
    unittest.main()
