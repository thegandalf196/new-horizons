#!/usr/bin/env python3
"""Completeness of the physical protection migration.

Enumerates every source of physical protection the tree holds and compares it
with CI/resistance_sources.json. Fails when something found is neither
migrated to Resistance nor recorded as deliberately outside it, and when the
record names something that no longer exists.

What is enumerated:
  * the fields of DamageAttackInfo whose name says protection, whatever their type;
  * the fields that carry an attacker's output but hold a named protection of
    the defender as well (attackerFields), each with the protections it holds
    and, once such a protection is resolved, its own guards: the expressions in
    the code that keep it out of the field under the Resistance rules (a tripwire
    for the guard being removed, not a proof that the guard is right);
  * the slots of the nativeDamage::factors() array: their number, and for each
    slot its recorded classification and the token its statement must name;
  * the members of nativeDamage::FinalDamageFactors;
  * the rows of the table in lib/battle/resistance/ResistanceSources.cpp;
  * every C++ file that names one of the two older protection bonus types, with
    the number of times it names them, so a new grant in a recorded file fails;
  * every C++, .inl and Lua file that names one of them as a string;
  * every game data file that grants one of them, with the number of grants;
  * the bridge's rules, each as a full stacking key that a record claims and
    whose parts the granting code still spells out;
  * a producer that grants RESISTANCE beside an older reduction bonus: a data
    entry with both, or a code file that names both and is not recorded as a reader;
  * the recorded protections that are none of the above (file and token must exist).

Not caught, because a text check cannot see it:
  * a protection written as a product folded into an existing factor: one more
    multiplication inside the statement of a recorded slot, of a recorded
    FinalDamageFactors member, or of a payload field that is already recorded
    (Hardened lived in rampartSpecialtyDamageMultiplier that way);
  * a protection carried by a payload field whose name does not say protection
    (Reduction, Protection, Immovable, Bastion, sylvanDefense, commandBeneficiary)
    and that is not listed in attackerFields. Name new fields accordingly;
  * a protection applied after the calculator (as Dauntless Assault was) or
    carried by a marker bonus of another type, unless it is recorded in "other";
  * a stacking key assembled from parts that are not string literals.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAYLOAD = "lib/combatScripts/IDamageCalculatorScript.h"
FACTORS_H = "lib/combatScripts/NativeDamageFactors.h"
FACTORS_CPP = "lib/combatScripts/NativeDamageFactors.cpp"
TABLE = "lib/battle/resistance/ResistanceSources.cpp"
BRIDGE = "lib/battle/resistance/ResistanceBonusBridge.cpp"
GUARD_TOKEN_LENGTH = 16
OLDER = ("GENERAL_DAMAGE_REDUCTION", "PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS")
FIELD = re.compile(r"^\t(?:const )?[\w:]+(?:<[^>;]+>)? (\w+)(?: = [^;]+| ?\{[^;]*\})?;", re.M)
PROTECTS = re.compile(r"Reduction|Protection|Immovable|Bastion|sylvanDefense|commandBeneficiary")
STATUSES = {"migrated": None, "outside": "reason", "notYet": "missing"}
SLOT_CLASSES = ("attackDefense", "attacker", "attackerQuirk", "vulnerability", "legacyStage", "neutralised")
RESISTANCE_NAME = re.compile(r"BonusType::RESISTANCE\b")
OLDER_NAME = re.compile(r"BonusType::(?:%s)\b" % "|".join(OLDER))
OLDER_STRING = re.compile(r'"(?:%s)"' % "|".join(OLDER))
DATA_ENTRY = re.compile(r'^\t"[^"\n]+"\s*:', re.M)
DATA_RESISTANCE = re.compile(r'"RESISTANCE"')
CODE_TOPS = ("lib", "server", "AI", "client", "mapeditor", "launcher", "scripts")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Report:
    def __init__(self):
        self.errors = []
        self.pending = []

    def status(self, where, name, entry):
        kind = entry.get("status")
        if kind not in STATUSES:
            self.errors.append(f"{where} {name}: status must be one of {sorted(STATUSES)}")
            return None
        needs = STATUSES[kind]
        if needs and not str(entry.get(needs, "")).strip():
            self.errors.append(f"{where} {name}: status {kind} needs a '{needs}' text")
        if kind == "notYet":
            self.pending.append(f"{where} {name}: {entry.get('missing', '')}")
        return kind

    def compare(self, what, found, recorded, missing, stale):
        for name in sorted(found - recorded):
            self.errors.append(f"{what} {name} {missing}")
        for name in sorted(recorded - found):
            self.errors.append(f"{what} {name} {stale}")
        return sorted(found & recorded)


def check_attacker_fields(record, report, every):
    """Fields of an attacker's output that also hold a protection of the defender."""
    named = {entry.get("name"): entry.get("status") for entry in record["other"]}
    for name, entry in record["attackerFields"].items():
        if name not in every:
            report.errors.append(f"attacker field {name} is recorded but no longer exists")
        if PROTECTS.search(name):
            report.errors.append(f"attacker field {name}: its name says protection, record it among the payload fields")
        if not str(entry.get("reason", "")).strip():
            report.errors.append(f"attacker field {name} needs a 'reason' text")
        guards = entry.get("guards", {})
        if not isinstance(guards, dict):
            report.errors.append(f"attacker field {name}: 'guards' must map each resolved protection to its own guards")
            guards = {}
        for protection in entry.get("protections", []):
            if protection not in named:
                report.errors.append(f"attacker field {name}: protection {protection} has no record of its own")
            elif named[protection] in ("migrated", "outside") and not guards.get(protection):
                report.errors.append(f"attacker field {name}: {protection} is recorded as resolved, so 'guards' must name "
                    "the code that keeps it out of the field under the Resistance rules")
        for protection, sites in guards.items():
            if protection not in entry.get("protections", []):
                report.errors.append(f"attacker field {name}: guards are recorded for {protection}, which the field does not hold")
            for guard in sites:
                token = str(guard.get("token", "")).strip()
                path = ROOT / guard.get("file", "")
                if len(token) < GUARD_TOKEN_LENGTH:
                    report.errors.append(f"attacker field {name}: a guard of {protection} needs a token of at least "
                        f"{GUARD_TOKEN_LENGTH} characters, the guarding expression itself")
                elif not guard.get("file") or not path.is_file() or token not in path.read_text(encoding="utf-8", errors="replace"):
                    report.errors.append(f"attacker field {name}: {guard.get('file')} no longer contains the guard of {protection}: {token}")
    return len(record["attackerFields"])


def check_payload(record, report, rows):
    every = set(FIELD.findall(read(PAYLOAD)))
    check_attacker_fields(record, report, every)
    fields = {name for name in every if PROTECTS.search(name)}
    recorded = record["payloadFields"]
    for name in report.compare("payload field", fields, recorded.keys(),
            "is neither migrated nor recorded as outside Resistance", "is recorded but no longer exists"):
        entry = recorded[name]
        if report.status("payload field", name, entry) != "migrated":
            continue
        if entry.get("source") not in rows:
            report.errors.append(f"payload field {name}: source {entry.get('source')} is not a row of the table")
        reader = entry.get("readIn", TABLE)
        if not re.search(rf"\b{entry.get('token', name)}\b", read(reader)):
            report.errors.append(f"payload field {name} is recorded as migrated but {reader} does not read it")
    return len(fields)


def factor_slots(source):
    """The slots nativeDamage::factors() writes: {index: statement text}, the array size, and what could not be read."""
    function = re.search(r"std::array<double, (\d+)> factors\([^)]*\)\s*\{(.*?)\n\}", source, re.S)
    if not function:
        return {}, 0, ["the factors() function was not found"]
    size, body = int(function.group(1)), function.group(2)
    slots, problems = {}, []
    for match in re.finditer(r"result\s*\[\s*([^\]]*?)\s*\]", body):
        if not match.group(1).isdigit():
            problems.append(f"a slot is written through the index '{match.group(1)}', which the check cannot read")
            continue
        begin = max(body.rfind(";", 0, match.start()), body.rfind("{", 0, match.start()), body.rfind("}", 0, match.start()))
        slots.setdefault(int(match.group(1)), "")
        slots[int(match.group(1))] += body[begin + 1:body.find(";", match.end()) + 1]
    for match in re.finditer(r"result\s*\.\s*(\w+)\s*\(([^;]*);", body):
        offset = re.fullmatch(r"\)\s*\+\s*(\d+)\)", match.group(2).strip())
        span = [int(n) for n in re.findall(r"LegacyPhysical(?:First|Last) = (\d+)", source)]
        if match.group(1) != "begin" or not offset or len(span) != 2 or int(offset.group(1)) != span[0]:
            problems.append(f"result.{match.group(1)}(...) writes slots in a way the check cannot read")
            continue
        for index in range(span[0], span[1] + 1):
            slots[index] = slots.get(index, "") + body
    return slots, size, problems


def check_factor_slots(record, report, source=None):
    slots, size, problems = factor_slots(read(FACTORS_CPP) if source is None else source)
    report.errors.extend(f"damage factors: {problem}" for problem in problems)
    recorded = record["factorSlots"]
    if size != recorded.get("count"):
        report.errors.append(f"damage factors: the array has {size} slots, {recorded.get('count')} are recorded")
    written = {str(index) for index in slots}
    for name in report.compare("factor slot", written, recorded["slots"].keys(),
            "is written and not classified", "is recorded but no longer written"):
        entry = recorded["slots"][name]
        if entry.get("class") not in SLOT_CLASSES:
            report.errors.append(f"factor slot {name}: class must be one of {list(SLOT_CLASSES)}")
        statement = slots[int(name)]
        if entry.get("token", "\0") not in statement:
            report.errors.append(f"factor slot {name} no longer names {entry.get('token')}; classify what it holds now")
        if entry.get("class") == "neutralised" and "usesResistance(info)" not in statement:
            report.errors.append(f"factor slot {name} is recorded as neutralised but does not ask usesResistance(info)")
    return len(slots)


def check_final_factors(record, report):
    struct = re.search(r"struct FinalDamageFactors\s*\{(.*?)\};", read(FACTORS_H), re.S)
    members = set(re.findall(r"(\w+) = 1\.0", struct.group(1))) if struct else set()
    neutral = re.search(r"applyResistanceRulesToFinalFactors\(.*?\n\}", read(FACTORS_CPP), re.S)
    recorded = record["finalFactors"]
    for name in report.compare("final factor", members, recorded.keys(),
            "is not recorded (attacker, vulnerability, weakenedRetaliation or neutralised)",
            "is recorded but no longer exists"):
        role = recorded[name]
        if role not in ("attacker", "vulnerability", "weakenedRetaliation", "neutralised"):
            report.errors.append(f"final factor {name}: unknown role {role}")
        if role == "neutralised" and (not neutral or f"result.{name} = 1.0" not in neutral.group(0)):
            report.errors.append(f"final factor {name} is recorded as neutralised but the Resistance rules do not reset it")
    return len(members)


def code_sources():
    for top in CODE_TOPS:
        for path in (ROOT / top).rglob("*"):
            if path.suffix in (".cpp", ".h", ".inl", ".lua") and path.is_file():
                yield path.relative_to(ROOT).as_posix(), path.read_text(encoding="utf-8", errors="replace")


def bridge_rules(source):
    return re.findall(r'BridgeRule\{"([^"]+)"', source)


def check_bridge_keys(record, report, bridge, texts):
    """Every rule of the bridge is one full stacking key that a record claims, and the granting code spells its parts."""
    rules = bridge_rules(bridge)
    claimed = {}
    for name, entry in record["codeFiles"].items():
        for key in entry.get("stackingKeys", []):
            claimed.setdefault(key.get("key"), []).append((name, key))
    for key in sorted(set(rules) - claimed.keys()):
        report.errors.append(f"bridge rule {key} is claimed by no recorded code file")
    for key in sorted(claimed.keys() - set(rules)):
        report.errors.append(f"{claimed[key][0][0]}: the bridge has no rule with the full key {key}")
    for key, claims in claimed.items():
        if len(claims) > 1:
            report.errors.append(f"bridge rule {key} is claimed by more than one record")
        name, claim = claims[0]
        rest = str(key).removesuffix("*")
        for part in claim.get("parts", []):
            where = part.get("in", name)
            if f'"{part.get("literal")}"' not in texts.get(where, "") and not part.get("runtime"):
                report.errors.append(f"{name}: {where} no longer spells \"{part.get('literal')}\" of the stacking key {key}")
            piece = part.get("runtime") or part.get("literal") or "\0"
            if not rest.startswith(piece):
                report.errors.append(f"{name}: the parts recorded for {key} do not spell it (at '{piece}')")
                break
            rest = rest[len(piece):]
        else:
            if rest or not claim.get("parts"):
                report.errors.append(f"{name}: the parts recorded for {key} do not spell it whole ('{rest}' is left)")
    return len(rules)


def check_code_files(record, report, texts=None, bridge=None):
    texts = dict(code_sources()) if texts is None else texts
    bridge = read(BRIDGE) if bridge is None else bridge
    counts = {name: len(OLDER_NAME.findall(text)) for name, text in texts.items() if OLDER_NAME.search(text)}
    recorded = record["codeFiles"]
    for name in report.compare("code file", counts.keys(), recorded.keys(),
            "names an older protection bonus type and is not recorded",
            "is recorded but no longer names an older protection bonus type"):
        entry = recorded[name]
        report.status("code file", name, entry)
        if entry.get("count") != counts[name]:
            report.errors.append(f"{name}: names an older protection bonus type {counts[name]} times, "
                f"{entry.get('count')} recorded; record what the new one does")
        if RESISTANCE_NAME.search(texts[name]) and not str(entry.get("alsoNamesResistance", "")).strip():
            report.errors.append(f"{name} names RESISTANCE beside an older protection bonus type: a producer must not "
                "grant both (the bridge would count it twice); a reader records why under 'alsoNamesResistance'")
    check_bridge_keys(record, report, bridge, texts)
    return len(counts)


def check_string_sites(record, report, texts=None):
    """The older types named as a string, which the BonusType:: search does not see."""
    texts = dict(code_sources()) if texts is None else texts
    counts = {name: len(OLDER_STRING.findall(text)) for name, text in texts.items() if OLDER_STRING.search(text)}
    recorded = record["stringSites"]
    for name in report.compare("string site", counts.keys(), recorded.keys(),
            "names an older protection bonus type as a string and is not recorded",
            "is recorded but no longer names an older protection bonus type as a string"):
        entry = recorded[name]
        report.status("string site", name, entry)
        if entry.get("count") != counts[name]:
            report.errors.append(f"{name}: {counts[name]} string sites found, {entry.get('count')} recorded")
    return len(counts)


def data_double_grants(text):
    """Names of the top-level entries of a data file that grant RESISTANCE beside an older reduction bonus."""
    starts = [match.start() for match in DATA_ENTRY.finditer(text)] or [0]
    result = []
    for begin, end in zip(starts, starts[1:] + [len(text)]):
        entry = text[begin:end]
        if DATA_RESISTANCE.search(entry) and OLDER_STRING.search(entry):
            result.append(entry.split('"')[1] if entry.count('"') >= 2 else "?")
    return result


def check_data_files(record, report):
    grant = re.compile(r'"(?:%s)"' % "|".join(OLDER))
    counts = {}
    for top in ("config", "Mods"):
        for path in (ROOT / top).rglob("*.json"):
            rel = path.relative_to(ROOT).as_posix()
            if "/translations/" in rel or "/schemas/" in rel:
                continue
            number = len(grant.findall(path.read_text(encoding="utf-8", errors="replace")))
            if number:
                counts[rel] = number
    recorded = record["dataFiles"]
    for name in report.compare("data file", counts.keys(), recorded.keys(),
            "grants an older protection bonus and is not recorded",
            "is recorded but grants no older protection bonus any more"):
        entry = recorded[name]
        report.status("data file", name, entry)
        if entry.get("count") != counts[name]:
            report.errors.append(f"{name}: {counts[name]} grants found, {entry.get('count')} recorded; record the new one")
        for both in data_double_grants((ROOT / name).read_text(encoding="utf-8", errors="replace")):
            if both not in entry.get("definesBoth", []):
                report.errors.append(f"{name}: {both} grants RESISTANCE beside an older reduction bonus; the bridge would count it twice")
    return len(counts)


def check_other(record, report):
    for entry in record["other"]:
        report.status("protection", entry.get("name", "?"), entry)
        path = ROOT / entry.get("file", "")
        if not path.is_file() or entry.get("token", "\0") not in path.read_text(encoding="utf-8", errors="replace"):
            report.errors.append(f"protection {entry.get('name')}: {entry.get('file')} no longer contains {entry.get('token')}")
    return len(record["other"])


def main():
    record = json.loads(read("CI/resistance_sources.json"))
    report = Report()
    rows = set(re.findall(r'\{PhysicalSource::\w+, "([\w.]+)"', read(TABLE)))
    if not rows:
        report.errors.append(f"{TABLE}: no table rows found")
    texts = dict(code_sources())
    counts = (check_payload(record, report, rows), check_factor_slots(record, report), check_final_factors(record, report),
        len(rows), check_code_files(record, report, texts), check_string_sites(record, report, texts),
        check_data_files(record, report), check_other(record, report))
    for line in report.pending:
        print("not yet migrated:", line)
    for line in report.errors:
        print("ERROR:", line)
    print("%d payload fields, %d factor slots, %d final factors, %d table rows, %d code files, %d string sites, "
        "%d data files, %d other protections; " % counts
        + f"{len(report.pending)} not yet migrated, {len(report.errors)} errors")
    return 1 if report.errors else 0


if __name__ == "__main__":
    sys.exit(main())
