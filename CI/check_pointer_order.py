#!/usr/bin/env python3

"""Review every container of the game code that is ordered by memory addresses.

A set or map whose key is a pointer is ordered by address, or by a hash of the
address. Addresses differ between runs, so whatever is read from such a container
by iterating over it comes in a different order each time. The rule is in
"Determinism" in docs/developers/Coding_Guidelines.md.

The check finds each declaration of such a container, also through an alias or a
smart pointer key. A container with a comparator of its own is accepted. Every
other one must be listed below:

* `LOOKUP` holds those that are only searched. The check verifies that neither
  the declaring file nor a file that includes it iterates over them.
* `ITERATED` holds those that are iterated over, with the reason why the order
  cannot reach a result.

Entries that are no longer needed are errors too. The check reads text: it does
not follow a container that is passed to a function under another name.
"""

from __future__ import annotations

from collections import defaultdict
from pathlib import Path
import re
import sys


DIRECTORIES = ("lib", "server", "AI")

LOOKUP: dict[str, set[str]] = {
    "AI/HorizonsBattleAI/SpellAims.cpp": {"met"},
    "AI/HorizonsBattleAI/SpellForecast.cpp": {"caught"},
    "AI/Nullkiller2/Analyzers/ObjectClusterizer.cpp": {"heroesProcessed"},
    "AI/Nullkiller2/Engine/AIMemory.h": {"knownSubterraneanGates"},
    "AI/Nullkiller2/Engine/Nullkiller.cpp": {"buildEvaluationContexts", "evaluationContexts", "result"},
    "AI/Nullkiller2/Engine/Nullkiller.h": {"buildEvaluationContexts", "evaluationContexts"},
    "AI/Nullkiller2/Pathfinding/AINodeStorage.cpp": {"candidateMasks", "currentMasks", "masks", "realMoveMasks"},
    "AI/Nullkiller2/Pathfinding/AINodeStorage.h": {"realMoveMasks"},
    "lib/battle/BattleMoraleQueries.cpp": {"adjustedByOriginal"},
    "lib/battle/CUnitStateDetachedBonuses.cpp": {"visited"},
    "lib/battle/CommittedBonusOperations.cpp": {"path"},
    "lib/battle/MechanicsPresence.cpp": {"seen"},
    "lib/battle/NewHorizonsDiscipline.cpp": {"copies"},
    "lib/battle/OwnedFrameCaptureRequirements.cpp": {"bonuses", "seen"},
    "lib/battle/OwnedFrameRawCapture.cpp": {"indices"},
    "lib/battle/OwnedFrameRelationCapture.cpp": {"indices"},
    "lib/battle/OwnedRecipientPeer.cpp": {"removed", "sourceReplacements"},
    "lib/battle/OwnedUnitBonusFrame.cpp": {"inspected", "removed"},
    "lib/battle/OwnedUnitBonusFrameData.h": {"sourceReplacements"},
    "lib/battle/PhysicalAffliction.cpp": {"distinctVectors"},
    "lib/battle/ScopedStackEffectQueryData.h": {"aliases", "lists", "parentChanges"},
    "lib/bonuses/Bonus.cpp": {"visited"},
    "lib/bonuses/BonusDependencyCapture.cpp": {"active", "exporters", "origins"},
    "lib/bonuses/BonusDependencyCapture.h": {"origins"},
    "lib/bonuses/BonusDependencyFacts.cpp": {"active"},
    "lib/bonuses/BonusDependencyOverlay.cpp": {"currentOrigins", "earlier", "origins"},
    "lib/bonuses/BonusDependencyOverlay.h": {"currentOrigins"},
    "lib/bonuses/BonusDependencyQueryBuilder.cpp": {"allowedOrigins"},
    "lib/bonuses/BonusDependencyQueryFrame.h": {"outputOrigins"},
    "lib/bonuses/BonusGraphQuery.cpp": {"visited"},
    "lib/bonuses/OwnedBonusPayloads.cpp": {"bonusIndex", "copies", "limiterIndex", "originals", "updaterIndex"},
    "lib/bonuses/OwnedRecipientBonusGraph.cpp": {"seen"},
    "lib/bonuses/OwnedRecipientBonusGraph.h": {"indices", "inheritedOnlyRecords"},
    "lib/bonuses/OwnedRuntimeBonusPayloads.cpp": {"bonusAliases", "limiterAliases", "parameterAliases", "propagatorAliases", "updaterAliases"},
    "lib/bonuses/PeerBonusDependencyClosure.cpp": {"selected", "visited"},
    "lib/bonuses/PreparedBonusGraphFinalization.cpp": {"authority"},
    "lib/bonuses/ProjectedBonusGraph.h": {"active", "durationAliases", "views"},
    "lib/bonuses/ProjectedBonusGraphCleanup.cpp": {"active"},
    "lib/bonuses/ProjectedBonusGraphDurations.cpp": {"active"},
    "lib/bonuses/ProjectedBonusGraphValidation.cpp": {"active"},
    "lib/bonuses/ProjectedBonusInvalidations.h": {"stamps"},
    "lib/bonuses/ProjectedBonusRoster.cpp": {"occurrences"},
    "lib/bonuses/RecipientBonusOverlay.cpp": {"updatedCopies"},
    "lib/bonuses/RecipientBonusOverlay.h": {"removed"},
    "lib/caravan/PreparedCaravanArmy.cpp": {"affected", "authority"},
    "lib/entities/artifact/CArtifactInstance.cpp": {"placementMap"},
    "lib/entities/artifact/CArtifactInstance.h": {"placementMap"},
    "lib/entities/artifact/CArtifactSet.cpp": {"putArtifact", "resArtPlacement"},
    "lib/entities/artifact/CArtifactSet.h": {"putArtifact"},
    "lib/entities/artifact/HeroOutfits.cpp": {"dressed", "from", "used"},
    "lib/filesystem/AdapterLoaders.h": {"writeableLoaders"},
    "lib/gameState/CapturedGameRules.cpp": {"documents", "growthDocuments", "perkDocuments"},
    "lib/gameState/CaravanPacks.cpp": {"updatedStock"},
    "lib/mapObjects/CGHeroInstance.cpp": {"putArtifact"},
    "lib/mapObjects/CGHeroInstance.h": {"putArtifact"},
    "lib/mapObjects/NewHorizonsNeutralArmies.cpp": {"visited"},
    "lib/mapObjects/army/CCreatureSet.cpp": {"creatureMap", "cresToAdd", "getCreatureMap"},
    "lib/mapObjects/army/CCreatureSet.h": {"getCreatureMap"},
    "lib/mapObjects/army/CStackInstance.cpp": {"putArtifact"},
    "lib/mapObjects/army/CStackInstance.h": {"putArtifact"},
    "lib/mapping/CMap.cpp": {"partsMap"},
    "lib/serializer/WorldWriteChecks.h": {"known"},
    "lib/network/NetworkServer.h": {"connections"},
    "lib/serializer/BinaryDeserializer.h": {"loadedSharedPointers"},
    "lib/serializer/BinarySerializer.h": {"savedPointers"},
}

ITERATED: dict[str, dict[str, str]] = {
    "AI/Nullkiller2/Analyzers/DangerHitMapAnalyzer.cpp": {
        "getOneTurnAccessibleObjects": "see the header",
        "result": "returned by getOneTurnAccessibleObjects",
    },
    "AI/Nullkiller2/Analyzers/DangerHitMapAnalyzer.h": {
        "getOneTurnAccessibleObjects": "the only reader, PriorityEvaluator, takes the maximum of a value",
    },
    "AI/Nullkiller2/Pathfinding/AINodeStorage.cpp": {
        "getAllHeroes": "see the header",
        "heroes": "returned by getAllHeroes; the other loops use containers of the same name that are ordered by id",
        "actorsOfInitial": "copied and sorted by hero id before use",
    },
    "AI/Nullkiller2/Pathfinding/AINodeStorage.h": {
        "getAllHeroes": "AILayerTransitionRule fills maps that are ordered by hero id, one entry per hero",
    },
    "AI/Nullkiller2/Pathfinding/Actors.h": {
        "exchangeMap": "the destructor frees every entry",
    },
    "lib/CConfigHandler.h": {
        "listeners": "interface settings of this computer; each listener reads its own setting",
    },
    "lib/battle/ScopedStackEffectQueryData.h": {
        "rows": "searches for any match, and sets the same value on every row",
    },
    "lib/bonuses/BonusDependencyCapture.cpp": {
        "aliases": "fills another map, one entry per record",
        "rows": "the loop is over a local list of the same name",
    },
    "lib/bonuses/BonusDependencyOverlay.cpp": {
        "removed": "removed records are matched by identity; the order of a result comes from the lists of added and updated records",
    },
    "lib/bonuses/BonusDependencyOverlay.h": {
        "ownedOrigins": "fills another map, one entry per record",
    },
    "lib/bonuses/ProjectedBonusGraph.h": {
        "bindings": "searches for a match or a conflict; more than one pending form is an error",
        "entries": "every node is checked, edited or committed on its own",
        "recipientOverlays": "searches for any match",
    },
    "lib/gameState/CaravanPacks.cpp": {
        "stock": "each entry sets the stock of another dwelling row",
    },
    "lib/mapping/CMapEditManager.cpp": {
        "objects": "removeObjects sorts them by id before use",
    },
    "lib/mapping/CMapEditManager.h": {
        "objects": "removeObjects sorts them by id; other files iterate over containers of the same name",
    },
    "lib/mapping/MapFormatH3M.h": {
        "questsToResolve": "each entry completes another quest",
    },
    "lib/pathfinder/PathfinderCache.h": {
        "pathCache": "returns buffers to a pool; they are filled again before use",
    },
}

LITERALS = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.DOTALL)
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"(?:[^"\n]*/)?([^"/\n]+)"', re.MULTILINE)
CONTAINER = re.compile(r"\b(?:unordered_|flat_)?(?:multi)?(?:set|map)\s*<")
ALIAS = re.compile(r"\busing\s+(\w+)\s*=\s*(?:typename\s+)?(?:std::|boost::container::)?$")
NAME = re.compile(r"\s*(?:const\b\s*)?[&*]*\s*((?:\w+::)*~?\w+)")


def without_literals(text: str) -> str:
    """Blank comments and literals, keeping every offset and line."""
    return LITERALS.sub(lambda match: re.sub(r"[^\n]", " ", match[0]), text.replace("\r\n", "\n"))


def template_arguments(text: str, start: int) -> tuple[list[str], int]:
    """Split the argument list that begins after '<'. Return it with the offset after '>'."""
    arguments, depth, begin = [], 0, start
    for position in range(start, len(text)):
        character = text[position]
        if character in "<([{":
            depth += 1
        elif character == ">" and depth == 0:
            arguments.append(text[begin:position].strip())
            return arguments, position + 1
        elif character in ">)]}":
            depth -= 1
        elif character == "," and depth == 0:
            arguments.append(text[begin:position].strip())
            begin = position + 1
        elif character == ";":
            break
    return [], start


def ordered_by_address(container: str, arguments: list[str]) -> bool:
    if not arguments:
        return False
    key = arguments[0]
    if not (key.endswith("*") or re.search(r"\*\s*const$|\*\s*[,>]|\b(?:shared|unique|weak)_ptr\s*<", key)):
        return False
    # The comparator of a tree, or the hash and equality of a hash table
    own_order = len(arguments) > (2 if "map" in container else 1) and "unordered" not in container
    return not own_order


def declarations(text: str, aliases: set[str]) -> tuple[set[str], set[str]]:
    """Return the names declared with a container ordered by address, and new aliases of one."""
    names: set[str] = set()
    found: set[str] = set()
    for match in CONTAINER.finditer(text):
        arguments, end = template_arguments(text, match.end())
        if not ordered_by_address(match[0], arguments):
            continue
        alias = ALIAS.search(text[max(0, match.start() - 200):match.start()])
        typedef = re.search(r"\btypedef\s+(?:std::)?$", text[max(0, match.start() - 40):match.start()])
        name = NAME.match(text, end)
        if alias:
            found.add(alias[1])
        elif typedef and name:
            found.add(name[1])
        elif name:
            names.add(name[1].split("::")[-1])
    for alias in aliases:
        for match in re.finditer(rf"\b{alias}\b(?!\s*::)", text):
            name = NAME.match(text, match.end())
            if name and not re.search(r"\b(?:using|typedef)\b[^;\n]*$", text[:match.start()][-200:]):
                names.add(name[1].split("::")[-1])
    return names - {"const", "operator"}, found


def iterates(name: str, text: str) -> bool:
    access = rf"(?:[\w.>\-]*(?:\.|->))?{re.escape(name)}"
    return bool(re.search(rf"\bfor\s*\([^;{{}}]*[^:]:\s*\*?{access}\s*(?:\(\s*\))?\s*\)", text)
                or re.search(rf"\b{re.escape(name)}\s*(?:\.|->)\s*c?r?begin\s*\(", text))


def find_problems(sources: dict[str, str], lookup: dict[str, set[str]],
                  iterated: dict[str, dict[str, str]]) -> tuple[list[str], int]:
    texts = {path: without_literals(text) for path, text in sorted(sources.items())}
    aliases: set[str] = set()
    for text in texts.values():
        aliases |= declarations(text, set())[1]

    declared: dict[str, set[str]] = defaultdict(set)
    for path, text in texts.items():
        declared[path] = declarations(text, aliases)[0]

    includers: dict[str, list[str]] = defaultdict(list)
    for path, text in sources.items():
        for header in set(INCLUDE.findall(text)):
            includers[header].append(path)

    problems = []
    count = 0
    for path, names in declared.items():
        for name in sorted(names):
            count += 1
            if name in iterated.get(path, {}):
                continue
            files = {path} | (set(includers[path.rsplit("/", 1)[-1]]) if path.endswith(".h") else set())
            readers = [reader for reader in sorted(files)
                       if (reader == path or name not in declared[reader]) and iterates(name, texts[reader])]
            if readers:
                problems.append(
                    f"{path}: {name} is ordered by memory address and iterated over in {', '.join(readers)}. Give it a key "
                    "or a comparator that is the same in every run. If the order cannot reach a result, add it to ITERATED "
                    "in CI/check_pointer_order.py with the reason.")
            elif name not in lookup.get(path, set()):
                problems.append(
                    f"{path}: {name} is ordered by memory address. If it is only searched, add it to LOOKUP in "
                    "CI/check_pointer_order.py; if anything reads it in order, use a key that is the same in every run.")
    for listed in (lookup, iterated):
        for path, names in listed.items():
            for name in sorted(set(names) - declared.get(path, set())):
                problems.append(f"CI/check_pointer_order.py: {path} has no such container {name} any more; remove its entry.")
    return problems, count


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    sources = {
        path.relative_to(root).as_posix(): path.read_text(encoding="utf-8", errors="replace")
        for directory in DIRECTORIES
        for path in sorted((root / directory).rglob("*"))
        if path.suffix in {".h", ".cpp"} and "tests" not in path.relative_to(root).parts
    }
    problems, count = find_problems(sources, LOOKUP, ITERATED)
    for problem in problems:
        print(problem, file=sys.stderr)
    if problems:
        return 1
    print(f"{count} containers ordered by memory address are reviewed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
