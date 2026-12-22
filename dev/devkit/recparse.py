import struct, sys, csv, io
def parse(fn):
    b = open(fn, 'rb').read()
    assert b[:8] == b'ESPOBDR1'
    L = struct.unpack_from('<I', b, 8)[0]
    hdr = dict(l.split('=', 1) for l in b[12:12+L].decode().splitlines() if '=' in l)
    cols = hdr['columns'].split(','); i = 12 + L
    rows, frames = [], []
    while i < len(b):
        if i + 5 > len(b): break
        ty = b[i]; t = struct.unpack_from('<I', b, i+1)[0]; i += 5
        if t > 0xF0000000: t -= 1 << 32      # frame queued just before Record (firmware before v38): small negative time
        if ty in (1, 3):
            if i + 3 > len(b): break
            fid, dlc = struct.unpack_from('<HB', b, i); i += 3
            frames.append((t*1e-5, fid, b[i:i+dlc])); i += dlc
        elif ty in (2, 4):
            fid, dlc = struct.unpack_from('<IB', b, i); i += 5; i += dlc
        elif ty in (0x10, 0x12):
            n = struct.unpack_from('<H', b, i)[0]; i += 2
            if ty == 0x10: rows.append(b[i:i+n].decode(errors='replace'))
            i += n
        elif ty == 0x11: i += 2
        elif ty == 0x13: i += 8
        else: print('bad type', ty, i); break
    return hdr, cols, rows, frames
