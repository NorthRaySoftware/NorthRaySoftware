// NorthRay Glyph: start-up and the message loop. One window; a second launch brings the first forward.
#include "glyph_window.hpp"

#include "cjui/packages.hpp"

#include <objbase.h>

#include <string>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int show) {
    const std::wstring args = cmdLine ? cmdLine : L"";   // --edit <font> <code>, --new <font>, --back <window> (0.3)
    cjui::installCrashReport(L"NorthRay Glyph", L"Glyph");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // One copy at a time: two would both write the shared symbols folder.
    HANDLE once = CreateMutexW(nullptr, TRUE, L"NorthRay.Glyph.Running");
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"NorthRayGlyph", nullptr);
        if (other && !IsWindowVisible(other)) ShowWindow(other, SW_SHOWNORMAL);   // a copy from before 0.3.1, running unseen
        if (other) {
            if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
            // What it was asked to open (Writing Studio's Edit in NorthRay Glyph), handed to the copy already running.
            if (!args.empty()) {
                COPYDATASTRUCT cd{};
                cd.dwData = 0x4E524731;   // "NRG1"
                cd.cbData = (DWORD)((args.size() + 1) * sizeof(wchar_t));
                cd.lpData = (void*)args.c_str();
                SendMessageW(other, WM_COPYDATA, 0, (LPARAM)&cd);
            }
        }
        CloseHandle(once);
        return 0;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    int code = 0;
    {
        nrg::GlyphWindow window;
        if (!window.create(inst, show, args)) {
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
