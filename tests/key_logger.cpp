// Journalise tous les événements clavier (injectés compris) pendant une durée.
// Usage : key_logger.exe <duration_ms> <log_path>
#include <windows.h>

#include <cstdio>
#include <cstdlib>

namespace {

FILE* g_log = nullptr;
ULONGLONG g_start = 0;

LRESULT CALLBACK loggerProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && g_log) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        const char* dir = nullptr;
        if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
            dir = "DOWN";
        } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
            dir = "UP";
        }
        if (dir) {
            // Le suffixe " injected" permet au smoke test d'ignorer les
            // frappes réelles de l'utilisateur pendant l'exécution.
            const char* suffix = (kb->flags & LLKHF_INJECTED) ? " injected" : "";
            std::fprintf(g_log, "t=%llu %s 0x%02X%s\n", static_cast<unsigned long long>(GetTickCount64() - g_start),
                         dir, static_cast<unsigned>(kb->vkCode), suffix);
            std::fflush(g_log);
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: key_logger <duration_ms> <log_path>\n");
        return 2;
    }
    const DWORD duration = static_cast<DWORD>(std::strtoul(argv[1], nullptr, 10));
    g_log = std::fopen(argv[2], "wb");
    if (!g_log) {
        return 1;
    }

    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, loggerProc, GetModuleHandleW(nullptr), 0);
    if (!hook) {
        std::fclose(g_log);
        return 1;
    }

    // Sans résolution 1 ms, Sleep(1) dure ~15,6 ms : le journal serait retardé
    // et ses horodatages quantifiés, faussant l'ordre et les délais mesurés.
    timeBeginPeriod(1);

    g_start = GetTickCount64();
    MSG msg;
    while (GetTickCount64() - g_start < duration) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(1);
    }

    timeEndPeriod(1);
    UnhookWindowsHookEx(hook);
    std::fclose(g_log);
    return 0;
}
