// NorthRay Conlang: start-up and the message loop. One window; a second launch brings the first forward.
#include "conlang_window.hpp"

#include "cjui/packages.hpp"

#include <objbase.h>

#include <string>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int show) {
    const std::wstring command = cmdLine ? cmdLine : L"";
    cjui::installCrashReport(L"NorthRay Conlang", L"Conlang");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE once = CreateMutexW(nullptr, TRUE, L"NorthRay.Conlang.Running");
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(L"NorthRayConlang", nullptr)) {
            if (!IsWindowVisible(other)) ShowWindow(other, SW_SHOWNORMAL);
            if (!command.empty()) {   // Writing Studio's Open in NorthRay Conlang: the running copy opens that language
                COPYDATASTRUCT cd{nrc::kOpenMessage, (DWORD)((command.size() + 1) * sizeof(wchar_t)), (void*)command.c_str()};
                SendMessageW(other, WM_COPYDATA, 0, (LPARAM)&cd);
            }
            if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        CloseHandle(once);
        return 0;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    int code = 0;
    {
        nrc::ConlangWindow window;
        if (!window.create(inst, show, command)) {
            MessageBoxW(nullptr, L"NorthRay Conlang couldn't create its window. Your graphics driver may not support Direct2D.", L"NorthRay Conlang", MB_ICONERROR);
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
