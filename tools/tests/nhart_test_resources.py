"""Read shipping NHART resources in tests without extracting loose files."""

import base64
from functools import lru_cache
from io import BytesIO
import hashlib
import importlib.util
from PIL import Image
from pathlib import Path, PurePosixPath
import json

ROOT = Path(__file__).resolve().parents[2]
ARCHIVE = ROOT / "Mods/new-horizons/NewHorizons.nhart"
MANIFEST = ROOT / "assets/new-horizons/runtime-art-manifest.json"


def later_art_waves():
    """Explicit additive selection ledger, absent on pre-ledger revisions."""
    path = ROOT / 'assets/new-horizons/runtime-art-additions.json'
    return json.loads(path.read_text(encoding='utf-8'))['waves'] if path.exists() else []


def later_art_resources():
    names = [name for wave in later_art_waves() for name in wave['resources']]
    if len(names) != len(set(names)):
        raise ValueError('Duplicate later-art resource selection')
    return set(names)


class ProjectedEntries(list):
    """Manifest rows of a projection that deliberately omits whole families.

    The released-art bridge projection drops its added families entirely; a later
    wave that replaced one of their rows has nothing to undo in that projection."""

    def __init__(self, rows, omitted_families):
        super().__init__(rows)
        self.omitted_families = frozenset(omitted_families)


def entries_before_wave(entries, waves, index):
    """Undo selected additions/replacements without rewriting historical anchors."""
    omitted = getattr(entries, 'omitted_families', frozenset())
    previous = {row['resource']: row for row in entries}
    if len(previous) != len(entries):
        raise ValueError('Duplicate selected resource')
    from .nhart_governor_history import governor_boundary, remove_governor_icons
    for position in reversed(range(index, len(waves))):
        wave = waves[position]
        if position + 1 < len(waves) and governor_boundary(wave, waves[position + 1]):
            remove_governor_icons(previous)
        for row in wave.get('retiredEntries', []):
            if row['resource'] in previous:
                raise ValueError('Retired resource is still selected')
            previous[row['resource']] = row
        for replacement in wave.get('replacedEntries', []):
            old, current = replacement['previous'], replacement['current']
            name = current['resource']
            if name not in previous and old['family'] in omitted and current['family'] == old['family']:
                continue
            if old['resource'] != name or previous.get(name) != current or name in wave['resources']:
                raise ValueError('Broken resource replacement history')
            previous[name] = old
        for name in wave['resources']:
            if name not in previous:
                raise ValueError('Missing added resource in history')
            del previous[name]
    return list(previous.values())


def resource_before_wave(name, waves, index, reader=None):
    """Reconstruct a descriptor's exact old bytes from a reversible append.

    A resource retired by a later wave has no shipped payload: return None and
    let the caller prove the row from the retirement record instead."""
    if any(row['resource'] == name for wave in waves[index:] for row in wave.get('retiredEntries', [])):
        return None
    payload = (reader or read_resource)(name)
    proven = None  # A typed-proof replacement stands for this row; its pixels are not reconstructed.
    for wave in reversed(waves[index:]):
        for replacement in reversed(wave.get('replacedEntries', [])):
            current, old = replacement['current'], replacement['previous']
            if current['resource'] != name:
                continue
            if old['resource'] != name or (proven != current and (
                    len(payload) != current['size'] or hashlib.sha256(payload).hexdigest() != current['sha256'])):
                raise ValueError('Current replacement payload mismatch')
            proven = None
            if 'plasmaPaletteImport' in wave:
                if (name not in {'SPRITES/avwattak.json', 'SPRITES/cprsmall.json', 'SPRITES/twcrport.json'}
                        or set(replacement) != {'previous', 'current', 'previousJson'}):
                    raise ValueError('Unexpected Plasma descriptor replacement')
                payload = replacement['previousJson'].encode()
                if (len(payload), hashlib.sha256(payload).hexdigest()) != (old['size'], old['sha256']):
                    raise ValueError('Historical Plasma descriptor changed')
                continue
            if 'magiSmallIconCrop' in wave:
                payload = base64.b64decode(replacement['previousPng'])
                if (len(payload), hashlib.sha256(payload).hexdigest()) != (old['size'], old['sha256']):
                    raise ValueError('Historical Magi icon changed')
                continue
            if 'cabirBreathingArtwork' in wave:
                from .nhart_cabir_breathing import historical_payload as still_payload
                payload = still_payload(replacement, payload)
                continue
            if 'waterIceRestoration' in wave:
                from .nhart_water_ice_restoration import historical_payload
                payload = historical_payload(wave, replacement, payload)
                continue
            if 'statusIconRepaint' in wave:
                from .nhart_status_icon_repaint import historical_payload as repaint_payload
                payload = repaint_payload(wave, replacement, payload)
                continue
            if 'flatInterfaceRepaint' in wave:
                from .nhart_flat_interface_repaint import historical_payload as flat_payload
                payload = flat_payload(wave, replacement, payload)
                continue
            if 'academyTownAnimation' in wave:
                from .nhart_academy_town_animation import historical_payload as town_payload
                payload = town_payload(wave, replacement, payload)
                continue
            if 'academyTownAnimationMasks' in wave:
                from .nhart_academy_town_masks import historical_payload as mask_payload
                payload = mask_payload(wave, replacement, payload)
                continue
            if 'academyHallIcons' in wave:
                from .nhart_academy_hall_icons import historical_payload as hall_payload
                payload = hall_payload(wave, replacement, payload)
                continue
            if 'heroPortraitRepaint' in wave:
                from .nhart_hero_portrait_repaint import historical_payload as portrait_payload
                payload = portrait_payload(wave, replacement, payload)
                continue
            if 'supportEquipmentCartRework' in wave:
                from .nhart_support_cart_rework import historical_payload as cart_payload
                payload = cart_payload(wave, replacement, payload)
                continue
            if 'heroPortraitDetailPass' in wave:
                from .nhart_hero_portrait_detail import historical_payload as detail_payload
                payload, proven = detail_payload(wave, replacement, payload), old
                continue
            if 'heroPortraitColourGrade' in wave:
                from .nhart_hero_portrait_grade import historical_payload as grade_payload, is_artwork_replacement
                # Conflux approval rows keep their bytes: only new artwork stands on a typed proof.
                payload = grade_payload(wave, replacement, payload)
                proven = old if is_artwork_replacement(replacement) else None
                continue
            if not name.endswith('.json') or set(replacement) != {'previous', 'current', 'removeAppendedSequence'}:
                raise ValueError('Unsupported reversible resource change')
            descriptor = json.loads(payload)
            sequences = descriptor.get('sequences', [])
            added = replacement['removeAppendedSequence']
            if not sequences or sequences[-1] != added or any(row.get('group') == added['group'] for row in sequences[:-1]):
                raise ValueError('Appended sequence does not match history')
            sequences.pop()
            payload = (json.dumps(descriptor, indent=2) + '\n').encode()
            if len(payload) != old['size'] or hashlib.sha256(payload).hexdigest() != old['sha256']:
                raise ValueError('Historical replacement payload mismatch')
    return payload

_spec = importlib.util.spec_from_file_location("nhart_test_reader", ROOT / "tools/nhart.py")
_reader = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_reader)


@lru_cache(maxsize=1)
def verified_index():
    """Hash and inventory-check the shipping archive once per test process."""
    result = _reader.verify(ARCHIVE, MANIFEST)
    return {row["resource"]: row for row in result["entries"] if row["resource"] != _reader.MANIFEST}


def resource_names(prefix=""):
    return {name for name in verified_index() if name.startswith(prefix)}


@lru_cache(maxsize=None)
def read_resource(name):
    row = verified_index()[name]
    with ARCHIVE.open("rb") as stream:
        stream.seek(row["offset"])
        payload = stream.read(row["size"])
    if len(payload) != row["size"] or hashlib.sha256(payload).hexdigest() != row["sha256"]:
        raise ValueError("Shipping NHART changed after verification")
    return payload


def open_image(name):
    """Decode verified shipping bytes, without a filesystem art fallback."""
    image = Image.open(BytesIO(read_resource(name)))
    image.load()
    return image


class ArtPath:
    """Small read-only path facade for existing payload-oriented assertions."""

    def __init__(self, resource="SPRITES"):
        self.resource = str(resource).rstrip("/")

    def __truediv__(self, component):
        return ArtPath(self.resource + "/" + PurePosixPath(component).as_posix())

    def is_file(self):
        return self.resource in verified_index()

    def read_bytes(self):
        return read_resource(self.resource)

    def read_text(self, encoding="utf-8"):
        return self.read_bytes().decode(encoding)

    @property
    def name(self):
        return PurePosixPath(self.resource).name

    @property
    def stem(self):
        return PurePosixPath(self.resource).stem

    def with_suffix(self, suffix):
        return ArtPath(PurePosixPath(self.resource).with_suffix(suffix))

    def open_image(self):
        return open_image(self.resource)

    def glob(self, pattern):
        prefix = self.resource + "/"
        return [ArtPath(name) for name in sorted(resource_names(prefix))
                if "/" not in name[len(prefix):] and PurePosixPath(name[len(prefix):]).match(pattern)]

    def __str__(self):
        return "NHART:" + self.resource
