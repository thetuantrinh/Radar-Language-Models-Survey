"""
Natural-language descriptions of the 10 classes. Each class gets several phrasings; the text encoder
embeds all of them and the class embedding is their mean (prompt ensembling, as in CLIP zero-shot).

The descriptions name the motion, not the label, so that a class left out of training can still be
matched by its description alone (zero-shot extension of the label bank, README experiment E3).
"""

DESCRIPTIONS = {
    'no-ges': [
        'an empty scene with nothing moving in front of the radar',
        'no hand and no motion near the sensor',
        'a static room, the radar sees only stationary clutter',
    ],
    'counter-clockwise': [
        'a hand drawing a counter-clockwise circle in the air',
        'the hand moves round in a circle against the clock direction',
        'continuous anticlockwise circular hand motion',
    ],
    'clockwise': [
        'a hand drawing a clockwise circle in the air',
        'the hand moves round in a circle in the clock direction',
        'continuous clockwise circular hand motion',
    ],
    'push_up': [
        'a hand pushing upwards, moving up and away',
        'the palm is raised quickly in an upward push',
        'an upward pushing motion of the hand',
    ],
    'push_down': [
        'a hand pushing downwards, moving down',
        'the palm is lowered quickly in a downward push',
        'a downward pushing motion of the hand',
    ],
    'zoom-in': [
        'the hand moves towards the radar, closing the fingers as if zooming in',
        'a pinch gesture that approaches the sensor',
        'fingers come together while the hand moves closer',
    ],
    'zoom-out': [
        'the hand moves away from the radar, spreading the fingers as if zooming out',
        'a spreading gesture that recedes from the sensor',
        'fingers open while the hand moves farther away',
    ],
    'left': [
        'a hand swiping to the left',
        'the hand sweeps sideways from right to left',
        'a quick leftward swipe across the sensor',
    ],
    'right': [
        'a hand swiping to the right',
        'the hand sweeps sideways from left to right',
        'a quick rightward swipe across the sensor',
    ],
    'none-ges': [
        'a person moving nearby without making a hand gesture',
        'random body motion that is not a gesture',
        'someone walking or shifting in front of the radar',
    ],
}
