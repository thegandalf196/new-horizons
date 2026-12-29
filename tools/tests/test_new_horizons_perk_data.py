#!/usr/bin/env python3
"""Validate the canonical New Horizons Skill/perk registry shape only.

This is deliberately a data-contract test.  Active effects are expected to
have matching runtime coverage; unimplemented registry entries remain planned.
"""
import json
from pathlib import Path
import unittest

from jsonschema import Draft4Validator
if __package__:
    from .nh_estates_captures import legacy_estates_perks
else:
    from nh_estates_captures import legacy_estates_perks

ROOT = Path(__file__).resolve().parents[2]
RANKS = ("basic", "advanced", "expert")
ACTIVE_PERKS = {
    "new-horizons:warcast.fieldEnchanter",
    "new-horizons:warcast.kindledEdge",
    "new-horizons:warcast.commandersMeditation",
    "new-horizons:warcast.layeredEnchantment",
    "new-horizons:warcast.sustainingCommand",
    "new-horizons:warcast.opening",
    "new-horizons:warcast.wardedRanks",
    "new-horizons:warcast.enchantedSteel",
    "new-horizons:warcast.grandConvergence",
    "new-horizons:warcast.unbrokenCommand",
    "new-horizons:command.battlePlan",
    "new-horizons:command.veteranCommander",
    "new-horizons:command.decisiveOrders",
    *{"new-horizons:authority." + key for key in (
        "massedRanks", "veteranCadre", "familiarStandards", "foreignLegion",
        "officerCorps", "missileCommand", "regimentalOrganization", "combinedArms",
        "grandMarshal", "masterOfLegions")},
    *{"new-horizons:metamagic." + key for key in (
        "arcaneWard", "manaSiphon", "deepReserves", "formulaRecovery",
        "arcaneCycle", "afterglow", "crescendo", "cleansingWeave",
        "grandWeaving", "spellstorm")},
    *{"new-horizons:divineMandate." + key for key in (
        "enduringPrayer", "joyfulDevotion", "fearlessAdvance", "unshakableFaith",
        "communionOfSaints", "righteousSentence", "ferventInvocation",
        "sacredAccord", "antiphonalPrayer", "livingLiturgy")},
    "new-horizons:demonicGating.swiftGate",
    "new-horizons:demonicGating.wideGate",
    "new-horizons:demonicGating.hellfireArrival",
    "new-horizons:demonicGating.reinforcedGate",
    "new-horizons:demonicGating.infernalOnslaught",
    "new-horizons:demonicGating.infernalBeacon",
    "new-horizons:demonicGating.hellstride",
    "new-horizons:demonicGating.infernalDiscipline",
    "new-horizons:demonicGating.masterGate",
    "new-horizons:demonicGating.endlessLegion",
    "new-horizons:battlecraft.rapidResponse",
    "new-horizons:discipline.heroicSpirit",
    "new-horizons:diplomacy.mercenaryCaptain",
    "new-horizons:diplomacy.loyalMercenaries",
    "new-horizons:diplomacy.legendaryReputation",
    "new-horizons:luck.opportunist",
    "new-horizons:command.crisisCommand",
    "new-horizons:shadowMagic.plaguebearer",
    "new-horizons:armorer.unyielding",
    "new-horizons:havocMagic.demolitionist",
    "new-horizons:havocMagic.meteorologist",
    "new-horizons:havocMagic.cataclysm",
    "new-horizons:spellcraft.preciseCasting",
    "new-horizons:command.ironWill",
    "new-horizons:warcasting.arcaneReprisal",
    "new-horizons:recruitment.drillSergeant",
    "new-horizons:recruitment.fieldInstructor",
    "new-horizons:recruitment.reinforcementDrill",
    "new-horizons:warMachines.precisionBombardment",
    "new-horizons:warMachines.breachmaker",
    "new-horizons:warMachines.fieldWorkshop",
    "new-horizons:spellcraft.crossSchoolFormula",
    "new-horizons:spellcraft.concentration",
    "new-horizons:spellcraft.extendSpell",
    "new-horizons:recruitment.recruiterSContacts",
    "new-horizons:elementalRebirth.phoenixTide",
    "new-horizons:wisdom.spellFamiliarity",
    "new-horizons:learning.prodigy",
    "new-horizons:wisdom.sage",
    "new-horizons:learning.scholar",
    "new-horizons:learning.historian",
    "new-horizons:learning.duelLessons",
    "new-horizons:shroudOfMalassa.deepFlank",
    "new-horizons:shroudOfMalassa.encircledDoom",
    "new-horizons:estates.alchemist",
    "new-horizons:learning.seasonedAdventurer",
    "new-horizons:elementalRebirth.emberWake",
    "new-horizons:discipline.veteranCohesion",
    "new-horizons:estates.stewardship",
    "new-horizons:elementalRebirth.galeStrike",
    "new-horizons:estates.supervisor",
    "new-horizons:estates.merchantPrince",
    "new-horizons:bloodrage.firstBlood",
    "new-horizons:bloodrage.slayer",
    "new-horizons:chaosMagic.realityBreaker",
    "new-horizons:luck.luckyRecovery",
    "new-horizons:shroudOfMalassa.veiledMovement",
    "new-horizons:shroudOfMalassa.permanentShadow",
    "new-horizons:bloodrage.avatarOfRage",
    "new-horizons:chaosMagic.shapeshifter",
    "new-horizons:chaosMagic.fateDealer",
    "new-horizons:chaosMagic.pandemoniumMaster",
    "new-horizons:logistics.pursuitMarch",
    "new-horizons:natureMagic.worldroot",
    "new-horizons:natureMagic.mireShaper",
    "new-horizons:chaosMagic.confounder",
    "new-horizons:elementalRebirth.riptide",
    "new-horizons:elementalRebirth.bedrock",
    "new-horizons:elementalRebirth.spiritCurrent",
    "new-horizons:elementalRebirth.lingeringTide",
    "new-horizons:natureMagic.elementalConjurer",
    "new-horizons:discipline.espritDeCorps",
    "new-horizons:luck.serendipity",
    "new-horizons:battlecraft.preEmptiveStrike",
    "new-horizons:chaosMagic.frenziedCurse",
    "new-horizons:elementalRebirth.confluence",
    "new-horizons:elementalRebirth.ebb",
    "new-horizons:elementalRebirth.swell",
    "new-horizons:chaosMagic.mindbreaker",
    "new-horizons:diplomacy.recruitmentPact",
    "new-horizons:diplomacy.envoy",
    "new-horizons:diplomacy.peacemaker",
    "new-horizons:diplomacy.tribute",
    "new-horizons:diplomacy.negotiator",
    "new-horizons:diplomacy.commonCause",
    "new-horizons:diplomacy.grandDiplomat",
    "new-horizons:battlecraft.grandTactics",
    "new-horizons:logistics.mountaineer",
    "new-horizons:logistics.rapidEmbarkation",
    "new-horizons:battlecraft.redeployment",
    "new-horizons:battlecraft.tactics",
    "new-horizons:battlecraft.passingLines",
    "new-horizons:command.doubleCommand",
    "new-horizons:bloodrage.bloodScent",
    "new-horizons:bloodrage.rageThroughPain",
    "new-horizons:bloodrage.unrelenting",
    "new-horizons:bloodrage.berserker",
    "new-horizons:bloodrage.furyUnbound",
    "new-horizons:bloodrage.endlessBloodshed",
    "new-horizons:command.commandingPresence",
    "new-horizons:discipline.steadfast",
    "new-horizons:armorer.bastion",
    "new-horizons:havocMagic.mineLayer",
    "new-horizons:natureMagic.geomancer",
    "new-horizons:lightMagic.sanctuaryKeeper",
    "new-horizons:natureMagic.venomancer",
    "new-horizons:havocMagic.pyromancer",
    "new-horizons:havocMagic.cryomancer",
    "new-horizons:havocMagic.controlledBlast",
    "new-horizons:warMachines.masterGunner",
    "new-horizons:warMachines.piercingBolts",
    "new-horizons:warMachines.counterBattery",
    # Ballista spell perks (quartermaster-skill-20261130.md, section 3).
    "new-horizons:warMachines.spellMarkedQuarry",
    "new-horizons:warMachines.spellConduit",
    "new-horizons:warMachines.manaBolts",
    "new-horizons:warMachines.runicBolts",
    "new-horizons:warMachines.arcaneVolley",
    # Quartermaster pool: identifiers kept at their tiers by the revised table (2026-12-08).
    "new-horizons:quartermaster.surgeon",
    "new-horizons:quartermaster.swiftOrderlies",
    "new-horizons:quartermaster.reinforcedPavilion",
    "new-horizons:quartermaster.wellStocked",
    "new-horizons:quartermaster.battlefieldMedic",
    "new-horizons:quartermaster.fieldWorkshop",
    "new-horizons:quartermaster.readyReserves",
    "new-horizons:quartermaster.forager",
    "new-horizons:quartermaster.triage",
    "new-horizons:quartermaster.supplyLine",
    "new-horizons:spellcraft.counterpressure",
    "new-horizons:spellcraft.arcaneFocus",
    "new-horizons:spellcraft.grandFormula",
    "new-horizons:estates.taxCollector",
    "new-horizons:estates.conscription",
    "new-horizons:estates.architect",
    "new-horizons:estates.mercenaryCompany",
    "new-horizons:estates.decentralization",
    "new-horizons:estates.hoarder",
    "new-horizons:learning.mentor",
    "new-horizons:learning.philosopher",
    "new-horizons:learning.connoisseur",
    "new-horizons:learning.fieldStudy",
    "new-horizons:learning.eagleEye",
    "new-horizons:chaosMagic.paradoxShield",
    "new-horizons:wisdom.manaFasting",
    "new-horizons:wisdom.manaConservation",
    "new-horizons:wisdom.arcaneInsight",
    "new-horizons:wisdom.arcaneMomentum",
    "new-horizons:wisdom.archmage",
    "new-horizons:wisdom.mysticism",
    "new-horizons:command.combinedArms",
    "new-horizons:battlecraft.reserve",
    "new-horizons:battlecraft.overwatch",
    "new-horizons:discipline.standardBearer",
    "new-horizons:discipline.holdFast",
    "new-horizons:discipline.fearless",
    "new-horizons:command.aggressiveCommander",
    "new-horizons:command.defensiveCommander",
    "new-horizons:chaosMagic.blinkmaster",
    "new-horizons:chaosMagic.misfortuneWeaver",
    "new-horizons:shroudOfMalassa.backstab",
    "new-horizons:shroudOfMalassa.shadowHex",
    "new-horizons:shroudOfMalassa.shadowAssault",
    "new-horizons:shroudOfMalassa.noEscape",
    "new-horizons:shroudOfMalassa.evasiveShroud",
    "new-horizons:shroudOfMalassa.exposedWeakness",
    "new-horizons:spellcraft.empowerSpell",
    "new-horizons:spellcraft.spellPenetration",
    "new-horizons:spellcraft.overwhelmingFormula",
    "new-horizons:natureMagic.herbalist",
    "new-horizons:bulwarkOfTheMire.healthySpecimens",
    "new-horizons:bulwarkOfTheMire.animalInstinct",
    "new-horizons:bulwarkOfTheMire.patientStalkers",
    "new-horizons:bulwarkOfTheMire.lethalSecretions",
    "new-horizons:bulwarkOfTheMire.frenziedAppetite",
    "new-horizons:bulwarkOfTheMire.prolificBrood",
    "new-horizons:bulwarkOfTheMire.leechingParasites",
    "new-horizons:bulwarkOfTheMire.naturalVenom",
    "new-horizons:bulwarkOfTheMire.domestication",
    "new-horizons:bulwarkOfTheMire.survivalOfTheFittest",
    "new-horizons:logistics.pathfinding",
    "new-horizons:logistics.forcedMarch",
    "new-horizons:logistics.navigation",
    "new-horizons:logistics.scouting",
    "new-horizons:logistics.roadmaster",
    "new-horizons:logistics.wayfarer",
    "new-horizons:logistics.masterLogistician",
    "new-horizons:wisdom.intelligence",
    "new-horizons:wisdom.spellScholar",
    "new-horizons:lightMagic.benediction",
    "new-horizons:lightMagic.healer",
    "new-horizons:lightMagic.guardian",
    "new-horizons:lightMagic.aegis",
    "new-horizons:lightMagic.litany",
    "new-horizons:lightMagic.purifier",
    "new-horizons:lightMagic.retributionist",
    "new-horizons:lightMagic.miracleWorker",
    "new-horizons:lightMagic.crusader",
    "new-horizons:natureMagic.rootcaller",
    "new-horizons:natureMagic.beastcaller",
    "new-horizons:natureMagic.verdantWarden",
    "new-horizons:natureMagic.verdantCommunion",
    "new-horizons:shadowMagic.malediction",
    "new-horizons:shadowMagic.bloodDrinker",
    "new-horizons:shadowMagic.painweaver",
    "new-horizons:shadowMagic.witheringTouch",
    "new-horizons:shadowMagic.soulBinder",
    "new-horizons:shadowMagic.darkGift",
    "new-horizons:shadowMagic.nightFeeder",
    "new-horizons:shadowMagic.reanimator",
    "new-horizons:shadowMagic.grandMalediction",
    "new-horizons:warcasting.enchantedWeapons",
    "new-horizons:warcasting.spellshock",
    "new-horizons:warcasting.spellward",
    "new-horizons:warcasting.lingeringInspiration",
    "new-horizons:warcasting.battleFocus",
    "new-horizons:warcasting.grandInspiration",
    "new-horizons:warcasting.arcaneSupremacy",
    "new-horizons:warcasting.arcaneValor",
    "new-horizons:warcasting.arcaneBulwark",
    "new-horizons:archery.targetCaller",
    "new-horizons:archery.skirmisher",
    "new-horizons:archery.pointBlankShot",
    "new-horizons:archery.counterfire",
    "new-horizons:archery.armorPiercingShot",
    "new-horizons:archery.suppression",
    "new-horizons:archery.highArc",
    "new-horizons:archery.crossfire",
    "new-horizons:archery.deadeye",
    "new-horizons:archery.rainOfArrows",
    "new-horizons:offense.shockAssault",
    "new-horizons:offense.encirclement",
    "new-horizons:offense.pursuit",
    "new-horizons:offense.executioner",
    "new-horizons:offense.armorPiercer",
    "new-horizons:offense.breakthrough",
    "new-horizons:offense.cleave",
    "new-horizons:offense.vengeance",
    "new-horizons:offense.relentlessAssault",
    "new-horizons:offense.noQuarter",
    "new-horizons:discipline.inspirationalLeader",
    "new-horizons:discipline.rally",
    "new-horizons:discipline.unbreakable",
    "new-horizons:armorer.shieldMaster",
    "new-horizons:armorer.ironDiscipline",
    "new-horizons:armorer.countercharge",
    "new-horizons:armorer.pavise",
    "new-horizons:armorer.formationFighting",
    "new-horizons:armorer.veteran",
    "new-horizons:armorer.defiant",
    "new-horizons:armorer.lastStand",
    "new-horizons:luck.fortuneSFavor",
    "new-horizons:luck.luckyAim",
    "new-horizons:luck.secondChance",
    "new-horizons:luck.gambler",
    "new-horizons:luck.chainOfFortune",
    "new-horizons:luck.twistOfFate",
    "new-horizons:luck.perfectFortune",
    "new-horizons:sorceryMagic.overcharger",
    "new-horizons:sorceryMagic.matterShaper",
    "new-horizons:sorceryMagic.selectiveDispel",
    "new-horizons:sorceryMagic.temporalField",
    "new-horizons:sorceryMagic.temporalist",
    "new-horizons:sorceryMagic.teleporter",
    "new-horizons:sorceryMagic.countermage",
    "new-horizons:sorceryMagic.illusionist",
    "new-horizons:sorceryMagic.chronomancer",
    "new-horizons:sorceryMagic.spellbinder",
    "new-horizons:sylvanLuck.elvenPrecision",
    "new-horizons:sylvanLuck.forestSFavor",
    "new-horizons:sylvanLuck.serendipity",
    "new-horizons:sylvanLuck.luckyRecovery",
    "new-horizons:sylvanLuck.sharedFortune",
    "new-horizons:sylvanLuck.forestCover",
    "new-horizons:sylvanLuck.fortunateAim",
    "new-horizons:sylvanLuck.startle",
    "new-horizons:sylvanLuck.perfectMoment",
    "new-horizons:sylvanLuck.apexPredator",
    "new-horizons:necromancy.boneCollector",
    "new-horizons:necromancy.corpsePreservation",
    "new-horizons:necromancy.darkConversion",
    "new-horizons:necromancy.blackHarvest",
    "new-horizons:necromancy.soulHarvester",
    "new-horizons:necromancy.masterOfBones",
    "new-horizons:necromancy.deathLord",
    "new-horizons:necromancy.graveKnowledge",
    "new-horizons:necromancy.ossuary",
    "new-horizons:necromancy.lordOfTheDead",
    "new-horizons:bloodrage.warDrums",
    "new-horizons:battlecraft.entrench",
    "new-horizons:battlecraft.battlefieldMastery",
    "new-horizons:recruitment.volunteerNetwork",
    "new-horizons:recruitment.externalRecruiter",
    "new-horizons:recruitment.broadMuster",
    "new-horizons:recruitment.eliteDraft",
    "new-horizons:recruitment.championSCall",
    "new-horizons:recruitment.masterRecruiter",
    "new-horizons:havocMagic.stormcaller",
    "new-horizons:havocMagic.conductor",
    "new-horizons:havocMagic.annihilator",
}
ACTIVE_RANK_SKILLS = {
    "new-horizons:bulwarkOfTheMire",
    "new-horizons:warcast",
    "new-horizons:quartermaster",
    "new-horizons:elementalRebirth",
    "new-horizons:divineMandate",
    "new-horizons:diplomacy",
    "new-horizons:warcasting",
    "new-horizons:demonicGating",
    "new-horizons:offense",
    "new-horizons:armorer",
    "new-horizons:archery",
    "new-horizons:battlecraft",
    "new-horizons:command",
    "new-horizons:lightMagic",
    "new-horizons:shadowMagic",
    "new-horizons:natureMagic",
    "new-horizons:havocMagic",
    "new-horizons:sorceryMagic",
    "new-horizons:chaosMagic",
    "new-horizons:warMachines",
    "new-horizons:discipline",
    "new-horizons:recruitment",
    "new-horizons:logistics",
    "new-horizons:estates",
    "new-horizons:learning",
    "new-horizons:luck",
    "new-horizons:wisdom",
    "new-horizons:sylvanLuck",
    "new-horizons:necromancy",
    "new-horizons:bloodrage",
    "new-horizons:metamagic",
    "new-horizons:shroudOfMalassa",
}
EXPECTED_SKILLS = (
    "new-horizons:offense",
    "new-horizons:armorer",
    "new-horizons:archery",
    "new-horizons:battlecraft",
    "new-horizons:warMachines",
    "new-horizons:discipline",
    "new-horizons:recruitment",
    "new-horizons:command",
    "new-horizons:authority",
    "new-horizons:lightMagic",
    "new-horizons:shadowMagic",
    "new-horizons:natureMagic",
    "new-horizons:havocMagic",
    "new-horizons:sorceryMagic",
    "new-horizons:chaosMagic",
    "new-horizons:spellcraft",
    "new-horizons:wisdom",
    "new-horizons:warcasting",
    "new-horizons:logistics",
    "new-horizons:diplomacy",
    "new-horizons:estates",
    "new-horizons:learning",
    "new-horizons:luck",
    "new-horizons:divineMandate",
    "new-horizons:sylvanLuck",
    "new-horizons:metamagic",
    "new-horizons:shroudOfMalassa",
    "new-horizons:demonicGating",
    "new-horizons:necromancy",
    "new-horizons:bloodrage",
    "new-horizons:bulwarkOfTheMire",
    "new-horizons:elementalRebirth",
    "new-horizons:warcast",
    "new-horizons:quartermaster",
)


def load(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8"))


class NewHorizonsPerkDataTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rules = load("config/newHorizonsPerks.json")
        cls.schema = load("config/schemas/newHorizonsPerks.json")
        cls.historical = load(
            "test/testdata/vcmi-test/content/test/newHorizonsHistoricalFactionPerks.json")

    def test_registry_validates_against_schema(self):
        Draft4Validator(self.schema).validate(self.rules)

    def test_parent_first_policy_has_configurable_valid_normalization(self):
        self.assertEqual(self.rules['offerWeightPolicyVersion'], 2)
        self.assertEqual(self.rules['perkOfferNormalization'], {
            'maximumPreferenceRatio': 2.0, 'mathVersion': 1})
        self.assertEqual(self.rules['maxPerksPerSkill'], 3)
        validator = Draft4Validator(self.schema)
        for ratio in (1.0, 1.5, 2.0, 3.0):
            with self.subTest(ratio=ratio):
                candidate = json.loads(json.dumps(self.rules))
                candidate['perkOfferNormalization']['maximumPreferenceRatio'] = ratio
                validator.validate(candidate)
        for normalization in (
                {'maximumPreferenceRatio': 0.99, 'mathVersion': 1},
                {'maximumPreferenceRatio': None, 'mathVersion': 1},
                {'maximumPreferenceRatio': 2.0, 'mathVersion': 2},
                {'maximumPreferenceRatio': 2.0},
                {'maximumPreferenceRatio': 2.0, 'mathVersion': 1, 'unknown': 1}):
            with self.subTest(invalid=normalization):
                candidate = json.loads(json.dumps(self.rules))
                candidate['perkOfferNormalization'] = normalization
                self.assertTrue(list(validator.iter_errors(candidate)))

    def test_hero_luck_reworks_keep_saved_ids_ranks_and_sylvan_identity(self):
        perks = {p['id']: p for p in self.rules['skills']['new-horizons:luck']['perks']}
        for identity, name, rank in (
                ('luckyRecovery', 'Lucky Day', 'advanced'),
                ('gambler', 'Erratic Mana', 'advanced'),
                ('twistOfFate', 'Druidic Luck', 'expert')):
            perk = perks['new-horizons:luck.' + identity]
            self.assertEqual((perk['name'], perk['requires']), (name, rank))
            self.assertEqual(perk['effect']['status'], 'active')
            self.assertEqual(perk['description'], perk['effect']['description'])
        self.assertNotIn('new-horizons:luck.luckyDay', perks)
        self.assertNotIn('new-horizons:luck.erraticMana', perks)
        self.assertNotIn('new-horizons:luck.druidicLuck', perks)
    def test_revised_order_perks_preserve_saved_ids_and_tiers(self):
        expected = (
            ('offense', 'encirclement', 'Spearhead', 'basic',
             'Charge! grants an additional +5 percentage points of damage.'),
            ('armorer', 'shieldMaster', 'Shield Master', 'basic',
             'Hold the Line! grants an additional +5% Melee and Ranged Resistance, and its ceiling rises to 20%.'),
            ('command', 'combinedArms', 'Combined Arms', 'advanced',
             'Focus Fire! grants friendly melee attacks 50% of its damage bonus against the designated target. '
             'Feint! grants an additional +5 percentage points of retaliation damage reduction, up to 50%.'),
            ('lightMagic', 'crusader', 'Exalted Champion', 'expert',
             'The Chosen lasts 1 additional round, added after its nominal duration cap.'),
        )
        for skill_id, perk_id, name, tier, description in expected:
            skill = self.rules['skills']['new-horizons:' + skill_id]
            identity = 'new-horizons:' + skill_id + '.' + perk_id
            with self.subTest(identity=identity):
                matches = [perk for perk in skill['perks'] if perk['id'] == identity]
                self.assertEqual(len(matches), 1)
                perk = matches[0]
                self.assertEqual((perk['name'], perk['requires']), (name, tier))
                self.assertEqual(perk.get('details', perk['description']), description)
                self.assertEqual(perk['effect']['status'], 'active')
                self.assertEqual(perk['effect']['description'], perk['description'])

    def test_necromancy_revision_keeps_ids_and_correct_tier_alternatives(self):
        skill = self.rules['skills']['new-horizons:necromancy']
        perks = {p['id'].split('.', 1)[1]: p for p in skill['perks']}
        expected = (
            ('graveKnowledge', 'Grave Knowledge', 'basic', "restore 35% of this hero's own eligible fallen"),
            ('darkConversion', 'Boneward', 'basic', '+30% Magic Resistance'),
            ('blackHarvest', 'Soul Drinker', 'basic', 'recover 1 Mana for each new Skeleton or Skeleton Warrior'),
            ('corpsePreservation', 'Death March', 'basic', '+2 Speed. Initiative is unchanged.'),
            ('masterOfBones', 'Bone and Steel', 'advanced', 'upgraded form'),
            ('boneCollector', 'Bone Collector', 'advanced', '25% more new Skeletons and Skeleton Warriors'),
            ('deathLord', 'Graveplate', 'advanced', '+20% Melee and Ranged Resistance'),
            ('ossuary', "Dead Man's Luck", 'advanced', '+3 Luck'),
            ('soulHarvester', 'Tomb Guard', 'expert', 'strike twice'),
            ('lordOfTheDead', 'Lord of the Dead', 'expert', '90% total Leadership Requirement reduction'),
        )
        self.assertEqual(len(perks), len(expected))
        for identity, name, tier, effect in expected:
            with self.subTest(perk=identity):
                perk = perks[identity]
                self.assertEqual((perk['name'], perk['requires']), (name, tier))
                self.assertIn(effect, perk.get('details', perk['description']))
                self.assertEqual(perk['effect'], {
                    'status': 'active', 'description': perk['description'],
                    **({'parameters': {'skeletonRequirementDiscountPercent': 90}} if identity == 'lordOfTheDead' else {})})
        self.assertIn('never rejects a spell', perks['darkConversion']['details'])
        self.assertIn('Retaliations are unchanged', perks['soulHarvester']['details'])
        self.assertIn('Multiple Double Strike effects do not add more strikes', perks['soulHarvester']['details'])
        self.assertIn('up to 15 Mana per battle', perks['blackHarvest']['details'])
        self.assertIn('Zombies and Grave Knowledge recovery do not count', perks['blackHarvest']['details'])
        self.assertIn('Grave Knowledge recovery is unchanged', perks['boneCollector']['description'])
        self.assertIn('rounded down separately for each form', perks['graveKnowledge']['details'])
        self.assertIn('Destroyed remains, summoned creatures and clones are excluded',
                      perks['graveKnowledge']['details'])
        self.assertNotIn('enemy', perks['graveKnowledge']['details'])
        self.assertNotIn('Construct', perks['deathLord']['description'])
        self.assertEqual(perks['lordOfTheDead']['effect']['parameters'], {'skeletonRequirementDiscountPercent': 90})
        self.assertNotIn('boneAndSteel', perks)
        self.assertNotIn('deathMarch', perks)
        for rank, raising in zip(RANKS, (10, 20, 30)):
            description = skill['ranks'][rank].get('details', skill['ranks'][rank]['description'])
            self.assertIn(f'{raising}% of eligible living enemy casualties', description)
            self.assertIn('Leadership Requirement reduction', description)
            self.assertIn('ordinary seven-slot limit', description)
        self.assertIn('eligible enemy casualties', skill['description'])
        self.assertIn('explicitly destroyed or invalid remains are excluded', skill['description'])

    def test_necromancy_policy_is_optional_strict_and_configurable(self):
        policy = self.rules['necromancyPolicy']
        self.assertEqual(policy, {
            'version': 4,
            'skeletonLeadershipReductionPercent': [0, 50, 60, 70],
            'lordOfTheDeadLeadershipReductionPercent': 90,
            'deathMarchSpeed': 2,
            'bonewardMagicalReductionPercent': 0,
            'tombGuardAdditionalRetaliations': 0,
            'graveplatePhysicalReductionPercent': 20,
            'graveKnowledgeRecoveryPercent': 35,
            'bonewardMagicResistancePercent': 50,
            'tombGuardDoubleStrike': True,
            'deadMansLuckBonus': 3,
            'boneCollectorRaiseBonusPercent': 25,
            'soulHarvesterManaPerRaisedCreature': 1,
            'soulHarvesterManaCap': 15,
        })
        validator = Draft4Validator(self.schema)
        strict_legacy = legacy_estates_perks(self.rules)
        absent = json.loads(json.dumps(strict_legacy))
        del absent['necromancyPolicy']
        self.assertFalse(validator.is_valid(absent))
        absent.pop('quartermasterPolicy')
        absent['skills'].pop('new-horizons:quartermaster')
        absent.pop('warcastPolicy')
        absent['skills'].pop('new-horizons:warcast')
        absent.pop('commandAuthorityPolicy')
        absent.pop('warfarePolicyVersion')
        absent.pop('unifiedSkillProgressionVersion')
        absent['commandPolicyVersion'] = 1
        absent['skills'].pop('new-horizons:authority')
        validator.validate(absent)
        version1 = {
            'version': 1,
            'skeletonLeadershipReductionPercent': [0, 50, 60, 70],
            'lordOfTheDeadLeadershipReductionPercent': 90,
            'deathMarchSpeed': 2,
            'bonewardMagicalReductionPercent': 30,
            'tombGuardAdditionalRetaliations': 1,
            'graveplatePhysicalReductionPercent': 20,
            'graveKnowledgeRecoveryPercent': 20,
        }
        validator.validate({**absent, 'necromancyPolicy': version1})
        version2 = {**policy, 'version': 2}
        validator.validate({**absent, 'necromancyPolicy': version2})
        legacy = {key: value for key, value in strict_legacy.items() if key != 'unifiedSkillProgressionVersion'}
        validator.validate({**legacy, 'necromancyPolicy': version2})
        self.assertFalse(validator.is_valid({**strict_legacy, 'necromancyPolicy': version2}))
        configurable = json.loads(json.dumps(self.rules))
        configurable['necromancyPolicy'].update({
            'lordOfTheDeadLeadershipReductionPercent': 50,
            'deathMarchSpeed': 0,
            'graveplatePhysicalReductionPercent': 100,
            'graveKnowledgeRecoveryPercent': 0,
            'bonewardMagicResistancePercent': 100,
            'tombGuardDoubleStrike': False,
            'deadMansLuckBonus': 10,
            'boneCollectorRaiseBonusPercent': 100,
            'soulHarvesterManaPerRaisedCreature': 100,
            'soulHarvesterManaCap': 1000000,
        })
        validator.validate(configurable)
        invalid = [None, {}, {**policy, 'unknown': 1}, {**policy, 'version': 5},
                   {**version1, 'tombGuardDoubleStrike': True}]
        invalid.extend({k: v for k, v in policy.items() if k != omitted} for omitted in policy)
        invalid.extend({**policy, 'skeletonLeadershipReductionPercent': value} for value in (
            [0, 50, 60], [0, 50, 60, 70, 80], [1, 50, 60, 70],
            [0, -1, 60, 70], [0, 50, 60, 100], [0, 50.5, 60, 70], '50'))
        invalid.extend({**policy, key: value} for key, value in (
            ('lordOfTheDeadLeadershipReductionPercent', -1),
            ('deathMarchSpeed', -1), ('bonewardMagicalReductionPercent', 1),
            ('tombGuardAdditionalRetaliations', 1),
            ('graveplatePhysicalReductionPercent', -1), ('graveplatePhysicalReductionPercent', 101),
            ('graveKnowledgeRecoveryPercent', -1), ('graveKnowledgeRecoveryPercent', 101),
            ('graveKnowledgeRecoveryPercent', 20.5), ('bonewardMagicResistancePercent', 101),
            ('tombGuardDoubleStrike', 1), ('deadMansLuckBonus', 11),
            ('boneCollectorRaiseBonusPercent', -1), ('boneCollectorRaiseBonusPercent', 101),
            ('soulHarvesterManaPerRaisedCreature', 101), ('soulHarvesterManaCap', 1000001),
            ('version', True)))
        for value in invalid:
            with self.subTest(invalid=value):
                candidate = {**self.rules, 'necromancyPolicy': value}
                self.assertTrue(list(validator.iter_errors(candidate)))

    def test_heroic_spirit_is_an_expert_captured_hero_morale_efficiency_perk(self):
        perk = next(p for p in self.rules['skills']['new-horizons:discipline']['perks']
                    if p['id'] == 'new-horizons:discipline.heroicSpirit')
        self.assertEqual((perk['name'], perk['requires']), ('Heroic Spirit', 'expert'))
        self.assertEqual(perk['effect']['status'], 'active')
        self.assertEqual(perk['description'], perk['effect']['description'])
        self.assertIn('+5 percentage points', perk['description'])
        self.assertIn('capped at +30 percentage points', perk['description'])
        self.assertIn('issuing hero', perk['details'])
        self.assertIn('no additional Hero Action', perk['details'])
        self.assertNotIn('retaliation', perk['description'])

    def test_provenance_metadata_and_runtime_selection_limits(self):
        self.assertEqual(self.rules["schemaVersion"], 1)
        self.assertEqual(self.rules["rulesetVersion"], 2)
        self.assertIsInstance(self.rules["sourceDocument"], str)
        self.assertTrue(self.rules["sourceDocument"].strip())
        self.assertRegex(self.rules["sourceSha256"], r"\A[0-9a-f]{64}\Z")
        self.assertEqual(self.rules["maxSkillChoices"], 2)
        self.assertEqual(self.rules["maxPerkChoices"], 2)
        self.assertEqual(self.rules["maxPerksPerSkill"], 3)

    def test_current_34_skill_roster(self):
        self.assertEqual(tuple(self.rules["skills"]), EXPECTED_SKILLS)
        self.assertEqual(len(self.rules["skills"]), 34)

    def test_cleave_is_active_advanced_offense_perk(self):
        cleave = next(
            perk
            for perk in self.rules["skills"]["new-horizons:offense"]["perks"]
            if perk["id"] == "new-horizons:offense.cleave"
        )
        description = (
            "After destroying a stack in melee, automatically strike the adjacent enemy "
            "stack with the highest current aggregate HP for 50% normal damage. Ties use "
            "deterministic hex order. Once per activation; Cleave cannot trigger itself."
        )
        self.assertEqual(cleave["name"], "Cleave")
        self.assertEqual(cleave["requires"], "advanced")
        self.assertEqual(cleave["details"], description)
        self.assertEqual(cleave["effect"]["status"], "active")
        self.assertEqual(cleave["effect"]["description"], cleave["description"])

    def test_vengeance_is_active_advanced_offense_perk(self):
        vengeance = next(
            perk
            for perk in self.rules["skills"]["new-horizons:offense"]["perks"]
            if perk["id"] == "new-horizons:offense.vengeance"
        )
        description = "While Riposte! is active, each affected stack gains one additional retaliation for the round."
        self.assertEqual(vengeance["name"], "Vengeance")
        self.assertEqual(vengeance["requires"], "advanced")
        self.assertEqual(vengeance["description"], description)
        self.assertEqual(vengeance["effect"]["status"], "active")
        self.assertEqual(vengeance["effect"]["description"], description)

    def test_relentless_assault_is_active_expert_offense_perk(self):
        perk = next(
            perk
            for perk in self.rules["skills"]["new-horizons:offense"]["perks"]
            if perk["id"] == "new-horizons:offense.relentlessAssault"
        )
        description = (
            "Consecutive activations attacking the same enemy stack gain +10% damage, "
            "stacking to +30%. Attacking another target resets the bonus."
        )
        self.assertEqual(perk["name"], "Relentless Assault")
        self.assertEqual(perk["requires"], "expert")
        self.assertEqual(perk["description"], description)
        self.assertEqual(perk["effect"]["status"], "active")
        self.assertEqual(perk["effect"]["description"], description)

    def test_no_quarter_is_active_expert_offense_perk(self):
        perk = next(
            perk
            for perk in self.rules["skills"]["new-horizons:offense"]["perks"]
            if perk["id"] == "new-horizons:offense.noQuarter"
        )
        description = (
            "If a melee attack leaves an enemy below 25% maximum HP, it loses all remaining "
            "retaliations for the round and suffers -2 Morale until the end of its next activation."
        )
        self.assertEqual(perk["name"], "No Quarter")
        self.assertEqual(perk["requires"], "expert")
        self.assertEqual(perk["details"], description)
        self.assertEqual(perk["effect"]["status"], "active")
        self.assertEqual(perk["effect"]["description"], perk["description"])

    def test_all_ten_archery_perks_are_active_at_their_canonical_ranks(self):
        skill = self.rules["skills"]["new-horizons:archery"]
        canonical = {
            "new-horizons:archery.targetCaller": "basic",
            "new-horizons:archery.skirmisher": "basic",
            "new-horizons:archery.pointBlankShot": "basic",
            "new-horizons:archery.counterfire": "basic",
            "new-horizons:archery.armorPiercingShot": "advanced",
            "new-horizons:archery.suppression": "advanced",
            "new-horizons:archery.highArc": "advanced",
            "new-horizons:archery.crossfire": "advanced",
            "new-horizons:archery.deadeye": "expert",
            "new-horizons:archery.rainOfArrows": "expert",
        }
        perks = {perk["id"]: perk for perk in skill["perks"]}
        self.assertEqual(set(perks), set(canonical))
        for perk_id, rank in canonical.items():
            with self.subTest(perk=perk_id):
                self.assertEqual(perks[perk_id]["requires"], rank)
                self.assertEqual(perks[perk_id]["effect"]["status"], "active")

    def test_hazardous_beasts_keeps_the_fortress_skill_id_and_its_4_4_2_perks(self):
        skill = self.rules["skills"]["new-horizons:bulwarkOfTheMire"]
        self.assertEqual(skill["name"], "Handling of Hazardous Beasts")
        self.assertEqual(self.rules["hazardousBeastsPolicy"], {"version": 1})
        tiers = {perk["id"].split(".", 1)[1]: perk["requires"] for perk in skill["perks"]}
        self.assertEqual(tiers, {
            "domestication": "basic", "healthySpecimens": "basic", "animalInstinct": "basic", "naturalVenom": "basic",
            "frenziedAppetite": "advanced", "leechingParasites": "advanced", "lethalSecretions": "advanced",
            "prolificBrood": "advanced", "patientStalkers": "expert", "survivalOfTheFittest": "expert"})
        shroud = {perk["id"]: perk for perk in self.rules["skills"]["new-horizons:shroudOfMalassa"]["perks"]}
        self.assertNotIn("new-horizons:shroudOfMalassa.vanish", shroud)
        self.assertEqual(shroud["new-horizons:shroudOfMalassa.permanentShadow"]["requires"], "expert")
        self.assertEqual(shroud["new-horizons:shroudOfMalassa.permanentShadow"]["effects"]["permanentShadow"]["limiters"],
                         [{"type": "FACTION_LIMITER", "faction": "dungeon"}])

    def test_hazardous_beasts_ranks_unlock_each_creature_line_once(self):
        skills = json.loads((ROOT / "config" / "newHorizonsSkills.json").read_text(encoding="utf-8"))
        # Skill entities name no scope; the mod resolves these in its core dependency.
        lines = {"cannibalism": "gnoll", "caudalAutotomy": "lizardman", "parasitism": "serpentFly",
                 "livingStone": "basilisk", "deathIncarnate": "gorgon", "oviposition": "wyvern",
                 "immortalFlesh": "hydra"}
        unlocked = {"basic": ["cannibalism", "caudalAutotomy", "parasitism"],
                    "advanced": ["livingStone", "deathIncarnate", "oviposition"], "expert": ["immortalFlesh"]}
        expected = []
        for index, rank in enumerate(RANKS):
            expected += unlocked[rank]
            effects = dict(skills["bulwarkOfTheMire"][rank]["effects"])
            # A hidden rank marker (1 to 3) that Merist's early Immortal Flesh reads.
            marker = effects.pop("hazardousBeastsRank")
            # Cannibalism is an action: the Devour spell, cast after walking next to a corpse.
            action, uses = effects.pop("devourAction"), effects.pop("devourUses")
            with self.subTest(rank=rank):
                gnolls = [{"type": "CREATURE_TYPE_LIMITER", "creature": "gnoll", "includeUpgrades": True}]
                self.assertEqual((action["type"], action["subtype"], action["limiters"]),
                                 ("ADJACENT_SPELLCASTER", "new-horizons:devour", gnolls))
                self.assertEqual((uses["type"], uses["val"], uses["limiters"]), ("CASTS", 99, gnolls))
                self.assertEqual((marker["type"], marker["subtype"], marker["val"], marker["hidden"]),
                                 ("BEAST_ABILITY", "hazardousBeastsRank", index + 1, True))
                self.assertNotIn("limiters", marker)
                self.assertEqual(sorted(effects), sorted(expected))
                for ability, row in effects.items():
                    self.assertEqual((row["type"], row["subtype"], row["val"]), ("BEAST_ABILITY", ability, 100))
                    self.assertEqual(row["limiters"], [{"type": "CREATURE_TYPE_LIMITER", "creature": lines[ability],
                                                        "includeUpgrades": True}])

    def test_the_devour_plumbing_stays_off_the_card_and_the_card_says_the_corpse_is_gone(self):
        skills = json.loads((ROOT / "config" / "newHorizonsSkills.json").read_text(encoding="utf-8"))
        for rank in RANKS:
            effects = skills["bulwarkOfTheMire"][rank]["effects"]
            with self.subTest(rank=rank):
                self.assertTrue(effects["devourAction"]["hidden"])
                self.assertTrue(effects["devourUses"]["hidden"])
        # bonuses.json is relaxed JSON; the card text is one line of it.
        card = next(line for line in (ROOT / "config" / "bonuses.json").read_text(encoding="utf-8").splitlines()
                    if '"bonusSubtype.cannibalism" : "{Cannibalism}' in line)
        self.assertIn("The corpse cannot be raised afterwards, in or after the battle.", card)
        spell = json.loads((ROOT / "Mods" / "new-horizons" / "Content" / "config" / "spells" / "devour.json")
                           .read_text(encoding="utf-8"))
        self.assertTrue(spell["devour"]["flags"]["silentCast"])
        # Owner decision 2026-12-21: Survival of the Fittest counts devoured Fortress creatures, and says so.
        perks = {perk["id"]: perk for perk in self.rules["skills"]["new-horizons:bulwarkOfTheMire"]["perks"]}
        fittest = perks["new-horizons:bulwarkOfTheMire.survivalOfTheFittest"]
        self.assertIn("Creatures whose corpse was devoured still count.", fittest["description"])

    def test_oviposition_texts_state_the_battle_limit(self):
        card = next(line for line in (ROOT / "config" / "bonuses.json").read_text(encoding="utf-8").splitlines()
                    if '"bonusSubtype.oviposition" : "{Oviposition}' in line)
        self.assertIn("at most half the stack's starting number per battle, rounded down", card)
        skill = self.rules["skills"]["new-horizons:bulwarkOfTheMire"]
        self.assertIn("at most half its starting number per battle, rounded down",
                      skill["ranks"]["advanced"]["details"])
        prolific = next(perk for perk in skill["perks"] if perk["id"].endswith(".prolificBrood"))
        self.assertIn("at most three quarters of its starting number per battle, rounded down", prolific["details"])

    def test_each_skill_has_ranked_effects_and_4_4_2_perks(self):
        all_perk_ids = []
        for skill_id, skill in self.rules["skills"].items():
            with self.subTest(skill=skill_id):
                self.assertEqual(skill["id"], skill_id)
                self.assertEqual(set(skill["ranks"]), set(RANKS))
                for rank in RANKS:
                    effect = skill["ranks"][rank]["effect"]
                    expected_status = "active" if (skill_id in ACTIVE_RANK_SKILLS or
                                                   skill_id in {"new-horizons:spellcraft", "new-horizons:authority"}) else "planned"
                    self.assertEqual(effect["status"], expected_status)
                    self.assertTrue(effect["description"])
                    self.assertEqual(skill["ranks"][rank]["description"], effect["description"])

                perks = skill["perks"]
                self.assertEqual(len(perks), 10)
                self.assertEqual(
                    {rank: sum(perk["requires"] == rank for perk in perks) for rank in RANKS},
                    {"basic": 4, "advanced": 4, "expert": 2},
                )
                for perk in perks:
                    self.assertTrue(perk["id"].startswith(skill_id + "."))
                    self.assertEqual(perk["description"], perk["effect"]["description"])
                    expected_status = "active" if perk["id"] in ACTIVE_PERKS else "planned"
                    self.assertEqual(perk["effect"]["status"], expected_status)
                    self.assertTrue(perk["name"])
                    self.assertTrue(perk["description"])
                    all_perk_ids.append(perk["id"])

        self.assertEqual(len(all_perk_ids), 340)
        self.assertEqual(len(set(all_perk_ids)), 340)

    def test_historical_metamagic_text_describes_round_long_optional_spell_actions(self):
        metamagic = self.historical["skills"]["new-horizons:metamagic"]
        for rank in RANKS:
            with self.subTest(rank=rank):
                description = metamagic["ranks"][rank]["description"]
                self.assertIn("optional Spell Action usable until the round ends", description)
                self.assertIn("Casting with it spends", description)
                self.assertIn("cannot trigger Metamagic again", description)

        grand = next(
            perk for perk in metamagic["perks"]
            if perk["id"] == "new-horizons:metamagic.grandMetamagic"
        )["description"]
        self.assertIn("first additional Spell of the third used Metamagic sequence", grand)
        self.assertIn("Both opportunities expire at the end of the round", grand)
        self.assertIn("neither can trigger Metamagic", grand)

    def test_historical_metamagic_rewards_distinguish_normal_restoration_from_buffer(self):
        perks = {
            perk["id"]: perk for perk in self.historical["skills"]["new-horizons:metamagic"]["perks"]
        }
        self.assertNotIn("new-horizons:metamagic.spellEcho", perks)
        self.assertNotIn("new-horizons:metamagic.countersequence", perks)
        acquisition = perks["new-horizons:metamagic.arcaneAcquisition"]
        self.assertEqual(acquisition["name"], "Arcane Acquisition")
        self.assertEqual(acquisition["effect"]["status"], "active")
        self.assertIn("each living enemy stack", acquisition["description"])
        self.assertIn("Check each target when it is damaged", acquisition["description"])
        buffer = perks["new-horizons:metamagic.spellBuffer"]
        self.assertEqual(buffer["requires"], "advanced")
        self.assertIn("Once per combat", buffer["description"])
        self.assertIn("expires unused at the end of the round", buffer["description"])
        self.assertIn("6 Buffer Spell Points", buffer["description"])
        self.assertIn("does not consume a Metamagic use", buffer["description"])
        reserve = perks["new-horizons:metamagic.formulaReserve"]["description"]
        self.assertIn("After each Metamagic sequence", reserve)
        self.assertIn("at least one additional Spell", reserve)
        self.assertIn("3 Normal Spell Points", reserve)

    def test_historical_spell_point_perks_keep_runtime_pool_terminology(self):
        perks = {
            perk["name"]: perk["description"]
            for perk in self.historical["skills"]["new-horizons:metamagic"]["perks"]
        }
        self.assertIn("Normal Spell Points", perks["Formula Reserve"])
        self.assertIn("Buffer Spell Points", perks["Spell Buffer"])
        intelligence = next(
            perk for perk in self.rules["skills"]["new-horizons:wisdom"]["perks"]
            if perk["name"] == "Intelligence"
        )["details"]
        self.assertIn("gives 13 maximum Normal Spell Points instead of 10", intelligence)

    def test_current_faction_policies_are_strict(self):
        validator = Draft4Validator(self.schema)
        for key, expected in (
            ('metamagicPolicy', {
                'version': 7, 'usesPerCombatByRank': [0, 1, 2, 3], 'followUpMustDiffer': True, 'halonAdditionalUses': 1,
                'arcaneWardSpellPowerMultiplier': 100, 'manaSiphonMana': 2, 'deepReservesAdditionalUses': 1,
                'formulaReserveMana': 2, 'arcaneCycleRoundInterval': 3, 'afterglowAdditionalRounds': 1,
                'crescendoSpellPowerPerSpentUse': 1, 'crescendoMaximumSpellPower': 3, 'cleansingWeaveEffects': 1, 'grandWeavingAdditionalUses': 2,
                'spellstormManaReductionPercent': 25, 'spellstormDoubleCastThreshold': 3}),
            ('divineMandatePolicy', {'version': 4, 'potencyFaithBonusByRank': [0, 0, 3, 5],
                                     'ferventInvocationAdditionalFaith': 5, 'chosen': True}),
            ('demonicGatingPolicy', {'version': 2}),
        ):
            with self.subTest(policy=key):
                self.assertEqual(self.rules[key], expected)
                validator.validate(self.rules)
                for invalid in (None, {}, {'version': 1}, {'version': 4},
                                {'version': '3'}, {'version': True},
                                {**expected, 'unexpected': 1}):
                    self.assertTrue(list(validator.iter_errors({**self.rules, key: invalid})))
        for invalid in ({'version': 2}, {'version': 3, 'adeptAdditionalMarks': 1},
                        {'version': 3, 'adeptAdditionalPoints': -1},
                        {'version': 3, 'adeptAdditionalPoints': 13},
                        {'version': 3, 'adeptAdditionalPoints': True},
                        {'version': 3, 'adeptAdditionalPoints': 1.5}):
            self.assertTrue(list(validator.iter_errors({**self.rules, 'metamagicPolicy': invalid})))

    def test_current_dungeon_and_conflux_replacements_keep_other_perks(self):
        expected = {
            'shroudOfMalassa': ('shadowHex', 'exposedWeakness', 'ambusher', 'nightProwler'),
            'elementalRebirth': ('emberWake', 'swell', 'elementalConduit', 'elementalCataclysm'),
        }
        for skill, (basic, advanced, removed_basic, removed_advanced) in expected.items():
            pool = {p['id'].split('.')[-1]: p for p in self.rules['skills']['new-horizons:' + skill]['perks']}
            self.assertEqual(pool[basic]['requires'], 'basic')
            self.assertEqual(pool[advanced]['requires'], 'advanced')
            self.assertNotIn(removed_basic, pool)
            self.assertNotIn(removed_advanced, pool)
            self.assertEqual(len(pool), 10)
            self.assertEqual([sum(p['requires'] == rank for p in pool.values()) for rank in RANKS], [4, 4, 2])

    def test_current_consecrated_arms_describes_chosen_prayers_and_faith(self):
        skill = self.rules['skills']['new-horizons:divineMandate']
        entities = load('config/newHorizonsSkills.json')['divineMandate']
        self.assertEqual(skill['name'], 'Consecrated Arms')
        self.assertIn('Each committed Order grants one chosen prayer to one chosen recipient stack',
                      skill['description'])
        self.assertNotIn('random', json.dumps(skill))
        self.assertIn('Faith is Spell Power plus Knowledge', skill['description'])
        for rank, faith in zip(RANKS, (0, 3, 5)):
            row = skill['ranks'][rank]
            self.assertIn('one chosen prayer to one chosen recipient', row['description'])
            self.assertIn(f'Prayer potency uses Spell Power + Knowledge + {faith} Faith',
                          row['description'])
            self.assertIn('duration uses actual Spell Power + Knowledge', row['description'])
            self.assertIn('min(4, 2 + floor(Faith / 8)) rounds', row['description'])
            self.assertEqual(row['description'], row['effect']['description'])
            self.assertEqual(row['description'], entities[rank]['description'])
            self.assertIn('Six prayers:', row['details'])
            for prayer in ('Divine Purpose', 'Dauntless Assault', 'Steadfast Soul',
                           'Vicarious Redemption', 'Unbroken Vow', "Heaven's Judgment"):
                self.assertIn(prayer, row['details'])
            self.assertIn('No Light spell, charge pool or additional Order attribute scaling',
                          row['details'])
            self.assertIn('without duplicate strength or shield refill', row['details'])
        perks = {p['id'].split('.')[-1]: p for p in skill['perks']}
        self.assertEqual(tuple(perks), (
            'enduringPrayer', 'joyfulDevotion', 'fearlessAdvance', 'unshakableFaith',
            'communionOfSaints', 'righteousSentence', 'ferventInvocation',
            'sacredAccord', 'antiphonalPrayer', 'livingLiturgy'))
        self.assertIn('5 additional Faith', perks['ferventInvocation']['description'])
        self.assertIn('Duration still uses actual Spell Power plus Knowledge',
                      perks['ferventInvocation']['details'])
        self.assertIn('two different chosen prayers to the chosen stack',
                      perks['antiphonalPrayer']['description'])
        self.assertIn('same chosen recipient', perks['antiphonalPrayer']['details'])
        self.assertIn('refreshes all existing Consecrated Arms prayers',
                      perks['livingLiturgy']['description'])
        self.assertIn('Preserve existing Redemption shield without refill',
                      perks['livingLiturgy']['details'])

    def test_current_gating_describes_temporary_original_stack_reinforcements(self):
        skill = self.rules['skills']['new-horizons:demonicGating']
        self.assertIn('no reserve troops are required or consumed', skill['description'])
        self.assertIn('Summoned stacks cannot Gate', skill['description'])
        for rank, categories in zip(RANKS, ('Core', 'Core and Elite', 'Core, Elite and Champion')):
            description = skill['ranks'][rank].get('details', skill['ranks'][rank]['description'])
            self.assertIn(f'Original {categories} Inferno stacks may Gate once per combat', description)
            self.assertIn('spending their creature activation', description)
            self.assertIn('start of the next round', description)
            self.assertIn('within three hexes', description)
            self.assertIn('30% of current creatures, rounded down with a minimum of one', description)
            self.assertIn('disappear after combat and cannot Gate', description)
        perks = {p['id'].split('.')[-1]: p for p in skill['perks']}
        self.assertEqual(tuple(perks), (
            'swiftGate', 'wideGate', 'hellfireArrival', 'reinforcedGate',
            'infernalOnslaught', 'infernalBeacon', 'hellstride', 'infernalDiscipline',
            'masterGate', 'endlessLegion'))
        self.assertIn('cannot be healed or resurrected', perks['reinforcedGate']['description'])
        self.assertIn('does not increase Hellfire Arrival damage', perks['infernalOnslaught']['description'])
        self.assertIn('Initiative is unchanged', perks['hellstride']['description'])
        self.assertIn('does not spend', perks['masterGate']['description'])
        self.assertIn('50%', perks['endlessLegion']['description'])

    def test_historical_faction_fixture_keeps_retired_identities_and_no_new_policies(self):
        historical = json.loads(json.dumps(self.rules))
        for key in ('metamagicPolicy', 'divineMandatePolicy', 'demonicGatingPolicy'):
            historical.pop(key)
            self.assertNotIn(key, self.historical)
        historical['skills'].update(self.historical['skills'])
        Draft4Validator(self.schema).validate(historical)
        for skill, retained, retired in (
            ('metamagic', 'grandMetamagic', 'arcanePerfection'),
            ('divineMandate', 'knightlySequence', 'knightlyValor'),
            ('demonicGating', 'reserveDiscipline', 'infernalDiscipline'),
        ):
            perks = historical['skills'][f'new-horizons:{skill}']['perks']
            ids = {p['id'].split('.')[-1] for p in perks}
            self.assertIn(retained, ids)
            self.assertNotIn(retired, ids)
            self.assertEqual(len(ids), 10)
            self.assertEqual({rank: sum(p['requires'] == rank for p in perks) for rank in RANKS},
                             {'basic': 4, 'advanced': 4, 'expert': 2})

    def test_game_settings_schema_exposes_registry_without_activating_it(self):
        settings = load("config/schemas/gameSettings.json")
        heroes = settings["properties"]["heroes"]["properties"]
        self.assertEqual(heroes["newHorizonsPerks"], {"$ref": "newHorizonsPerks.json"})

    def test_default_module_carries_canonical_registry(self):
        module = load("Mods/new-horizons/mod.json")
        self.assertEqual(module["version"], load("config/newHorizonsVersion.json")["version"].split("-", 1)[0])
        self.assertEqual(module["settings"]["heroes"]["newHorizonsPerks"], self.rules)


if __name__ == "__main__":
    unittest.main()
