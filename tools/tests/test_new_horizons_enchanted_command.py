#!/usr/bin/env python3
"""Guard the Arcane Valor replacement for Enchanted Command (7259614903)."""
from pathlib import Path
import unittest

from tools.tests.test_new_horizons_perfect_moment_client import function

BATTLE = Path(__file__).resolve().parents[2] / "lib/battle"


class ArcaneValorContractTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rules = (BATTLE / "ArcaneInspirationRules.cpp").read_text()
        cls.effects = (BATTLE / "ArcaneInspirationEffects.cpp").read_text()

    def test_perk_is_captured_as_an_inspiration_rider_without_an_order(self):
        profile = function(self.rules, "Profile profile(")
        for token in ("hero->hasActivePerk(SKILL,", "if(result.corePercent == 0)",
                      '{"arcaneValor", VALOR}', "if(has(name))", "result.riders |= rider"):
            self.assertIn(token, profile)
        for token in ("enchantedCommand", "getWarcastingState", "orderBonus(", "HeroCommand::"):
            self.assertNotIn(token, self.rules)
            self.assertNotIn(token, self.effects)

    def test_valor_has_one_point_of_morale_and_an_explicit_expiry(self):
        self.assertIn('VALOR_KEY = "new-horizons:warcasting.arcaneValor"', self.effects)
        valor = function(self.effects, "Bonus valorMarker(")
        self.assertIn("marker(VALOR_KEY, BonusType::MORALE, 1, owner, round)", valor)
        marker = function(self.effects, "Bonus marker(")
        for token in ("BonusDuration::ONE_BATTLE", "BonusSource::HERO_SPECIAL", "result.stacking = identity",
                      "result.statusIdentity = identity", "result.turnsRemain = round + 1"):
            self.assertIn(token, marker)
        advance = function(self.effects, "void advanceRound(")
        self.assertIn("!isRetained(effect.get()) && effect->turnsRemain <= nextRound", advance)
        self.assertIn("battle.removeUnitBonus(unit->unitId(), expired)", advance)

    def test_active_recipient_lookup_is_owner_scoped_and_read_only(self):
        active = function(self.rules, "Profile activeProfile(")
        for token in ("unit.getUnstackedBonuses(CSelector(isActive))", "effect->spellCasterOwner == owner",
                      "std::max(result.corePercent, effect->val)", "result.riders |="):
            self.assertIn(token, active)
        for token in ("sendAndApply", "addUnitBonus", "randomizer", "getRandomGenerator", "const_cast"):
            self.assertNotIn(token, active)

    def test_wrong_provenance_and_invalid_valor_magnitude_are_rejected(self):
        check = function(self.effects, "bool isEffect(")
        for token in ("bonus->stacking != VALOR_KEY", "bonus->statusIdentity != bonus->stacking",
                      "BonusStatusTag::NON_TRANSFERABLE", "!bonus->spellCasterOwner.isValidPlayer()",
                      "bonus->stacking == VALOR_KEY ? BonusType::MORALE : BonusType::NONE",
                      "bonus->val != (bonus->stacking == SHOCK ? 10 : 1)",
                      'throw std::runtime_error("Invalid Arcane Inspiration effect provenance")',
                      'throw std::runtime_error("Invalid Arcane Inspiration rider")'):
            self.assertIn(token, check)


if __name__ == "__main__":
    unittest.main()
