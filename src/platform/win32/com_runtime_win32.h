#pragma once
#include <windows.h>
#include <objbase.h>

// The SDK hides the MTA usage declarations below Windows 8. Reuse its opaque
// handle tag without requiring those declarations or changing the OS baseline.
struct CO_MTA_USAGE_COOKIE__;

namespace oneui::win32 {
#ifdef STRICT
using BackgroundMtaCookie = ::CO_MTA_USAGE_COOKIE__*;
#else
using BackgroundMtaCookie = HANDLE;
#endif
using IncrementMtaUsage = HRESULT(WINAPI*)(BackgroundMtaCookie*);

// OpenGL drivers can keep message-loop threads alive after the last HWND is
// destroyed. UIA hooks execute on those threads, which have no explicit COM
// apartment. Keep one process-wide implicit MTA available for their callbacks.
inline HRESULT ensureBackgroundComRuntime() {
    struct ProcessUsage {
        BackgroundMtaCookie cookie = nullptr;
        HRESULT result = S_FALSE;
        ProcessUsage() {
            const auto ole = GetModuleHandleW(L"ole32.dll");
            const auto increment = ole ? reinterpret_cast<IncrementMtaUsage>(
                GetProcAddress(ole, "CoIncrementMTAUsage")) : nullptr;
            // Dynamic lookup preserves Windows 7 compatibility.
            if (increment) result = increment(&cookie);
        }
    };
    // One bounded lease for the process, not one per window. Driver-owned
    // threads cannot be joined by OneUI and may still receive UIA callbacks
    // during CRT/DLL teardown. COM forbids CoDecrementMTAUsage at that point;
    // leave this lease to process termination rather than tearing MTA down
    // beneath foreign threads. No OneUI callback or worker is retained.
    static const ProcessUsage usage;
    return usage.result;
}
} // namespace oneui::win32
