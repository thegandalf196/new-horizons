#!/usr/bin/env python3

"""Keep the reviewed list of the server's battle unit writers complete.

The battle AI's engagement walk (lib/battle/engagement) plays an attack on copies of
the two units and must leave them as the server's packets leave them; the guard test
EngagementStateGuardTest compares the two after every blow. A writer the walk does
not know about would make its forecasts quietly wrong, so every function under
server/battles that declares a packet changing a unit's state (SetStackEffect,
BattleUnitsChanged, BattleSetStackProperty, StacksInjured, BattleTriggerEffect,
BattleStackMoved) is listed here with what the walk does about it:

* SHARED: the server and the walk call the same lib function; each named symbol
  must appear both in the server file and in lib/battle/engagement.
* WALKED: the walk writes the same thing itself; the named text must appear in
  lib/battle/engagement, and the guard test compares the result.
* REFUSED: the walk refuses the attack by name; the named cause must appear as a
  string in lib/battle/engagement.
* MOVEMENT: a leg of the move before or after the blows, which the walk's path plays.
* CHANCE: a roll the walk does not play; the entry says why it changes nothing the
  forecast shows for this action (a later blow's damage, an answer, kills, losses).
  A roll that can change one of these is rolled with the after-hit chances or refused.
* AFTER: runs once the attack's last blow is over (a continuation, a follow-up).
* REMAINING: a known difference, with the reason it changes nothing the forecast shows.
* OUTSIDE: not part of an attack (activation, round, spell, action of another kind).

A new, moved or removed writer fails until this list says what the walk does about it.

The scan finds only packets declared in server/battles. The writers an attack reaches
through lib/ (a packet applied by a lib function) or through a spell cast are kept by
hand in CALLED_WRITERS: each named function must still appear in its file, with the
same dispositions and checks as above.

What a text check does not catch, stated plainly:

* a packet declared outside server/battles, or built by a helper with another name;
* a state written through acquireState() and carried by a packet declared elsewhere
  (the BattleAttack packet itself carries the attacker's and the victims' states);
* whether a SHARED or WALKED entry is still played in the same order and under the
  same conditions: that is EngagementStateGuardTest's job, not this file's.
"""

from __future__ import annotations

from pathlib import Path
import re
import subprocess
import sys

from tree_sitter import Language, Parser
import tree_sitter_cpp

CPP = Language(tree_sitter_cpp.language())
ROOT = "server/battles/"
WALK = "lib/battle/engagement/"
PACKET = re.compile(rb"\b(SetStackEffect|BattleUnitsChanged|BattleSetStackProperty|StacksInjured|BattleTriggerEffect"
                    rb"|BattleStackMoved)\s+\w+\s*[;{(]")

SHARED, WALKED, REFUSED, MOVEMENT, CHANCE, AFTER, REMAINING, OUTSIDE = (
    "SHARED", "WALKED", "REFUSED", "MOVEMENT", "CHANCE", "AFTER", "REMAINING", "OUTSIDE")

# path -> function -> (packets declared, disposition, what it writes, names checked against the walk)
WRITERS = {
    "BattleAcademySpecialties.cpp": {
        "markHardenedHits": (1, SHARED, "Neela's Hardened marks", ["strikeAftermath::hardenedMarks"]),
    },
    "BattleActionProcessor.cpp": {
        "applyShadowGiftSacrifice": (1, OUTSIDE, "Shadow Gift's health cost, paid by a spell cast", []),
        "BattleActionProcessor::doHealAction": (4, OUTSIDE, "the heal action", []),
        "BattleActionProcessor::finalizeOpportunistSequence": (1, AFTER, "Opportunist's sequence, after the action", []),
        "BattleActionProcessor::makeAttack": (7, SHARED, "pre-emptive strike rounds, Shroud flank markers, "
                                              "Suppression, Counterfire round",
                                              ["strikeAftermath::flankEffects", "strikeAftermath::suppressionSlow"]),
        "BattleActionProcessor::removeBonuses": (1, WALKED, "effects that end on being struck or after the sequence",
                                                 ["untilTakingIndirectDamage"]),
        "BattleActionProcessor::resolveOverwatch": (1, MOVEMENT, "Overwatch's shot on a voluntary move", []),
        "BattleActionProcessor::resolveRainOfArrows": (1, WALKED, "Rain of Arrows on the second target",
                                                       ["rainDamage"]),
        "BattleActionProcessor::runPredefinedReaction": (1, REFUSED, "attack-event reactions the walk does not follow",
                                                         ["attack-event reaction"]),
        "BattleActionProcessor::setCleaveUsed": (1, WALKED, "Cleave's use this activation", ["cleaveUsedThisActivation"]),
        "BattleActionProcessor::setPursuitMovementRemaining": (1, AFTER, "Pursuit's movement after the attack", []),
        "completeHeroPurifyAction": (1, OUTSIDE, "the hero's Purify cast", []),
        "recordDivineRetributionDamage": (1, SHARED, "Divine Retribution's judgment record on the attacker",
                                          ["newHorizonsDivineRetribution::judgments"]),
    },
    "BattleOpportunityAttack.cpp": {
        "BattleActionProcessor::commitWalkSegmentWithOpportunityAttacks": (2, MOVEMENT, "walk segment movement and Night Prowler (Shroud path refused)", []),
        "BattleActionProcessor::resolveForcedDisplacementSteps": (1, MOVEMENT, "step-by-step forced displacement movement", []),
        "BattleActionProcessor::resolveOpportunityAttacksOnLeave": (1, MOVEMENT, "per-round opportunityAttacksUsed update before strike", []),
        "shedTail": (1, MOVEMENT, "Caudal Autotomy records the shed tail before the step it frees", []),
    },
    "BattleActivationEffects.cpp": {
        "applyExistingRecovery": (2, OUTSIDE, "activation", []),
        "applyPhysicalPoison": (1, OUTSIDE, "activation", []),
        "applyRegeneration": (1, OUTSIDE, "activation", []),
    },
    "BattleCartEffects.cpp": {
        "applyPrimary": (1, SHARED, "the Cart's Ignition, Venom Poison and Capacitor shred",
                         ["newHorizonsCartEffects::applyIgnition", "newHorizonsCartEffects::applyPoison",
                          "newHorizonsCartEffects::applyCapacitor"]),
    },
    "BattleCartIgnition.cpp": {
        "completeIgnitionActivation": (1, OUTSIDE, "activation", []),
        "publishUnitState": (1, OUTSIDE, "Ignition at activation and round end", []),
        "resolveForceArrow": (1, AFTER, "Force Arrow's push after the volley", []),
    },
    "BattleCastleSpecialtyCasts.cpp": {
        "BattleActionProcessor::completeCastleSpecialtyCast": (1, OUTSIDE, "spell cast", []),
        "replaceBenediction": (1, OUTSIDE, "spell cast", []),
    },
    "BattleConsecratedArms.cpp": {
        "applyJudgment": (1, REFUSED, "Consecrated Arms judgment damage", ["a Consecrated Arms judgment"]),
    },
    "BattleLivingStone.cpp": {
        "afterPetrify": (1, WALKED, "Living Stone's kills after a Basilisk's petrify lands", ["hazardousBeasts::livingStoneKills"]),
    },
    "BattleBeastCasualties.cpp": {
        "recordParasites": (1, REMAINING, "Parasitism's pool on the infested dead after a damage packet; the flies "
                            "hatch only at the next activation, so nothing an attack's forecast shows changes", []),
    },
    "BattleBeastEffects.cpp": {
        "bleed": (1, OUTSIDE, "activation (Leeching Parasites)", []),
        "send": (1, REMAINING, "Oviposition's hidden records; a clutch laid by a Last Stand Hold inside an attack "
                 "hatches only at the next activation, so nothing an attack's forecast shows changes", []),
    },
    "BattleBroodArrival.cpp": {
        "form": (2, OUTSIDE, "activation (a brood hatching)", []),
        "grow": (1, OUTSIDE, "activation (a brood hatching)", []),
    },
    "BattleCreatureBurn.cpp": {
        "onActivation": (2, OUTSIDE, "activation", []),
    },
    "BattleDefendAction.cpp": {
        "BattleActionProcessor::doDefendAction": (1, OUTSIDE, "Brittle post-move Defend close clears activation flags", []),
        "BattleActionProcessor::applyDefendStance": (2, SHARED, "the Defend action, and the stance Last Stand gives the unit "
                                                     "it saved, which a later blow meets",
                                                     ["strikeAftermath::defendStance"]),
        "BattleActionProcessor::finishUnifiedWalkActivation": (1, OUTSIDE, "unified activation post-move continuation state", []),
        "BattleActionProcessor::clearMovedThisActivation": (1, OUTSIDE, "clears movedThisActivation after a closing action", []),
    },
    "BattleDemonicGatingArrival.cpp": {
        "addStack": (1, OUTSIDE, "arrival", []),
        "applyHellfire": (1, OUTSIDE, "arrival", []),
        "grantArrivalBonuses": (1, OUTSIDE, "arrival", []),
        "reinforce": (1, OUTSIDE, "arrival", []),
    },
    "BattleElementalTides.cpp": {
        "afterAttack": (1, SHARED, "Water slow, Ember Wake, Riptide", ["strikeAftermath::tideDebuffs"]),
        "beginRound": (2, OUTSIDE, "round", []),
        "endRound": (1, OUTSIDE, "round", []),
        "grantSwell": (1, OUTSIDE, "round", []),
        "onActivation": (1, OUTSIDE, "activation", []),
    },
    "BattleFlowProcessor.cpp": {
        "BattleFlowProcessor::activateNextStack": (1, OUTSIDE, "activation", []),
        "BattleFlowProcessor::onActionMade": (3, OUTSIDE, "after an action", []),
        "BattleFlowProcessor::resolveDivineRetribution": (2, OUTSIDE, "Divine Retribution's payout", []),
        "BattleFlowProcessor::rollGoodMorale": (2, OUTSIDE, "activation", []),
        "BattleFlowProcessor::stackTurnTrigger": (3, OUTSIDE, "activation", []),
        "BattleFlowProcessor::startNextRound": (1, OUTSIDE, "round", []),
        "BattleFlowProcessor::tryActivateBerserkPenalty": (3, OUTSIDE, "activation", []),
        "BattleFlowProcessor::tryActivateConfusion": (3, OUTSIDE, "activation", []),
        "BattleFlowProcessor::tryActivateMoralePenalty": (1, OUTSIDE, "activation", []),
        "BattleFlowProcessor::tryMakeAutomaticAction": (2, OUTSIDE, "activation", []),
    },
    "BattleFlyingMovement.cpp": {
        "BattleActionProcessor::commitFlyingMovement": (1, MOVEMENT, "a flier's move", []),
    },
    "BattleFocusMagic.cpp": {
        "consumeAcceptedStrike": (1, SHARED, "Focus Magic's charge for a shot", ["newHorizonsFocusMagic::consume"]),
    },
    "BattleMaintenanceRecovery.cpp": {
        "publish": (1, OUTSIDE, "the Defend action", []),
    },
    "BattleOrderIssuance.cpp": {
        "BattleActionProcessor::doHeroCommandAction": (3, OUTSIDE, "hero Orders", []),
    },
    "BattlePetrifyingBlood.cpp": {
        "BattleActionProcessor::handlePetrifyingBlood": (1, SHARED, "Petrifying Blood's mark on a struck unit",
                                                         ["newHorizonsPetrifyingBlood::qualifies"]),
    },
    "BattlePrimaryStrikeAftermath.cpp": {
        "applyOrdinaryEffect": (1, SHARED, "the primary strike's plans", ["strikeAftermath::primaryPlans",
                                                                          "strikeAftermath::reachingPlan"]),
    },
    "BattleProcessor.cpp": {
        "BattleProcessor::cheatBattleVictory": (1, OUTSIDE, "cheat", []),
        "BattleProcessor::expireStackActivationBonuses": (4, OUTSIDE, "activation", []),
        "BattleProcessor::tryForcedDisplacement": (1, AFTER, "pushes after an attack or a spell", []),
    },
    "BattlePurifyAction.cpp": {
        "applyPurifyAction": (3, OUTSIDE, "Purify", []),
        "clearGraveDust": (1, OUTSIDE, "Purify", []),
        "clearPhysicalMarkers": (1, OUTSIDE, "Purify", []),
        "clearStoredPoison": (1, OUTSIDE, "Purify", []),
    },
    "BattleRampartSpecialtyCasts.cpp": {
        "grantAgainstTheOdds": (1, OUTSIDE, "round", []),
        "refresh": (1, OUTSIDE, "spell cast", []),
    },
    "BattleRangedFollowup.cpp": {
        "publish": (1, AFTER, "Master Gunner's follow-up, granted after the volley", []),
    },
    "BattleRoundHealing.cpp": {
        "afterRound": (1, OUTSIDE, "round", []),
        "beforeTurn": (1, OUTSIDE, "activation", []),
        "publishRegeneration": (1, OUTSIDE, "round", []),
    },
    "BattleSecretTunnel.cpp": {
        "BattleActionProcessor::tunnelStack": (1, REFUSED, "a Secret Tunnel move", ["a Secret Tunnel sortie"]),
    },
    "BattleSpecialtyProcs.cpp": {
        "resolveStun": (1, CHANCE, "a specialty's Stun: it costs the unit its next activation and gates neither an answer "
                                   "(ableToRetaliate) nor any damage of this action", []),
    },
    "BattleStunActivation.cpp": {
        "BattleFlowProcessor::completeStunnedActivation": (2, OUTSIDE, "activation", []),
    },
    "BattleTentRiders.cpp": {
        "publish": (1, SHARED, "First Aid Tent riders at activation, and the tonic's healing after the attacker's "
                               "melee blow (resolveTentTonic)", ["newHorizonsEquipment::tentTonicRestoration"]),
    },
    "BattleToxicSting.cpp": {
        "apply": (1, CHANCE, "Toxic Sting: its poison ticks at the unit's activation and changes no damage, answer or "
                             "count of this action", []),
    },
    "BattleVoluntaryMovementHistory.cpp": {
        "record": (1, MOVEMENT, "the distance a voluntary move covered", []),
        "recordApproach": (1, MOVEMENT, "the approach Sylvan ambushes read later", []),
    },
    "BattleWaitState.cpp": {
        "accept": (2, OUTSIDE, "the Wait action", []),
    },
    "CreatureAbilityApplication.cpp": {
        "resisted": (1, REFUSED, "Unshakable Faith turning an affliction away",
                     ["an Unshakable Faith ward on a struck unit"]),
    },
    "DreadCavalryAction.cpp": {
        "publish": (1, MOVEMENT, "Dread Cavalry's move (a strike and return after it is refused)",
                    ["strike and return after a Dread Cavalry move"]),
    },
    "FirstAidTentTreatment.cpp": {
        "cleanse": (1, OUTSIDE, "First Aid Tent", []),
        "publishState": (1, OUTSIDE, "First Aid Tent", []),
    },
    "FrozenAttackResolution.cpp": {
        "resolveFrozenAttack": (1, WALKED, "Frozen and Shatter", ["newHorizonsFrozen::isFrozen"]),
    },
    "ItemFallenEnemies.cpp": {
        "count": (1, OUTSIDE, "marks a destroyed stack as counted, when the battle settles after an action", []),
        "raise": (1, OUTSIDE, "Skeletons from a destroyed stack, when the battle settles after an action", []),
        "spreadDread": (1, REMAINING, "enemy Morale after a stack is destroyed in melee: it decides later activations, "
                        "so no damage, answer or count of this attack changes", []),
        "sweep": (1, REMAINING, "a share of a melee blow on one more enemy next to the target, never the attacker or "
                  "the target, whose forecast it leaves as it is", []),
    },
    "ItemRoundEffects.cpp": {
        "cleanse": (2, OUTSIDE, "round", []),
        "echoSpells": (2, OUTSIDE, "round", []),
        "encourageSurvivors": (1, OUTSIDE, "round", []),
        "frightenBloodied": (1, OUTSIDE, "round", []),
        "guardAfterFlanking": (1, SHARED, "the Resistance of a flanker with the Homeland Regalia",
                               ["homelandRegalia::flankingResistance"]),
        "mendMostWounded": (1, OUTSIDE, "round", []),
        "payInBlood": (1, OUTSIDE, "round", []),
        "raiseFirstFallen": (2, OUTSIDE, "round", []),
    },
    "NewHorizonsParalyzingGaze.cpp": {
        "applyAfterShot": (1, WALKED, "Paralyzing Gaze's mark", ["newHorizonsParalyzingGaze::marker"]),
        "consumeRetaliation": (2, WALKED, "Paralyzing Gaze answering in place of a retaliation",
                               ["newHorizonsParalyzingGaze::pending"]),
    },
    "NewHorizonsSerpentsEmbrace.cpp": {
        "applyBinding": (1, SHARED, "Serpent's Embrace", ["bindingAfterHit"]),
    },
    "NoQuarterAftermath.cpp": {
        "apply": (2, SHARED, "No Quarter", ["strikeAftermath::noQuarterTargets", "strikeAftermath::noQuarterEffects"]),
    },
    "SupportMachineSalvage.cpp": {
        "grantSalvageCrew": (2, OUTSIDE, "after an action destroyed a Cart or Tent", []),
    },
    "TentMultiTargetExecution.cpp": {
        "executeApothecaryRelocation": (1, OUTSIDE, "First Aid Tent", []),
        "executeFumeDamages": (1, OUTSIDE, "First Aid Tent", []),
        "publishUnitState": (1, OUTSIDE, "First Aid Tent", []),
    },
}


# Writers an attack reaches that the scan cannot see: file -> function -> (disposition, what, names).
CALLED_WRITERS = {
    "lib/battle/ArcaneReprisal.cpp": {
        "publishReprisals": (SHARED, "Arcane Reprisal's magical strike back at the unit that struck",
                             ["arcaneInspiration::captureReprisal", "arcaneInspiration::reprisalDamage"]),
    },
    "lib/battle/RedemptionEvent.cpp": {
        "RedemptionEvent::complete": (WALKED, "Vicarious Redemption's shields from the kills of an attack or a cast",
                                      ["gainRedemptionShield", "COMMUNION_OF_SAINTS"]),
    },
    "lib/combatScripts/nativeEvents/NativeEventPackets.cpp": {
        "damage": (WALKED, "attack-event reactions' damage (Fire Shield); other scripts refused by events::survey", ["engagementReact"]),
        "heal": (WALKED, "attack-event reactions' healing (Life Drain, Vampirism); other scripts refused by events::survey", ["engagementReact"]),
        "addBonus": (WALKED, "attack-event bonus writers; non-followed scripts are refused by events::survey", ["events::survey"]),
        "removeBonuses": (WALKED, "attack-event bonus removals; non-followed scripts are refused by events::survey", ["events::survey"]),
        "clearFrozen": (WALKED, "attack-event frozen clear; non-followed scripts are refused by events::survey", ["events::survey"]),
        "addUnit": (WALKED, "attack-event summon; non-followed scripts are refused by events::survey", ["events::survey"]),
        "removeUnit": (WALKED, "attack-event unit removal; non-followed scripts are refused by events::survey", ["events::survey"]),
        "changeUnit": (WALKED, "attack-event unit mutation; non-followed scripts are refused by events::survey", ["events::survey"]),
        "moveUnit": (WALKED, "attack-event unit move; non-followed scripts are refused by events::survey", ["events::survey"]),
    },
    "lib/battle/BattleObstacleTriggers.cpp": {
        "CBattleInfoCallback::handleObstacleTriggersForUnitWithObstacles": (WALKED, "obstacle triggers along the mover's path", ["engagementPath"]),
    },
    "server/battles/BattlePassiveDivineMandate.cpp": {
        "BattleActionProcessor::castDivineFury": (REFUSED, "Divine Fury's Holy Wrath, a hero spell cast after a blow",
                                                  ["Divine Fury"]),
    },
    "server/battles/BattleAttackCasting.cpp": {
        "BattleActionProcessor::handleAfterAttackCasting": (WALKED, "the spells cast after an attack", ["afterHit::land"]),
    },
    "server/battles/BattleActionProcessor.cpp": {
        "consumeHeroOrderUnit": (SHARED, "a Charge the first melee blow spends (travel >= 3), walked on a per-walk Order copy",
                                 ["strikeAftermath::chargeConsumedByBlow"]),
        "battleFocusMagic::consumeAcceptedStrike": (WALKED, "Focus Magic strike-counter bookkeeping; changes no blow damage or unit count",
                                                    ["engagementFocusPaid"]),
    },
    "server/battles/BattlePrimaryStrikeAftermath.cpp": {
        "apply": (SHARED, "primary-strike aftermath (Petrifying Blood, Hardened, Frozen, Mana Leeches)",
                  ["strikeAftermath::primaryPlans"]),
    },
    "server/battles/BattleTentRiders.cpp": {
        "resolveTentTonic": (SHARED, "the Tent's tonic after the attacker's melee blow",
                             ["newHorizonsEquipment::tentTonicRestoration"]),
    },
}


def has_identifier(text: str, ident: str) -> bool:
    prefix = r"(?<![\w:])" if "::" in ident else r"(?<!\w)"
    return re.search(rf"{prefix}{re.escape(ident)}\b", text) is not None


def has_call_or_def(text: str, ident: str) -> bool:
    prefix = r"(?<![\w:])" if "::" in ident else r"(?<!\w)"
    return re.search(rf"{prefix}{re.escape(ident)}\s*\(", text) is not None


def called_issues(repo: Path, walk: str) -> list[str]:
    issues: list[str] = []
    server_text = "\n".join((repo / p).read_text() for p in sorted((repo / "server/battles").glob("*.cpp")))
    for relative, functions in CALLED_WRITERS.items():
        source = (repo / relative).read_text()
        for function, (disposition, _, names) in functions.items():
            short = function.split("::")[-1]
            if not has_call_or_def(source, function) and not has_call_or_def(source, short):
                issues.append(f"{relative}: {function} is listed but no longer appears as a function/call there")
            if relative.startswith("server/battles/") and not has_call_or_def(server_text, short):
                issues.append(f"{relative}: {function} is no longer called in server/battles/")
            for name in names:
                if disposition == REFUSED:
                    if f'"{name}"' not in walk:
                        issues.append(f"{relative}: {function}: the walk names no refusal \"{name}\"")
                elif not has_identifier(walk, name) and not has_identifier(walk, name.split("::")[-1]):
                    issues.append(f"{relative}: {function}: {name} does not appear in {WALK}")
                if disposition == SHARED and not has_identifier(source, name.split("::")[-1]):
                    issues.append(f"{relative}: {function}: {name} does not appear in its file")
    return issues


def function_name(node) -> str:
    declarator = node.child_by_field_name("declarator")
    while declarator is not None and declarator.type != "function_declarator":
        declarator = declarator.child_by_field_name("declarator")
    if declarator is None:
        return "<unnamed>"
    return declarator.child_by_field_name("declarator").text.decode()


def writers(repo: Path) -> dict[tuple[str, str], int]:
    files = subprocess.check_output(["git", "-C", str(repo), "ls-files", ROOT], text=True).split()
    found: dict[tuple[str, str], int] = {}
    parser = Parser(CPP)
    for relative in files:
        if not relative.endswith(".cpp"):
            continue
        source = (repo / relative).read_bytes()
        matches = list(PACKET.finditer(source))
        if not matches:
            continue
        tree = parser.parse(source)
        for match in matches:
            node = tree.root_node.descendant_for_byte_range(match.start(), match.start())
            while node is not None and node.type != "function_definition":
                node = node.parent
            name = function_name(node) if node is not None else "<file scope>"
            key = (relative[len(ROOT):], name)
            found[key] = found.get(key, 0) + 1
    return found


def walk_text(repo: Path) -> str:
    return "".join(path.read_text() for path in sorted((repo / WALK).glob("*.cpp")))


def main(repo: Path | None = None) -> int:
    repo = repo or Path(__file__).resolve().parents[1]
    issues: list[str] = []
    found = writers(repo)
    walk = walk_text(repo)
    listed = {(path, name) for path, functions in WRITERS.items() for name in functions}
    for key, count in sorted(found.items()):
        if key not in listed:
            issues.append(f"{ROOT}{key[0]}: {key[1]} writes unit state ({count} packets) and is not listed")
            continue
        expected, disposition, _, names = WRITERS[key[0]][key[1]]
        if count != expected:
            issues.append(f"{ROOT}{key[0]}: {key[1]} declares {count} packets, the list says {expected}")
        server = (repo / ROOT / key[0]).read_text()
        for name in names:
            if disposition == REFUSED or (disposition == MOVEMENT and " " in name):
                if f'"{name}"' not in walk:
                    issues.append(f"{ROOT}{key[0]}: {key[1]}: the walk names no refusal \"{name}\"")
            elif name not in walk:
                issues.append(f"{ROOT}{key[0]}: {key[1]}: {name} does not appear in {WALK}")
            if disposition == SHARED and name not in server and name.split("::")[-1] not in server:
                issues.append(f"{ROOT}{key[0]}: {key[1]}: {name} does not appear in the server file")
    for key in sorted(listed - set(found)):
        issues.append(f"{ROOT}{key[0]}: {key[1]} is listed but writes no unit state any more")
    issues += called_issues(repo, walk)
    for issue in issues:
        print(issue)
    print(f"Attack state writers: {len(found)} functions, {len(issues)} issues")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
