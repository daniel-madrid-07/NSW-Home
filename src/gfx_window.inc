// Included by gfx.cpp (inside namespace gfx): the window's drawing target and the
// drawing diagnostics log (issue #15: a window that stays white on some PCs).
//
// The window is drawn by the first of these that works, in order:
//   1. Direct3D 11 on the graphics card that drives the window's monitor,
//   2. Direct3D 11 on the default card (when that is another one),
//   3. WARP (Direct3D 11 on the processor),
//   4. a Direct2D window target drawn in software.
// Each is checked with a black frame put on the screen before it is taken. A target
// that keeps failing to draw is dropped for the next one; a lost device starts the
// list again. When nothing works the window shows a plain message with the log's path
// (see PaintFailure) instead of staying white.
//
// NSWHOME_RENDERER=hw|warp|software forces one (hw: 1 then 2).
// NSWHOME_LOG=1 writes the log to the data folder (nswhome.log), NSWHOME_LOG=<file>
// there; without it the log is still written as soon as anything in the drawing setup
// fails. NSWHOME_GFX_FAULT (tests only, comma-separated): hwmon, hwdef, warp, software
// make that step fail; present makes every Direct3D present fail; lost loses the
// device once; vblank makes every present wait 300 ms on the screen's refresh.

// ---- the log ----------------------------------------------------------------

static std::wstring diagPath;
static bool diagOn = false;
static std::vector<std::wstring> diagEarly; // lines from before the file was opened
static const ULONGLONG diagStart = GetTickCount64();

static void DiagWrite(const std::wstring& line) {
    FILE* f = nullptr;
    if (diagPath.empty() || _wfopen_s(&f, diagPath.c_str(), L"a, ccs=UTF-8") || !f) return;
    fputws(line.c_str(), f);
    fputwc(L'\n', f);
    fclose(f);
}

// From now on every line goes to the file, the ones kept so far first.
static void DiagOpen() {
    if (diagOn || diagPath.empty()) return;
    diagOn = true;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(diagPath.c_str(), GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh || fa.nFileSizeLow > (1u << 20)))
        DeleteFileW(diagPath.c_str()); // never grows past a megabyte
    for (const std::wstring& l : diagEarly) DiagWrite(l);
    diagEarly.clear();
}

void Diag(const wchar_t* fmt, ...) {
    wchar_t text[1024];
    int at = swprintf_s(text, L"%8llu ms  ", GetTickCount64() - diagStart);
    if (at < 0) at = 0;
    va_list args;
    va_start(args, fmt);
    _vsnwprintf_s(text + at, ARRAYSIZE(text) - at, _TRUNCATE, fmt, args);
    va_end(args);
    if (diagOn) DiagWrite(text);
    else if (diagEarly.size() < 500) diagEarly.push_back(text);
}

static std::wstring EnvText(const wchar_t* name) {
    wchar_t v[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(name, v, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(v) : std::wstring();
}

void DiagInit(const std::wstring& defaultPath) {
    diagPath = defaultPath;
    const std::wstring v = EnvText(L"NSWHOME_LOG");
    if (v.empty() || v == L"0") return;
    if (v != L"1") diagPath = v;
    DiagOpen();
}

std::wstring DiagPath() {
    return diagPath;
}

// ---- the window's target ----------------------------------------------------

enum Stage { kMonitorGpu, kDefaultGpu, kWarp, kSoftware, kStages, kNoTarget = kStages };
static const wchar_t* const kStageNames[] = {L"hardware (monitor's GPU)", L"hardware (default GPU)", L"WARP",
                                             L"software window target", L"none"};

static ComPtr<ID3D11Device> d3dDev;
static ComPtr<ID2D1Device> d2dDev;
static ComPtr<ID2D1DeviceContext> dc;
static ComPtr<IDXGISwapChain1> swapChain;
static int stage = kNoTarget;
static int firstStage = kMonitorGpu, lastStage = kSoftware; // NSWHOME_RENDERER narrows these
static bool vsync = true;         // paced by Present waiting on the refresh; false: by a timer
static int slowPresents = 0;      // presents in a row that waited far longer than a refresh
static int failStreak = 0;        // frames in a row that could not be put on the screen
static int presentsLogged = 0;
static bool presented = false;    // a frame has reached the window
static bool occludedSaid = false, lostOnce = false;
static float frameMs = 1000.0f / 60.0f;
static LARGE_INTEGER lastFrame = {};
static ULONGLONG lastRetry = 0;

static bool Fault(const wchar_t* token) {
    static const std::wstring faults = L"," + EnvText(L"NSWHOME_GFX_FAULT") + L",";
    return faults.find(L"," + std::wstring(token) + L",") != std::wstring::npos;
}

static void ClientSize(UINT& w, UINT& h) {
    RECT rc = {};
    GetClientRect(window, &rc);
    w = static_cast<UINT>((std::max)(1L, rc.right - rc.left));
    h = static_cast<UINT>((std::max)(1L, rc.bottom - rc.top));
}

static void DropTarget() {
    if (dc) dc->SetTarget(nullptr);
    brush.Reset();
    rt.Reset();
    hwndRt.Reset();
    swapChain.Reset();
    dc.Reset();
    d2dDev.Reset();
    d3dDev.Reset();
    stage = kNoTarget;
}

// A refresh rate a clock can be taken from: 0 and 1 mean "the hardware's default",
// and a virtual display can report anything.
static bool SaneHz(DWORD hz) {
    return hz >= 20 && hz <= 1000;
}

static DWORD RefreshOf(const wchar_t* device) {
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    return EnumDisplaySettingsW(device, ENUM_CURRENT_SETTINGS, &dm) ? dm.dmDisplayFrequency : 0;
}

// Every adapter and its outputs into the log; returns the one whose output shows
// `monitor` (null if none does, or it is a software adapter).
static ComPtr<IDXGIAdapter1> AdapterForMonitor(HMONITOR monitor) {
    ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        Diag(L"CreateDXGIFactory1: hr=0x%08X", static_cast<unsigned>(hr));
        return nullptr;
    }
    ComPtr<IDXGIAdapter1> found;
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; i++) {
        DXGI_ADAPTER_DESC1 d = {};
        adapter->GetDesc1(&d);
        const bool software = (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
        Diag(L"adapter %u: %s  vendor 0x%04X device 0x%04X  LUID %08X:%08X  %llu MB%s%s", i, d.Description, d.VendorId,
             d.DeviceId, static_cast<unsigned>(d.AdapterLuid.HighPart), d.AdapterLuid.LowPart,
             static_cast<unsigned long long>(d.DedicatedVideoMemory >> 20), software ? L"  (software)" : L"",
             i == 0 ? L"  (default)" : L"");
        ComPtr<IDXGIOutput> output;
        for (UINT o = 0; adapter->EnumOutputs(o, &output) != DXGI_ERROR_NOT_FOUND; o++) {
            DXGI_OUTPUT_DESC od = {};
            output->GetDesc(&od);
            const RECT& r = od.DesktopCoordinates;
            Diag(L"  output %u: %s  %ldx%ld at %ld,%ld  %lu Hz%s%s", o, od.DeviceName, r.right - r.left, r.bottom - r.top,
                 r.left, r.top, RefreshOf(od.DeviceName), od.AttachedToDesktop ? L"" : L"  (not on the desktop)",
                 od.Monitor == monitor ? L"  <- the window's monitor" : L"");
            if (od.Monitor == monitor && !found && !software) found = adapter;
            output.Reset();
        }
        adapter.Reset();
    }
    return found;
}

static HRESULT BindBackBuffer() {
    ComPtr<IDXGISurface> surface;
    HRESULT hr = swapChain->GetBuffer(0, IID_PPV_ARGS(&surface));
    if (FAILED(hr)) return hr;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
    ComPtr<ID2D1Bitmap1> target;
    hr = dc->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target);
    if (FAILED(hr)) return hr;
    dc->SetTarget(target.Get());
    dc->SetDpi(96.0f, 96.0f);
    return S_OK;
}

static void Said(const wchar_t* what, HRESULT hr) {
    Diag(L"  %s: hr=0x%08X", what, static_cast<unsigned>(hr));
}

// Direct3D 11 on `adapter` (null: the driver type's default), Direct2D on top of it,
// and a swap chain on the window.
static HRESULT TryDirect3D(IDXGIAdapter1* adapter, D3D_DRIVER_TYPE type) {
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                  D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3,  D3D_FEATURE_LEVEL_9_2,
                                  D3D_FEATURE_LEVEL_9_1};
    const D3D_DRIVER_TYPE driver = adapter ? D3D_DRIVER_TYPE_UNKNOWN : type;
    D3D_FEATURE_LEVEL got = {};
    ComPtr<ID3D11Device> device;
    HRESULT hr = D3D11CreateDevice(adapter, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels),
                                   D3D11_SDK_VERSION, &device, &got, nullptr);
    if (hr == E_INVALIDARG) // a system without 11.1
        hr = D3D11CreateDevice(adapter, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels + 1,
                               ARRAYSIZE(levels) - 1, D3D11_SDK_VERSION, &device, &got, nullptr);
    Diag(L"  D3D11CreateDevice: hr=0x%08X, feature level %X.%X", static_cast<unsigned>(hr), (got >> 12) & 15, (got >> 8) & 15);
    if (FAILED(hr)) return hr;
    ComPtr<IDXGIDevice1> dxgiDevice;
    ComPtr<IDXGIAdapter> used;
    ComPtr<IDXGIFactory2> factory;
    ComPtr<ID2D1Factory1> factory1;
    if (FAILED(hr = device.As(&dxgiDevice)) || FAILED(hr = dxgiDevice->GetAdapter(&used)) ||
        FAILED(hr = used->GetParent(IID_PPV_ARGS(&factory)))) {
        Said(L"DXGI device/factory", hr);
        return hr;
    }
    DXGI_ADAPTER_DESC ad = {};
    used->GetDesc(&ad);
    Diag(L"  device on: %s (LUID %08X:%08X)", ad.Description, static_cast<unsigned>(ad.AdapterLuid.HighPart), ad.AdapterLuid.LowPart);
    if (FAILED(hr = d2d.As(&factory1))) {
        Said(L"ID2D1Factory1", hr);
        return hr;
    }
    ComPtr<ID2D1Device> device2d;
    ComPtr<ID2D1DeviceContext> context;
    if (FAILED(hr = factory1->CreateDevice(dxgiDevice.Get(), &device2d))) {
        Said(L"ID2D1Factory1::CreateDevice", hr);
        return hr;
    }
    if (FAILED(hr = device2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context))) {
        Said(L"CreateDeviceContext", hr);
        return hr;
    }
    UINT w, h;
    ClientSize(w, h);
    DXGI_SWAP_CHAIN_DESC1 sd = {};
    sd.Width = w;
    sd.Height = h;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 1;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; // the same presentation the old window target used
    ComPtr<IDXGISwapChain1> chain;
    hr = factory->CreateSwapChainForHwnd(device.Get(), window, &sd, nullptr, nullptr, &chain);
    Diag(L"  CreateSwapChainForHwnd %ux%u: hr=0x%08X", w, h, static_cast<unsigned>(hr));
    if (FAILED(hr)) return hr;
    factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); // full screen is ours
    d3dDev = device;
    d2dDev = device2d;
    dc = context;
    swapChain = chain;
    if (FAILED(hr = BindBackBuffer())) {
        Said(L"back buffer", hr);
        return hr;
    }
    rt = dc;
    return S_OK;
}

static HRESULT TrySoftware() {
    UINT w, h;
    ClientSize(w, h);
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f); // fixed 96 DPI: the design space is scaled by hand
    HRESULT hr = d2d->CreateHwndRenderTarget(
        props, D2D1::HwndRenderTargetProperties(window, D2D1::SizeU(w, h),
                                                vsync ? D2D1_PRESENT_OPTIONS_NONE : D2D1_PRESENT_OPTIONS_IMMEDIATELY),
        hwndRt.GetAddressOf());
    Said(L"CreateHwndRenderTarget (software)", hr);
    if (FAILED(hr)) return hr;
    rt = hwndRt;
    return S_OK;
}

// One black frame through the whole path, to the screen.
static HRESULT TestFrame() {
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0));
    HRESULT hr = rt->EndDraw();
    if (SUCCEEDED(hr) && swapChain) hr = swapChain->Present(0, 0);
    if (SUCCEEDED(hr) && swapChain && Fault(L"present")) hr = E_FAIL;
    Said(L"first frame (EndDraw + Present)", hr);
    if (hr == DXGI_STATUS_OCCLUDED) Diag(L"  the window is occluded (not an error)");
    return hr;
}

static const wchar_t* const kFaultNames[] = {L"hwmon", L"hwdef", L"warp", L"software"};

// The first target from stage `from` on that works.
static bool Choose(int from) {
    DropTarget();
    generation++; // every picture belongs to the old device
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(monitor, &mi);
    const DWORD hz = RefreshOf(mi.szDevice);
    frameMs = SaneHz(hz) ? 1000.0f / hz : 1000.0f / 60.0f;
    Diag(L"window's monitor: %s, %lu Hz%s", mi.szDevice, hz, SaneHz(hz) ? L"" : L" (not usable as a clock: 60 assumed)");
    ComPtr<IDXGIAdapter1> mine = AdapterForMonitor(monitor);
    if (!mine) Diag(L"no hardware adapter shows the window's monitor: the default one is used");
    for (int s = (std::max)(from, firstStage); s <= lastStage; s++) {
        Diag(L"trying %s", kStageNames[s]);
        HRESULT hr = E_FAIL;
        if (Fault(kFaultNames[s])) {
            Diag(L"  fault injected (NSWHOME_GFX_FAULT)");
        } else if (s == kMonitorGpu) {
            if (!mine) {
                Diag(L"  skipped: no adapter of its own");
                continue;
            }
            hr = TryDirect3D(mine.Get(), D3D_DRIVER_TYPE_UNKNOWN);
        } else if (s == kDefaultGpu) {
            hr = TryDirect3D(nullptr, D3D_DRIVER_TYPE_HARDWARE);
        } else if (s == kWarp) {
            hr = TryDirect3D(nullptr, D3D_DRIVER_TYPE_WARP);
        } else {
            hr = TrySoftware();
        }
        if (SUCCEEDED(hr)) {
            hr = rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), brush.GetAddressOf());
            if (FAILED(hr)) Said(L"CreateSolidColorBrush", hr);
        }
        if (SUCCEEDED(hr)) hr = TestFrame();
        if (SUCCEEDED(hr)) {
            stage = s;
            failStreak = 0;
            UINT w, h;
            ClientSize(w, h);
            Fit(static_cast<float>(w), static_cast<float>(h));
            Diag(L"drawing with: %s; clock: %s", kStageNames[s], vsync ? L"the screen's refresh (Present waits)" : L"timer");
            return true;
        }
        DiagOpen(); // something in the drawing setup failed: the log is always written
        DropTarget();
    }
    // Nothing works: draw into a small picture nobody sees (so the menu still runs)
    // and let the window say so (PaintFailure).
    DiagOpen();
    Diag(L"NO WAY TO DRAW THE WINDOW: it shows a message instead");
    offscreen.Reset();
    if (SUCCEEDED(wic->CreateBitmap(64, 36, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, offscreen.GetAddressOf())) &&
        SUCCEEDED(d2d->CreateWicBitmapRenderTarget(
            offscreen.Get(),
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                         D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
            rt.GetAddressOf())))
        rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), brush.GetAddressOf());
    Fit(64, 36);
    stage = kNoTarget;
    lastRetry = GetTickCount64();
    InvalidateRect(window, nullptr, TRUE);
    return false;
}

bool AttachWindow(HWND hwnd) {
    window = hwnd;
    const std::wstring force = EnvText(L"NSWHOME_RENDERER");
    if (force == L"hw") lastStage = kDefaultGpu;
    else if (force == L"warp") firstStage = lastStage = kWarp;
    else if (force == L"software") firstStage = lastStage = kSoftware;
    if (!force.empty()) Diag(L"NSWHOME_RENDERER=%s", force.c_str());
    Choose(kMonitorGpu);
    return rt != nullptr; // false only when not even the hidden picture could be made
}

bool WindowFailed() {
    return window && stage == kNoTarget;
}

bool Presented() {
    return presented;
}

const wchar_t* RendererName() {
    return kStageNames[stage];
}

void PaintFailure(HDC hdc, const RECT& rc) {
    FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    std::wstring text = L"NSW-Home could not draw its picture on this PC.\n\nWhat it tried was written to:\n" + diagPath +
                        L"\n\nPlease attach that file to an issue on GitHub.";
    RECT box = rc;
    InflateRect(&box, -40, -40);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(235, 235, 235));
    HGDIOBJ old = SelectObject(hdc, GetStockObject(DEFAULT_GUI_FONT));
    DrawTextW(hdc, text.c_str(), -1, &box, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(hdc, old);
}

void Resize(UINT w, UINT h) {
    if (!window || w == 0 || h == 0) return;
    if (hwndRt) {
        hwndRt->Resize(D2D1::SizeU(w, h));
    } else if (swapChain) {
        dc->SetTarget(nullptr);
        HRESULT hr = swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
        if (SUCCEEDED(hr)) hr = BindBackBuffer();
        if (FAILED(hr)) {
            DiagOpen();
            Diag(L"resize to %ux%u: hr=0x%08X; drawing set up again", w, h, static_cast<unsigned>(hr));
            Choose(kMonitorGpu);
            return;
        }
    } else {
        return; // no target: the hidden picture keeps its size
    }
    Fit(static_cast<float>(w), static_cast<float>(h));
}

// Without the refresh to wait on (it was found not to be a usable clock, or the window
// is occluded), frames are spaced by a timer.
static void Pace() {
    LARGE_INTEGER f, now;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&now);
    const double ms = lastFrame.QuadPart ? (now.QuadPart - lastFrame.QuadPart) * 1000.0 / f.QuadPart : 1e9;
    if (ms < frameMs) Sleep(static_cast<DWORD>(frameMs - ms));
}

bool End() {
    if (!window) return SUCCEEDED(rt->EndDraw()); // offscreen
    if (stage == kNoTarget) {
        rt->EndDraw();
        if (GetTickCount64() - lastRetry > 10000) { // maybe a driver came back
            Diag(L"trying again to draw the window");
            if (Choose(kMonitorGpu)) InvalidateRect(window, nullptr, TRUE);
        }
        Sleep(50);
        return false;
    }
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    HRESULT hr = rt->EndDraw();
    if (presented && !lostOnce && Fault(L"lost")) {
        lostOnce = true;
        hr = D2DERR_RECREATE_TARGET;
    }
    bool occluded = false;
    if (SUCCEEDED(hr) && swapChain) {
        if (vsync && Fault(L"vblank")) Sleep(300);
        hr = swapChain->Present(vsync ? 1 : 0, 0);
        if (Fault(L"present")) hr = E_FAIL;
        occluded = hr == DXGI_STATUS_OCCLUDED;
    }
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    const double ms = (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart;
    if (presentsLogged < 5) {
        presentsLogged++;
        Diag(L"frame %d: EndDraw/Present hr=0x%08X, %.1f ms", presentsLogged, static_cast<unsigned>(hr), ms);
    }
    if (occluded && !occludedSaid) {
        occludedSaid = true;
        Diag(L"the window is occluded: frames are spaced by a timer while it is");
    }
    if (hr == D2DERR_RECREATE_TARGET || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        DiagOpen();
        Diag(L"device lost (hr=0x%08X, reason 0x%08X): drawing set up again", static_cast<unsigned>(hr),
             d3dDev ? static_cast<unsigned>(d3dDev->GetDeviceRemovedReason()) : 0u);
        Choose(kMonitorGpu);
        return false;
    }
    if (FAILED(hr)) {
        DiagOpen();
        if (failStreak < 5) Diag(L"%s: a frame failed, hr=0x%08X", kStageNames[stage], static_cast<unsigned>(hr));
        if (++failStreak >= 3) {
            Diag(L"%s keeps failing: the next way is tried", kStageNames[stage]);
            Choose(stage + 1);
        }
        return false;
    }
    failStreak = 0;
    if (!presented) {
        presented = true;
        Diag(L"first frame drawn in the window at %llu ms", GetTickCount64() - diagStart);
    }
    // A refresh that holds a frame back far longer than any screen would is no clock.
    if (vsync && !occluded && ms > 200.0) {
        if (++slowPresents >= 2) {
            vsync = false;
            Diag(L"presents wait %.0f ms on the refresh: clock is now a timer (%.1f ms a frame)", ms, frameMs);
            if (hwndRt) Choose(stage); // its presents wait on their own: made again without
        }
    } else if (vsync) {
        slowPresents = 0;
    }
    if (!vsync || occluded) Pace();
    QueryPerformanceCounter(&lastFrame);
    return true;
}

void ReleaseWindowTarget() {
    DropTarget();
    window = nullptr;
}
