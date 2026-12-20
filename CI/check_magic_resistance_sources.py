#!/usr/bin/env python3
"""Completeness of the magical cutover to Magic Resistance.

Enumerates what reduces magical damage, rolls to resist a spell or carries a
magical protection in the tree and compares it with
CI/magic_resistance_sources.json. Every use is recorded per file. Data files
keep their use counts, so a new grant in a recorded data file fails; a code
file is classified once and may change how often it names a source (the
Resistance rules are live, and the record is no longer kept use by use). A
new file that names a source must still be classified. Each record is `migrated` (it reads or feeds Magic
Resistance under the Resistance rules), `outside` with the reason it stays as
it is, or `notYet` with what is missing. The cutover is complete when the
check prints zero not yet migrated.

What is enumerated:
  * shipped MAGIC_SHOT grants: a bonus object or a legacy bonus vector
    requires the resistance object in the shipped module's magic rules;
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
  * magicShotGates: every SPELL_LIKE_ATTACK and magicShot identifier in code
    including public headers, plus zero-argument spellLike() packet flags in
    the server battle and library state and network-pack directories. Each file
    needs its own decision;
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

Hostile timed effects (record key `hostileTimedEffects`):
  * sites: every code file under lib/battle, lib/spells, server/battles and
    lib/combatScripts that sets the DEBUFF status tag or assigns `turnsRemain`,
    builds a status from a descriptor (the "N_TURNS" or "DEBUFF" strings) or
    adds a bonus through the native event helper (TIMED_SITE), with its count;
    `migrated` names the effect row the site's effects meet (`row`), `outside`
    gives the reason, `notYet` what is missing;
  * every spell of the runtime producer components and every negative
    magical spell whose data holds a timed effect (config/spells and the
    mod's spell files) has a row in config/newHorizonsResistanceEffects.json;
  * recorders: a file that calls stampSpellEffectOrigins also calls
    resistAppliedEffects, or is recorded `outside` with the reason, and the
    stamp itself calls it, so a new effect recorder cannot skip Magic
    Resistance;
  * packets: every code file under lib and server that names the
    SetStackEffect packet is classified (`migrated`: its effects meet Magic
    Resistance, `outside` with the reason, `notYet` with what is missing), so
    a new producer of unit effects must be classified. The packet name alone
    misses helpers that build effects without naming it; the sites above
    catch those.

Recorded but not enumerated yet (the `pending` list; each counts as not yet
migrated until the slice that builds it replaces the entry with a check):
  * the non-bonus accessors of magical protection;
  * the rows of the Magic table and of the bridge;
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
SHOT_GATES = ("SPELL_LIKE_ATTACK", "magicShot", "spellLike()")
SPELL_LIKE_FLAG_ROOTS = ("server/battles/", "lib/gameState/", "lib/networkPacks/")
GROUPS = {"bonuses": BONUS_TYPES, "folds": FOLD_CALLS, "rolls": ROLL_NAMES,
          "resolver": RESOLVER_CALLS, "magicShotGates": SHOT_GATES}
CODE_ROOTS = ("lib", "server", "client", "AI", "scripts", "include")
DATA_ROOTS = ("config", "Mods")
CODE_SUFFIXES = (".cpp", ".h", ".inl", ".lua")
STATUSES = {"migrated": None, "outside": "reason", "notYet": "missing"}
RECORD = "CI/magic_resistance_sources.json"
TIMED_ROOTS = ("lib/battle/", "lib/spells/", "server/battles/", "lib/combatScripts/")
TIMED_SITE = re.compile(r'turnsRemain\s*(?:=(?!=)|\+=|-=)|BonusStatusTag::DEBUFF|"N_TURNS"|"DEBUFF"'
                        r'|(?:nativeEvents::|(?<![\w:>.]))addBonus\(')
EFFECT_TABLE = "config/newHorizonsResistanceEffects.json"
PRODUCERS = "lib/battle/NewHorizonsDebuffStatuses.cpp"
PRODUCER_SPELL = re.compile(r'ProducerComponent\{"([^"]+)"')
STAMP = re.compile(r"(?<![A-Za-z0-9_])stampSpellEffectOrigins\s*\(")
RESIST = re.compile(r"(?<![A-Za-z0-9_])resistAppliedEffects\s*\(")
STAMP_HOME = "lib/spells/SpellBonusProvenance.cpp"
PACKET_ROOTS = ("lib/", "server/")
PACKET = re.compile(r"(?<![A-Za-z0-9_])SetStackEffect(?![A-Za-z0-9_])")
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
    if name == "spellLike()":
        return re.compile(r"(?<![A-Za-z0-9_])spellLike\s*\(\s*\)")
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
            if path.startswith("include/") and group != "magicShotGates":
                continue
            if not code and group != "bonuses":
                continue
            for name in names:
                if name == "spellLike()" and not path.startswith(SPELL_LIKE_FLAG_ROOTS):
                    continue
                count = len(pattern(name).findall(text))
                if count:
                    found[group][name][path] = count
    return found


MODULE = "Mods/new-horizons/mod.json"
JSON_TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|//[^\r\n]*|/\*.*?\*/|\S', re.DOTALL)
SHOT_BONUS = re.compile(r"(?:(?i:core):)?(?:bonus\.)?MAGIC_SHOT")


def magic_shot_grant_lines(text: str):
    """Keep offsets in the original JSONC. Declarations and prose do not grant bonuses."""
    if "MAGIC_SHOT" not in text and "\\u" not in text:
        return
    tokens = [m for m in JSON_TOKEN.finditer(text) if not m[0].startswith("/")]
    for i, token in enumerate(tokens):
        if not token[0].startswith('"') or not SHOT_BONUS.fullmatch(json.loads(token[0])):
            continue
        # JsonUtils::parseBonus reads "type" or the first entry of a legacy
        # [type, value, subtype, additionalInfo] vector with a numeric value.
        field = (i >= 2 and tokens[i - 1][0] == ":" and json.loads(tokens[i - 2][0]) == "type")
        vector = (0 < i < len(tokens) - 2 and tokens[i - 1][0] == "[" and tokens[i + 1][0] == ","
                  and tokens[i + 2][0][0] in "-0123456789")
        if field or vector:
            yield 1 + text.count("\n", 0, token.start())


def magic_shot_issues(texts: dict[str, str]) -> list[str]:
    """GameSettings replaces the entire magic context, including an explicit null."""
    grants = [(path, line) for path, text in sorted(texts.items())
              if path.startswith(("config/", "Mods/new-horizons/")) and path.endswith(".json")
              for line in magic_shot_grant_lines(text)]
    if not grants:
        return []
    import jstyleson  # only needed once a grant is found; the plain interpreter lacks it

    try:
        shipped = jstyleson.loads(texts[MODULE])["settings"]["magic"]["newHorizons"]["resistance"]
    except (KeyError, TypeError, ValueError, IndexError):
        shipped = None
    if isinstance(shipped, dict):
        return []
    return [f"{path}:{line}: MAGIC_SHOT requires a settings.magic.newHorizons.resistance object in {MODULE}"
            for path, line in grants]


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


def shot_gate_issue(name: str, path: str, entry) -> str | None:
    where = f"magicShotGates.{name} in {path}"
    if not isinstance(entry, dict) or entry.get("status") not in ("migrated", "outside"):
        return f"{where}: each file needs its own migrated or outside classification"
    if type(entry.get("count")) is not int or entry["count"] <= 0:
        return f"{where}: a positive use count is required"
    field = "decision" if entry["status"] == "migrated" else "reason"
    if not isinstance(entry.get(field), str) or not entry[field].strip():
        return f"{where}: a non-empty {field} is required"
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
                if path.endswith(CODE_SUFFIXES) and want is not None:
                    # Since the Resistance rules are live, a recorded code file
                    # may change how often it names a source; only data counts.
                    if have == 0:
                        continue
                elif want != have:
                    issues.append(f"{group}.{name}: {path} holds {have} use(s), recorded {want}; classify the change in {RECORD}")
                    continue
                if group == "magicShotGates":
                    issue = shot_gate_issue(name, path, own)
                    if issue:
                        issues.append(issue)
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


def without_comments(text: str) -> str:
    """JSON with // and /* */ comments, as the game reads it, made plain JSON."""
    out, i, quoted = [], 0, False
    while i < len(text):
        c = text[i]
        if quoted:
            out.append(c)
            if c == "\\":
                out.append(text[i + 1])
                i += 1
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
            out.append(c)
        elif text.startswith("//", i):
            while i < len(text) and text[i] != "\n":
                i += 1
            continue
        elif text.startswith("/*", i):
            i = text.index("*/", i) + 2
            continue
        else:
            out.append(c)
        i += 1
    return re.sub(r",(\s*[}\]])", r"\1", "".join(out))


def declares_timed(node) -> bool:
    if isinstance(node, dict):
        kind, duration = node.get("type"), node.get("duration")
        if kind in ("timed", "core:timed") or duration == "N_TURNS" or (isinstance(duration, list) and "N_TURNS" in duration):
            return True
        return any(declares_timed(child) for child in node.values())
    if isinstance(node, list):
        return any(declares_timed(child) for child in node)
    return False


def merged_spells(texts: dict[str, str]) -> dict[str, dict]:
    """Spell key -> merged definition from config/spells and the mod's spell files."""
    def merge(into: dict, other: dict):
        for key, value in other.items():
            if isinstance(value, dict) and isinstance(into.get(key), dict):
                merge(into[key], value)
            else:
                into[key] = value
    spells: dict[str, dict] = {}
    files = [(path, "core:") for path in sorted(texts) if path.startswith("config/spells/") and path.endswith(".json")]
    mod = texts.get("Mods/new-horizons/mod.json")
    if mod:
        for relative in json.loads(without_comments(mod)).get("spells", []):
            files.append(("Mods/new-horizons/Content/" + relative, "new-horizons:"))
    for path, scope in files:
        if path not in texts:
            continue
        for key, definition in json.loads(without_comments(texts[path])).items():
            if isinstance(definition, dict):
                merge(spells.setdefault(key if ":" in key else scope + key, {}), definition)
    return spells


def hostile_timed_issues(texts: dict[str, str], record: dict) -> tuple[list[str], int]:
    """Issues, and the number of sites not yet migrated."""
    issues: list[str] = []
    pending = 0
    entry = record.get("hostileTimedEffects", {})
    rows = json.loads(without_comments(texts.get(EFFECT_TABLE, "{}"))).get("effects", {})
    found = {path: len(TIMED_SITE.findall(text)) for path, text in texts.items()
             if path.startswith(TIMED_ROOTS) and path.endswith(CODE_SUFFIXES) and TIMED_SITE.search(text)}
    sites = entry.get("sites", {})
    for path in sorted(found.keys() | sites.keys()):
        own = sites.get(path)
        if isinstance(own, dict) and not found.get(path, 0):
            continue
        if not isinstance(own, dict):
            issues.append(f"hostileTimedEffects.sites: {path} holds {found.get(path, 0)} site(s), recorded "
                          f"{own.get('count') if isinstance(own, dict) else None}; classify it in {RECORD}")
            continue
        issue = status_issue(f"hostileTimedEffects.sites in {path}", own)
        if issue:
            issues.append(issue)
            continue
        if own["status"] == "migrated":
            for row in own.get("rows", []):
                if row not in rows:
                    issues.append(f"hostileTimedEffects.sites in {path}: the row {row} is not in {EFFECT_TABLE}")
            if not own.get("rows"):
                issues.append(f"hostileTimedEffects.sites in {path}: a migrated site names its rows")
        pending += own["status"] == "notYet"
    for spell in PRODUCER_SPELL.findall(texts.get(PRODUCERS, "")):
        if spell not in rows:
            issues.append(f"hostileTimedEffects: the producer component spell {spell} has no row in {EFFECT_TABLE}")
    for key, spell in sorted(merged_spells(texts).items()):
        flags = spell.get("flags", {}) if isinstance(spell.get("flags"), dict) else {}
        if flags.get("negative") and not flags.get("nonMagical") and declares_timed(spell.get("levels", {})) and key not in rows:
            issues.append(f"hostileTimedEffects: the negative timed spell {key} has no row in {EFFECT_TABLE}")
    recorders = entry.get("recorders", {})
    stamping = {path for path, text in texts.items() if path.endswith(CODE_SUFFIXES) and STAMP.search(text)}
    for path in sorted(stamping | recorders.keys()):
        own = recorders.get(path)
        if path not in stamping:
            issues.append(f"hostileTimedEffects.recorders: {path} is recorded but calls no stampSpellEffectOrigins")
        elif RESIST.search(texts[path]):
            if own is not None:
                issues.append(f"hostileTimedEffects.recorders: {path} resists itself; drop its record")
        elif not isinstance(own, dict) or own.get("status") != "outside" or not str(own.get("reason", "")).strip():
            issues.append(f"hostileTimedEffects.recorders: {path} stamps a cast's effects without resistAppliedEffects")
    if STAMP_HOME in texts and not RESIST.search(texts[STAMP_HOME]):
        issues.append(f"hostileTimedEffects: {STAMP_HOME} no longer resists the effects it stamps")
    packets = entry.get("packets", {})
    naming = {path for path, text in texts.items()
              if path.startswith(PACKET_ROOTS) and path.endswith(CODE_SUFFIXES) and PACKET.search(text)}
    for path in sorted(naming | packets.keys()):
        if path not in naming:
            issues.append(f"hostileTimedEffects.packets: {path} is recorded but names no SetStackEffect")
            continue
        issue = status_issue(f"hostileTimedEffects.packets: {path} names SetStackEffect; classify it in {RECORD}",
                             packets.get(path))
        if issue:
            issues.append(issue)
            continue
        pending += packets[path]["status"] == "notYet"
    return issues, pending


def main(argv: list[str] | None = None) -> int:
    root = Path(__file__).resolve().parents[1]
    record = json.loads((root / RECORD).read_text(encoding="utf-8"))
    texts = tracked_texts(root)
    found = scan(texts)
    issues, pending = compare(found, record)
    issues += hand_filled_hits(texts)
    timed_issues, timed_pending = hostile_timed_issues(texts, record)
    issues += timed_issues
    pending += timed_pending
    issues += magic_shot_issues(texts)
    for issue in issues:
        print(issue, file=sys.stderr)
    uses = sum(sum(files.values()) for names in found.values() for files in names.values())
    files = len({path for names in found.values() for files in names.values() for path in files})
    print(f"Magic Resistance sources: {sum(map(len, GROUPS.values()))} names, {uses} uses in {files} files; "
          f"{pending} not yet migrated, {len(issues)} issue(s)")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
