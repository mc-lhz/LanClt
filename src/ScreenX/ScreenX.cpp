// ScreenX.dll  —  screen capture engine stub
// LanCap32.dll loads this at runtime and resolves 39 SX_* entry points.
// Real DLL (and its capture driver) is lost; stubs report success/no-data so
// LanClt keeps running instead of aborting inside LanInitDriver.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define STUB0(name) extern "C" int __cdecl name(void) { return 1; }
#define STUB_RET0(name) extern "C" int __cdecl name(void) { return 0; }

// --- init / teardown ---
extern "C" int __cdecl SX_Initialize(void) { return 1; }
extern "C" int __cdecl SX_Finalize(void) { return 1; }

// --- capture / send ---
extern "C" int __cdecl SX_SetCaptureDriverEnable(void) { return 1; }
extern "C" int __cdecl SX_SetTransport(void) { return 1; }
extern "C" int __cdecl SX_SetNotifyCallback(void) { return 1; }
extern "C" int __cdecl SX_SetCompressorList(void) { return 1; }

// --- receive ---
extern "C" int __cdecl SX_Receive_Start(void) { return 1; }
extern "C" int __cdecl SX_Receive_Stop(void) { return 1; }

// --- send screen ---
extern "C" int __cdecl SX_SendScreen_Start(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_Stop(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_PostFull(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_PostFullXOR(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetBitmapFormat(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetBitmapStretchEnable(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetBitmapStretchDetectEnable(void) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetCompressorCurrent(void) { return 1; }

// --- send playing ---
extern "C" int __cdecl SX_SendPlaying_Start(void) { return 1; }
extern "C" int __cdecl SX_SendPlaying_Stop(void) { return 1; }

// --- record ingoing ---
extern "C" int __cdecl SX_RecordIngoing_Start(void) { return 1; }
extern "C" int __cdecl SX_RecordIngoing_Stop(void) { return 1; }
extern "C" int __cdecl SX_RecordIngoing_Pause(void) { return 1; }
extern "C" int __cdecl SX_RecordIngoing_IsRunning(void) { return 0; }

// --- record outgoing ---
extern "C" int __cdecl SX_RecordOutgoing_Start(void) { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_Stop(void) { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_Pause(void) { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_IsRunning(void) { return 0; }

// --- render ---
extern "C" int __cdecl SX_Render_GetSnapShot(void) { return 0; }
extern "C" int __cdecl SX_Render_GetSourceScreenSize(void) { return 0; }
extern "C" int __cdecl SX_Render_SetCursorShow(void) { return 1; }
extern "C" int __cdecl SX_Render_SetFullScreen(void) { return 1; }
extern "C" int __cdecl SX_Render_SetOwner(void) { return 1; }
extern "C" int __cdecl SX_Render_SetSourcePosition(void) { return 1; }
extern "C" int __cdecl SX_Render_SetStretchMode(void) { return 1; }
extern "C" int __cdecl SX_Render_SetTargetPosition(void) { return 1; }
extern "C" int __cdecl SX_Render_SetVisible(void) { return 1; }

// --- playback ---
extern "C" int __cdecl SX_Playback_Start(void) { return 1; }
extern "C" int __cdecl SX_Playback_Stop(void) { return 1; }
extern "C" int __cdecl SX_Playback_Pause(void) { return 1; }
extern "C" int __cdecl SX_Playback_DragPlay(void) { return 1; }

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID p)
{
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(h);
    return TRUE;
}
