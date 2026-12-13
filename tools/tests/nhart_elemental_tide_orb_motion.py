"""Elemental Tides orb motion sheets (2026-12-13), added as new NHART resources.

The owner asked for the orb itself to swirl instead of an overlaid spiral, and
for it to materialise instead of popping in. Each selected orb gets one
pre-rendered sheet of 64x64 frames: row 0 is a seamless idle loop of the orb's
own painted contents circulating inside the fixed glass sphere, row 1 the
scale-in played when the orb appears. The frames are derived from the selected
orb masters without repainting, so every idle frame keeps the selected still
orb's exact alpha channel. The wave replaces no earlier NHART row, and the
still orbs stay as the fallback. The exact selection record pins hashes,
masters and approval; config/widgets/elementalTides.json binds the sheets.
"""
import hashlib
import importlib.util
import json
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/elemental-tide-orb-motion-selection.json'
SELECTION_SHA256 = '0488573d972d9c182c39c2a44bded44db278de4828a5b6469bcec0f39334b15c'
WAVE_SHA256 = 'ef422c86699b690c5338a9e5fc53a23b7d7570cfbdec23293e2d3ac8a574d042'
CONFIG = 'config/widgets/elementalTides.json'
TIDES = ('fire', 'air', 'water', 'earth')
FAMILY = 'elemental-tide-orb-motion'
SOURCE_STEM = 'Mods/new-horizons/Images/'
FRAME = 64


def sheet(tide):
    return 'SPRITES/NH_battle_elemental_tide_orb_%s_swirl.png' % tide


def still(tide):
    return 'SPRITES/NH_battle_elemental_tide_orb_%s.png' % tide


def orb_motion_wave(waves):
    matches = [wave for wave in waves if 'elementalTideOrbMotion' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Elemental Tides orb motion wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Elemental Tides orb motion wave changed')
    return matches[0]


def validate_binding(config_text=None):
    """The client plays exactly the packed layout: frame counts, frame size and the four stems."""
    config = json.loads((ROOT / CONFIG).read_text() if config_text is None else config_text)
    layout = json.loads((ROOT / SELECTION).read_text())['layout']
    swirl = config['swirl']
    if (config['orbSize'] != FRAME or layout['frame'] != [FRAME, FRAME]
            or (swirl['idleFrames'], swirl['enterFrames']) != (layout['idleFrames'], layout['enterFrames'])
            or any(not 0 < swirl[key] <= 5000 for key in ('frameMs', 'delayMs', 'enterMs', 'leaveMs'))):
        raise ValueError('Elemental Tides orb motion layout is not the packed layout')
    for tide in TIDES:
        row = config['tides'][tide]
        if 'SPRITES/' + row['swirl'] + '.png' != sheet(tide) or 'SPRITES/' + row['orb'] + '.png' != still(tide):
            raise ValueError('Elemental Tides orb motion sheet is not bound to its tide')
    return swirl


def _key_colour_problems(data):
    spec = importlib.util.spec_from_file_location('nhart_key_colours', ROOT / 'tools/check_nhart_key_colours.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.key_colour_problems(data)


def _frames(data, layout):
    with Image.open(BytesIO(data)) as image:
        image.load()
        columns = max(layout['idleFrames'], layout['enterFrames'])
        if (image.mode, image.size, image.info) != ('RGBA', (columns * FRAME, 2 * FRAME), {}):
            raise ValueError('Elemental Tides orb motion sheet canvas changed')
        cut = lambda column, row: image.crop((column * FRAME, row * FRAME, (column + 1) * FRAME, (row + 1) * FRAME))
        return ([cut(index, 0) for index in range(layout['idleFrames'])],
                [cut(index, 1) for index in range(layout['enterFrames'])])


def _check_motion(data, still_data, layout):
    """Motion of the selected orb, not a repaint: same silhouette, a real loop, an entrance that lands on it."""
    idle, enter = _frames(data, layout)
    with Image.open(BytesIO(still_data)) as image:
        still_alpha = image.convert('RGBA').getchannel('A')
    if any(frame.getchannel('A').tobytes() != still_alpha.tobytes() for frame in idle):
        raise ValueError('Elemental Tides idle frame changed the selected orb silhouette')
    steps = [sum(ImageChops.difference(idle[index].convert('RGB'), idle[(index + 1) % len(idle)].convert('RGB'))
                 .convert('L').histogram()[8:]) for index in range(len(idle))]
    if min(steps) == 0 or max(steps) > 2 * min(steps):
        raise ValueError('Elemental Tides idle loop stalls or jumps')
    if enter[-1].tobytes() != idle[-1].tobytes():
        raise ValueError('Elemental Tides entrance does not land on the idle loop')
    widths = [frame.getchannel('A').getbbox()[2] - frame.getchannel('A').getbbox()[0] for frame in enter]
    if widths[0] * 2 > widths[-1] * 1.4 or any(later < earlier - 2 for earlier, later in zip(widths, widths[1:])):
        raise ValueError('Elemental Tides entrance does not scale in')
    if _key_colour_problems(data):
        raise ValueError('Elemental Tides orb motion sheet uses a renderer key colour')


def validate_orb_motion(wave, entries, reader):
    orb_motion_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Elemental Tides orb motion provenance changed')
    record = json.loads(payload)
    lookup = {row['resource']: row for row in entries}
    names = [sheet(tide) for tide in TIDES]
    rows = [{'id': tide, 'resources': [sheet(tide)], 'family': FAMILY, 'selectionRecordSha256': SELECTION_SHA256}
            for tide in TIDES]
    if (wave['resources'] != names or wave['elementalTideOrbMotion'] != rows or wave['perks'] or wave['statuses']
            or wave.get('replacedEntries') or wave['entryCount'] != wave['baselineCount'] + len(names)
            or wave['approval'] != record['approval'] or 'not Final' not in record['approval']
            or record['selectedOn'] != '2026-12-13' or not record['selectedBy'].startswith('owner')
            or record['selection'] == record['approval'] or [row['tide'] for row in record['sheets']] != list(TIDES)
            or sorted(row['resource'] for row in entries if row.get('family') == FAMILY) != sorted(names)):
        raise ValueError('Incomplete Elemental Tides orb motion set')
    for row in record['sheets']:
        name = sheet(row['tide'])
        meta = lookup.get(name, {})
        data = reader(name)
        base = lookup.get(still(row['tide']), {})
        if (row['resource'] != name or hashlib.sha256(data).hexdigest() != row['sha256'] or meta.get('sha256') != row['sha256']
                or meta.get('size') != len(data) or row['size'] != len(data) or meta.get('family') != FAMILY
                or (meta.get('selection'), meta.get('approval'), meta.get('origin'))
                != (record['selection'], record['approval'], row['origin'])
                or meta.get('source') != SOURCE_STEM + name.split('/', 1)[1]
                or row['stillResource'] != still(row['tide']) or base.get('sha256') != row['stillSha256']
                or row['mode'] != 'RGBA'):
            raise ValueError('Elemental Tides orb motion bytes or provenance changed')
        _check_motion(data, reader(still(row['tide'])), record['layout'])
