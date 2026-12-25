// Not a test by itself: talks to a running Capture over its control pipe (0.34), as the Stream Deck plug-in does, and
// prints what comes back. capture_control_check.exe [line ...]: each argument is sent as a line; with none it says
// hello, asks for the state and waits two seconds for events.
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    HANDLE h = CreateFileW(L"\\\\.\\pipe\\NorthRayCapture.control", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::printf("couldn't connect (%lu)\n", GetLastError());
        return 1;
    }
    std::vector<std::string> lines;
    for (int i = 1; i < argc; ++i) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s((size_t)n - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, s.data(), n, nullptr, nullptr);
        lines.push_back(s);
    }
    if (lines.empty()) lines = {R"({"id":1,"hello":"control check","version":1})", R"({"id":2,"get":"state"})"};
    for (auto& l : lines) {
        const std::string out = l + "\n";
        DWORD n = 0;
        WriteFile(h, out.data(), (DWORD)out.size(), &n, nullptr);
    }
    // Read for two seconds.
    const ULONGLONG until = GetTickCount64() + 2500;
    char buf[8192];
    while (GetTickCount64() < until) {
        DWORD avail = 0;
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) break;
        if (!avail) {
            Sleep(50);
            continue;
        }
        DWORD n = 0;
        if (!ReadFile(h, buf, sizeof buf - 1, &n, nullptr) || !n) break;
        buf[n] = 0;
        std::fputs(buf, stdout);
        std::fflush(stdout);
    }
    CloseHandle(h);
    return 0;
}
