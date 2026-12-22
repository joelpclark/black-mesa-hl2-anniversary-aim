"""Finds and decodes the plugin's exported debug state (src/debug_state.h), for the recorders."""
import struct

LAYOUT = '<2I3f4I6f'
NAMES = ['version', 'gate', 'ax', 'ay', 'az', 'shots', 'bent', 'onTarget', 'candidate', 'miss', 'radius',
         'aimedPitch', 'aimedYaw', 'firedPitch', 'firedYaw']
SIZE = struct.calcsize(LAYOUT)
GATE = 4  # offset of `gate`


def export_rva(path, name=b'hl2aim_debug'):
    """Address of an exported variable relative to the module base, or None if this build doesn't export it."""
    with open(path, 'rb') as f:
        d = f.read()
    pe, = struct.unpack_from('<I', d, 0x3c)
    count, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
    secs = [struct.unpack_from('<IIII', d, pe + 24 + opt + i * 40 + 8) for i in range(count)]

    def at(rva):
        return next(rva - v + raw for vs, v, rs, raw in secs if v <= rva < v + max(vs, rs))

    table, = struct.unpack_from('<I', d, pe + 24 + 96)
    if not table:
        return None
    n, funcs, names, ords = struct.unpack_from('<4I', d, at(table) + 24)
    for i in range(n):
        s = at(struct.unpack_from('<I', d, at(names) + 4 * i)[0])
        if d[s:d.index(b'\0', s)] == name:
            o, = struct.unpack_from('<H', d, at(ords) + 2 * i)
            return struct.unpack_from('<I', d, at(funcs) + 4 * o)[0]
    return None


def decode(raw):
    return dict(zip(NAMES, struct.unpack(LAYOUT, raw)))
