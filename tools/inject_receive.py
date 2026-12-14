import ctypes, struct, sys
from ctypes import wintypes
import pefile

TH32CS_SNAPPROCESS=0x2; TH32CS_SNAPMODULE=0x8|0x10
class PROCESSENTRY32W(ctypes.Structure):
    _fields_=[('dwSize',wintypes.DWORD),('cntUsage',wintypes.DWORD),('th32ProcessID',wintypes.DWORD),('th32DefaultHeapID',ctypes.c_void_p),('th32ModuleID',wintypes.DWORD),('cntThreads',wintypes.DWORD),('th32ParentProcessID',wintypes.DWORD),('pcPriClassBase',wintypes.LONG),('dwFlags',wintypes.DWORD),('szExeFile',ctypes.c_wchar*260)]
class MODULEENTRY32W(ctypes.Structure):
    _fields_=[('dwSize',wintypes.DWORD),('th32ModuleID',wintypes.DWORD),('th32ProcessID',wintypes.DWORD),('GlblcntUsage',wintypes.DWORD),('ProccntUsage',wintypes.DWORD),('modBaseAddr',ctypes.c_void_p),('modBaseSize',wintypes.DWORD),('hModule',wintypes.HMODULE),('szModule',ctypes.c_wchar*256),('szExePath',ctypes.c_wchar*260)]
k=ctypes.windll.kernel32; u=ctypes.windll.user32
k.CreateToolhelp32Snapshot.restype=ctypes.c_void_p
k.Process32FirstW.argtypes=[ctypes.c_void_p,ctypes.POINTER(PROCESSENTRY32W)]; k.Process32NextW.argtypes=[ctypes.c_void_p,ctypes.POINTER(PROCESSENTRY32W)]
k.Module32FirstW.argtypes=[ctypes.c_void_p,ctypes.POINTER(MODULEENTRY32W)]; k.Module32NextW.argtypes=[ctypes.c_void_p,ctypes.POINTER(MODULEENTRY32W)]
k.OpenProcess.restype=ctypes.c_void_p; k.VirtualAllocEx.restype=ctypes.c_void_p; k.CreateRemoteThread.restype=ctypes.c_void_p
k.WriteProcessMemory.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
k.CreateRemoteThread.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p,ctypes.c_void_p,wintypes.DWORD,ctypes.POINTER(wintypes.DWORD)]

def find_pid():
    s=k.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0); pe=PROCESSENTRY32W(); pe.dwSize=ctypes.sizeof(pe); ok=k.Process32FirstW(ctypes.c_void_p(s),ctypes.byref(pe))
    while ok:
        if pe.szExeFile.lower()=='lanclt.exe': k.CloseHandle(ctypes.c_void_p(s)); return pe.th32ProcessID
        ok=k.Process32NextW(ctypes.c_void_p(s),ctypes.byref(pe))
    k.CloseHandle(ctypes.c_void_p(s)); return 0

def module_base(pid,name):
    s=k.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid); me=MODULEENTRY32W(); me.dwSize=ctypes.sizeof(me); ok=k.Module32FirstW(ctypes.c_void_p(s),ctypes.byref(me))
    while ok:
        if me.szModule.lower()==name.lower():
            b=ctypes.cast(me.modBaseAddr,ctypes.c_void_p).value; k.CloseHandle(ctypes.c_void_p(s)); return b
        ok=k.Module32NextW(ctypes.c_void_p(s),ctypes.byref(me))
    k.CloseHandle(ctypes.c_void_p(s)); return 0

def find_window(pid):
    result=[]
    CB=ctypes.WINFUNCTYPE(wintypes.BOOL,wintypes.HWND,wintypes.LPARAM)
    @CB
    def cb(h,l):
        p=wintypes.DWORD(); u.GetWindowThreadProcessId(h,ctypes.byref(p))
        if p.value==pid:
            n=u.GetWindowTextLengthA(h); b=ctypes.create_string_buffer(n+1); u.GetWindowTextA(h,b,n+1)
            t=b.value.decode('mbcs','ignore')
            if 'LanStar 8' in t: result.append(h)
        return True
    u.EnumWindows(cb,0); return result[0] if result else 0

pid=find_pid();
if not pid: print('LanClt not found'); sys.exit(1)
base=module_base(pid,'LanCap32.dll');
if not base: print('LanCap32 not found'); sys.exit(2)
hwnd=find_window(pid);
if not hwnd: print('LanStar 8 window not found'); sys.exit(3)
pe=pefile.PE(r'C:\lanclt_run\LanCap32.dll'); ex={e.name.decode():e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if e.name}
rva_owner=ex['SetOwner']; rva_visible=ex['SetVisible']; rva_recv=ex['SetScreenReceive']
rva_drain=ex['SetMessageDrain']; rva_threadwnd=ex['SetScreenReceiveThreadWnd']; rva_full=ex['SetFullScreenMode']; rva_cursor=ex['SetCursorDisplay']
print(f'pid={pid} base=0x{base:X} hwnd=0x{hwnd:X}')

def call2(addr,a,b):
    out=bytearray(); out+=b'\x6a'+struct.pack('<b',b) if b<128 else b'\x68'+struct.pack('<I',b)
    out+=b'\x6a'+struct.pack('<b',a) if a<128 else b'\x68'+struct.pack('<I',a)
    out+=b'\xb8'+struct.pack('<I',addr); out+=b'\xff\xd0\x83\xc4\x08'; return out
code=bytearray()
code+=call2(base+rva_owner,hwnd,0)
code+=call2(base+rva_visible,1,0)
code+=call2(base+rva_drain,hwnd,0)
code+=call2(base+rva_cursor,3,0)
code+=call2(base+rva_threadwnd,1,0)
code+=call2(base+rva_full,1,0)
code+=call2(base+rva_recv,1,0)
code+=b'\x31\xc0\xc3'
h=k.OpenProcess(0x1A|0x8|0x20|0x400,False,pid)
# LanCap32 receive globals: INADDR_ANY, port 5501.
for addr, blob in [(base+0x5EB04, struct.pack('<I',0)), (base+0x5EB44, struct.pack('<H',5501))]:
    tmp=ctypes.create_string_buffer(blob); wn=ctypes.c_size_t()
    if not k.WriteProcessMemory(h,addr,tmp,len(blob),ctypes.byref(wn)):
        print('write receive global failed',hex(addr),ctypes.get_last_error()); sys.exit(4)
mem=k.VirtualAllocEx(h,None,4096,0x3000,0x40); buf=ctypes.create_string_buffer(bytes(code)); written=ctypes.c_size_t()
if not k.WriteProcessMemory(h,mem,buf,len(code),ctypes.byref(written)): print('write failed',ctypes.get_last_error()); sys.exit(4)
tid=wintypes.DWORD(); t=k.CreateRemoteThread(h,None,0,mem,None,0,ctypes.byref(tid))
if not t: print('thread failed',ctypes.get_last_error()); sys.exit(5)
k.WaitForSingleObject(t,5000); ec=wintypes.DWORD(); k.GetExitCodeThread(t,ctypes.byref(ec)); print('remote exit',ec.value)
k.CloseHandle(t); k.VirtualFreeEx(h,mem,0,0x8000); k.CloseHandle(h)
