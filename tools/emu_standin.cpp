// A stand-in emulator for tools/emu_standin_test.ps1 (issue #16): a program with no emulation in
// it that lays its windows out the way one of the yuzu family's does on Windows, so that NSW-Home's
// "the game is drawing" rule can be tried without a real emulator. How, from EMU_STANDIN (words
// joined by commas):
//   lichii    Lichii (github.com/zortos293/Lichii, src/lichii/bootmanager.cpp RenderWidget and
//             main.cpp AA_DontCreateNativeWidgetSiblings): the main window has a single native
//             child, the render surface, shown only once the game draws. (The default.)
//   eden      Eden: main window > central widget > game list, placeholder, loading screen, render
//             window > surface; the loading screen shows first, then only the render window.
//   none      a main window and nothing that ever looks like a game's picture.
//   separate  (lichii) "single window mode" off: the surface is in a render window of its own, a
//             second top-level window beside the game list's.
//   child     the windows belong to a second process this one starts (and waits for).
//   load=<ms> how long the "game" loads before it draws (default 6000).
//   dialog    an error box (an owned window with a title) is up from the start and stays.
//   stop=<ms> that long after it draws, emulation stops inside the emulator: the render window
//             of its own closes (separate), or the surface goes (the others); the program stays.
// The main window's title is the emulator's ("Lichii 0.3.0 | master-1"), its class Qt's
// ("Qt6100QWindowIcon"); the children's class is "Qt6100QWindow". -f: the main window goes full
// screen (a frameless window over its monitor) when the game draws, as Qt's borderless full
// screen does. Windows are shown without activation on the leftmost monitor. It reads and writes
// nothing and plays no sound; it ends when its main window is closed or the process is ended.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static const wchar_t* kTop = L"Qt6100QWindowIcon";
static const wchar_t* kChild = L"Qt6100QWindow";
static UINT_PTR kTimer = 1;

static bool lichii = true, eden = false, none = false, separate = false, fullscreen = false;
static DWORD loadMs = 6000, stopMs = 0;
static bool dialog = false, stopping = false;
static UINT_PTR kStop = 2;
static HWND top, render, surface, central, loading, gameList, placeholder, renderWin;
static RECT mon;

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        // The surface draws a colour of its own, the rest is dark grey: a capture can tell them apart.
        HBRUSH b = CreateSolidBrush(h == surface ? RGB(30, 160, 90) : h == loading ? RGB(60, 60, 60) : RGB(25, 25, 25));
        FillRect(dc, &ps.rcPaint, b);
        DeleteObject(b);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_DESTROY && (h == top || (h == renderWin && !stopping))) PostQuitMessage(0);
    return DefWindowProcW(h, m, w, l);
}

static BOOL CALLBACK MonProc(HMONITOR, HDC, LPRECT r, LPARAM) {
    if (r->left < mon.left || (mon.right == mon.left)) mon = *r;
    return TRUE;
}

static HWND Child(HWND parent, int x, int y, int cx, int cy, bool shown) {
    return CreateWindowExW(0, kChild, L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | (shown ? WS_VISIBLE : 0), x, y, cx, cy,
                           parent, nullptr, GetModuleHandleW(nullptr), nullptr);
}

static void GoFullscreen(HWND h) {
    SetWindowLongW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
    SetWindowPos(h, nullptr, mon.left, mon.top, mon.right - mon.left, mon.bottom - mon.top + 1,
                 SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void Draw() {
    // The game draws: what the emulator shows from now on.
    if (none) return;
    if (eden) {
        ShowWindow(loading, SW_HIDE);
        ShowWindow(renderWin, SW_SHOWNA);
        if (fullscreen) GoFullscreen(top);
        RECT rc;
        GetClientRect(top, &rc);
        SetWindowPos(central, nullptr, 0, 0, rc.right, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(renderWin, nullptr, 0, 0, rc.right, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(surface, nullptr, 0, 0, rc.right, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    HWND holder = separate ? renderWin : top;
    if (separate) {
        ShowWindow(renderWin, SW_SHOWNA);
        if (fullscreen) GoFullscreen(renderWin);
    } else if (fullscreen) {
        GoFullscreen(top);
    }
    RECT rc;
    GetClientRect(holder, &rc);
    SetWindowPos(surface, nullptr, 0, 0, rc.right, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static int RunWindows() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = Proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kTop;
    RegisterClassW(&wc);
    wc.lpszClassName = kChild;
    RegisterClassW(&wc);
    EnumDisplayMonitors(nullptr, nullptr, MonProc, 0);

    const int w = 1280, h = 760;
    const DWORD ex = WS_EX_NOACTIVATE;
    top = CreateWindowExW(ex, kTop, L"Lichii 0.3.0 | master-1", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, mon.left + 40, mon.top + 40, w, h,
                          nullptr, nullptr, wc.hInstance, nullptr);
    if (!top) return 1;
    RECT rc;
    if (eden) {
        SetWindowTextW(top, L"Eden 0.0.4 | master-1");
        GetClientRect(top, &rc);
        central = Child(top, 0, 0, rc.right, rc.bottom - 20, true);
        gameList = Child(central, 0, 0, rc.right, rc.bottom - 20, true);
        placeholder = Child(central, 0, 0, 10, 10, false);
        loading = Child(central, 0, 0, rc.right, rc.bottom - 20, false);
        renderWin = Child(central, 0, 0, rc.right, rc.bottom - 20, false);
        surface = Child(renderWin, 0, 0, rc.right, rc.bottom - 20, true);
    } else if (!none) {
        if (separate) {
            renderWin = CreateWindowExW(ex, kTop, L"Lichii 0.3.0 | master-1 | Juego", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, mon.left + 80,
                                        mon.top + 80, w, h, nullptr, nullptr, wc.hInstance, nullptr);
            GetClientRect(renderWin, &rc);
            surface = Child(renderWin, 0, 0, rc.right, rc.bottom, false);
        } else {
            GetClientRect(top, &rc);
            surface = Child(top, 0, 0, rc.right, rc.bottom, false);
        }
    }
    ShowWindow(top, SW_SHOWNOACTIVATE);
    // The game's name in the title once it starts loading, as the emulators do.
    SetTimer(top, kTimer, loadMs, nullptr);
    if (dialog) {
        HWND d = CreateWindowExW(WS_EX_NOACTIVATE, kTop, L"Error", WS_POPUP | WS_CAPTION | WS_SYSMENU, mon.left + 300, mon.top + 300, 420, 160,
                                 top, nullptr, wc.hInstance, nullptr);
        ShowWindow(d, SW_SHOWNOACTIVATE);
    }
    if (eden) {
        ShowWindow(gameList, SW_HIDE);
        ShowWindow(loading, SW_SHOWNA);
    }
    SetWindowTextW(top, eden ? L"Eden 0.0.4 | master-1 | Juego (64-bit) | 1.0.0 | NVIDIA" : L"Lichii 0.3.0 | master-1 | Juego (64-bit) | 1.0.0 | NVIDIA");
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_TIMER && msg.hwnd == top && msg.wParam == kTimer) {
            KillTimer(top, kTimer);
            Draw();
            if (stopMs) SetTimer(top, kStop, stopMs, nullptr);
            continue;
        }
        if (msg.message == WM_TIMER && msg.hwnd == top && msg.wParam == kStop) {
            KillTimer(top, kStop);
            stopping = true;
            if (separate && renderWin) DestroyWindow(renderWin);
            else if (eden) ShowWindow(renderWin, SW_HIDE), ShowWindow(gameList, SW_SHOWNA);
            else if (surface) ShowWindow(surface, SW_HIDE);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    char opts[256] = {};
    GetEnvironmentVariableA("EMU_STANDIN", opts, sizeof opts);
    bool child = false;
    char* ctx = nullptr;
    for (char* t = strtok_s(opts, ",", &ctx); t; t = strtok_s(nullptr, ",", &ctx)) {
        if (!strcmp(t, "eden")) eden = true, lichii = false;
        else if (!strcmp(t, "none")) none = true, lichii = false;
        else if (!strcmp(t, "separate")) separate = true;
        else if (!strcmp(t, "child")) child = true;
        else if (!strncmp(t, "load=", 5)) loadMs = static_cast<DWORD>(atoi(t + 5));
        else if (!strncmp(t, "stop=", 5)) stopMs = static_cast<DWORD>(atoi(t + 5));
        else if (!strcmp(t, "dialog")) dialog = true;
    }
    bool isChild = false;
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"-f")) fullscreen = true;
        if (!wcscmp(argv[i], L"--standin-child")) isChild = true;
    }
    if (child && !isChild) {
        // The windows are another process's: this one starts it with the same words and waits.
        std::wstring line = GetCommandLineW();
        line += L" --standin-child";
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        STARTUPINFOW si = {sizeof(si)};
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(exe, &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 2;
        CloseHandle(pi.hThread);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        return static_cast<int>(code);
    }
    return RunWindows();
}
