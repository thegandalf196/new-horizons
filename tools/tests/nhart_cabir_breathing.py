"""Exact earlier Cabir animations, from before the standing loop had more than one frame."""
import hashlib
import json

HOLDING = 2
STILL = ['idle/frame-00.png']
BREATHING = STILL + [f'breathing-v1/frame-{frame:02d}.png' for frame in range(1, 8)]
ANIMATIONS = {'SPRITES/NH_CabirCompleteHandoff.json', 'SPRITES/NH_CabirMasterCompleteHandoff.json'}


def historical_payload(replacement, payload):
    """Return the descriptor with its single standing frame, proven by the recorded hash."""
    old = replacement['previous']
    if (old['resource'] not in ANIMATIONS or set(replacement) != {'previous', 'current', 'restoreSequenceFrames'}
            or replacement['restoreSequenceFrames'] != {'group': HOLDING, 'frames': STILL}):
        raise ValueError('Unexpected Cabir animation replacement')
    descriptor = json.loads(payload)
    holding = [row for row in descriptor['sequences'] if row['group'] == HOLDING]
    if len(holding) != 1 or holding[0]['frames'] != BREATHING:
        raise ValueError('Cabir standing loop does not match history')
    holding[0]['frames'] = list(STILL)
    payload = (json.dumps(descriptor, indent=2) + '\n').encode()
    if len(payload) != old['size'] or hashlib.sha256(payload).hexdigest() != old['sha256']:
        raise ValueError('Historical Cabir animation changed')
    return payload
