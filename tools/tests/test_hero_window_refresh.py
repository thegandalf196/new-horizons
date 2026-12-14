# SPDX-License-Identifier: GPL-2.0-or-later
"""Source checks for hero window construction, refresh and interaction order."""
from pathlib import Path
import unittest


WINDOWS = Path(__file__).resolve().parents[2] / 'client/windows'


def method(file, name):
    source = (WINDOWS / (file + '.cpp')).read_text(encoding='utf-8')
    return source.split('CHeroWindow::' + name + '(', 1)[1].split('\n}', 1)[0]


class HeroWindowRefreshTest(unittest.TestCase):
    def ordered(self, body, *events):
        offset = 0
        for event in events:
            offset = body.index(event, offset) + len(event)

    def test_controls_exist_before_layout_and_initial_refresh(self):
        self.ordered(method('CHeroWindow', 'CHeroWindow'), 'OBJECT_CONSTRUCTION;', 'curHero = hero;',
                     'newHorizonsLayout =', 'statRowLeadership =', 'createHeroControls(hero);',
                     'createHeroAttributes();', 'createHeroSkillSlots(hero);', 'createHeroStatLabels();',
                     'finishHeroLayout();', 'addUsedEvents(KEYBOARD);', 'CHeroWindow::updateArtifacts();')
        self.ordered(method('HeroWindowCommandReadout', 'finishHeroLayout'), 'learnedPerksSummary =',
                     'legacyCommandArea =', 'legacyBoneCollectorImage =', 'if(newHorizonsLayout)',
                     'configureNewHorizonsLayout();', 'learnedPerksSummary->disable();',
                     'legacyCommandArea->disable();', 'legacyBoneCollectorImage->disable();')

    def test_covered_window_does_not_own_drag_cursor(self):
        self.ordered(method('CHeroWindow', 'onScreenResize'), 'restoreLegacyLayout();',
                     'CWindowObject::onScreenResize();', 'if(refresh)', 'refreshHero(isActive());')
        self.assertIn('refreshHero(isActive());', method('HeroWindowCommandReadout', 'refreshCommandPresentation'))
        refresh = method('CHeroWindow', 'refreshHero')
        self.assertEqual(refresh.count('CWindowWithArtifacts::updateArtifacts();'), 1)
        self.assertRegex(refresh, r'if\(refreshArtifactInteraction\)\s+CWindowWithArtifacts::updateArtifacts\(\);')
        self.ordered(refresh, 'OBJECT_CONSTRUCTION;', 'refreshDemonicReserveVisibility();', 'restoreLegacyLayout();',
                     'if(refreshArtifactInteraction)', 'refreshGarrisonAndArtifacts();', 'refreshPrimarySkills();',
                     'refreshSecondarySkills();', 'refreshHeroReadout();', 'refreshLegacyReadouts();',
                     'refreshHeroTooltips();', 'refreshActionButtons();', 'morale->set(', 'luck->set(', 'redraw();')

    def test_perk_row_clears_old_hit_targets_before_binding(self):
        self.ordered(method('CHeroWindow', 'refreshSecondarySkills'), 'secSkillSlider->getValue() * 2',
                     'if(newHorizonsLayout)', 'refreshPerkRow(g, offset);', 'if(curHero->secSkills.size()',
                     'setSkill(SecondarySkill::NONE)', 'continue;', 'setSkillForHero(*curHero, skill, level)')
        self.ordered(method('CHeroWindow', 'refreshPerkRow'), 'cellLabels.at(labelIndex + label)->setText("");',
                     'area->text.clear();', 'area->details.clear();', 'area->hoverText.clear();', 'area->disable();',
                     'provisionalAbilityIcons[g][ability]->disable();', 'if(!learnedSkill || !skillDefinition)',
                     'continue;', 'evaluateSelectionSlot(', 'evaluateTier(', 'setHeroPerkCaptions(',
                     'if(slot.selectedPerk)', 'newHorizonsHybridCapturedPerkIcon(', 'area->enable();')

    def test_learned_skill_click_uses_current_scroll_offset_and_legacy_fallback(self):
        self.ordered(method('CHeroWindowLayout', 'createHeroSkillSlots'), 'setClickPressedCallback([this, i]',
                     'if(!curHero)', 'secSkillSlider->getValue()) * 2', 'skillIndex = i + offset;',
                     'if(skillIndex < curHero->secSkills.size())', 'newHorizonsPerkHelp::skillDefinition(',
                     'createAndPushWindow<NewHorizonsPerkBrowser>(*curHero, skillId);', 'return;',
                     'if(!skillArea.text.empty())', 'LRClickableAreaWTextComp::clickPressed(cursorPosition);')
