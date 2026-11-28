#!/usr/bin/env python3
"""Supplemental selected-art and UI source-routing guard; no rendered/native claim."""
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/tests"))
from nhart_test_resources import open_image

rules = json.loads((ROOT / "config/newHorizonsHeroes.json").read_text())
assert rules["defaultCreatureLineReplacements"] == {
    "core:pasis": "new-horizons:wisp", "core:monere": "new-horizons:wisp"
}
for resource in ("SPRITES/Wisp/icons/wisp-icon-32.png",
                 "SPRITES/WispUpgrade/icons/icon-32x32.png"):
    with open_image(resource) as image:
        assert image.size == (32, 32), (resource, image.size)

# Keep all seven display consumers. The lobby tooltip implementation is split
# from OptionsTab.cpp, whose popup paths must still supply the selected context.
bindings = {
    "client/lobby/OptionsTab.cpp": (
        "createAndPushWindow<CHeroOverview>(helper.playerSettings.hero,",
        "heroStartingPreview(helper.playerSettings.hero, SEL->getMapInfo(), helper.playerSettings.color)",
        "heroStartingPreview(helper.playerSettings.hero, SEL->getMapInfo(), helper.playerSettings.color));\n"
        "\t\t\t\telse\n\t\t\t\t\tENGINE->windows().createAndPushWindow<CPlayerOptionTooltipBox>(helper);",
        "createAndPushWindow<CHeroOverview>(playerSettings.hero,",
        "heroStartingPreview(playerSettings.hero, SEL->getMapInfo(), playerSettings.color)",
        "heroStartingPreview(playerSettings.hero, SEL->getMapInfo(), playerSettings.color));\n"
        "\telse\n\t\tENGINE->windows().createAndPushWindow<CPlayerOptionTooltipBox>(*this);",
    ),
    "client/lobby/OptionsTabTooltip.cpp": (
        "case HERO:\n\t\t\tgenHeroWindow();",
        "void OptionsTab::CPlayerOptionTooltipBox::genHeroWindow()",
        "heroStartingPreview(heroIndex, SEL->getMapInfo(), playerSettings.color)",
        "imageSpeciality = std::make_shared<CAnimImage>(starting.specialty.animation(), starting.specialty.frame(),",
        "labelSpecialityName = std::make_shared<CLabel>",
        "Colors::WHITE, starting.specialty.name)",
    ),
    "client/windows/CHeroOverview.cpp": (
        "starting(std::move(preview))",
        "starting.specialty.name)",
        "imageSpeciality = std::make_shared<CAnimImage>(starting.specialty.animation(), starting.specialty.frame(), r)",
        "labelSpecialityDescription = std::make_shared<CTextBox>(starting.specialty.description,",
    ),
    "client/windows/wiki/WikiHeroContent.cpp": (
        "heroStartingPreview(hero->getId(), nullptr, PlayerColor::NEUTRAL, mapHero)",
        "const std::string specName = starting.specialty.name;",
        "const std::string specDesc = starting.specialty.description;",
        "starting.specialty.animation(), starting.specialty.frame(),",
        "Colors::WHITE, specDesc)",
    ),
    "client/windows/wiki/WikiTownContent.cpp": (
        "const auto specialty = heroStartingPreview(h->getId()).specialty;",
        "specialty.animation(),",
        "specialty.frame(),",
        "specialty.name)",
    ),
    "client/windows/CHeroWindow.cpp": (
        "const auto specialty = heroSpecialtyPresentation(*curHero);",
        "specArea->text = specialty.description;",
        "specImage->setAnimationPath(specialty.animation(), specialty.frame());",
        "heroWindowLabelText::setSpecialtyName(*specName, specialty.name,",
    ),
    "client/windows/CExchangeWindow.cpp": (
        "const auto specialty = heroSpecialtyPresentation(*hero);",
        "specImages[leftRight] = std::make_shared<CAnimImage>(specialty.animation(true), specialty.frame(),",
        "specialtyAreas[b]->text = specialty.description;",
    ),
    "client/windows/CKingdomInterface.cpp": (
        "heroSpecialtyPresentation(*hero).name",
        "heroSpecialtyPresentation(*hero).animation(size == InfoBox::SIZE_SMALL)",
        "heroSpecialtyPresentation(*hero).frame()",
        "text = heroSpecialtyPresentation(*hero).description;",
    ),
    "client/windows/HeroStartingPreview.cpp": (
        "context.development = capturedHero->getPrimaryGrowthRules();",
        "result.specialty = capturedHero ? heroSpecialtyPresentation(*capturedHero)",
        "heroSpecialtyPresentation(prototype, context.development, specialtyTarget, context.magic)",
    ),
    "client/windows/HeroSpecialtyPresentation.h": (
        "newHorizonsHeroes::resolveSpecialtyPresentation(hero, development, magic, target)",
        "heroSpecialtyPresentation(*hero.getHeroType(), hero.getSpecialtyPresentation())",
    ),
    "client/CMakeLists.txt": (
        "lobby/OptionsTabTooltip.cpp",
        "windows/HeroStartingPreview.cpp",
    ),
}


def check_routes(sources):
    for relative, required in bindings.items():
        for binding in required:
            assert binding in sources[relative], (relative, binding)


sources = {relative: (ROOT / relative).read_text() for relative in bindings}
check_routes(sources)
negative_controls = 0
for relative, required in bindings.items():
    for binding in required:
        broken = dict(sources)
        broken[relative] = broken[relative].replace(binding, "")
        try:
            check_routes(broken)
        except AssertionError:
            negative_controls += 1
        else:
            raise AssertionError(("missing UI route/binding accepted", relative, binding))

print("PASS two captured identities, selected 32px icons, seven UI consumers and context routing; "
      f"{negative_controls} missing-binding controls rejected. Source checks only.")
