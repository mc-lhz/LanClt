import ctypes, struct, sys
from ctypes import wintypes
import pefile

TH32CS_SNAPPROCESS = 0x00000002
TH32CS_SNAPMODULE = 0x00000008 | 0x00000010
INVALID = ctypes.c_void_p(-1).value

class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [('dwSize',wintypes.DWORD),('cntUsage',wintypes.DWORD),('th32ProcessID',wintypes.DWORD),
                ('th32DefaultHeapID',ctypes.c_void_p),('th32ModuleID',wintypes.DWORD),('cntThreads',wintypes.DWORD),
                ('th32ParentProcessID',wintypes.DWORD),('pcPriClassBase',wintypes.LONG),('dwFlags',wintypes.DWORD),
                ('szExeFile',ctypes.c_wchar*260)]
class MODULEENTRY32W(ctypes.Structure):
    _fields_ = [('dwSize',wintypes.DWORD),('th32ModuleID',wintypes.DWORD),('th32ProcessID',wintypes.DWORD),
                ('GlblcntUsage',wintypes.DWORD),('ProccntUsage',wintypes.DWORD),('modBaseAddr',ctypes.c_void_p),
                ('modBaseSize',wintypes.DWORD),('hModule',wintypes.HMODULE),('szModule',ctypes.c_wchar*256),
                ('szExePath',ctypes.c_wchar*260)]

k = ctypes.windll.kernel32
k.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
k.Process32FirstW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
k.Process32NextW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
k.Module32FirstW.argtypes = [ctypes.c_void_p, ctypes.POINTER(MODULEENTRY32W)]
k.Module32NextW.argtypes = [ctypes.c_void_p, ctypes.POINTER(MODULEENTRY32W)]
k.OpenProcess.restype = ctypes.c_void_p
k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k.VirtualAllocEx.restype = ctypes.c_void_p
k.VirtualAllocEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD, wintypes.DWORD]
k.WriteProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k.CreateRemoteThread.restype = ctypes.c_void_p
k.CreateRemoteThread.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)]
k.WaitForSingleObject.argtypes = [ctypes.c_void_p, wintypes.DWORD]
k.GetExitCodeThread.argtypes = [ctypes.c_void_p, ctypes.POINTER(wintypes.DWORD)]
k.VirtualFreeEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD]
k.CloseHandle.argtypes = [ctypes.c_void_p]

def find_pid():
    s = k.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    pe = PROCESSENTRY32W(); pe.dwSize = ctypes.sizeof(pe)
    ok = k.Process32FirstW(ctypes.c_void_p(s), ctypes.byref(pe))
    while ok:
        if pe.szExeFile.lower() == 'lanclt.exe':
            k.CloseHandle(ctypes.c_void_p(s)); return pe.th32ProcessID
        ok = k.Process32NextW(ctypes.c_void_p(s), ctypes.byref(pe))
    k.CloseHandle(ctypes.c_void_p(s)); return 0

def module_base(pid, name):
    s = k.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid)
    me = MODULEENTRY32W(); me.dwSize = ctypes.sizeof(me)
    ok = k.Module32FirstW(ctypes.c_void_p(s), ctypes.byref(me))
    while ok:
        if me.szModule.lower() == name.lower():
            base = ctypes.cast(me.modBaseAddr, ctypes.c_void_p).value
            k.CloseHandle(ctypes.c_void_p(s)); return base
        ok = k.Module32NextW(ctypes.c_void_p(s), ctypes.byref(me))
    k.CloseHandle(ctypes.c_void_p(s)); return 0

pid = find_pid()
if not pid:
    print('LanClt not found'); sys.exit(1)
base = module_base(pid, 'LanCap32.dll')
if not base:
    print('remote LanCap32 not found'); sys.exit(2)
pe = pefile.PE(r'C:\lanclt_run\LanCap32.dll')
ex = {e.name.decode():e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if e.name}
rva_addr = ex['SetBroadcastAddress']; rva_start = ex['SetScreenBroadcast']
print(f'pid={pid} base=0x{base:X} rva_addr=0x{rva_addr:X} rva_start=0x{rva_start:X}')

code = bytearray()
code += b'\x68' + struct.pack('<I', 5501)
code += b'\x68' + struct.pack('<I', 0x0100007F)
code += b'\xb8' + struct.pack('<I', base + rva_addr)
code += b'\xff\xd0\x83\xc4\x08'
code += b'\x6a\x01'
code += b'\xb8' + struct.pack('<I', base + rva_start)
code += b'\xff\xd0\x83\xc4\x04'
code += b'\x31\xc0\xc3'

h = k.OpenProcess(0x001A | 0x0008 | 0x0020 | 0x0400, False, pid)
if not h:
    print('OpenProcess failed', ctypes.get_last_error()); sys.exit(3)
mem = k.VirtualAllocEx(h, None, 4096, 0x3000, 0x40)
if not mem:
    print('VirtualAllocEx failed', ctypes.get_last_error()); sys.exit(4)
buf = ctypes.create_string_buffer(bytes(code))
written = ctypes.c_size_t()
ok = k.WriteProcessMemory(h, mem, buf, len(code), ctypes.byref(written))
if not ok:
    print('WriteProcessMemory failed', ctypes.get_last_error()); sys.exit(5)
tid = wintypes.DWORD()
t = k.CreateRemoteThread(h, None, 0, mem, None, 0, ctypes.byref(tid))
if not t:
    print('CreateRemoteThread failed', ctypes.get_last_error()); sys.exit(6)
k.WaitForSingleObject(t, 5000)
ec = wintypes.DWORD(); k.GetExitCodeThread(t, ctypes.byref(ec))
print('remote thread exit', ec.value)
k.CloseHandle(t); k.VirtualFreeEx(h, mem, 0, 0x8000); k.CloseHandle(h)
