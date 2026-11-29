// NorthRay Glyph: start-up and the message loop. One window; a second launch brings the first forward.
#include "glyph_window.hpp"

#include "cjui/packages.hpp"

#include <objbase.h>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    cjui::installCrashReport(L"NorthRay Glyph", L"Glyph");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // One copy at a time: two would both write the shared symbols folder.
    HANDLE once = CreateMutexW(nullptr, TRUE, L"NorthRay.Glyph.Running");
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(L"NorthRayGlyph", nullptr)) {
            if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        CloseHandle(once);
        return 0;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    int code = 0;
    {
        nrg::GlyphWindow window;
        if (!window.create(inst, show)) {
            MessageBoxW(nullptr, L"NorthRay Glyph couldn't create its window. Your graphics driver may not support Direct2D.", L"NorthRay Glyph",
                        MB_ICONERROR);
            code = 1;
        } else {
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            code = (int)msg.wParam;
        }
    }
    CoUninitialize();
    if (once) CloseHandle(once);
    return code;
}
