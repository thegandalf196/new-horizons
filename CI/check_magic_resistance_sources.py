#!/usr/bin/env python3
"""Completeness of the magical cutover to Magic Resistance.

Enumerates what reduces magical damage, rolls to resist a spell or carries a
magical protection in the tree and compares it with
CI/magic_resistance_sources.json. Every use is recorded per file with its
count, so a new use in a recorded file fails, as does a recorded file that no
longer holds the name. Each record is `migrated` (it reads or feeds Magic
Resistance under the Resistance rules), `outside` with the reason it stays as
it is, or `notYet` with what is missing. The cutover is complete when the
check prints zero not yet migrated.

What is enumerated:
  * bonuses: the C++ names and the data grants of the older magical
    protection, resistance and reflection bonus types (BONUS_TYPES);
  * folds: every caller of the functions that reduce magical damage or shred
    a magical protection (FOLD_CALLS);
  * rolls: every use of the functions, types and values that roll, compute
    or show whether a spell is resisted, turned by a mirror or warded by a
    prayer (ROLL_NAMES); the reflection bonus itself is counted under
    bonuses (MAGIC_MIRROR);
  * resolver: every use of the functions that resolve or apply a magical hit
    and of the two that add up its sources and its stored penetration
    (RESOLVER_CALLS), so a new caller is seen;
  * a hit filled by hand: outside the four files named in HIT_FILES nothing
    names resistance::MagicHit, and a file that names the record type or
    calls a helper that returns one (so also a file that holds the record
    through `auto`) neither reaches into its hit (`.hit`), nor writes a field
    of the record or of the hit (plain, compound, increment or designated),
    nor makes a record of its own, empty or from values (an empty record
    would switch the older reduction off and apply nothing; the seam also
    ignores one). A caller takes the resolved record from the helper and
    passes it on. The rule reads names, not types:
    in such a file an unrelated member called like a field of the hit (for
    example `.target =`) is refused too; give the record its own function.
A file may override the status of its name with its own record in `files`.

Recorded but not enumerated yet (the `pending` list; each counts as not yet
migrated until the slice that builds it replaces the entry with a check):
  * the non-bonus accessors of magical protection;
  * the rows of the Magic table and of the bridge;
  * the producers of hostile timed effects and their effect rows;
  * a producer that grants Magic Resistance beside an older magical bonus.

Not caught, because a text check cannot see it:
  * a magical reduction written as plain arithmetic on a damage number;
  * a name reached through a macro, an alias or a string assembled from parts;
  * a use inside a comment counts as a use: reword the comment or record it.
"""
from pathlib import Path
import json
import re
import subprocess
import sys

BONUS_TYPES = ("SPELL_DAMAGE_REDUCTION", "SPELL_DAMAGE_REDUCTION_BASIS_POINTS", "MAGIC_RESISTANCE", "SPELL_RESISTANCE_AURA",
               "MAGIC_MIRROR", "NATIVE_RESISTANCE_REFLECTION", "TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION")
FOLD_CALLS = ("adjustRawDamage", "applyLegacyMagicalDamageReduction", "newHorizonsMagicalAbilityDamage::adjustDamage",
              "applyMagicalAttackReduction", "adjustUnmitigatedMagicalDamage", "adjustFireDamage",
              "applyMagicalProtectionShred", "targetMdrPenetrations", "capturedMdrPenetrations", "mitigateIncomingDamage")
ROLL_NAMES = ("wouldResist", "ResistanceSample", "magicResistance", "battleGetMagicResistance", "normalResistanceBasisPoints",
              "applicationChance", "prepareResistanceRolls", "isReflected", "unshakableResistanceBP", "resistanceBP",
              "debuffRetryChance", "effectiveResistanceFailureProbability", "combinedMagicResistance",
              "uncertainResistanceReroll", "ResistanceCondition")
RESOLVER_CALLS = ("magicHitFor", "magicHitForDelayed", "magicHitForCastRemainder", "magicHitForShare", "magicHitForFullBypass", "leftByHeroCast",
                  "shownMagicResistance", "magicResistanceForAbility", "magicResistanceForAttack", "magicBreakdownForAttack",
                  "resolveMagicHit", "applyMagicHit", "applyResolvedMagicHit",
                  "usedForMagicHit", "forMagicHit", "magicSituationalBasisPoints", "storedPenetrationBasisPoints")
GROUPS = {"bonuses": BONUS_TYPES, "folds": FOLD_CALLS, "rolls": ROLL_NAMES, "resolver": RESOLVER_CALLS}
CODE_ROOTS = ("lib", "server", "client", "AI", "scripts")
DATA_ROOTS = ("config", "Mods")
CODE_SUFFIXES = (".cpp", ".h", ".inl", ".lua")
STATUSES = {"migrated": None, "outside": "reason", "notYet": "missing"}
RECORD = "CI/magic_resistance_sources.json"
# A magical hit is described by resistance::magicHitFor alone, so that no
# caller adds up the sources or the penetration itself.
HIT_TYPE = re.compile(r"(?<![A-Za-z0-9_])MagicHit(?![A-Za-z0-9_])")
HIT_HOLDER = re.compile(r"(?<![A-Za-z0-9_])(?:MagicHitRecord|magicHitFor[A-Za-z0-9_]*|resolveMagicHit)(?![A-Za-z0-9_])")
HIT_FIELDS = ("hit", "usedBasisPoints", "prevented", "grounded", "target", "dealer", "origin", "spell", "spellLevel",
              "penetrationOfTheHitBasisPoints", "bypassesResistance", "passesGrounding", "situationalBasisPoints")
ASSIGNS = r"\s*(?:(?:[-+*/%|&^]|<<|>>)?=(?!=)|\+\+|--)"
HIT_REACH = re.compile(
    # into the hit of a record
    r"(?:\.|->)[ \t]*hit(?![A-Za-z0-9_])"
    # a write to a field of the record or of the hit, compound and designated forms included
    r"|(?:\.|->)[ \t]*(?:" + "|".join(HIT_FIELDS[1:]) + r")(?![A-Za-z0-9_])" + ASSIGNS +
    r"|(?:\+\+|--)\s*[A-Za-z0-9_.>()*-]*(?:\.|->)[ \t]*(?:" + "|".join(HIT_FIELDS[1:]) + r")(?![A-Za-z0-9_])"
    r"|(?<![A-Za-z0-9_])usedBasisPoints" + ASSIGNS +
    # a record made here, empty or from values: a pointer or a reference to one is the only use
    r"|(?<![A-Za-z0-9_])MagicHitRecord(?:\s*>)?(?:\s+[A-Za-z_][A-Za-z0-9_]*\s*[;{=(]|\s*[{(])")
HIT_FILES = ("lib/battle/resistance/ResistanceMagic.h", "lib/battle/resistance/ResistanceMagic.cpp",
             "lib/spells/MagicHitForCast.h", "lib/spells/MagicHitForCast.cpp")


def pattern(name: str) -> re.Pattern:
    """A whole identifier; wouldResist also names wouldResistSpell and its kin.
    A qualified name also matches when its namespace is opened or aliased."""
    if "::" in name:
        space, function = name.split("::")
        return re.compile(r"(?<![A-Za-z0-9_])" + re.escape(space) + r"\s*::\s*" + re.escape(function) + r"(?![A-Za-z0-9_])")
    return re.compile(r"(?<![A-Za-z0-9_])" + re.escape(name) + (r"[A-Za-z0-9_]*" if name in ("wouldResist", "battleGetMagicResistance")
                                                                else r"(?![A-Za-z0-9_])"))


def scan(texts: dict[str, str]) -> dict[str, dict[str, dict[str, int]]]:
    """group -> name -> file -> number of uses."""
    found: dict[str, dict[str, dict[str, int]]] = {group: {name: {} for name in names} for group, names in GROUPS.items()}
    for path, text in texts.items():
        code = path.endswith(CODE_SUFFIXES)
        for group, names in GROUPS.items():
            if not code and group != "bonuses":
                continue
            for name in names:
                count = len(pattern(name).findall(text))
                if count:
                    found[group][name][path] = count
    return found


def hand_filled_hits(texts: dict[str, str]) -> list[str]:
    issues = []
    for path, text in sorted(texts.items()):
        if not path.endswith(CODE_SUFFIXES) or path in HIT_FILES:
            continue
        if HIT_TYPE.search(text):
            issues.append(f"{path}: names resistance::MagicHit; take the resolved record from resistance::magicHitFor instead of filling a hit")
        elif HIT_HOLDER.search(text) and HIT_REACH.search(text):
            issues.append(f"{path}: reaches into a resolved magical hit, writes one of its fields or builds a record by hand; "
                          "a record is passed on as the helper resolved it")
    return issues


def status_issue(where: str, entry) -> str | None:
    if not isinstance(entry, dict) or entry.get("status") not in STATUSES:
        return f"{where}: status must be migrated, outside or notYet"
    needs = STATUSES[entry["status"]]
    if needs and not str(entry.get(needs, "")).strip():
        return f"{where}: status {entry['status']} needs a non-empty '{needs}'"
    return None


def compare(found: dict, record: dict) -> tuple[list[str], int]:
    """Issues, and the number of records still not migrated."""
    issues: list[str] = []
    pending = 0
    for group, names in GROUPS.items():
        recorded = record.get(group, {})
        for name in sorted(recorded.keys() - set(names)):
            issues.append(f"{group}.{name}: recorded but not enumerated by the check")
        for name in names:
            entry = recorded.get(name)
            if entry is None:
                issues.append(f"{group}.{name}: no record")
                continue
            issue = status_issue(f"{group}.{name}", entry)
            if issue:
                issues.append(issue)
                continue
            files = entry.get("files", {})
            uses = found[group][name]
            for path in sorted(uses.keys() | files.keys()):
                own = files.get(path)
                have = uses.get(path, 0)
                want = own.get("count") if isinstance(own, dict) else own
                if want != have:
                    issues.append(f"{group}.{name}: {path} holds {have} use(s), recorded {want}; classify the change in {RECORD}")
                    continue
                effective = entry
                if isinstance(own, dict) and "status" in own:
                    issue = status_issue(f"{group}.{name} in {path}", own)
                    if issue:
                        issues.append(issue)
                        continue
                    effective = own
                pending += effective["status"] == "notYet"
    for index, entry in enumerate(record.get("pending", [])):
        if not isinstance(entry, dict) or not str(entry.get("name", "")).strip() or not str(entry.get("missing", "")).strip():
            issues.append(f"pending[{index}]: needs a name and what is missing")
        pending += 1
    return issues, pending


def tracked_texts(root: Path) -> dict[str, str]:
    listed = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--cached", "--others", "--exclude-standard",
                             "--", *CODE_ROOTS, *DATA_ROOTS],
                            check=True, capture_output=True).stdout.decode().split("\0")
    texts = {}
    for relative in listed:
        code = relative.startswith(tuple(r + "/" for r in CODE_ROOTS)) and relative.endswith(CODE_SUFFIXES)
        data = relative.startswith(tuple(r + "/" for r in DATA_ROOTS)) and relative.endswith(".json")
        if code or data:
            try:
                texts[relative] = (root / relative).read_text(encoding="utf-8", errors="replace")
            except FileNotFoundError:
                pass
    return texts


def main(argv: list[str] | None = None) -> int:
    root = Path(__file__).resolve().parents[1]
    record = json.loads((root / RECORD).read_text(encoding="utf-8"))
    texts = tracked_texts(root)
    found = scan(texts)
    issues, pending = compare(found, record)
    issues += hand_filled_hits(texts)
    for issue in issues:
        print(issue, file=sys.stderr)
    uses = sum(sum(files.values()) for names in found.values() for files in names.values())
    files = len({path for names in found.values() for files in names.values() for path in files})
    print(f"Magic Resistance sources: {sum(map(len, GROUPS.values()))} names, {uses} uses in {files} files; "
          f"{pending} not yet migrated, {len(issues)} issue(s)")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
