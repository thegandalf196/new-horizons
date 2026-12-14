"""Source contracts for the NH recruitment slider, separate from rendered checks."""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def body(source, signature):
    start = source.index("{", source.index(signature))
    depth = 1
    for end in range(start + 1, len(source)):
        depth += (source[end] == "{") - (source[end] == "}")
        if not depth:
            return source[start + 1:end]
    raise AssertionError("Unclosed function " + signature)


class RecruitmentGrowthOption(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tab = read("client/lobby/NewHorizonsOptionsTab.cpp")
        cls.rows = read("client/lobby/NewHorizonsOptionsRows.cpp")
        cls.row = body(cls.tab, "void NewHorizonsOptionsTab::addRecruitmentGrowthRow()")
        cls.extra = read("lib/ExtraOptionsInfo.h")

    def test_three_positions_next_to_neutral_army_size(self):
        self.assertRegex(read("config/gameConfig.json"), r'"recruitmentGrowthPercent"\s*:\s*50\b')
        self.assertIn("RECRUITMENT_GROWTH_CHOICES{50, 75, 100}", self.extra)
        self.assertRegex(self.tab, r"addNeutralArmyRow\(\);\s*addRecruitmentGrowthRow\(\);")
        self.assertIn("addRow<NewHorizonsSliderRow>", self.row)
        self.assertIn("ExtraOptionsInfo::RECRUITMENT_GROWTH_CHOICES.size()", self.row)
        self.assertIn("position < 0 || position >= static_cast<int>(choices.size())", self.row)
        self.assertIn("info.recruitmentGrowthPercent = choices.at(position)", self.row)
        self.assertIn("info.validateRecruitmentGrowth()", self.row)

    def test_host_and_scenario_guards(self):
        gate = body(self.rows, "bool NewHorizonsOptionsRow::canChangeStartOptions()")
        for check in ("ESelectionScreen::newGame", "EStartMode::NEW_GAME", "isHost()", "!GAME->server().battleMode"):
            self.assertIn(check, gate)
        submit = body(self.rows, "void NewHorizonsOptionsRow::submit(")
        self.assertLess(submit.index("canChangeStartOptions()"), submit.index("setExtraOptionsInfo(info)"))
        server = read("server/LobbyExtraOptions.cpp")
        commit = server.index("srv.si->extraOptionsInfo = pack.extraOptionsInfo")
        for check in ("validateRecruitmentGrowth()", "recruitmentGrowthPercent != current.recruitmentGrowthPercent",
                      "EServerState::LOBBY", "EStartMode::NEW_GAME", "!srv.mi->mapHeader->battleOnly",
                      "if(changed && !freshScenario)"):
            self.assertLess(server.index(check), commit)

    def test_defaults_include_the_request_and_accept_old_profiles(self):
        defaults = read("client/lobby/NewHorizonsLobbyDefaults.cpp")
        for check in ("values.recruitmentGrowthPercent = info.recruitmentGrowthPercent",
                      "info.recruitmentGrowthPercent = values.recruitmentGrowthPercent",
                      'readRecruitmentGrowth(stored["recruitmentGrowthPercent"])',
                      'node["recruitmentGrowthPercent"].Integer() = values.recruitmentGrowthPercent.value_or(0)'):
            self.assertIn(check, defaults)
        schema = read("config/schemas/settings.json")
        settings = json.loads("\n".join(line for line in schema.splitlines() if not line.strip().startswith("//")))
        section = settings["properties"]["newHorizons"]["properties"]["lobbyDefaults"]
        self.assertIn("recruitmentGrowthPercent", section["required"])
        option = section["properties"]["recruitmentGrowthPercent"]
        self.assertEqual(option["default"], 0)
        self.assertEqual(option["enum"], [0, 50, 75, 100])

    def test_live_packets_do_not_extend_the_save_layout(self):
        saved = body(self.extra, "void serialize(Handler &h)")
        self.assertNotIn("h & recruitmentGrowthPercent", saved)
        self.assertRegex(saved, r"if\(!h.saving\)\s*recruitmentGrowthPercent.reset\(\)")
        packets = read("lib/networkPacks/PacksForLobby.h")
        self.assertIn("lobbyStartOptions::serializeRequest(h, extraOptionsInfo)", packets)
        self.assertIn("lobbyStartOptions::serializeUpdate(h, state, refreshList)", packets)
        wire = read("lib/networkPacks/LobbyStartOptions.h")
        self.assertIn("h & options.recruitmentGrowthPercent", wire)
        self.assertIn("h & state.si->extraOptionsInfo.recruitmentGrowthPercent", wire)
        self.assertIn("ReplayLog::recordPack(CPackForClient &", read("lib/gameState/ReplayLog.cpp"))

    def test_only_fresh_initialization_changes_the_map_before_creature_creation(self):
        start = read("lib/StartInfo.cpp")
        self.assertIn("copy->extraOptionsInfo.recruitmentGrowthPercent = extraOptionsInfo.recruitmentGrowthPercent", start)
        apply = body(start, "void StartInfo::applyMapStartOptions(")
        self.assertIn("mode == EStartMode::NEW_GAME && !map.battleOnly && extraOptionsInfo.recruitmentGrowthPercent", apply)
        self.assertIn("map.overrideGameSetting(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT", apply)
        init = body(read("lib/gameState/CGameState.cpp"), "void CGameState::init(")
        self.assertEqual(init.count("si->copyForInitialization()"), 2)
        for step in ("initHeroes(", "initTowns(", "initMapObjects("):
            self.assertLess(init.index("scenarioOps->applyMapStartOptions(*map)"), init.index(step))
        load = body(read("lib/gameState/CGameStateMemory.cpp"), "void CGameState::updateOnLoad(")
        self.assertNotIn("overrideGameSetting", load)
        self.assertIn("scenarioOps->extraOptionsInfo.recruitmentGrowthPercent.reset()", load)

    def test_read_only_label_and_original_control_behaviour(self):
        self.assertIn("ESelectionScreen::scenarioInfo", self.row)
        self.assertIn("newHorizonsRecruitmentGrowth::percentage(GAME->interface()->cb->getSettings())", self.row)
        self.assertIn("EStartMode::LOAD_GAME", self.row)
        refresh = body(self.rows, "void NewHorizonsSliderRow::refresh(")
        for action in ("slider->scrollTo(position, false)", "slider->block(!editable)", "slider->setInputEnabled(editable)"):
            self.assertIn(action, refresh)
        self.assertNotIn("setExtraOptionsInfo", refresh)

    def test_untouched_control_names_a_map_authored_rule(self):
        self.assertIn("LIBRARY->mapFormat->isSupported(selected->mapHeader->version)", self.row)
        self.assertIn('getFormatSettings()["creatures"][newHorizonsRecruitmentGrowth::SETTING_KEY]', self.row)
        self.assertIn("mapRule().value_or(newHorizonsRecruitmentGrowth::percentage(*LIBRARY->engineSettings()))", self.row)
        self.assertRegex(self.row, r'mapRule\(\)\s*\? "vcmi.optionsTab.recruitmentGrowth.map" : "vcmi.optionsTab.recruitmentGrowth.default"')

    def test_english_text_and_nominal_panel_bounds(self):
        text = json.loads(read("Mods/vcmi/Content/config/translations/english.json"))
        prefix = "vcmi.optionsTab.recruitmentGrowth."
        for suffix in ("title", "help", "default", "map", "saved"):
            self.assertIn(prefix + suffix, self.row)
            self.assertTrue(text[prefix + suffix])
        self.assertEqual(text[prefix + "title"], "Recruitment growth")
        self.assertIn("rounded up", text[prefix + "help"])
        self.assertIn("If untouched, the map's own rule applies.", text[prefix + "help"])
        self.assertEqual(text[prefix + "default"].count("%d"), 1)
        # Source dimensions only. Native fonts and sprites still require the renderer.
        layout = read("client/lobby/NewHorizonsOptionsTab.h") + self.rows
        constants = {key: int(value) for key, value in re.findall(r"constexpr int (\w+) = (\d+);", layout)}
        y = constants["FIRST_ROW_Y"]
        rows = re.findall(r"(add\w+Row)\(\);", body(self.tab, "void NewHorizonsOptionsTab::buildRows()"))
        self.assertEqual(rows[-1], "addDefaultsRow")
        for name in rows:
            code = body(self.tab, f"void NewHorizonsOptionsTab::{name}()")
            kind = "SLIDER" if "NewHorizonsSliderRow" in code else "TOGGLE"
            height = int(re.search(r"row.helpHeight = (\d+);", code).group(1))
            y += constants[f"NH_ROW_{kind}_HELP_Y"] + height + constants["NH_ROW_SPACING"]
        self.assertLessEqual(y, 574)


if __name__ == "__main__":
    unittest.main()
