#!/usr/bin/env python3

"""Keep the reviewed list of damage producers and their damage kinds complete.

Every hit that reduces a battle unit's Health is prepared by the static
CStack::prepareAttacked, whose fourth argument names the damage kind
(battle::DamageKind: melee, ranged, magic or unclassified). The compiler already
rejects a call that names none. This check pins what the compiler cannot:

* PRODUCERS: every production call of CStack::prepareAttacked, in source order,
  with the kind it deals. The check resolves the kind from the source: a literal,
  the damage class its damage context is declared with, or one of three named
  rules (ATTACK, SPELL, CALLER below).
* DAMAGE_CALLERS: every production call of nativeEvents::damage, the one CALLER
  producer, with the kind its arguments select. Each call must state the
  `magical` argument, so the declaration's default never chooses a kind.
* DIRECT_HEALTH: every lib/server/client call that damages a unit state
  directly, with the reason it is not a hit.
* STANCE: every production call of CSpell::adjustRawDamage, the arithmetic all
  spell damage goes through, with how the damage meets the stance of the army
  it hits (Spread Out lowers hero spells, Volley raises them). A new way for a
  spell to deal damage fails until it says so.
* Unclassified damage takes no Resistance, so every entry that is or can be
  unclassified carries its reason.

A new, moved or reclassified producer fails until the list says what it deals.

What a text check does not catch, stated plainly:

* code hidden by the preprocessor (a macro that expands to a call, token
  pasting; a call inside an #if branch is read whatever the condition);
* a damage context changed after its declaration through a reference or by a
  callee (only direct assignments to it or its damageClass are rejected);
* what the ATTACK, SPELL and CALLER rules return at run time: they are
  battle::damageKind(BattleAttackInfo), ISpellMechanics::spellDamageContext and
  the arguments of nativeEvents::damage, covered by DamageKindTest and
  DamageKindProducerTest, not by this file;
* a packet built by hand (BattleStackAttacked or StacksInjured filled without
  prepareAttacked), a new health-reducing function with another name, and the
  battle AIs' own projections, which change hypothetical states only;
* content: which spells are non-magical is data (the moats), not source.
"""

from __future__ import annotations

from pathlib import Path
import re
import subprocess
import sys

ROOTS = ("lib", "server", "client", "clientsdl2", "clientsdl3", "AI", "mapeditor", "launcher")
DIRECT_ROOTS = ("lib/", "server/", "client/")
DEFINITION = {"lib/CStack.cpp", "lib/CStack.h"}
UNIT_STATE = "lib/battle/CUnitState.cpp"  # the implementation of damage itself

MELEE, RANGED, MAGIC, UNCLASSIFIED = "MELEE", "RANGED", "MAGIC", "UNCLASSIFIED"
# Melee, ranged or magic by battle::damageKind(BattleAttackInfo): attacks, retaliations, war machine and tower shots.
ATTACK = "ATTACK"
# By the spell: magic, or unclassified for a non-magical spell (ISpellMechanics::spellDamageContext).
SPELL = "SPELL"
# Chosen by the caller of nativeEvents::damage; see DAMAGE_CALLERS.
CALLER = "CALLER"

# path -> (kind, what it is; for unclassified damage, why) of each CStack::prepareAttacked call, in source order.
PRODUCERS = {
    "lib/CStack.cpp": [(UNCLASSIFIED, "the unit's own convenience overload, for tests only; production code may not call it")],
    "lib/battle/ArcaneReprisal.cpp": [(MAGIC, "Arcane Reprisal")],
    "lib/battle/NewHorizonsPlague.cpp": [(MAGIC, "Plague")],
    "lib/combatScripts/nativeEvents/NativeEventPackets.cpp": [(CALLER, "nativeEvents::damage")],
    "lib/spells/SecondarySpellHits.cpp": [(SPELL, "the spill and the second hit of the cast spell")],
    "lib/spells/effects/native/NativeForceLance.cpp": [(SPELL, "Force Lance, a magical spell")],
    "server/CGameHandler.cpp": [(MAGIC, "Soul Chain echo")],
    "server/battles/BattleActionProcessor.cpp": [
        (UNCLASSIFIED, "Shadow Gift: a health cost, not a hit"),
        (MAGIC, "Rain of Arrows on the second target after a Magic Shot"),
        (RANGED, "Rain of Arrows on the second target after a physical shot"),
        (ATTACK, "every attack, retaliation, war machine and tower shot"),
    ],
    "server/battles/BattleActivationEffects.cpp": [
        (UNCLASSIFIED, "physical poison tick: a physical condition, neither a blow nor a shot"),
    ],
    "server/battles/BattleBeastEffects.cpp": [
        (UNCLASSIFIED, "Leeching Parasites' bleed: a periodic condition, neither a blow nor a shot"),
    ],
    "server/battles/BattleCartIgnition.cpp": [(MAGIC, "Cart ignition")],
    "server/battles/BattleConsecratedArms.cpp": [(MAGIC, "Consecrated judgment")],
    "server/battles/BattleCreatureBurn.cpp": [(MAGIC, "creature Burn")],
    "server/battles/BattleDemonicGatingArrival.cpp": [(MAGIC, "Demonic Gating hellfire")],
    "server/battles/BattleFlowProcessor.cpp": [(MAGIC, "Divine Retribution payout")],
    "server/battles/ItemFallenEnemies.cpp": [(MELEE, "the sweep of a two-handed sword through a second enemy")],
    "server/battles/ItemRoundEffects.cpp": [
        (UNCLASSIFIED, "the blood price of an artifact: a health cost, not a hit"),
        (MAGIC, "the echo of a spell at the start of the next round"),
    ],
    "server/battles/TentMultiTargetExecution.cpp": [(MAGIC, "Tent fumes")],
}

# path -> (kind, what it is) of each nativeEvents::damage call, in source order.
DAMAGE_CALLERS = {
    "lib/combatScripts/nativeEvents/NativeAttackEvents.cpp": [
        (UNCLASSIFIED, "destruction: a kill count taken from the stack, not a damage roll (recorded exception)"),
    ],
    "lib/combatScripts/nativeEvents/NativeReflectEvents.cpp": [
        (MAGIC, "damage returned to a melee attacker"),
        (MAGIC, "damage returned to a melee attacker, per adjacent bearer"),
        (MAGIC, "retribution on the unit itself"),
        (MAGIC, "retribution on each listed target"),
    ],
    "lib/spells/NewHorizonsMetamagicCompletion.cpp": [(SPELL, "deferred metamagic damage of the cast spell")],
    "lib/spells/NewHorizonsMetamagicOverflow.cpp": [(MAGIC, "overflow onto the secondary target")],
    "lib/spells/RunicReturn.cpp": [(MAGIC, "the Runic return of damage Magic Resistance kept out of a spell")],
    "lib/spells/effects/native/DamageApplication.cpp": [
        (SPELL, "spell damage; a moat is a non-magical spell, so its damage is unclassified (recorded exception: terrain)"),
        (SPELL, "the arc of a spell to a second enemy next to its target"),
        (SPELL, "spell damage with an overflow witness; moats as above"),
    ],
    "lib/spells/effects/native/LifeDrain.cpp": [(SPELL, "life drain of the cast spell")],
    "lib/spells/effects/native/NativeOrderedNature.cpp": [(SPELL, "ordered Nature damage of the cast spell")],
}

# How damage meets the stance: newHorizonsMetamagic::spellDamage() asks for its author, a direct call of
# battleHeroSpellDamageAfterStance() is always a hero's, NO_STANCE needs a reason, PREVIEW has no target.
AUTHOR, HERO, NO_STANCE, PREVIEW = "spellDamage(", "battleHeroSpellDamageAfterStance(", "NO_STANCE", "PREVIEW"
# path -> (number of adjustRawDamage calls, how each meets the stance, what they are).
STANCE = {
    "lib/spells/SpellRecipientDamage.cpp": (2, AUTHOR, "a direct hit, and a share of a cast on a further stack"),
    "lib/spells/NewHorizonsNaturesWrath.cpp": (1, AUTHOR, "Nature's Wrath"),
    "lib/spells/NewHorizonsPandemonium.cpp": (1, AUTHOR, "Pandemonium"),
    "lib/spells/NewHorizonsDivineRetribution.cpp": (1, AUTHOR, "Divine Retribution"),
    "lib/combatScripts/nativeEvents/NativeAttackEventRules.cpp": (1, AUTHOR, "damage of a stored effect"),
    "lib/battle/NewHorizonsPlague.cpp": (1, AUTHOR, "Plague"),
    "lib/battle/NewHorizonsSoulChain.cpp": (1, AUTHOR, "Soul Chain, the author OTHER: a share of damage that met a stance"),
    "lib/spells/NewHorizonsMetamagicOverflow.cpp": (1, HERO, "Metamagic overflow"),
    "lib/spells/NewHorizonsMetamagicCompletion.cpp": (1, HERO, "Metamagic discharge"),
    "lib/spells/RunicReturn.cpp": (1, NO_STANCE, "a return of damage by the bearer's own Magic Resistance, not a hero's spell"),
    "lib/spells/DirectSpellEffectPreview.cpp": (1, PREVIEW, "the spellbook's number without a target"),
    "lib/spells/PlacementSpellEffectPreview.cpp": (1, PREVIEW, "the spellbook's number without a target"),
    "lib/spells/StormSpellEffectPreview.cpp": (1, PREVIEW, "the spellbook's number without a target"),
    "lib/spells/ConditionalSpellEffectPreview.cpp": (6, PREVIEW, "the spellbook's numbers without a target"),
}
RAW_DAMAGE = re.compile(r"(?:\.|->)\s*adjustRawDamage\s*\(")

# path -> (number of direct unit-state damage calls, why none of them is a hit that needs a kind).
DIRECT_HEALTH = {
    "lib/CStack.cpp": (2, "prepareAttacked itself applies the prepared hit to the state it was given"),
    "lib/battle/BattleRetaliationPreview.cpp": (1, "damage estimate on a detached state"),
    "lib/battle/engagement/EngagementAfterHit.cpp": (2, "a forecast lands an after-hit spell's damage and Living Stone's "
                                                     "kills on a detached state"),
    "server/battles/BattleLivingStone.cpp": (1, "Living Stone turns a kill count to stone; not a hit, so the "
                                                "petrified rest stays stone"),
    "lib/battle/engagement/EngagementForecast.cpp": (1, "kills of a summed melee or volley fallback estimate on a detached state"),
    "lib/battle/ObstacleTriggerQueries.cpp": (1, "plays an obstacle's spell damage on a forecast's detached state"),
    "lib/battle/engagement/EngagementEvents.cpp": (2, "plays a forecast's Fire Shield and Death Stare on detached states"),
    "lib/battle/engagement/EngagementWalkAftermath.cpp": (1, "plays Arcane Reprisal's strike back in a forecast "
                                                         "on a detached state"),
    "lib/battle/engagement/EngagementWalkShares.cpp": (2, "plays a forecast's further hits and Rain of Arrows on "
                                                       "detached states"),
    "lib/battle/BodyHealthLoss.cpp": (1, "casualty preview on a copy of the health"),
    "lib/battle/NewHorizonsForestAmbush.cpp": (1, "applies an attack to a projected state; no packet"),
    "lib/battle/ProjectedBattleWorldArenaForecast.cpp": (1, "forecast arena; no packet"),
    "lib/battle/SupportMachineMarkers.cpp": (1, "destroys a support machine by its markers"),
    "lib/spells/NewHorizonsMetamagicOverflow.cpp": (2, "spell preview on a copy"),
    "lib/spells/SecondarySpellHits.cpp": (1, "spell preview on a copy"),
    "lib/spells/effects/native/Damage.cpp": (1, "spell preview on a copy"),
    "lib/spells/effects/native/DamageApplication.cpp": (1, "spell preview on a copy"),
    "lib/spells/effects/native/LifeDrain.cpp": (2, "spell preview on a copy"),
    "lib/spells/effects/native/NativeForceLance.cpp": (1, "spell preview on a copy"),
    "lib/spells/effects/native/NativeOrderedNature.cpp": (2, "spell preview on a copy"),
    "lib/spells/effects/native/NativeTimedSummons.cpp": (1, "trims a new summon's own excess health"),
    "lib/spells/effects/native/NativeTransfigureMatter.cpp": (1, "trims a new summon's own excess health"),
    "lib/spells/effects/native/NativeVerdantPrison.cpp": (1, "trims a new summon's own excess health"),
}

CLASS_KIND = {"MELEE": MELEE, "RANGED": RANGED, "MAGICAL": MAGIC,
              "PHYSICAL": UNCLASSIFIED, "UNCLASSIFIED": UNCLASSIFIED, "HEALTH_COST": UNCLASSIFIED}
PREPARE = re.compile(r"\bprepareAttacked\b")
QUALIFIED = re.compile(r"\bCStack\s*::\s*$")
MEMBER = re.compile(r"(?:->|\.)\s*$")
LITERAL = re.compile(r"battle\s*::\s*DamageKind\s*::\s*(\w+)")
DERIVED = re.compile(r"battle\s*::\s*damageKind\s*\(\s*(\w+)\s*\)")
ADDRESS = re.compile(r"&\s*(\w+)")
CALLER_RULE = re.compile(
    r"const\s+auto\s+kind\s*=\s*damageContext\s*\?\s*battle\s*::\s*damageKind\s*\(\s*\*\s*damageContext\s*\)"
    r"\s*:\s*battle\s*::\s*spellDamageKind\s*\(\s*magical\s*\|\|\s*spell\s*\)\s*;")
DAMAGE_CALL = re.compile(r"(?<![\w.>])(nativeEvents\s*::\s*)?damage\s*\(")
NATIVE_SCOPE = re.compile(r"\bnamespace\s+nativeEvents\b(?!\s*::)")
NATIVE_ALIAS = re.compile(r"\busing\s+nativeEvents\s*::\s*damage\b|\bnamespace\s+\w+\s*=\s*nativeEvents\b"
                          r"|&\s*nativeEvents\s*::\s*damage\b")
DIRECT = re.compile(r"(?:->|\.)\s*(?:damage|damageWithContext)\s*\(")
CODE = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)


def code(source: str) -> str:
    """The source with comments and literals blanked, line structure unchanged."""
    return CODE.sub(lambda found: re.sub(r"[^\n]", " ", found.group()), source)


def arguments(source: str, start: int) -> list[str]:
    """Top-level arguments of the call whose opening parenthesis ends at start."""
    result, depth, current = [], 0, []
    for character in source[start:]:
        if character in "([{":
            depth += 1
        elif character in ")]}":
            if depth == 0:
                result.append(" ".join("".join(current).split()))
                return result
            depth -= 1
        elif character == "," and depth == 0:
            result.append(" ".join("".join(current).split()))
            current = []
            continue
        current.append(character)
    return result


def context_kind(source: str, name: str, position: int) -> str | None:
    """Kind of the damage context `name` as declared last before position; None when it cannot be pinned."""
    declared = list(re.finditer(r"\b(?:auto|DamageContext)\s*&?\s*" + re.escape(name) + r"\b", source[:position]))
    if not declared:
        return None
    start, tail = declared[-1].start(), source[declared[-1].end():position]
    if re.search(r"\b" + re.escape(name) + r"\s*(?:\.\s*damageClass\s*)?=(?!=)", tail):
        return None
    statement = source[start:source.find(";", start) + 1]
    if found := re.match(r"DamageContext\s+\w+\s*\{\s*(?:battle\s*::\s*)?DamageClass\s*::\s*(\w+)\s*[,}]", statement):
        return CLASS_KIND.get(found.group(1))
    if re.match(r"auto\s+\w+\s*=\s*(?:\w+\s*(?:\.|->)\s*)?spellDamageContext\s*\(", statement):
        return SPELL
    if re.match(r"auto\s+\w+\s*=\s*battleConsecratedArms\s*::\s*damageContext\s*\(.*,\s*battle\s*::\s*strikeDamageClass"
                r"\s*\(\s*\w+\s*\)\s*\)\s*;", statement, re.S):
        return ATTACK
    return None


def expression_kind(source: str, expression: str, position: int) -> str | None:
    if found := LITERAL.fullmatch(expression):
        return found.group(1) if found.group(1) in (MELEE, RANGED, MAGIC, UNCLASSIFIED) else None
    if found := DERIVED.fullmatch(expression):
        return context_kind(source, found.group(1), position)
    if expression == "kind":
        declared = list(re.finditer(r"\bkind\s*=(?!=)", source))
        if len(declared) == 1 and CALLER_RULE.match(source, source.rfind("const", 0, declared[0].start())):
            return CALLER
    return None


def producers(relative: str, source: str) -> tuple[list[str], list[str]]:
    """Kinds of the prepareAttacked calls in source order, and the uses that are not plain calls."""
    found, issues = [], []
    for use in PREPARE.finditer(source):
        before, after = source[:use.start()], source[use.end():]
        opening = re.match(r"\s*\(", after)
        call = arguments(source, use.end() + opening.end()) if opening else []
        if call and call[0].startswith("BattleStackAttacked &"):
            if relative not in DEFINITION:
                issues.append(f"{relative}: prepareAttacked may be declared and defined by CStack only")
            continue
        if MEMBER.search(before):
            issues.append(f"{relative}: production code must call the static CStack::prepareAttacked and name a damage kind")
            continue
        qualified = QUALIFIED.search(before)
        pointer = qualified and before[:qualified.start()].rstrip().endswith("&")
        if not opening or pointer or not (qualified or relative in DEFINITION):
            issues.append(f"{relative}: prepareAttacked may only be called directly as CStack::prepareAttacked(...);"
                          " no alias, pointer or other qualification")
            continue
        expression = call[3] if len(call) > 3 else ""
        kind = expression_kind(source, expression, use.start())
        if kind is None:
            issues.append(f"{relative}: '{expression}' is not a damage kind the check can pin: use a battle::DamageKind"
                          " literal or battle::damageKind(<context declared in this file with its class>)")
        found.append(kind or "?")
    return found, issues


def callers(relative: str, source: str) -> tuple[list[str], list[str]]:
    """Kinds selected by the nativeEvents::damage calls in source order, and the uses the check rejects."""
    found, issues = [], []
    if NATIVE_ALIAS.search(source) or re.search(r"\busing\s+namespace\s+nativeEvents\b", source):
        issues.append(f"{relative}: nativeEvents::damage may only be called directly; no using, alias or pointer")
    unqualified = bool(NATIVE_SCOPE.search(source))
    for use in DAMAGE_CALL.finditer(source):
        if not (use.group(1) or unqualified):
            continue
        call = arguments(source, use.end())
        if call and call[0].startswith("const Context &"):
            continue
        kind = None
        context = call[9] if len(call) > 9 else "nullptr"
        spell = call[5] if len(call) > 5 else "nullptr"
        if len(call) < 5 or call[4] not in ("true", "false"):
            issues.append(f"{relative}: nativeEvents::damage must state its `magical` argument as true or false")
        elif context != "nullptr":
            pointed = ADDRESS.fullmatch(context)
            kind = context_kind(source, pointed.group(1), use.start()) if pointed else None
            if kind is None:
                issues.append(f"{relative}: damage context '{context}' cannot be pinned: pass the address of a context"
                              " declared in this file")
        else:
            kind = MAGIC if call[4] == "true" or spell != "nullptr" else UNCLASSIFIED
        found.append(kind or "?")
    return found, issues


def compare(relative: str, what: str, table: str, actual: list[str], expected: list[tuple[str, str]] | None) -> list[str]:
    issues = []
    listed = [kind for kind, _ in expected or []]
    if actual != listed:
        issues.append(f"{relative}: {what} {actual} differ from the reviewed list {listed};"
                      f" classify the damage and update {table} in CI/check_damage_producers.py")
    issues += [f"{relative}: {table} entry {index + 1} is or can be unclassified and must say why"
               for index, (kind, reason) in enumerate(expected or []) if kind in (UNCLASSIFIED, SPELL) and len(reason) < 12]
    return issues


def stance_issues(relative: str, source: str, row: tuple[int, str, str] | None) -> list[str]:
    count, (reviewed, how, _) = len(RAW_DAMAGE.findall(source)), row or (0, NO_STANCE, "")
    if count != reviewed:
        return [f"{relative}: {count} adjustRawDamage call(s), reviewed {reviewed}; a hero's spell must meet the stance of"
                " its target, see STANCE in CI/check_damage_producers.py"]
    if how in (AUTHOR, HERO) and how.lower() not in source.lower():
        return [f"{relative}: its spell damage no longer goes through {how})"]
    return []


def file_issues(relative: str, text: str, expected: list[tuple[str, str]] | None,
                expected_callers: list[tuple[str, str]] | None = None, direct: tuple[int, str] | None = None,
                stance: tuple[int, str, str] | None = None) -> list[str]:
    source = code(text)
    actual, issues = producers(relative, source)
    issues += compare(relative, "damage producers", "PRODUCERS", actual, expected)
    called, more = callers(relative, source)
    issues += more + compare(relative, "nativeEvents::damage callers", "DAMAGE_CALLERS", called, expected_callers)
    issues += stance_issues(relative, source, stance)
    if relative.startswith(DIRECT_ROOTS) and relative != UNIT_STATE:
        count, reviewed = len(DIRECT.findall(source)), direct[0] if direct else 0
        if count != reviewed:
            issues.append(f"{relative}: {count} direct unit-state damage call(s), reviewed {reviewed}; a hit goes through"
                          " CStack::prepareAttacked, anything else is recorded with its reason in DIRECT_HEALTH")
    return issues


def tracked(root: Path) -> list[str]:
    listed = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--", *ROOTS],
                            check=True, capture_output=True).stdout.decode().split("\0")
    return sorted(path for path in listed if path.endswith((".cpp", ".h", ".hpp", ".mm")))


def main(root: Path = Path(__file__).resolve().parents[1]) -> int:
    issues, seen = [], set()
    for relative in tracked(root):
        path = root / relative
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        if "prepareAttacked" not in text and "damage" not in text and "adjustRawDamage" not in text:
            continue
        seen.add(relative)
        issues += file_issues(relative, text, PRODUCERS.get(relative), DAMAGE_CALLERS.get(relative), DIRECT_HEALTH.get(relative),
                              STANCE.get(relative))
    for name, table in (("PRODUCERS", PRODUCERS), ("DAMAGE_CALLERS", DAMAGE_CALLERS), ("DIRECT_HEALTH", DIRECT_HEALTH),
                        ("STANCE", STANCE)):
        issues += [f"{relative}: listed in {name} but not found" for relative in sorted(table.keys() - seen)]
    for issue in issues:
        print(issue, file=sys.stderr)
    print(f"Damage producers: {sum(map(len, PRODUCERS.values()))} listed, {sum(map(len, DAMAGE_CALLERS.values()))} callers of"
          f" nativeEvents::damage, {sum(count for count, _ in DIRECT_HEALTH.values())} direct, {len(issues)} issue(s)")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
