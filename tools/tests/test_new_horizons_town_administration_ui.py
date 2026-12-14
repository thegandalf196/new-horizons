"""Town economy routing and accepted-state readback stay presentation-only."""
from pathlib import Path
import unittest
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from import_new_horizons_spell_art import parse_jsonc


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class TownAdministrationUITest(unittest.TestCase):
    def test_income_click_keeps_market_and_administration_separate(self):
        source = read("client/windows/TownEstateUI.cpp")
        castle = read("client/windows/CCastleInterface.cpp")
        market = castle.split("fastMarket = std::make_shared<LRClickableArea>", 1)[1].split("fastAdministration =", 1)[0]
        self.assertIn("town->getOwner() == GAME->interface()->playerID && GAME->interface()->makingTurn", market)
        self.assertIn("builds->enterAnyMarket();", market)
        self.assertIn("CRClickPopup::createAndPush(townEstateUI::incomeHelp(*town));", market)
        self.assertNotIn("showAdministration", market)
        self.assertIn("getTownsInfo(true)", source)
        self.assertIn("fastAdministration = townEstateUI::createGovernorAccess(*town,", castle)
        self.assertIn("townEstateUI::showAdministration(*town);", source)
        admin = source.split("void showAdministration(", 1)[1].split("\n}", 1)[0]
        self.assertIn("town.getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn", admin)
        self.assertIn("!newHorizonsEstates::stewardsAvailable(*town.cb)", admin)
        self.assertIn("createAndPushWindow<CGovernorProjectWindow>", admin)
        self.assertIn("showStewards(town.id);", admin)
        self.assertNotIn("enterAnyMarket", admin)
        self.assertNotIn("TownIncomeMenu", source)

    def test_shortcut_and_cancel_do_not_confirm_an_appointment(self):
        bindings = parse_jsonc(read("config/keyBindingsConfig.json"))
        self.assertEqual(bindings["keyboard"]["townOpenAdministration"], "S")
        self.assertIn('"townOpenAdministration", EShortcut::TOWN_OPEN_ADMINISTRATION',
                      read("client/gui/ShortcutHandler.cpp"))
        source = read("client/windows/TownEstateUI.cpp")
        castle = read("client/windows/CCastleInterface.cpp")
        shortcut = castle.split("case EShortcut::TOWN_OPEN_ADMINISTRATION:", 1)[1].split("break;", 1)[0]
        self.assertEqual(shortcut.strip(), "townEstateUI::showAdministration(*town);")
        appointment = source.split("void showStewards(", 1)[1].split("\n}", 1)[0]
        self.assertIn("std::make_shared<CObjectListWindow>", appointment)
        self.assertIn("std::move(select)", appointment)
        self.assertNotIn("onExit", appointment)
        self.assertLess(appointment.index("if(index < 0 || static_cast<size_t>(index) >= candidates.size())"),
                        appointment.index("const auto selected = candidates[index];"))
        self.assertIn("if(governorRules && selected == ObjectInstanceID::NONE)", appointment)
        self.assertIn("[callback, townID, selected] { callback->assignTownSteward(townID, selected); }, nullptr)", appointment)
        self.assertEqual(appointment.count("callback->assignTownSteward(townID, selected);"), 2)
        objects = read("client/windows/GUIClasses.cpp")
        self.assertIn("std::bind(&CObjectListWindow::exitPressed, this), EShortcut::GLOBAL_CANCEL", objects)
        cancel = objects.split("void CObjectListWindow::exitPressed()", 1)[1].split("\n}", 1)[0]
        self.assertIn("toCall = onExit", cancel)
        self.assertIn("close();", cancel)
        self.assertNotIn("onSelect", cancel)
        confirm = objects.split("void CObjectListWindow::elementSelected()", 1)[1].split("\n}", 1)[0]
        self.assertIn("toCall = onSelect", confirm)
        self.assertLess(confirm.index("close();"), confirm.index("toCall(where);"))

    def test_gold_refresh_follows_replicated_state_without_payment(self):
        source = read("client/EstatesNetPacks.cpp")
        self.assertLess(source.index('visitSetResources(notification);'), source.index('window->refreshIncome();'))
        self.assertIn('window->town->getOwner() == pack.owner', source)
        self.assertIn('settings["session"]["headless"].Bool()', source)
        ui = read("client/windows/TownEstateUI.cpp")
        refresh = ui[ui.index('void CCastleInterface::refreshIncome()'):]
        self.assertIn('town->dailyIncome()[EGameResID::GOLD]', refresh)
        self.assertIn('redraw();', refresh)
        for mutation in ('giveResource', 'setResource', 'sendAndApply', 'addResource'):
            self.assertNotIn(mutation, refresh)
