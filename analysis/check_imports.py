import struct, os, sys

ROOT = r'F:\Reverse\reverse\lanclt'

def parse_pe(path):
    d = open(path, 'rb').read()
    e = struct.unpack_from('<I', d, 0x3C)[0]
    machine = struct.unpack_from('<H', d, e+4)[0]
    nsec    = struct.unpack_from('<H', d, e+6)[0]
    sizeopt = struct.unpack_from('<H', d, e+20)[0]
    opt = e + 24
    magic = struct.unpack_from('<H', d, opt)[0]
    ddoff = opt + (96 if magic == 0x10B else 112)
    secs = []
    st = opt + sizeopt
    for i in range(nsec):
        s = st + i*40
        vs = struct.unpack_from('<I', d, s+8)[0]
        va = struct.unpack_from('<I', d, s+12)[0]
        rs = struct.unpack_from('<I', d, s+16)[0]
        ra = struct.unpack_from('<I', d, s+20)[0]
        secs.append((va, max(vs, rs), ra, rs))

    def r2o(rva):
        for va, size, ra, rs in secs:
            if va <= rva < va + size:
                off = ra + (rva - va)
                return off if off < len(d) else None
        return None

    # ---- imports: dll -> list of symbol names (or #ordinal) ----
    imports = {}
    imp_rva = struct.unpack_from('<I', d, ddoff + 8)[0]
    if imp_rva:
        o = r2o(imp_rva)
        while o and o + 20 <= len(d):
            ilt, ts, fc, name_rva, iat = struct.unpack_from('<IIIII', d, o)
            if not (ilt or name_rva or iat):
                break
            no = r2o(name_rva)
            if no is None:
                break
            end = d.find(b'\0', no)
            dll = d[no:end].decode('ascii', 'replace')
            syms = []
            t = r2o(ilt if ilt else iat)
            if t:
                k = 0
                while t + k*4 + 4 <= len(d):
                    thunk = struct.unpack_from('<I', d, t + k*4)[0]
                    if thunk == 0:
                        break
                    if thunk & 0x80000000:
                        syms.append('#%d' % (thunk & 0xFFFF))
                    else:
                        hn = r2o(thunk)
                        if hn is None:
                            break
                        he = d.find(b'\0', hn + 2)
                        syms.append(d[hn+2:he].decode('ascii', 'replace'))
                    k += 1
            imports[dll.lower()] = syms
            o += 20

    # ---- exports ----
    exports = set()
    exp_rva = struct.unpack_from('<I', d, ddoff)[0]
    if exp_rva:
        o = r2o(exp_rva)
        if o:
            nnames = struct.unpack_from('<I', d, o+24)[0]
            an = struct.unpack_from('<I', d, o+32)[0]
            ao = r2o(an)
            for i in range(min(nnames, 8192)):
                if not ao:
                    break
                nrva = struct.unpack_from('<I', d, ao + i*4)[0]
                no = r2o(nrva)
                if no is None:
                    continue
                end = d.find(b'\0', no)
                exports.add(d[no:end].decode('ascii', 'replace'))
    return machine, imports, exports


def resolve(name):
    for cand in (name, name.lower()):
        p = os.path.join(ROOT, cand)
        if os.path.exists(p):
            return p
    for dp, dn, fn in os.walk(ROOT):
        for f in fn:
            if f.lower() == name.lower():
                return os.path.join(dp, f)
    for sysdir in (r'C:\Windows\SysWOW64', r'C:\Windows\System32'):
        p = os.path.join(sysdir, name)
        if os.path.exists(p):
            return p
    return None


exe = os.path.join(ROOT, 'LanClt.exe')
machine, imports, _ = parse_pe(exe)
print('LanClt.exe  imports %d DLLs\n' % len(imports))

problems = []
for dll, syms in sorted(imports.items()):
    p = resolve(dll)
    if not p:
        print('[NO DLL ] %-22s (%d syms)' % (dll, len(syms)))
        problems.append((dll, 'DLL MISSING', syms))
        continue
    try:
        m, _, exps = parse_pe(p)
    except Exception as ex:
        print('[BAD PE ] %-22s %s' % (dll, ex))
        problems.append((dll, 'BADPE', syms))
        continue

    missing = []
    for s in syms:
        if s.startswith('#'):
            continue          # ordinal import: trust it
        if s not in exps:
            missing.append(s)

    if missing:
        print('[MISSING] %-22s  %d/%d symbols absent' % (dll, len(missing), len(syms)))
        for s in missing:
            print('            - %s' % s)
        problems.append((dll, 'MISSING SYMS', missing))
    else:
        print('[   OK  ] %-22s  %d symbols satisfied' % (dll, len(syms)))

print()
print('=' * 70)
if problems:
    print('PROBLEM DLLs: %d' % len(problems))
    total = sum(len(x[2]) for x in problems if isinstance(x[2], list))
    print('TOTAL missing symbols: %d' % total)
else:
    print('ALL IMPORT SYMBOLS SATISFIED')
