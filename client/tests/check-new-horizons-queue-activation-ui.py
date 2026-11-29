#!/usr/bin/env python3
"""Source bindings only; this is not rendered initiative-bar acceptance."""
from pathlib import Path
import json

ROOT = Path(__file__).resolve().parents[2]
netpacks = (ROOT / "client/ClientBattleActionDispatch.cpp").read_text()
player = (ROOT / "client/CPlayerInterfaceBattleActivation.cpp").read_text()
battle = (ROOT / "client/battle/BattleInterface.cpp").read_text()
activation = (ROOT / "client/battle/BattleActivationPresentation.cpp").read_text()
queue = (ROOT / "client/battle/StackQueue.cpp").read_text()
texts = json.loads((ROOT / "config/newHorizonsCombatTexts.json").read_text())

event = netpacks.split("void ApplyClientNetPackVisitor::visitBattleSetActiveStack(", 1)[1].split(
    "void ApplyClientNetPackVisitor::visitBattleLogMessage(", 1
)[0]
assert event.index("battleActiveStackReasonChanged") < event.index("AUTOMATIC_ACTION")
assert "pack.battleID, pack.stack, pack.reason" in event
forwarder = player.split("void CPlayerInterface::battleActiveStackReasonChanged(", 1)[1].split(
    "void CPlayerInterface::battleActivationPreparationStarted(", 1
)[0]
assert "GAME->interface() != this || (isAutoFightOn && !battleInt)" in forwarder
assert "battleInt->getBattleID() != battleID" in forwarder
assert "battleInt->activeStackReasonChanged(stackID, reason)" in forwarder

readback = activation.split("void BattleInterface::activeStackReasonChanged(", 1)[1].split(
    "const newHorizonsQueueActivationStatus::Status &", 1
)[0]
for token in (
    "newHorizonsMagic::rulesActive", "getMagicRules()", "HeroCommand::SECOND_WIND",
    "secondWindActive", "primaryTargetUnitId == activeUnit->unitId()",
    "battle->battleGetRound()", "newHorizonsQueueActivationStatus::update",
    "windowObject->updateQueue()",
):
    assert token in readback, f"Missing authoritative activation readback: {token}"

assert "boxIndex);" in queue, "Only the first queue box may carry the marker"
assert "battleActiveUnit()" in queue, "Use shared state, not a human-input stack pointer"
assert "activationStatus.round == battle->battleGetRound()" in queue
assert "marksCurrentEntry(activationStatus, unit->unitId(), queueIndex)" in queue
new_round = battle.split("void BattleInterface::newRound()", 1)[1].split(
    "void BattleInterface::", 1
)[0]
assert "queueActivationStatus = {};" in new_round
assert "Colors::YELLOW" in queue
assert 'extraActivation->setText(extraActivationHelp.empty() ? "" : "+")' in queue
assert "clearIfMatching(extraActivationHelp)" in queue
for key in ("queueExtraMorale", "queueExtraQuartermaster", "queueExtraSecondWind"):
    text_id = f"new-horizons.combat.{key}"
    assert text_id in texts and text_id in queue

print("PASS: post-apply initiative origin event, saved rules, exact recipient and first-entry bindings (not rendered acceptance)")

# Activation damage must complete before human/AI input. These are source
# bindings to the real controller, separate from the asset-free dispatch test.
controller = activation
clear_actor = controller.split("void BattleStacksController::clearActiveStack()", 1)[1].split(
    "void BattleStacksController::deactivateStack()", 1
)[0]
assert clear_actor.index("stackToActivate = nullptr") < clear_actor.index("setActiveStack(nullptr)")
prepare = activation.split("void BattleInterface::prepareActivationInput()", 1)[1].split(
    "void BattleInterface::finishActivationInputPreparation()", 1
)[0]
assert prepare.index("clearActiveStack()") < prepare.index("waitForAnimations()")
finish = activation.split("void BattleInterface::finishActivationInputPreparation()", 1)[1]
assert finish.index("waitForAnimations()") < finish.index("clearPresentationSnapshots()")
assert "dispatchBattleActivationInput(pack.preparingActivation" in event
assert "BattleUnitTurnReason::ACTIVATION_READY" in event
