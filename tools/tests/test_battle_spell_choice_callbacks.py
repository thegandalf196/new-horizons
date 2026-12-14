# SPDX-License-Identifier: GPL-2.0-or-later
"""Guard live spell-choice validation and dispatch order at the UI boundary."""
from pathlib import Path
import unittest


BATTLE = Path(__file__).resolve().parents[2] / 'client/battle'


def method(spell, name):
    text = (BATTLE / (spell + 'Window.cpp')).read_text(encoding='utf-8')
    return text.split('BattleInterface::' + name + '(', 1)[1].split('\n}', 1)[0]


class BattleSpellChoiceTest(unittest.TestCase):
    def ordered(self, body, *events):
        offset = 0
        for event in events:
            offset = body.index(event, offset) + len(event)

    def test_installation_and_cancellation(self):
        interface = (BATTLE / 'BattleInterface.cpp').read_text(encoding='utf-8')
        self.ordered(interface, 'installShadowGiftUI();', 'installSelectiveDispelUI();',
                     'installPurifyUI();', 'installTemporalFieldUI();')
        for spell in ('ShadowGift', 'Purify', 'TemporalField'):
            with self.subTest(spell=spell):
                body = method(spell, 'install' + spell + 'UI')
                cancel = body.split('context.cancel = [this]', 1)[1].split('};', 1)[0]
                self.assertEqual(cancel.split(), ['{', 'if(actionsController)',
                                                  'actionsController->endCastingSpell();'])

    def test_shadow_gift_rechecks_the_same_target_before_spending(self):
        preview = method('ShadowGift', 'makeShadowGiftEvaluator')
        self.ordered(preview, 'battleGetUnitByID(targetUnitID)', '!target->alive()', 'target->isClone()',
                     'target->unitSide() != callback->battleGetMySide()', 'values.currentHealthAfter > 0',
                     'values.maximumHealthAfter > 0', 'canBeCastAt(targetCheck, problem)')
        self.assertNotIn('battleMakeSpellAction', preview)
        picker = method('ShadowGift', 'installShadowGiftUI')
        self.ordered(picker, 'makeShadowGiftEvaluator(localBattleID, targetUnitID, spell)',
                     'context.initial = evaluate(10)', 'context.confirm =', 'isValidSacrificePercent(',
                     '!evaluate(sacrificePercent).legal', 'battleGetUnitByID(targetUnitID)',
                     '!target->alive()', 'target->isClone()', 'target->unitSide() != callback->battleGetMySide()',
                     'action.aimToUnit(target)', 'action.spellShadowGiftSacrificePercent = sacrificePercent',
                     'battleMakeSpellAction(localBattleID, action)', 'endCastingSpell()')

    def test_purify_rejects_stale_session_hero_or_choices_before_dispatch(self):
        confirm = method('Purify', 'makePurifyConfirmation')
        self.ordered(confirm, 'getCastingSession() != session', '!actionsController->heroSpellcastingModeActive()',
                     'hero->id != heroID', 'pending.side != casterSide', 'newHorizonsPurify::eligibleStacks(',
                     'validatedPurifyChoices(currentEligible, choices)', 'if(!accepted)',
                     'if(accepted->empty() && !clearsAutomaticPhysicalEffect)', 'canBeCastAt(targetCheck, problem)',
                     'action.spellPurifyChoices = std::move(*accepted)', 'consecratedArmsPrayerUI::submitHeroSpell(',
                     'battleMakeSpellAction(localBattleID, action)', 'endCastingSpell()')

    def test_temporal_field_preserves_ordinary_and_mass_paths(self):
        picker = method('TemporalField', 'installTemporalFieldUI')
        self.ordered(picker, 'makeTemporalFieldEvaluator(', 'context.initial = evaluate()',
                     'context.confirmOrdinary =', 'continueOrdinarySpellcast()',
                     'context.confirmMass = makeTemporalFieldConfirmation(')
        preview = method('TemporalField', 'makeTemporalFieldEvaluator')
        self.assertNotIn('battleMakeSpellAction', preview)
        confirm = method('TemporalField', 'makeTemporalFieldConfirmation')
        self.ordered(confirm, 'hasDistinctMassSlow(', 'battleWasTemporalFieldUsed(side)', 'setMassSlow(true)',
                     'canBeCast(problem)', 'getAffectedStacks(noTarget).empty()', 'action.spellMassSlow = true',
                     'battleMakeSpellAction(localBattleID, action)', 'endCastingSpell()')
