"""The turn from a BSP's axes to Godot's, which the native builds use: the converters' one copy, so
that what is drawn (convert.py) and what is walked on (convert_hulls.py) turn alike.
"""

ANGLES = 1024  # a full turn, in the native builds' angle units


def q16(x):
    return int(round(x * 65536))


def turned(v):
    """A place, or a way, in the map's axes (x, y, z up), in Godot's: x, y up, z, still in map
    units. It turns one in Godot's back to the map's, too."""
    x, y, z = v
    return -x, z, y


def turned_box(b):
    """The same for a box: its mins, then its maxs."""
    return -b[3], b[2], b[1], -b[0], b[5], b[4]


def turned_yaw(a):
    """A yaw (ANGLES to a turn) from the map's, 0 along its +x, to Godot's, 0 along -z."""
    return (a + ANGLES // 4) % ANGLES
