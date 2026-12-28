/* proxy_winmm.c — proxy winmm.dll for FM24Pro (Phase-3D emergency fix).
 *
 * Why a proxy: fm.exe and the game-local OpenAL32.dll import audio/multimedia
 * APIs (waveOutWrite, waveOutOpen, timeGetTime, …) from winmm.dll. The Windows
 * DLL search order picks a winmm.dll sitting next to the executable before
 * System32\winmm.dll, so placing this proxy in the game directory lets us
 * load FMProCore.dll (the hook bridge) without touching fm.exe, the registry,
 * or steam_api64/EOSSDK.
 *
 * Export strategy (full coverage, zero recursion):
 *   Every one of the 180 named System32\winmm.dll exports is forwarded by
 *   winmm.def to the FULL SYSTEM PATH, e.g.
 *       waveOutWrite = C:\Windows\System32\winmm.waveOutWrite @ 182
 *   A bare "winmm.waveOutWrite" forward would recurse (the loader would find
 *   this proxy again by name); the absolute path makes LoadLibrary open the
 *   real System32 module directly. Forwarding is done by the PE loader, so no
 *   per-function stub or signature is needed and every arity is covered.
 *
 *   This module therefore exports nothing itself — winmm.def supplies the
 *   entire export table — and only carries DllMain, which loads FMProCore.dll
 *   from the same directory. Its own imports stay within KERNEL32 + UCRT and
 *   never winmm.dll.
 *
 * Install  = copy winmm.dll (this proxy) + FMProCore.dll into the game dir.
 * Uninstall = delete both. No PE edit, no registry, no re-sign.
 *
 * Build: zig cc -target x86_64-windows-gnu -shared -O2 proxy_winmm.c winmm.def -o winmm.dll
 */
#include <windows.h>
#include <string.h>

static HMODULE g_core = NULL;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    (void)lpReserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        /* Load the FM24Pro core from this proxy's own directory. */
        wchar_t path[MAX_PATH];
        DWORD n = GetModuleFileNameW(hModule, path, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            wchar_t *slash = wcsrchr(path, L'\\');
            if (slash) {
                size_t room = MAX_PATH - (size_t)(slash + 1 - path);
                if (!wcscpy_s(slash + 1, room, L"FMProCore.dll"))
                    g_core = LoadLibraryW(path);
            }
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_core) { FreeLibrary(g_core); g_core = NULL; }
    }
    return TRUE;
}

/* No __declspec(dllexport) here on purpose: winmm.def supplies the entire
 * 180-entry export table (all forwards to the full-path System32 winmm), so
 * this module stays a pure winmm forwarder plus DllMain. Mixing a dllexport
 * with the .def ordinals would risk an ordinal collision. */
