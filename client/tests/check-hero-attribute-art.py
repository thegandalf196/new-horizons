#!/usr/bin/env python3
"""Focused source and resource guard for New Horizons hero-attribute art."""

from pathlib import Path
import json
import sys


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/tests"))
from nhart_test_resources import ArtPath
IMAGES = ArtPath()
HERO = (ROOT / "client/windows/CHeroWindow.cpp").read_text(encoding="utf-8")
HERO += (ROOT / "client/windows/CHeroWindowLayout.cpp").read_text(encoding="utf-8")
HERO += (ROOT / "client/windows/HeroWindowCommandReadout.cpp").read_text(encoding="utf-8")
HERO += (ROOT / "client/windows/HeroWindowStatRow.cpp").read_text(encoding="utf-8")
GROWTH = (ROOT / "client/windows/HeroGrowthWindow.cpp").read_text(encoding="utf-8")


def require(source: str, text: str, label: str) -> None:
    if text not in source:
        raise AssertionError(f"missing {label}: {text}")


def verify_image(stem: str, size: int) -> None:
    descriptor_path = IMAGES / f"{stem}.json"
    descriptor = json.loads(descriptor_path.read_text(encoding="utf-8"))
    assert descriptor["images"] == [{"group": 0, "frame": 0, "file": f"{stem}.png"}], stem
    with (IMAGES / f"{stem}.png").open_image() as image:
        assert image.size == (size, size), (stem, image.size)


def main() -> None:
    require(HERO, '"NH_hero_leadership_24"', "legacy hero Leadership binding")
    require(HERO, "Rect(410, 404, 24, 24)", "legacy Leadership display dimensions")
    require(HERO, '"NH_hero_leadership_44"', "hero-pane Leadership binding")
    require(HERO, '"NH_hero_movement_44"', "hero-pane Movement binding")
    require(HERO, 'commandArea = std::make_shared<LRClickableAreaWText>(cellRect(Cell::LEADERSHIP, statRowLeadership)', "Leadership tooltip area")
    require(HERO, 'movementArea = std::make_shared<LRClickableAreaWText>(cellRect(Cell::MOVEMENT, statRowLeadership)', "Movement tooltip area")
    require(HERO, '"Movement points remaining / current limit: "', "Movement tooltip readout")
    # Read the captured policy rather than assuming every historical hero gains Movement.
    require(HERO, "levelMovementBonus(curHero->getPrimaryGrowthRules(), 2)", "captured per-level Movement growth")
    require(HERO, "heroStatRow::textCenter(heroStatRow::MOVEMENT, statRowLeadership), heroStatRow::VALUE_Y", "centered Movement value and growth")
    require(HERO, "movementGrowthValue->disable()", "legacy Movement growth visibility")
    require(HERO, "currentDailyMovementBreakdown(curHero, false)", "shared land Movement breakdown")
    require(HERO, "currentDailyMovementBreakdown(curHero, true)", "shared sea Movement breakdown")
    for text in ("200 base", "percentageToBase", "percentageToAll", "breakdown.flat",
                 "x1.40 non-native", "x1.80 Desert", "Road: x0.67",
                 "Water Walk/Fly steps use x1.50", "Creature Speed is not a Movement modifier"):
        require(HERO, text, "Movement tooltip rule breakdown")
    require(GROWTH, '"NH_hero_movement_painted_32"', "hero-development Movement binding")
    if '"NH_hero_movement_32"' in HERO or '"NH_hero_movement_32"' in GROWTH:
        raise AssertionError("hero attribute surfaces must use the replacement Movement art")
    if '"NH_capability_leadership"' in HERO or '"NH_capability_leadership_32"' in HERO:
        raise AssertionError("hero Leadership art must remain separate from creature Leadership Cost art")

    for stem, size in {
        "NH_hero_leadership_24": 24,
        "NH_hero_leadership_44": 44,
        "NH_hero_movement_44": 44,
        "NH_hero_movement_painted_32": 32,
    }.items():
        verify_image(stem, size)

    print("Hero attribute art bindings and resource dimensions passed")


if __name__ == "__main__":
    main()
