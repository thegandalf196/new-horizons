#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent-authored presentation data shape; not loading/GUI acceptance."""
import copy
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

if __package__:
    from .test_new_horizons_content import ROOT, load
else:
    from test_new_horizons_content import ROOT, load


class ConvenienceDataTest(unittest.TestCase):
    def test_adaptive_hero_lists_reserve_native_overflow_controls(self):
        layout = load('Mods/new-horizons/Content/config/widgets/adventureMap.json')
        containers = [container for container in layout['items']
                      if any(item.get('type') == 'adventureMapHeroList'
                             for item in container.get('items', []))]
        branches = (
            ('listContainerSmall', {'heightMax': 664}, 196, 193, 5),
            ('nhListContainer665', {'heightMin': 664, 'heightMax': 665}, 259, 257, 7),
            ('listContainerLarge', {'heightMin': 665}, 260, 257, 7),
        )
        self.assertEqual([container['name'] for container in containers],
                         [branch[0] for branch in branches])
        for container, (name, gates, panel_height, height, count) in zip(containers, branches):
            with self.subTest(branch=name):
                self.assertEqual(container['exists'], gates)
                self.assertEqual(container['hideWhen'], 'worldViewMode')
                self.assertEqual(container['area'], {
                    'top': 196, 'right': 0, 'width': 193, 'height': panel_height,
                })
                heroes = [item for item in container['items']
                          if item.get('type') == 'adventureMapHeroList']
                self.assertEqual(len(heroes), 1)
                hero = heroes[0]
                self.assertEqual(set(hero), {
                    'type', 'name', 'area', 'scrollUp', 'scrollDown',
                    'item', 'itemsOffset', 'itemsCount',
                })
                self.assertEqual(hero['name'], 'heroList')
                self.assertEqual(hero['area'], {
                    'top': 0, 'right': 125, 'width': 68, 'height': height,
                })
                self.assertEqual(hero['item'], {
                    'top': 16, 'left': 3, 'width': 62, 'height': 32,
                })
                self.assertEqual(hero['itemsOffset'], {'x': 0, 'y': 32})
                self.assertEqual(hero['itemsCount'], count)
                for direction, edge, image, help_id in (
                    ('Up', 'top', 'IAM012.DEF', 'core.help.303'),
                    ('Down', 'bottom', 'IAM013.DEF', 'core.help.304'),
                ):
                    self.assertEqual(hero['scroll' + direction], {
                        'type': 'adventureMapButton', 'name': 'heroListScroll' + direction,
                        'image': image, 'help': help_id,
                        'area': {edge: 0, 'left': 2, 'width': 64, 'height': 16},
                    })
                # Protect space for actual native controls, not scaled portraits
                # or arrows laid over the first/last hero. This is data coverage;
                # real disabled states and scrolling still require the renderer.
                self.assertGreaterEqual(hero['item']['top'], hero['scrollUp']['area']['height'])
                last_bottom = (hero['item']['top'] + (count - 1) * hero['itemsOffset']['y']
                               + hero['item']['height'])
                self.assertLessEqual(last_bottom, height - hero['scrollDown']['area']['height'])
                self.assertEqual(height - hero['scrollDown']['area']['height'] - last_bottom, 1)

    def test_info_box_grows_only_into_free_space(self):
        layout = load('Mods/new-horizons/Content/config/widgets/adventureMap.json')['items']
        header = (ROOT / 'client/adventureMap/InfoBarLayout.h').read_text(encoding='utf-8')
        constant = lambda name: int(re.search(name + r' = (\d+);', header).group(1))
        container = next(item for item in layout if item.get('name') == 'adventureInfobarContainer')
        frame, box = container['items']
        area = container['area']
        height_min = box['experienceRow']['heightMin']
        for height in [height_min + 1, 720, 768, 800, 899, 900, 1080, 1440]:
            with self.subTest(height=height):
                top = height - area['height'] - constant('ROW_HEIGHT')
                for item in layout:
                    exists = item.get('exists', {})
                    if item is container or item.get('tournamentOnly') or item.get('hideWhen') != 'worldViewMode' or 'height' not in item['area']:
                        continue
                    if exists.get('heightMin', 0) >= height or exists.get('heightMax', height) < height:
                        continue
                    self.assertLessEqual(item['area']['top'] + item['area']['height'], top, item['name'])

        # The grown frame is drawn over this picture, so the code must know where the box stands on it.
        self.assertEqual(frame['image'], 'AdvMap.pcx')
        self.assertEqual(area['width'], constant('FRAME_WIDTH'))
        self.assertEqual(800 - frame['sourceArea']['right'] - frame['sourceArea']['width'], constant('FRAME_LEFT'))
        self.assertEqual(600 - frame['sourceArea']['bottom'] - frame['sourceArea']['height'], constant('FRAME_TOP'))
        info_bar = (ROOT / 'client/adventureMap/CInfoBar.h').read_text(encoding='utf-8')
        offset = [int(re.search('offset_' + axis + r' = (\d+);', info_bar).group(1)) for axis in 'xy']
        on_frame = re.search(r'PICTURE_ON_FRAME\((\d+), (\d+)\)', header).groups()
        self.assertEqual([int(value) for value in on_frame], [
            area['width'] - box['area']['right'] - box['area']['width'] + offset[0],
            area['height'] - box['area']['bottom'] - box['area']['height'] + offset[1],
        ])

    def test_tournament_score_stands_between_the_lists_and_the_grown_info_box(self):
        layout = load('Mods/new-horizons/Content/config/widgets/adventureMap.json')['items']
        additions = load('Mods/new-horizons/Content/config/widgets/nhConvenience.json')['items']
        header = (ROOT / 'client/adventureMap/InfoBarLayout.h').read_text(encoding='utf-8')
        row = int(re.search(r'ROW_HEIGHT = (\d+);', header).group(1))
        box = next(item for item in layout if item.get('name') == 'adventureInfobarContainer')
        self.assertEqual({item['hideWhen'] for item in layout if item.get('tournamentOnly')}, {'worldViewMode'})

        def present(item, height):
            exists = item.get('exists', {})
            return exists.get('heightMin', 0) < height <= exists.get('heightMax', height)

        for height in [600, 719, 720, 721, 722, 723, 768, 899, 900, 942, 943, 1080, 1440]:
            with self.subTest(height=height):
                tournament = [item for item in layout if item.get('tournamentOnly') and present(item, height)]
                panels = [item for item in tournament if item['items'][0]['type'] == 'adventureTournamentCounter']
                self.assertEqual(len(panels), int(720 <= height < 900 or height > 942))
                if not panels:
                    self.assertEqual(tournament, [])
                    continue
                self.assertGreater(layout.index(panels[0]), layout.index(box))
                self.assertEqual(panels[0]['area']['bottom'], box['area']['height'])
                self.assertEqual(panels[0]['area']['height'] - row, 38)
                top = min(height - item['area']['bottom'] - item['area']['height'] for item in tournament)
                for item in layout + additions:
                    if item.get('tournamentOnly') or item.get('hideWhen') != 'worldViewMode' \
                            or not present(item, height) or not {'top', 'height'} <= set(item['area']):
                        continue
                    self.assertLessEqual(item['area']['top'] + item['area']['height'], top, item['name'])

    def test_adaptive_layout_owns_two_namespaced_existing_actions_per_visible_branch(self):
        fragment = load('Mods/new-horizons/Content/config/widgets/nhConvenience.json')
        self.assertEqual(set(fragment), {'items'})
        self.assertEqual(len(fragment['items']), 3)

        layout = load('Mods/new-horizons/Content/config/widgets/adventureMap.json')
        containers = [container for container in layout['items']
                      if any(item.get('name') == 'nhButtonQuickSave'
                             for item in container.get('items', []))]
        self.assertEqual([container['name'] for container in containers],
                         ['buttonsContainer4', 'buttonsContainer5'])
        self.assertEqual(containers[0]['exists'], {'heightMin': 664, 'heightMax': 899})
        self.assertEqual(containers[1]['exists'], {'heightMin': 899})
        expected_images = (
            ['NH_qsave_32', 'NH_qload_32'],
            ['NH_qsave_64x32', 'NH_qload_64x32'],
        )
        expected_areas = (
            [
                {'top': 160, 'left': 0, 'width': 32, 'height': 32},
                {'top': 160, 'left': 32, 'width': 32, 'height': 32},
            ],
            [
                {'top': 64, 'left': 0, 'width': 64, 'height': 32},
                {'top': 96, 'left': 0, 'width': 64, 'height': 32},
            ],
        )
        for index, container in enumerate(containers):
            self.assertEqual(container['hideWhen'], 'worldViewMode')
            buttons = [item for item in container['items']
                       if item.get('name') in {'nhButtonQuickSave', 'nhButtonQuickLoad'}]
            self.assertEqual(len(buttons), 2)
            self.assertEqual([button['hotkey'] for button in buttons],
                             ['adventureQuickSave', 'adventureQuickLoad'])
            self.assertEqual([button['image'] for button in buttons], expected_images[index])
            self.assertEqual([button['area'] for button in buttons], expected_areas[index])
            self.assertEqual([button['help'] for button in buttons],
                             ['vcmi.adventureMap.quickSave', 'vcmi.adventureMap.quickLoad'])
            self.assertTrue(all(not button['playerColored'] for button in buttons))

    def test_reporter_does_not_cover_end_turn_or_other_native_controls(self):
        layout = load('Mods/new-horizons/Content/config/widgets/adventureMap.json')
        fragment = load('Mods/new-horizons/Content/config/widgets/nhConvenience.json')

        def visible(item, height):
            gates = item.get('exists', {})
            return (height > gates.get('heightMin', -1)
                    and height <= gates.get('heightMax', 10000))

        def bounds(area, parent):
            x, y, w, h = parent
            width = area.get('width', w - area.get('left', 0) - area.get('right', 0))
            height = area.get('height', h - area.get('top', 0) - area.get('bottom', 0))
            return (x + area.get('left', w - area.get('right', 0) - width),
                    y + area.get('top', h - area.get('bottom', 0) - height), width, height)

        def controls(items, parent, height):
            result = []
            for item in items:
                if not visible(item, height):
                    continue
                rect = bounds(item.get('area', {}), parent)
                if item['type'] == 'adventureMapButton':
                    result.append((item, rect))
                elif item['type'] == 'adventureMapContainer':
                    result.extend(controls(item['items'], rect, height))
            return result

        for height in range(600, 1201):
            with self.subTest(height=height):
                base = controls(layout['items'], (0, 0, 1280, height), height)
                reporters = controls(fragment['items'], (0, 0, 1280, height), height)
                self.assertEqual(len(reporters), int(height > 631))
                end_turn = [(item, rect) for item, rect in base if item.get('name') == 'buttonEndTurn']
                self.assertEqual(len(end_turn), 1)
                self.assertEqual(end_turn[0][0]['hotkey'], 'adventureEndTurn')
                for item, (x, y, w, h) in reporters:
                    self.assertEqual(item['callback'], 'reportBug')
                    self.assertNotIn('hotkey', item)
                    self.assertLessEqual(y + h, height - 210)  # Do not cover the info panel either.
                    for other, (ox, oy, ow, oh) in base:
                        overlaps = x < ox + ow and ox < x + w and y < oy + oh and oy < y + h
                        self.assertFalse(overlaps, (height, other.get('name')))

    def test_bonus_patches_change_only_icons_and_explicit_siege_text(self):
        patches = load('config/newHorizonsConvenienceBonuses.json')
        expected = {'UNDEAD': 'undead', 'FLYING': 'flying', 'SHOOTER': 'shooter',
                    'SIEGE_WEAPON': 'siege', 'BLOCKS_RETALIATION': 'noRetaliation',
                    'UNLIMITED_RETALIATIONS': 'unlimitedRetaliations',
                    'TWO_HEX_ATTACK_BREATH': 'breath', 'ATTACKS_ALL_ADJACENT': 'adjacent',
                    'MAGIC_RESISTANCE': 'resistance', 'HP_REGENERATION': 'regeneration'}
        self.assertEqual(set(patches), {'core:' + key for key in expected})
        core = load('config/bonuses.json')
        for key, stem in expected.items():
            self.assertIn(key, core)
            patch = patches['core:' + key]
            expected_patch = {'graphics': {'icon': 'NH_status_' + stem + '_50'}}
            if key == 'SIEGE_WEAPON':
                expected_patch['description'] = '{Siege Weapon}\nThis unit has the siege-weapon trait.'
            self.assertEqual(patch, expected_patch)
            # Model the intended additive overlay; actual engine merge needs its
            # separate native gate, not an inference from this Python check.
            merged = copy.deepcopy(core[key])
            merged.setdefault('graphics', {}).update(patch['graphics'])
            for field, value in core[key].items():
                if field != 'graphics':
                    self.assertEqual(merged[field], value)
        self.assertTrue(core['UNDEAD']['creatureNature'])
        self.assertNotIn('core:SPELL_IMMUNITY', patches)
        self.assertNotIn('core:NO_RETALIATION', patches)  # Temporary inability, not Vampire/Naga trait.

    def test_preview_generator_preserves_rules_and_live_module(self):
        live = ROOT / 'Mods/new-horizons/mod.json'
        before = live.read_bytes()
        script = ROOT / 'tools/update-new-horizons-convenience.py'
        (ROOT / 'build').mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / 'build') as temporary:
            output = Path(temporary) / 'mod.json'
            command = [sys.executable, str(script), '--output', str(output)]
            subprocess.run(command, check=True, capture_output=True)
            metadata = json.loads(output.read_text())
            self.assertEqual(metadata['version'], '0.5.1')
            # The presentation preview keeps its historical identity while
            # inheriting the live edition's settings and packaged art mounts.
            self.assertEqual(metadata['settings'], json.loads(before)['settings'])
            self.assertNotEqual(output.read_bytes(), before)
            self.assertEqual(metadata['bonuses'], load('config/newHorizonsConvenienceBonuses.json'))
            self.assertEqual(metadata['filesystem'], json.loads(before)['filesystem'])
            self.assertEqual(metadata['settings']['heroes']['newHorizonsMasteries'],
                             load('config/newHorizonsMasteries.json'))
            subprocess.run(command + ['--check'], check=True, capture_output=True)
            self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
        self.assertNotEqual(subprocess.run([sys.executable, str(script), '--output', str(live)],
                                          capture_output=True).returncode, 0)
        self.assertEqual(live.read_bytes(), before)


if __name__ == '__main__':
    unittest.main()
