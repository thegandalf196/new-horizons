#!/usr/bin/env python3
"""Source guard for automatic Cure targeting; native and graphical checks are separate."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text()


def check():
    controller = read("client/battle/BattleActionsController.cpp")
    interface = read("client/battle/BattleInterface.cpp")
    for obsolete in ("cureAfflictionPicker", "setCureAfflictionPicker",
                     "curePhysicalAfflictionChoices", "installCureAfflictionUI"):
        assert obsolete not in controller + interface, obsolete
    mechanics = read("lib/spells/BattleSpellMechanics.cpp")
    cast = mechanics.split("void BattleSpellMechanics::cast(", 1)[1].split(
        "void BattleSpellMechanics::beforeCast(", 1)[0]
    assert cast.index("server->apply(sc)") < cast.index("applyCureCleanse(&effectRecorder, target, false)")
    assert cast.index("applyCureCleanse(&effectRecorder, target, false)") < cast.index(
        "p.first->apply(&effectRecorder, this, p.second)"
    )
    forecast = mechanics.split("void BattleSpellMechanics::castEval(", 1)[1]
    assert "applyCureCleanse(effectServer, target, true)" in forecast
    cure = read("lib/spells/BattleSpellCure.cpp")
    projection = cure.split("if(projection)", 1)[1].split("\n\telse", 1)[0]
    assert "getRNG" not in projection and "getCureProjectionKind()" in projection
    assert "choices.size() == 1 ? 0 : server->getRNG()->nextInt" in cure
    preview = read("lib/spells/CureRecoveryPreview.cpp") + read("lib/battle/HealingPreview.cpp")
    assert "getRNG" not in preview and "castEval" not in preview
    assert "previewHealingAfterRemoval" in preview
    print("Automatic Cure stack targeting, accepted selection, and read-only forecast source guard PASS")


if __name__ == "__main__":
    check()
