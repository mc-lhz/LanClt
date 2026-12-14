import shutil
src = r'C:\lanclt_run\LanClt.exe.pre_commlog'
dst = r'C:\lanclt_run\LanClt.exe'
shutil.copy2(src, dst)
d = bytearray(open(dst, 'rb').read())
patches = [
    (0xBBB9, bytes.fromhex('0f8407030000')),
    (0xBD0F, bytes.fromhex('747f')),
    (0xBD17, bytes.fromhex('0f853d010000')),
    (0xBD23, bytes.fromhex('0f8529010000')),
]
for off, old in patches:
    assert d[off:off+len(old)] == old, (hex(off), d[off:off+len(old)].hex(), old.hex())
    d[off:off+len(old)] = b'\x90' * len(old)
    print('nop', hex(off), old.hex())
open(dst, 'wb').write(d)
