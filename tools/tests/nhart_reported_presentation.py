"""Validate the selected adventure map frames and Terek's two native specialty icons."""
import hashlib
import json
from io import BytesIO
from PIL import Image


def validate_reported_presentation(wave, read_resource):
    canonical = json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(canonical).hexdigest() != '3fc2d238409acb4f0b045507fa569623f3427e97e9fecd2b4ea3ecf781df6a90':
        raise ValueError('Magi map and Terek specialty selection changed')

    for alias, form in [('AVWmage0', 'magi'), ('AVWmagx0', 'archmagi')]:
        base = 'magi-vcmi-complete/map/' + form + '/'
        frames = [f'{number:03d}.png' for number in range(30)]
        descriptor = json.loads(read_resource('SPRITES/' + alias + '.json'))
        if descriptor != {'basepath': base, 'sequences': [{'group': 0, 'frames': frames, 'generateShadow': 0}]}:
            raise ValueError('Incorrect adventure animation for ' + form)
        for file in frames:
            with Image.open(BytesIO(read_resource('SPRITES/' + base + file))) as image:
                if image.size != (64, 64) or not image.convert('RGBA').getchannel('A').getbbox():
                    raise ValueError('Missing 64x64 visible map sprite for ' + base + file)

    stem = 'newHorizons/heroSpecialties/TerekMensSanaInCorporeSano/'
    for size in (32, 44):
        source = stem + f'icon-{size}.png'
        descriptor = json.loads(read_resource('SPRITES/' + stem + str(size) + '.json'))
        if descriptor != {'images': [{'group': 0, 'frame': 0, 'file': source}]}:
            raise ValueError('Incorrect Terek specialty descriptor at ' + str(size))
        with Image.open(BytesIO(read_resource('SPRITES/' + source))) as image:
            if image.size != (size, size) or len(image.convert('RGB').getcolors(size * size)) < 100:
                raise ValueError('Missing native Terek specialty artwork at ' + str(size))
