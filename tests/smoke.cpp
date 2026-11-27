#include <windows.h>
#include <array>
#include <atomic>
#include <string_view>

namespace {

HWND shellFixture = nullptr;
std::array<std::atomic<bool>, 256> testKeyDown{};
std::atomic<bool> emulateKeys{false};
std::atomic<HWND> fixtureForeground{nullptr};

SHORT WINAPI FixtureKeyState(int key) {
    if (emulateKeys) {
        return testKeyDown.at(static_cast<size_t>(key)) ? static_cast<SHORT>(0x8000) : 0;
    }
    return ::GetAsyncKeyState(key);
}

HWND WINAPI FixtureShellWindow() {
    return shellFixture ? shellFixture : ::GetShellWindow();
}

HWND WINAPI FixtureGetForegroundWindow() {
    const HWND simulated = fixtureForeground.load();
    return simulated ? simulated : ::GetForegroundWindow();
}

BOOL WINAPI FixtureSetForegroundWindow(HWND window) {
    if (fixtureForeground.load()) {
        fixtureForeground.store(window);
        return TRUE;
    }
    return ::SetForegroundWindow(window);
}

int FixtureIntSetting(std::wstring_view name) {
    if (name == L"animations" || name == L"closeMotion") {
        return 1;
    }
    return name == L"motionDuration" ? 400 : 0;
}

BOOL WINAPI FixtureSystemParametersInfo(UINT action, UINT parameter, PVOID data, UINT flags) {
    if (action == SPI_GETCLIENTAREAANIMATION) {
        *static_cast<BOOL*>(data) = TRUE;
        return TRUE;
    }
    if (action == SPI_GETHIGHCONTRAST) {
        static_cast<HIGHCONTRASTW*>(data)->dwFlags = 0;
        return TRUE;
    }
    return ::SystemParametersInfoW(action, parameter, data, flags);
}

}  // namespace

#define GetAsyncKeyState FixtureKeyState
#define GetShellWindow FixtureShellWindow
#define GetForegroundWindow FixtureGetForegroundWindow
#define SetForegroundWindow FixtureSetForegroundWindow
#define Wh_GetIntSetting FixtureIntSetting
#define SystemParametersInfoW FixtureSystemParametersInfo
#include "../prism-switcher.wh.cpp"
#undef SystemParametersInfoW
#undef Wh_GetIntSetting
#undef SetForegroundWindow
#undef GetForegroundWindow
#undef GetShellWindow
#undef GetAsyncKeyState

#include <cstdio>
#include <cstdlib>
#include <psapi.h>

namespace {

int failures = 0;

void Check(bool condition, const char* label) {
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", label);
    failures += !condition;
}

LRESULT CALLBACK FixtureProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        HBRUSH brush = CreateSolidBrush(static_cast<COLORREF>(GetWindowLongPtrW(window, GWLP_USERDATA)));
        FillRect(dc, &paint.rcPaint, brush);
        DeleteObject(brush);
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

void Pump() {
    MSG msg{};
    for (int remaining = 256; remaining && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); --remaining) {
        DispatchMessageW(&msg);
    }
    DwmFlush();
}

HWND MakeWindow(PCWSTR name, COLORREF color, DWORD style = WS_OVERLAPPEDWINDOW,
                DWORD ex = 0, HWND owner = nullptr, int x = 30) {
    const HWND window = CreateWindowExW(ex, L"PrismSmoke.Fixture", name, style, x, 42, 350, 274,
        owner, nullptr, GetModuleHandleW(nullptr), reinterpret_cast<void*>(static_cast<UINT_PTR>(color)));
    return window;
}

POINT PreviewCenter(const Layout& layout, int slot, const PanelPose& pose = {}) {
    const auto area = layout.Preview(slot);
    const float x = layout.width / 2 + ((area.left + area.right - layout.width) / 2) * pose.scaleX;
    const float y = layout.height / 2 + ((area.top + area.bottom - layout.height) / 2) * pose.scaleY;
    return {std::lround(x * layout.scale), std::lround(y * layout.scale)};
}

COLORREF SamplePreview(const Layout& layout, int slot, const PanelPose& pose = {}) {
    const auto point = PreviewCenter(layout, slot, pose);
    HDC screen = GetDC(nullptr);
    const COLORREF color = GetPixel(screen, layout.bounds.left + point.x, layout.bounds.top + point.y);
    ReleaseDC(nullptr, screen);
    return color;
}

bool Near(COLORREF a, COLORREF b) {
    return a != CLR_INVALID && std::abs(GetRValue(a) - GetRValue(b)) < 18 &&
           std::abs(GetGValue(a) - GetGValue(b)) < 18 && std::abs(GetBValue(a) - GetBValue(b)) < 18;
}

ULONGLONG PrivateBytes() {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                         sizeof(counters));
    return counters.PrivateUsage;
}

void TestKeyboard(HWND messageWindow) {
    Runtime runtime;
    runtime.window = messageWindow;
    runtime.accepting = true;
    Keyboard keyboard(runtime);
    shellFixture = messageWindow;
    emulateKeys = true;

    const auto event = [&](DWORD key, bool pressed, DWORD flags = 0) {
        if (testKeyDown[VK_LMENU] || testKeyDown[VK_RMENU]) {
            flags |= LLKHF_ALTDOWN;
        }
        KBDLLHOOKSTRUCT input{};
        input.vkCode = key;
        input.flags = flags;
        const bool handled = keyboard.Handle(pressed ? WM_KEYDOWN : WM_KEYUP, input);
        if (!(flags & LLKHF_INJECTED)) {
            testKeyDown[key] = pressed;
            testKeyDown[VK_MENU] = testKeyDown[VK_LMENU] || testKeyDown[VK_RMENU];
            testKeyDown[VK_SHIFT] = testKeyDown[VK_LSHIFT] || testKeyDown[VK_RSHIFT];
            testKeyDown[VK_CONTROL] = testKeyDown[VK_LCONTROL] || testKeyDown[VK_RCONTROL];
        }
        return handled;
    };
    const auto read = [&](UINT message, UINT_PTR session) {
        MSG posted{};
        const bool matches = PeekMessageW(&posted, messageWindow, kBeginForward, kCancel, PM_REMOVE) &&
                             posted.message == message && posted.wParam == session;
        if (matches && (message == kBeginForward || message == kBeginBackward)) {
            runtime.pendingBegin.store(0);
        }
        return matches;
    };

    bool ok = !event(VK_LMENU, true);
    ok &= event(VK_TAB, true);
    const auto quick = runtime.inputSession.load();
    ok &= event(VK_TAB, false);
    ok &= !event(VK_LMENU, false);
    ok &= quick && read(kBeginForward, quick) && read(kCommit, quick) && !runtime.inputSession.load();
    Check(ok, "forward tap queues Begin then Commit and pairs the captured Tab");

    ok = !event(VK_LMENU, true);
    ok &= !event(VK_LSHIFT, true);
    ok &= event(VK_TAB, true);
    const auto reverse = runtime.inputSession.load();
    ok &= read(kBeginBackward, reverse);
    ok &= event(VK_TAB, true);
    ok &= read(kNavigate, reverse);
    ok &= event(VK_TAB, false);
    ok &= event(VK_LEFT, true);
    ok &= read(kNavigate, reverse);
    ok &= event(VK_LEFT, false);
    ok &= event(VK_ESCAPE, true);
    ok &= read(kCancel, reverse);
    ok &= event(VK_ESCAPE, false);
    ok &= !event(VK_LSHIFT, false);
    ok &= !event(VK_LMENU, false);
    Check(ok && !runtime.inputSession.load(), "reverse cycling, arrow navigation and Escape cancellation");

    ok = !event(VK_LMENU, true);
    ok &= !event(VK_RMENU, true);
    ok &= event(VK_TAB, true);
    const auto bothAlt = runtime.inputSession.load();
    ok &= read(kBeginForward, bothAlt);
    ok &= event(VK_TAB, false);
    ok &= !event(VK_LMENU, false);
    ok &= runtime.inputSession.load() == bothAlt;
    ok &= !event(VK_RMENU, false);
    ok &= read(kCommit, bothAlt);
    Check(ok, "release waits for the last Alt key");

    ok = !event(VK_LMENU, true);
    ok &= event(VK_TAB, true);
    const auto enter = runtime.inputSession.load();
    ok &= read(kBeginForward, enter);
    ok &= event(VK_TAB, false);
    ok &= event(VK_RETURN, true);
    ok &= read(kCommit, enter);
    ok &= event(VK_RETURN, false);
    ok &= !event(VK_LMENU, false);
    Check(ok, "Enter commits without swallowing Alt release");

    ok = !event(VK_LMENU, true);
    ok &= event(VK_TAB, true);
    const auto cancel = runtime.inputSession.load();
    ok &= read(kBeginForward, cancel);
    ok &= event(VK_TAB, false);
    ok &= !event(VK_LCONTROL, true);
    ok &= read(kCancel, cancel);
    ok &= !event(VK_DELETE, true);
    ok &= !event(VK_DELETE, false);
    ok &= !event(VK_TAB, true);
    ok &= !event(VK_TAB, false);
    ok &= !event(VK_LCONTROL, false);
    ok &= !event(VK_LMENU, false);
    ok &= !event(VK_LWIN, true);
    ok &= !event(VK_TAB, true);
    ok &= !event(VK_TAB, false);
    ok &= !event(VK_LWIN, false);
    ok &= !event(VK_LCONTROL, true);
    ok &= !event(VK_RMENU, true);
    ok &= !event(VK_TAB, true);
    ok &= !event(VK_TAB, false);
    ok &= !event(VK_RMENU, false);
    ok &= !event(VK_LCONTROL, false);
    ok &= !event(VK_LMENU, true);
    ok &= !event(VK_TAB, true, LLKHF_INJECTED);
    ok &= !event(VK_TAB, false, LLKHF_INJECTED);
    ok &= !event(VK_SPACE, true);
    ok &= !event(VK_SPACE, false);
    ok &= !event(VK_F4, true);
    ok &= !event(VK_F4, false);
    ok &= !event(VK_LMENU, false);
    Check(ok && !runtime.inputSession.load(), "pass Ctrl/Win/AltGr, injected Tab, Alt+Space and Alt+F4");

    ok = !event(VK_LMENU, true);
    ok &= event(VK_TAB, true);
    const auto pending = runtime.inputSession.load();
    ok &= event(VK_TAB, false);
    ok &= !event(VK_LMENU, false);
    ok &= !event(VK_LMENU, true);
    ok &= !event(VK_TAB, true);
    ok &= !event(VK_TAB, false);
    ok &= !event(VK_LMENU, false);
    ok &= read(kBeginForward, pending) && read(kCommit, pending);
    Check(ok, "leave the next chord to Windows when the UI has an unprocessed Begin");

    shellFixture = nullptr;
    emulateKeys = false;
}

void TestMotionCurves() {
    bool panels = true;
    for (const auto motion : {PanelMotion::Slide, PanelMotion::Linear, PanelMotion::Bouncy,
                             PanelMotion::Rct, PanelMotion::Cinematic}) {
        const auto shown = OpeningPose(motion, 1);
        panels &= shown.scaleX == 1 && shown.scaleY == 1 && shown.offset == 0 && shown.opacity == 1;
        const auto closing = ClosingPose(motion, shown, 0, false);
        panels &= closing.scaleX == 1 && closing.scaleY == 1 && closing.opacity == 1;
        for (int i = 0; i <= 100; ++i) {
            const float t = i / 100.0f;
            for (const auto& pose : {OpeningPose(motion, t), ClosingPose(motion, shown, t, true)}) {
                panels &= pose.scaleX > 0 && pose.scaleX <= 1 &&
                          pose.scaleY > 0 && pose.scaleY <= 1 &&
                          pose.opacity >= 0 && pose.opacity <= 1 &&
                          std::isfinite(pose.offset);
            }
        }
    }
    const auto line = OpeningPose(PanelMotion::Rct, 0.26f);
    panels &= line.scaleY < 0.1f && line.scaleX > 0.8f &&
              OpeningPose(PanelMotion::Bouncy, 0.25f).offset < 0 &&
              ClosingPose(PanelMotion::Cinematic, {}, 0.5f, true).expansion > 0.8f;
    Check(panels, "five panel styles reach steady state and stay within the drawing surface");
    Check(NavigationAt(NavigationMotion::Linear, 0.25f) == 0.25f &&
          NavigationAt(NavigationMotion::Smooth, 0.25f) < 0.25f &&
          NavigationAt(NavigationMotion::Bouncy, 0.25f) > 1,
          "linear, smooth and bouncy card curves differ");
    Check(ParseAccent(L"#73a9F8") == 0x73A9F8 && ParseAccent(L"01FE20") == 0x01FE20 &&
          ParseAccent(L"system") == 0xFFFFFFFF && ParseAccent(L"#01XYZ0") == 0xFFFFFFFF,
          "preserve custom hex accents and accept Windows fallback");
}

ULONGLONG ThreadCpuTime(HANDLE thread) {
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetThreadTimes(thread, &created, &exited, &kernel, &user)) {
        return 0;
    }
    const ULARGE_INTEGER k{{kernel.dwLowDateTime, kernel.dwHighDateTime}};
    const ULARGE_INTEGER u{{user.dwLowDateTime, user.dwHighDateTime}};
    return k.QuadPart + u.QuadPart;
}

template <typename Predicate>
bool WaitUntil(Predicate condition) {
    for (int attempt = 0; attempt < 100 && !condition(); ++attempt) {
        Pump();
        Sleep(5);
    }
    return condition();
}

void TestShellSession(HWND overlay, HWND first, HWND second) {
    auto& runtime = *g_runtime;
    const HWND proxy = runtime.focusProxy.load();
    Check(proxy != nullptr, "initialize the transparent focus window");
    if (!proxy) {
        return;
    }
    fixtureForeground.store(first);
    runtime.accepting.store(true);
    emulateKeys.store(true);

    const auto sendHotkey = [&](HWND origin) {
        return PostMessageW(overlay, kShellHotkey, 0, reinterpret_cast<LPARAM>(origin)) != FALSE;
    };
    Check(sendHotkey(first) && WaitUntil([&] {
              return FixtureGetForegroundWindow() == second && !IsWindowVisible(overlay) &&
                     !IsWindowVisible(proxy);
          }),
          "commit a shell hotkey tap after Alt was released without showing the panel");

    const auto showHeldPanel = [&] {
        fixtureForeground.store(first);
        testKeyDown[VK_MENU].store(true);
        return sendHotkey(first) && WaitUntil([&] {
            return FixtureGetForegroundWindow() == proxy && runtime.inputSession.load() != 0 &&
                   IsWindowVisible(overlay);
        });
    };
    const auto checkDismissal = [&](const char* label) {
        // The layered style is set while the panel dismisses and cleared when its timer finishes.
        const auto layered = [&] { return (GetWindowLongPtrW(overlay, GWL_EXSTYLE) & WS_EX_LAYERED) != 0; };
        Check(WaitUntil([&] { return IsWindowVisible(overlay) && layered(); }) &&
              WaitUntil([&] { return !IsWindowVisible(overlay) && !layered(); }), label);
    };
    Check(showHeldPanel(), "borrow keyboard focus and show the held panel");

    Keyboard keyboard(runtime);
    KBDLLHOOKSTRUCT escape{};
    escape.vkCode = VK_ESCAPE;
    Check(keyboard.Handle(WM_SYSKEYDOWN, escape) &&
          WaitUntil([&] { return FixtureGetForegroundWindow() == first && !IsWindowVisible(proxy); }),
          "Escape returns focus to the original window");
    keyboard.Handle(WM_SYSKEYUP, escape);
    checkDismissal("finish the dismissal animation after Escape without another input");

    Check(showHeldPanel(), "open the panel again after dismissal");
    KBDLLHOOKSTRUCT alt{};
    alt.vkCode = VK_LMENU;
    keyboard.Handle(WM_SYSKEYUP, alt);
    testKeyDown[VK_MENU].store(false);
    Check(WaitUntil([&] { return FixtureGetForegroundWindow() == second && !IsWindowVisible(proxy); }),
          "release Alt to activate the selected window");
    checkDismissal("finish the dismissal animation after Alt release without another input");

    Check(showHeldPanel(), "hold a shell session open for unload");
}

void TestLifetime(HINSTANCE module, HWND first, HWND second) {
    Runtime runtime;
    runtime.module = module;
    runtime.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!runtime.stop) {
        Check(false, "create hook stop event");
        return;
    }
    const HANDLE input = CreateThread(nullptr, 0, Keyboard::Run, &runtime, 0, nullptr);
    // The accepting flag is false throughout. The installed hook forwards all real keys.
    if (input) {
        Sleep(75);
        const auto before = ThreadCpuTime(input);
        Sleep(500);
        const auto after = ThreadCpuTime(input);
        SetEvent(runtime.stop);
        const bool stopped = WaitForSingleObject(input, 3000) == WAIT_OBJECT_0;
        DWORD result = STILL_ACTIVE;
        GetExitCodeThread(input, &result);
        Check(stopped && result == ERROR_SUCCESS, "install and remove the Win32 keyboard hook");
        std::printf("idle_input_cpu_ms=%.3f over 500 ms\n", (after - before) / 10000.0);
        CloseHandle(input);
        if (!stopped) {
            std::exit(1);
        }
    } else {
        Check(false, "start the hook thread");
    }
    CloseHandle(runtime.stop);

    fixtureForeground.store(second);
    Wh_ModAfterInit();
    HWND window = nullptr;
    if (g_runtime) {
        for (int attempt = 0; !window && attempt < 100; ++attempt) {
            Sleep(10);
            window = g_runtime->window.load();
        }
    }
    Check(window && IsWindow(window) && !IsWindowVisible(window), "initialize the hidden UI through Windhawk callbacks");
    const HWND proxy = window ? g_runtime->focusProxy.load() : nullptr;
    if (window) {
        TestShellSession(window, first, second);
    }
    Wh_ModBeforeUninit();
    testKeyDown[VK_MENU].store(false);
    emulateKeys.store(false);
    Check(!g_runtime && (!window || !IsWindow(window)), "join workers and destroy the hidden UI on unload");
    Check(proxy && !IsWindow(proxy) && FixtureGetForegroundWindow() == first,
          "unload returns borrowed focus and destroys the focus window");
    fixtureForeground.store(nullptr);
}

double Millis(LARGE_INTEGER begin, LARGE_INTEGER end, LARGE_INTEGER frequency) {
    return (end.QuadPart - begin.QuadPart) * 1000.0 / frequency.QuadPart;
}

}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const PerMonitorDpi dpi;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HINSTANCE module = GetModuleHandleW(nullptr);
    WNDCLASSW klass{};
    klass.hInstance = module;
    klass.lpfnWndProc = FixtureProc;
    klass.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    klass.lpszClassName = L"PrismSmoke.Fixture";
    if (!RegisterClassW(&klass)) {
        std::printf("FAIL class (%lu)\n", GetLastError());
        return 1;
    }
    constexpr COLORREF teal = RGB(13, 132, 119);
    constexpr COLORREF pink = RGB(175, 54, 106);
    const HWND first = MakeWindow(L"Studio - editable document", teal);
    const HWND second = MakeWindow(L"Notes - a title that extends across the card", RGB(53, 71, 118),
                                   WS_OVERLAPPEDWINDOW, 0, nullptr, 400);
    const HWND minimized = MakeWindow(L"Minimized application", RGB(100, 90, 155), WS_OVERLAPPEDWINDOW,
                                      0, nullptr, 775);
    const HWND hidden = MakeWindow(L"Hidden application", teal);
    const HWND tool = MakeWindow(L"Tool window", teal, WS_POPUP, WS_EX_TOOLWINDOW);
    const HWND cloaked = MakeWindow(L"Cloaked application", teal);
    const HWND owned = MakeWindow(L"Owned dialog", teal, WS_POPUP | WS_CAPTION, 0, first);
    const HWND protectedWindow = MakeWindow(L"Protected application", teal, WS_OVERLAPPEDWINDOW,
                                            0, nullptr, 1140);
    const HWND appWindow = MakeWindow(L"Owned application", teal, WS_POPUP | WS_CAPTION,
                                     WS_EX_APPWINDOW, first);
    const HWND overlayWindow = MakeWindow(L"Prism test overlay", 0, WS_POPUP,
                                          WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST);
    Check(first && second && minimized && hidden && tool && cloaked && owned && protectedWindow &&
          appWindow && overlayWindow, "create Win32 fixtures");
    for (HWND window : {first, second, tool, cloaked, protectedWindow}) {
        ShowWindow(window, SW_SHOWNOACTIVATE);
    }
    ShowWindow(minimized, SW_SHOWMINNOACTIVE);
    const BOOL yes = TRUE;
    const bool cloakAvailable = SUCCEEDED(DwmSetWindowAttribute(cloaked, DWMWA_CLOAK, &yes, sizeof(yes)));
    const bool affinityAvailable = SetWindowDisplayAffinity(protectedWindow, WDA_EXCLUDEFROMCAPTURE);
    Pump();

    WindowCatalog catalog;
    catalog.Record(second);
    catalog.Record(first);
    const auto windows = catalog.Collect(nullptr);
    const auto found = [&](HWND window) {
        return std::find(windows.begin(), windows.end(), WindowId::Read(window)) != windows.end();
    };
    Check(windows.size() >= 3 && windows[0].hwnd == first && windows[1].hwnd == second, "seed and update MRU order");
    Check(found(minimized) && IsIconic(minimized), "keep iconic app in catalog");
    Check(cloakAvailable && !found(cloaked) && !found(hidden) && !found(tool), "exclude cloaked, hidden and tool windows");
    ShowWindow(owned, SW_SHOWNOACTIVATE);
    Check(TaskWindow(owned) == first, "map owned modal to root task");
    ShowWindow(owned, SW_HIDE);
    ShowWindow(appWindow, SW_SHOWNOACTIVATE);
    Check(TaskWindow(appWindow) == appWindow, "retain explicit owned app window");
    ShowWindow(appWindow, SW_HIDE);

    const HWND nimbus = FindWindowW(L"NimbusMenu_Content", nullptr);
    if (nimbus) {
        Check(!found(nimbus), "coexist with active Nimbus dock and exclude its window");
    } else {
        std::puts("SKIP Nimbus dock is absent");
    }
    TestKeyboard(overlayWindow);
    TestMotionCurves();
    const auto primary = ChooseMonitor(MonitorChoice::Primary, first);
    Settings settings;
    settings.theme = ThemeChoice::Dark;
    settings.accent = 0x73A9F8;
    const auto portrait = Layout::Measure({-1080, 0, 0, 1600}, 2.0f, 27, settings);
    const auto small = Layout::Measure({0, 0, 640, 480}, 2.5f, 50, settings);
    Check(portrait.bounds.left >= -1080 && portrait.bounds.right <= 0 &&
          portrait.bounds.bottom <= 1600 && portrait.columns <= 2 && portrait.Capacity() < 27 &&
          small.bounds.right <= 640 && small.bounds.bottom <= 480 && small.columns == 1,
          "fit paginated grid on high-DPI portrait and small displays");

    std::vector<WindowId> fixtures{WindowId::Read(first), WindowId::Read(second),
        WindowId::Read(minimized), WindowId::Read(protectedWindow)};
    LARGE_INTEGER frequency{}, started{}, configured{}, presented{};
    QueryPerformanceFrequency(&frequency);
    {
        Overlay overlay;
        Check(overlay.Initialize(overlayWindow), "initialize Direct2D, DirectWrite and WIC");
        QueryPerformanceCounter(&started);
        const bool configuredOk = overlay.Configure(primary, static_cast<int>(fixtures.size()), settings);
        Check(configuredOk, "configure the panel and place it on the primary work area");
        if (!configuredOk) {
            return 1;
        }
        QueryPerformanceCounter(&configured);
        overlay.SetPage(1, static_cast<int>(fixtures.size()));
        const HWND foreground = GetForegroundWindow();
        SetWindowPos(overlayWindow, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        Check(GetForegroundWindow() == foreground, "show overlay without changing foreground focus");
        ValidateRect(overlayWindow, nullptr);
        Check(overlay.Draw(1, -1, 4, 1), "present initial Direct2D frame");
        Pump();
        QueryPerformanceCounter(&presented);
        std::printf("configure_ms=%.2f first_frame_ms=%.2f\n",
                    Millis(started, configured, frequency), Millis(started, presented, frequency));
        while (overlay.HasPendingDetails()) {
            overlay.LoadDetail(fixtures, 1);
        }
        Check(overlay.Draw(1, -1, 4, 1), "render titles, app icons and registered previews");
        Pump();
        const auto& layout = overlay.Grid();
        const auto firstSample = SamplePreview(layout, 0);
        const auto well = layout.Preview(0);
        Check(overlay.HitTest(static_cast<int>((well.left + well.right) / 2 * layout.scale),
                               static_cast<int>((well.top + well.bottom) / 2 * layout.scale)) == 0,
              "hit test physical-pixel thumbnail rectangle");
        SetWindowLongPtrW(first, GWLP_USERDATA, pink);
        InvalidateRect(first, nullptr, FALSE);
        UpdateWindow(first);
        Pump();
        const auto secondSample = SamplePreview(layout, 0);
        std::printf("live_preview_samples=%06lx,%06lx\n", firstSample, secondSample);
        Check(Near(firstSample, teal) && Near(secondSample, pink), "DWM updates visible source content without redraw");
        Check(!Near(SamplePreview(layout, 2), teal) &&
              affinityAvailable && !Near(SamplePreview(layout, 3), teal), "icon fallback for minimized and capture-protected source");
        bool framesAligned = true;
        for (const auto style : {PanelMotion::Slide, PanelMotion::Linear, PanelMotion::Bouncy,
                                 PanelMotion::Rct, PanelMotion::Cinematic}) {
            overlay.EnableCardMotion(true);
            overlay.SetPose(OpeningPose(style, 0.55f));
            const bool drawn = overlay.Draw(1, 0, 4, NavigationAt(NavigationMotion::Bouncy, 0.55f), 0.7f);
            const auto point = PreviewCenter(layout, 0, overlay.Pose());
            framesAligned &= drawn && overlay.HitTest(point.x, point.y) == 0;
        }
        Check(framesAligned, "render all five panel styles with matching hit targets");
        const PanelPose compact{0.65f, 0.70f};
        overlay.SetPose(compact);
        const bool compactDrawn = overlay.Draw(1, -1, 4, 1);
        Pump();
        Check(compactDrawn && Near(SamplePreview(layout, 0, compact), pink),
              "move the live DWM preview with the animated card");
        const POINT center{layout.bounds.left + layout.PixelWidth() / 2,
                           layout.bounds.top + layout.PixelHeight() / 2};
        Check(SetDismissalInputPassthrough(overlayWindow, true) && WindowFromPoint(center) != overlayWindow,
              "pass mouse input through the dismissing panel");
        const bool dismissalDrawn = overlay.Draw(1, -1, 4, 1);
        Pump();
        Check(dismissalDrawn && Near(SamplePreview(layout, 0, compact), pink),
              "retain the live preview while mouse input passes through");
        SetDismissalInputPassthrough(overlayWindow, false);
        overlay.SetPose({});
        overlay.EnableCardMotion(false);
        ShowWindow(overlayWindow, SW_HIDE);
        overlay.Clear();

        const DWORD gdiBefore = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        const DWORD userBefore = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        const ULONGLONG memoryBefore = PrivateBytes();
        settings.acrylic = false;
        settings.columns = 2;
        settings.rows = 1;
        for (int i = 0; i < 100; ++i) {
            settings.thumbnails = (i % 2) == 0;
            if (!overlay.Configure(primary, 4, settings)) {
                Check(false, "repeat overlay layout");
                break;
            }
            overlay.SetPage(1, 4);
            while (overlay.HasPendingDetails()) {
                overlay.LoadDetail(fixtures, 1);
            }
            overlay.SetPage(3, 4);
            while (overlay.HasPendingDetails()) {
                overlay.LoadDetail(fixtures, 3);
            }
            overlay.Clear();
        }
        const DWORD gdiAfter = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        const DWORD userAfter = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        Pump();
        Sleep(150);
        const ULONGLONG memoryAfter = PrivateBytes();
        std::printf("100 sessions: gdi=%lu->%lu user=%lu->%lu private=%llu->%llu\n",
                    gdiBefore, gdiAfter, userBefore, userAfter, memoryBefore, memoryAfter);
        Check(memoryAfter <= memoryBefore + 16 * 1024 * 1024,
              "avoid allocating render targets for hidden layout changes");
        Check(gdiAfter <= gdiBefore + 1 && userAfter <= userBefore + 1, "release per-session USER and GDI resources");
        settings.theme = ThemeChoice::Light;
        settings.thumbnails = false;
        Check(overlay.Configure(primary, 4, settings), "configure light icon-only layout");
        overlay.SetPage(3, 4);
        Check(!overlay.Grid().previews && overlay.PageStart() == 2 && overlay.Draw(3, -1, 4, 1),
              "draw a later page in icon-only mode");
        overlay.Detach();
    }
    TestLifetime(module, first, second);
    for (HWND window : {overlayWindow, appWindow, owned, protectedWindow, cloaked,
                        tool, hidden, minimized, second, first}) {
        DestroyWindow(window);
    }
    UnregisterClassW(klass.lpszClassName, module);
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return failures ? 1 : 0;
}
