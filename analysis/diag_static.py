#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""静态递归解析 PE 导入表，找出 LanClt.exe 依赖链中的所有缺失 DLL"""
import struct, os, sys

ROOT = r'F:\Reverse\reverse\lanclt'
SYSTEM_HINT = {'kernel32.dll','user32.dll','gdi32.dll','advapi32.dll','shell32.dll',
               'ole32.dll','oleaut32.dll','winmm.dll','ws2_32.dll','iphlpapi.dll',
               'ntdll.dll','msvcrt.dll','mfc42.dll','version.dll','comctl32.dll',
               'comdlg32.dll','shlwapi.dll','wininet.dll','crypt32.dll','rpcrt4.dll',
               'setupapi.dll','uxtheme.dll','imm32.dll','oleacc.dll','msimg32.dll',
               'netapi32.dll','wtsapi32.dll','psapi.dll','dnsapi.dll','wsock32.dll',
               'opengl32.dll','glu32.dll','ddraw.dll','dsound.dll','dinput.dll',
               'avifil32.dll','msacm32.dll','vfw32.dll','ksuser.dll','secur32.dll'}

def parse_pe(path):
    """返回 (machine, imports[list of dll names], exports[set of names])"""
    d = open(path,'rb').read()
    if d[:2] != b'MZ':
        raise ValueError('not MZ')
    e = struct.unpack_from('<I', d, 0x3C)[0]
    if d[e:e+4] != b'PE\0\0':
        raise ValueError('not PE')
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

    # imports
    imports = []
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
            imports.append(d[no:end].decode('ascii','replace').lower())
            o += 20

    # exports
    exports = set()
    exp_rva = struct.unpack_from('<I', d, ddoff)[0]
    if exp_rva:
        o = r2o(exp_rva)
        if o:
            nnames = struct.unpack_from('<I', d, o+24)[0]
            an = struct.unpack_from('<I', d, o+32)[0]
            ao = r2o(an)
            for i in range(min(nnames, 4096)):
                nrva = struct.unpack_from('<I', d, ao + i*4)[0]
                no = r2o(nrva)
                if no is None: continue
                end = d.find(b'\0', no)
                exports.add(d[no:end].decode('ascii','replace'))
    return machine, imports, exports

def resolve(name):
    """在 ROOT 及系统目录查找 DLL"""
    for cand in (name, name.lower(), name.upper()):
        p = os.path.join(ROOT, cand)
        if os.path.exists(p):
            return p
    # 子目录
    for dp, dn, fn in os.walk(ROOT):
        for f in fn:
            if f.lower() == name.lower():
                return os.path.join(dp, f)
    # 系统
    for sysdir in (r'C:\Windows\SysWOW64', r'C:\Windows\System32'):
        p = os.path.join(sysdir, name)
        if os.path.exists(p):
            return p
    return None

print('='*78)
print('LanClt.exe 依赖链静态解析')
print('='*78)

exe = os.path.join(ROOT, 'LanClt.exe')
machine, imports, _ = parse_pe(exe)
print('LanClt.exe machine=0x%X (%s)  直接导入 %d 个 DLL\n' % (
    machine, 'x86' if machine==0x14C else '?', len(imports)))

seen = set()
missing = []
queue = [(n, 'LanClt.exe') for n in imports]

while queue:
    name, parent = queue.pop(0)
    if name in seen:
        continue
    seen.add(name)
    p = resolve(name)
    if p is None:
        tag = 'SYS?' if name in SYSTEM_HINT else 'MISSING'
        print('[%-7s] %-22s <- %s' % (tag, name, parent))
        if tag == 'MISSING':
            missing.append((name, parent))
        continue
    try:
        m, imps, exps = parse_pe(p)
    except Exception as ex:
        print('[%-7s] %-22s <- %s  (%s)' % ('BADPE', name, parent, ex))
        missing.append((name, parent))
        continue
    # 只在 ROOT 内的 DLL 继续递归（系统 DLL 不必展开）
    in_root = p.lower().startswith(ROOT.lower())
    flag = 'ROOT' if in_root else 'SYS'
    print('[%-7s] %-22s <- %-20s %d imports %d exports' % (flag, name, parent, len(imps), len(exps)))
    if in_root:
        for i in imps:
            if i not in seen:
                queue.append((i, name))

print()
print('='*78)
if missing:
    print('缺失/损坏的 DLL (%d):' % len(missing))
    for n, p in missing:
        print('  %-24s 需要者: %s' % (n, p))
else:
    print('依赖链完整')
