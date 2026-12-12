#!/usr/bin/env python3
"""Summarise a btsnoop (H4) log: SCO buffers, supported features, vendor commands, hands-free lookups.
usage: btsnoop_read.py bt_snoop_log   (never prints link keys)"""
import struct, sys

d = open(sys.argv[1], 'rb').read()
if d[:8] != b'btsnoop\0':
    sys.exit('not a btsnoop file')
o, n, sco, vendor = 16, 0, 0, []
while o + 24 <= len(d):
    orig, inc, flags, drops, ts = struct.unpack('>IIIIq', d[o:o + 24])
    p = d[o + 24:o + 24 + inc]
    o += 24 + inc
    n += 1
    if not p:
        continue
    kind, b = p[0], p[1:]
    if kind == 3:
        sco += 1
    elif kind == 1 and len(b) >= 3:  # command
        op = b[0] | b[1] << 8
        if op >= 0xfc00:
            vendor.append((op, b[3:]))
    elif kind == 4 and len(b) >= 6 and b[0] == 0x0e:  # command complete
        op, r = b[3] | b[4] << 8, b[5:]
        if op == 0x1005 and len(r) >= 8 and r[0] == 0:
            acl_len, sco_len, acl_num, sco_num = struct.unpack('<HBHH', r[1:8])
            print(f'Read_Buffer_Size: ACL {acl_len} x {acl_num}, SCO {sco_len} x {sco_num}')
        elif op == 0x1003 and len(r) >= 9:
            f = r[1:9]
            print(f'Features {f.hex()}: SCO link {bool(f[1] & 8)}, eSCO {bool(f[3] & 128)}')
        elif op == 0x1001 and len(r) >= 9:
            print(f'Version: HCI {r[1]}, manufacturer 0x{r[5] | r[6] << 8:04x}')
    if kind == 2:  # ACL: look for SDP UUID16 searches
        for uuid, name in ((0x111e, 'Handsfree'), (0x111f, 'Handsfree AG'), (0x1108, 'Headset'), (0x1112, 'Headset AG')):
            if b'\x19' + struct.pack('>H', uuid) in b:
                print(f'packet {n} {"from" if flags & 1 else "to"} device: SDP mentions {name} (0x{uuid:04x})')
print(f'{n} packets, {sco} SCO data packets, {len(vendor)} vendor commands:')
for op, par in vendor:
    print(f'  0x{op:04x} {par.hex()}')
