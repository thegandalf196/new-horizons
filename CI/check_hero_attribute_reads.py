#!/usr/bin/env python3

"""Keep every rule that depends on the scale of hero attributes on one reader.

A rule with a number per attribute point asks heroAttributes::rating
(lib/entities/hero/HeroAttributeScale.h) and never reads the attribute itself.
The scale those rules are written for is then set in one place.

This check finds the direct reads of a hero's attributes in production code, and
the Spell Power that something adds for one cast. A read inside the arguments of
rating(...) or knowledgeMana(...) is rated. Every other one must be listed in REVIEWED with the number
of reads in that file and the reason why the scale does not matter there. A new
or moved read fails until it is rated or listed.

What a text check does not catch, stated plainly:

* an attribute read here for a listed reason and later multiplied elsewhere;
* a formula that rates a value twice (rating(rating(...)), or the inputs of an
  Order, whose data is written per point);
* PRIMARY_SKILL bonuses collected through a selector built somewhere else;
* weights per point that a script or an AI gives to a bonus, an item or a
  reward: they value what is granted and read no hero.
"""

from __future__ import annotations

from pathlib import Path
import re
import subprocess
import sys

ROOTS = ("lib", "server", "client", "AI")
READER = {"lib/entities/hero/HeroAttributeScale.cpp", "lib/entities/hero/HeroAttributeScale.h"}

# path -> (number of direct reads, why they are not rated).
REVIEWED: dict[str, tuple[int, str]] = {
    "AI/BridgeAI/Observation.cpp": (1, "describes the hero's points to an outside player program"),
    "AI/Nullkiller2/Engine/PriorityEvaluator.cpp": (4, "compares two attributes of one hero, both in points"),
    "client/CPlayerInterfaceFourOfferLevel.cpp": (1, "shows the hero's points to the player"),
    "client/CPlayerInterfaceLevelUp.cpp": (1, "shows the hero's points to the player"),
    "client/battle/BattleHero.cpp": (
        2, "shows the hero's points to the player; the Soul Reliquary's gain is points too"),
    "client/battle/BattleHeroStatus.cpp": (3, "shows the hero's points to the player"),
    "client/battle/HeroInfoWindow.cpp": (4, "shows the hero's points to the player"),
    "client/battle/NewHorizonsOrderPresentation.h": (2, "Orders' data is written per point"),
    "client/widgets/MiscWidgets.cpp": (8, "shows the hero's points to the player"),
    "client/windows/CExchangeWindow.cpp": (1, "shows the hero's points to the player"),
    "client/windows/ExchangeHeroPanel.cpp": (1, "shows the hero's points to the player"),
    "client/windows/GUIClasses.cpp": (1, "shows the hero's points to the player"),
    "client/windows/HeroGrowthWindow.cpp": (2, "shows the hero's points to the player with their growth"),
    "client/windows/HeroClassOddsWindow.cpp": (1, "asks for the class profile, not the hero's points"),
    "client/windows/HeroReadouts.cpp": (3, "shows the hero's points to the player with their growth"),
    "client/windows/HeroWindowStatRow.cpp": (2, "shows the hero's points to the player with their growth"),
    "client/windows/KingdomHeroInfo.cpp": (1, "shows the hero's points to the player"),
    "client/windows/TentStatusPresentation.cpp": (1, "shows the points gained from souls"),
    "lib/BasicTypes.cpp": (1, "Defense of a creature, which has its own scale"),
    "lib/battle/ConsecratedArms.cpp": (2, "Faith is counted from points"),
    "lib/battle/HeroCommandCoefficient.cpp": (2, "Orders' data is written per point"),
    "lib/battle/HeroCommandCompanions.cpp": (3, "Orders' data is written per point"),
    "lib/battle/MetamagicDoubleCast.cpp": (3, "computes and adds up points for one cast; the callers rate the sum"),
    "lib/battle/NewHorizonsCartEffects.cpp": (
        2, "keeps the points at battle start as the cap of points gained from souls; the callers rate the sum"),
    "lib/bonuses/BonusCache.h": (1, "the cache behind the getter"),
    "lib/callback/HeroPrimaryGrowth.cpp": (3, "growth of the levels, in points"),
    "lib/caravan/PreparedCaravanArmy.cpp": (1, "passes points to manaLimitForKnowledge, which rates them"),
    "lib/entities/hero/NewHorizonsMysticismRecovery.cpp": (1, "the Mana recovered is written per point"),
    "lib/entities/hero/NewHorizonsSwampSeerExperience.cpp": (2, "counts the points that a visit grants"),
    "lib/gameState/GameStatePackVisitor.cpp": (2, "compares an attribute before and after a change"),
    "lib/gameState/InfoAboutArmy.cpp": (2, "copies the hero's points for the windows"),
    "lib/mapObjects/CGHeroInstance.cpp": (
        16, "the getter itself, growth in points, points given to functions that rate them (effect power, Mana) and formulas of the original rules (strength, value carried to the next campaign scenario)"),
    "lib/mapObjects/HeroCommandProgression.cpp": (2, "counts the points that a level gave"),
    "lib/mapObjects/HeroPrimarySkill.cpp": (3, "changes the hero's own points"),
    "lib/mapObjects/HeroPrimarySkillQueries.cpp": (4, "the getter itself: percentages of points give points"),
    "lib/mapObjects/ItemDay.cpp": (2, "difference of points passed to manaLimitForKnowledge, which rates them"),
    "lib/rewardable/Limiter.cpp": (1, "a map's condition is written in points"),
    "lib/rewardable/PrimaryAndExperienceRewardComponents.cpp": (1, "shows the points that a visit grants"),
    "lib/scripting/nativeMap/EventExpressions.cpp": (1, "a map's condition is written in points"),
    "lib/spells/MetamagicDoubleCastCompletion.cpp": (2, "the ward's strength is written per point"),
    "server/HeroLevelUpPreparation.cpp": (2, "counts the points that a level gave"),
}

READERS = {"rating", "knowledgeMana"}
READ = re.compile(
    r"\b(?:getPrimSkillLevel|getBasePrimarySkillValue|getProjectedPrimSkillLevel|getPrimaryGrowthView"
    r"|projectPrimarySkillChange|brimstoneSpellPowerBonus|crescendoSpellPower|reliquarySpellPower)\s*\("
    r"|\bprimarySkills\s*\.\s*getSkills?\s*\(|\bprimarySkillPolicy\s*::\s*(?:projectedValue|growthValue)\s*\("
    r"|\bprimskills\s*\[|\bgetSkills\s*\(\s*\)"
    r"|\b(?:valOfBonuses|getBonusesOfType|getFirstBonus|getLocalBonus)\s*\([^;{}]*?\bBonusType\s*::\s*PRIMARY_SKILL\b")
CODE = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)
CALLED = re.compile(r"(\w+)\s*$")
DECLARED = re.compile(r"\b(?!return\b|else\b|case\b)[\w>&*]+[\s&*]+(?:\w+\s*::\s*)*$")


def code(source: str) -> str:
    """The source with comments and literals blanked, line structure unchanged."""
    return CODE.sub(lambda found: re.sub(r"[^\n]", " ", found.group()), source)


def rated(source: str, position: int) -> bool:
    """Whether position lies inside the arguments of a call of the reader."""
    depth = 0
    for index in range(position - 1, -1, -1):
        character = source[index]
        if character in ")]":
            depth += 1
        elif character in "([":
            if depth:
                depth -= 1
            elif (name := CALLED.search(source, max(0, index - 80), index)) and name.group(1) in READERS:
                return True
        elif character in ";{}" and not depth:
            return False
    return False


def direct_reads(text: str) -> list[int]:
    """Lines of the reads that are not rated."""
    source = code(text)
    return [source.count("\n", 0, found.start()) + 1 for found in READ.finditer(source)
            if not DECLARED.search(source, max(0, found.start() - 120), found.start()) and not rated(source, found.start())]


def file_issues(relative: str, text: str, reviewed: tuple[int, str] | None) -> list[str]:
    lines = direct_reads(text)
    count, reason = reviewed or (0, "")
    issues = []
    if len(lines) != count:
        issues.append(f"{relative}: {len(lines)} direct read(s) of hero attributes at line(s) {lines}, reviewed {count};"
                      " use heroAttributes::rating (lib/entities/hero/HeroAttributeScale.h), or record the read with its"
                      " reason in CI/check_hero_attribute_reads.py")
    if reviewed and len(reason) < 12:
        issues.append(f"{relative}: the REVIEWED entry must say why the scale does not matter there")
    return issues


def tracked(root: Path) -> list[str]:
    listed = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--", *ROOTS],
                            check=True, capture_output=True).stdout.decode().split("\0")
    return sorted(path for path in listed if path.endswith((".cpp", ".h")) and not path.endswith("Test.cpp")
                  and path not in READER)


def main(root: Path = Path(__file__).resolve().parents[1]) -> int:
    issues, seen = [], set()
    for relative in tracked(root):
        path = root / relative
        if path.is_file():
            seen.add(relative)
            issues += file_issues(relative, path.read_text(encoding="utf-8", errors="replace"), REVIEWED.get(relative))
    issues += [f"{relative}: listed in REVIEWED but not found" for relative in sorted(REVIEWED.keys() - seen)]
    for issue in issues:
        print(issue, file=sys.stderr)
    print(f"Hero attribute reads: {sum(count for count, _ in REVIEWED.values())} reviewed in {len(REVIEWED)} files,"
          f" {len(issues)} issue(s)")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
