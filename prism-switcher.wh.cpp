// ==WindhawkMod==
// @id              prism-switcher
// @name            Prism Switcher
// @description     A native, customizable Alt+Tab switcher
// @version         0.1.0
// @author          Gourav
// @include         explorer.exe
// @architecture    amd64
// @compilerOptions -ldwmapi -lwtsapi32
// ==/WindhawkMod==

// ==WindhawkModSettings==
/*
- monitor: foreground
  $name: Overlay monitor
  $options:
  - foreground: Foreground window
  - cursor: Mouse pointer
  - primary: Primary monitor
- scope: all
  $name: Window scope
  $options:
  - all: All monitors
  - current: Overlay monitor only
- diagnostics: false
  $name: Diagnostic timing
  $description: Log session timings and activation results when Windhawk logging is enabled.
*/
// ==/WindhawkModSettings==

#include <windows.h>
#include <dwmapi.h>
#include <wtsapi32.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <deque>
#include <new>
#include <string_view>
#include <vector>

namespace {

constexpr wchar_t kOverlayClass[] = L"PrismSwitcher.Overlay";
constexpr UINT kBeginForward = WM_APP + 1;
constexpr UINT kBeginBackward = WM_APP + 2;
constexpr UINT kNavigate = WM_APP + 3;
constexpr UINT kCommit = WM_APP + 4;
constexpr UINT kCancel = WM_APP + 5;
constexpr UINT kSettingsChanged = WM_APP + 6;
constexpr UINT_PTR kSessionTimer = 1;
constexpr UINT_PTR kRestoreTimer = 2;
constexpr UINT kSessionInterval = 125;
constexpr UINT kRestoreInterval = 35;
constexpr ULONGLONG kRestoreBudget = 250;

enum class MonitorChoice { Foreground, Cursor, Primary };
enum class Direction { Next, Previous, Up, Down };

struct Settings {
    MonitorChoice monitor = MonitorChoice::Foreground;
    bool monitorOnly = false;
    bool diagnostics = false;
};

bool StringSettingEquals(PCWSTR key, std::wstring_view value) {
    PCWSTR setting = Wh_GetStringSetting(key);
    if (!setting) {
        return false;
    }
    const bool equal = value == setting;
    Wh_FreeStringSetting(setting);
    return equal;
}

Settings ReadSettings() {
    Settings settings;
    if (StringSettingEquals(L"monitor", L"cursor")) {
        settings.monitor = MonitorChoice::Cursor;
    } else if (StringSettingEquals(L"monitor", L"primary")) {
        settings.monitor = MonitorChoice::Primary;
    }
    settings.monitorOnly = StringSettingEquals(L"scope", L"current");
    settings.diagnostics = Wh_GetIntSetting(L"diagnostics") != 0;
    return settings;
}

struct WindowId {
    HWND hwnd = nullptr;
    DWORD thread = 0;
    DWORD process = 0;

    static WindowId Read(HWND hwnd) {
        WindowId id{hwnd};
        if (hwnd) {
            id.thread = GetWindowThreadProcessId(hwnd, &id.process);
        }
        return id;
    }

    explicit operator bool() const { return thread != 0; }
    bool operator==(const WindowId&) const = default;
    bool Exists() const { return *this && *this == Read(hwnd); }
};

DWORD ShellProcess() {
    return WindowId::Read(GetShellWindow()).process;
}

bool IsCloaked(HWND hwnd) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked;
}

// APPWINDOW lets an application explicitly expose an otherwise owned window.
bool IsTaskSurface(HWND hwnd) {
    if (!IsWindowVisible(hwnd) || hwnd == GetShellWindow()) {
        return false;
    }

    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((style & WS_CHILD) || (exStyle & WS_EX_NOACTIVATE) ||
        ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW))) {
        return false;
    }

    wchar_t className[128]{};
    GetClassNameW(hwnd, className, ARRAYSIZE(className));
    const std::wstring_view name(className);
    if (name == kOverlayClass || name == L"Progman" || name == L"WorkerW" ||
        name == L"Shell_TrayWnd" || name == L"Shell_SecondaryTrayWnd" ||
        name == L"TaskListThumbnailWnd" || name == L"MultitaskingViewFrame" ||
        name == L"TaskSwitcherWnd" || name == L"#32768" ||
        (name.starts_with(L"NimbusMenu_") && !(exStyle & WS_EX_APPWINDOW))) {
        return false;
    }

    RECT rect{};
    return (IsIconic(hwnd) ||
            (GetWindowRect(hwnd, &rect) && rect.right > rect.left && rect.bottom > rect.top)) &&
           !IsCloaked(hwnd);
}

HWND TaskWindow(HWND hwnd) {
    HWND root = GetAncestor(hwnd, GA_ROOT);
    for (unsigned depth = 0; root && depth < 32; ++depth) {
        HWND owner = GetWindow(root, GW_OWNER);
        if (!owner || (GetWindowLongPtrW(root, GWL_EXSTYLE) & WS_EX_APPWINDOW) ||
            !IsTaskSurface(owner)) {
            break;
        }
        root = owner;
    }
    return root && IsTaskSurface(root) ? root : nullptr;
}

HWND ActivationTarget(HWND hwnd) {
    HWND target = hwnd;
    HWND current = hwnd;
    for (unsigned depth = 0; depth < 32; ++depth) {
        HWND popup = GetLastActivePopup(current);
        if (!popup || popup == current ||
            (GetWindowLongPtrW(popup, GWL_EXSTYLE) & WS_EX_APPWINDOW)) {
            break;
        }
        if (IsWindowVisible(popup) && IsWindowEnabled(popup) && !IsCloaked(popup) &&
            !(GetWindowLongPtrW(popup, GWL_EXSTYLE) & WS_EX_NOACTIVATE)) {
            target = popup;
        }
        current = popup;
    }
    return target;
}

HMONITOR ChooseMonitor(MonitorChoice choice, HWND foreground) {
    POINT point{};
    if (choice == MonitorChoice::Cursor && GetCursorPos(&point)) {
        return MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
    }
    if (choice != MonitorChoice::Primary && foreground) {
        return MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST);
    }
    return MonitorFromPoint(POINT{}, MONITOR_DEFAULTTOPRIMARY);
}

class WindowCatalog {
public:
    void Record(HWND foreground) {
        const auto window = WindowId::Read(TaskWindow(foreground));
        if (!window || (!history_.empty() && history_.front() == window)) {
            return;
        }
        std::erase(history_, window);
        history_.push_front(window);
        if (history_.size() > 256) {
            history_.pop_back();
        }
    }

    std::vector<WindowId> Collect(HMONITOR monitorFilter) const {
        struct Context {
            HMONITOR monitor;
            std::vector<WindowId> windows;
        } context{monitorFilter, {}};
        if (!EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
                auto& context = *reinterpret_cast<Context*>(param);
                if (context.monitor && MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) != context.monitor) {
                    return TRUE;
                }
                if (TaskWindow(hwnd) != hwnd) {
                    return TRUE;
                }
                if (const auto window = WindowId::Read(hwnd)) {
                    try {
                        context.windows.push_back(window);
                    } catch (...) {
                        return FALSE;
                    }
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&context))) {
            return {};
        }

        // Keep Z order for windows we have yet to see in the foreground.
        auto next = context.windows.begin();
        for (const auto& recent : history_) {
            auto found = std::find(next, context.windows.end(), recent);
            if (found != context.windows.end()) {
                std::rotate(next, found, found + 1);
                ++next;
            }
        }
        return context.windows;
    }

private:
    std::deque<WindowId> history_;
};

struct Runtime {
    HMODULE module = nullptr;
    HANDLE stop = nullptr;
    HANDLE uiThread = nullptr;
    std::atomic<HWND> window{nullptr};
    std::atomic<UINT_PTR> inputSession{0};
    std::atomic<DWORD> keyEpoch{0};
    std::atomic<bool> accepting{false};
};

Runtime* g_runtime = nullptr;

void PumpMessages(HANDLE stop) {
    for (;;) {
        if (MsgWaitForMultipleObjectsEx(1, &stop, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) !=
            WAIT_OBJECT_0 + 1) {
            return;
        }
        MSG message{};
        while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT &&
               PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                return;
            }
            DispatchMessageW(&message);
        }
    }
}

bool KeyDown(int key) {
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

class Keyboard {
public:
    explicit Keyboard(Runtime& runtime) : runtime_(runtime) {}

    static DWORD WINAPI Run(void* context) {
        auto& runtime = *static_cast<Runtime*>(context);
        Keyboard keyboard(runtime);
        for (const int key : {VK_LMENU, VK_RMENU, VK_TAB, VK_ESCAPE, VK_RETURN,
                              VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN}) {
            keyboard.down_[key] = KeyDown(key);
        }
        current_ = &keyboard;
        HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, runtime.module, 0);
        if (hook) {
            Wh_Log(L"Prism keyboard hook installed");
            PumpMessages(runtime.stop);
            UnhookWindowsHookEx(hook);
        } else {
            Wh_Log(L"Prism keyboard hook failed (%lu)", GetLastError());
        }
        current_ = nullptr;
        return 0;
    }

private:
    static LRESULT CALLBACK Hook(int code, WPARAM message, LPARAM param) {
        if (code == HC_ACTION && current_ &&
            current_->Handle(message, *reinterpret_cast<const KBDLLHOOKSTRUCT*>(param))) {
            return 1;
        }
        return CallNextHookEx(nullptr, code, message, param);
    }

    bool Post(UINT message, UINT_PTR session, LPARAM value = 0) const {
        return PostMessageW(runtime_.window.load(), message, session, value) != FALSE;
    }

    void End(UINT command) {
        if (const auto session = runtime_.inputSession.exchange(0)) {
            Post(command, session);
        }
    }

    bool Handle(WPARAM message, const KBDLLHOOKSTRUCT& event) {
        const bool pressed = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        if (!pressed && message != WM_KEYUP && message != WM_SYSKEYUP) {
            return false;
        }
        DWORD key = event.vkCode;
        if (key == VK_MENU) {
            key = (event.flags & LLKHF_EXTENDED) ? VK_RMENU : VK_LMENU;
        }
        if (key >= down_.size()) {
            return false;
        }
        const bool alt = key == VK_LMENU || key == VK_RMENU;
        const bool modifier = alt || key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT;
        const bool cancelModifier = key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL ||
                                    key == VK_LWIN || key == VK_RWIN;
        const auto session = runtime_.inputSession.load();

        if (pressed) {
            runtime_.keyEpoch.fetch_add(1, std::memory_order_relaxed);
        }
        if (event.flags & LLKHF_INJECTED) {
            if (session && (alt || cancelModifier || key == VK_TAB)) {
                End(kCancel);
            }
            return false;
        }

        const bool repeat = down_[key];
        down_[key] = pressed;
        if (!pressed) {
            if (alt && session) {
                const int otherAlt = key == VK_LMENU ? VK_RMENU : VK_LMENU;
                if (!down_[otherAlt] || !KeyDown(otherAlt)) {
                    End(kCommit);
                }
            }
            const bool swallowed = swallowed_[key];
            swallowed_[key] = false;
            return swallowed;
        }

        if (modifier) {
            return false;
        }

        if (!session && key != VK_TAB && !swallowed_[key]) {
            return false;
        }

        const bool forbidden = cancelModifier || KeyDown(VK_CONTROL) ||
                               KeyDown(VK_LWIN) || KeyDown(VK_RWIN);
        if (forbidden || !runtime_.accepting.load()) {
            if (session) {
                End(kCancel);
            }
            swallowed_[key] = false;
            return false;
        }

        if (!session) {
            if (repeat) {
                return swallowed_[key];
            }
            if (key != VK_TAB || !(event.flags & LLKHF_ALTDOWN) ||
                !(down_[VK_LMENU] || down_[VK_RMENU]) ||
                ShellProcess() != GetCurrentProcessId()) {
                return false;
            }
            if (++nextSession_ == 0) {
                ++nextSession_;
            }
            runtime_.inputSession.store(nextSession_);
            const UINT command = KeyDown(VK_SHIFT) ? kBeginBackward : kBeginForward;
            if (Post(command, nextSession_, reinterpret_cast<LPARAM>(GetForegroundWindow()))) {
                swallowed_[key] = true;
                return true;
            }
            runtime_.inputSession.store(0);
            return false;
        }

        if (repeat && !swallowed_[key]) {
            return false;
        }
        bool handled = true;
        switch (key) {
            case VK_TAB:
                handled = Post(kNavigate, session,
                               static_cast<LPARAM>(KeyDown(VK_SHIFT) ? Direction::Previous : Direction::Next));
                break;
            case VK_LEFT:
                handled = Post(kNavigate, session, static_cast<LPARAM>(Direction::Previous));
                break;
            case VK_RIGHT:
                handled = Post(kNavigate, session, static_cast<LPARAM>(Direction::Next));
                break;
            case VK_UP:
                handled = Post(kNavigate, session, static_cast<LPARAM>(Direction::Up));
                break;
            case VK_DOWN:
                handled = Post(kNavigate, session, static_cast<LPARAM>(Direction::Down));
                break;
            case VK_RETURN:
                End(kCommit);
                break;
            case VK_ESCAPE:
                End(kCancel);
                break;
            default:
                End(kCancel);
                handled = false;
                break;
        }
        if (handled) {
            swallowed_[key] = true;
        }
        return handled;
    }

    static inline Keyboard* current_ = nullptr;
    Runtime& runtime_;
    UINT_PTR nextSession_ = 0;
    std::array<bool, 256> down_{};
    std::array<bool, 256> swallowed_{};
};

struct Session {
    UINT_PTR id = 0;
    HWND origin = nullptr;
    HWND originTask = nullptr;
    HMONITOR monitor = nullptr;
    std::vector<WindowId> windows;
    int selected = 0;
    ULONGLONG began = 0;
};

struct Restore {
    WindowId window;
    HWND origin = nullptr;
    DWORD keyEpoch = 0;
    ULONGLONG deadline = 0;
    bool legacyTried = false;
};

class Switcher {
public:
    explicit Switcher(Runtime& runtime) : runtime_(runtime) {}

    ~Switcher() {
        runtime_.accepting.store(false);
        SetEvent(runtime_.stop);
        if (keyboardThread_) {
            WaitForSingleObject(keyboardThread_, INFINITE);
            CloseHandle(keyboardThread_);
        }
        if (foregroundHook_) {
            UnhookWinEvent(foregroundHook_);
        }
        current_ = nullptr;
        EndSession();
        ClearRestore();
        runtime_.window.store(nullptr);
        if (sessionNotifications_) {
            WTSUnRegisterSessionNotification(window_);
        }
        if (window_) {
            DestroyWindow(window_);
        }
        if (registered_) {
            UnregisterClassW(kOverlayClass, runtime_.module);
        }
    }

    static DWORD WINAPI Run(void* context) {
        try {
            auto& runtime = *static_cast<Runtime*>(context);
            Switcher switcher(runtime);
            if (switcher.Initialize()) {
                PumpMessages(runtime.stop);
            }
        } catch (...) {
            Wh_Log(L"Prism initialization failed");
        }
        return 0;
    }

private:
    bool Initialize() {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.hInstance = runtime_.module;
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = kOverlayClass;
        registered_ = RegisterClassExW(&windowClass) != 0;
        if (!registered_) {
            Wh_Log(L"Prism window class failed (%lu)", GetLastError());
            return false;
        }
        window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                 kOverlayClass, L"Prism Switcher", WS_POPUP, 0, 0, 80, 64,
                                 nullptr, nullptr, runtime_.module, this);
        if (!window_) {
            Wh_Log(L"Prism window creation failed (%lu)", GetLastError());
            return false;
        }
        const BOOL excludeFromPeek = TRUE;
        DwmSetWindowAttribute(window_, DWMWA_EXCLUDED_FROM_PEEK, &excludeFromPeek, sizeof(excludeFromPeek));

        taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
        current_ = this;
        foregroundHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                          nullptr, ForegroundEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
        if (!foregroundHook_) {
            Wh_Log(L"Prism foreground observer failed (%lu)", GetLastError());
            return false;
        }
        sessionNotifications_ = WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION) != FALSE;
        runtime_.window.store(window_);
        settings_ = ReadSettings();
        catalog_.Record(GetForegroundWindow());
        StartInput();
        return true;
    }

    void StartInput() {
        if (keyboardThread_ || failed_ || ShellProcess() != GetCurrentProcessId()) {
            return;
        }
        keyboardThread_ = CreateThread(nullptr, 0, Keyboard::Run, &runtime_, 0, nullptr);
        if (!keyboardThread_) {
            Wh_Log(L"Prism could not start the input thread (%lu)", GetLastError());
            return;
        }
        runtime_.accepting.store(!suspended_);
    }

    static void CALLBACK ForegroundEvent(HWINEVENTHOOK, DWORD, HWND hwnd, LONG object,
                                         LONG child, DWORD, DWORD) {
        if (!current_ || object != OBJID_WINDOW || child != 0) {
            return;
        }
        try {
            current_->catalog_.Record(hwnd);
            if (current_->session_.id && !current_->OriginStillFocused()) {
                current_->EndSession();
            }
            current_->StartInput();
        } catch (...) {
            current_->FailOpen();
        }
    }

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* self = reinterpret_cast<Switcher*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) {
            try {
                return self->OnMessage(hwnd, message, wParam, lParam);
            } catch (...) {
                self->FailOpen();
                return 0;
            }
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    void FailOpen() {
        if (failed_) {
            return;
        }
        failed_ = true;
        runtime_.accepting.store(false);
        runtime_.inputSession.store(0);
        EndSession();
        ClearRestore();
        Wh_Log(L"Prism returned keyboard switching to Windows after an internal error");
    }

    LRESULT OnMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        if (taskbarCreated_ && message == taskbarCreated_) {
            StartInput();
            return 0;
        }
        switch (message) {
            case kBeginForward:
            case kBeginBackward:
                Begin(wParam, reinterpret_cast<HWND>(lParam), message == kBeginBackward);
                return 0;
            case kNavigate:
                if (session_.id == wParam) {
                    Move(static_cast<Direction>(lParam));
                }
                return 0;
            case kCommit:
                if (session_.id == wParam) {
                    Commit();
                }
                return 0;
            case kCancel:
                if (session_.id == wParam) {
                    EndSession();
                }
                return 0;
            case kSettingsChanged:
                EndSession();
                ClearRestore();
                settings_ = ReadSettings();
                return 0;
            case WM_TIMER:
                if (wParam == kSessionTimer && session_.id) {
                    CheckSession();
                } else if (wParam == kRestoreTimer && restore_.window) {
                    TryActivate();
                }
                return 0;
            case WM_WTSSESSION_CHANGE:
                if (wParam == WTS_SESSION_LOCK || wParam == WTS_CONSOLE_DISCONNECT ||
                    wParam == WTS_REMOTE_DISCONNECT) {
                    suspended_ = true;
                    runtime_.accepting.store(false);
                    runtime_.inputSession.store(0);
                    EndSession();
                    ClearRestore();
                } else if (wParam == WTS_SESSION_UNLOCK ||
                           wParam == WTS_CONSOLE_CONNECT || wParam == WTS_REMOTE_CONNECT) {
                    suspended_ = false;
                    runtime_.accepting.store(!failed_ && keyboardThread_ != nullptr);
                    StartInput();
                }
                return 0;
            case WM_CLOSE:
                return 0;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    void Begin(UINT_PTR id, HWND origin, bool backward) {
        if (!runtime_.accepting.load()) {
            return;
        }
        EndSession();
        ClearRestore();

        session_.id = id;
        session_.origin = origin;
        session_.originTask = TaskWindow(origin);
        session_.began = GetTickCount64();
        if (!OriginStillFocused()) {
            EndSession();
            return;
        }
        session_.monitor = ChooseMonitor(settings_.monitor, origin);
        catalog_.Record(origin);
        session_.windows = catalog_.Collect(settings_.monitorOnly ? session_.monitor : nullptr);
        if (session_.windows.empty()) {
            EndSession();
            return;
        }

        const auto active = std::find_if(session_.windows.begin(), session_.windows.end(),
            [&](const WindowId& candidate) { return candidate.hwnd == session_.originTask; });
        if (active == session_.windows.end()) {
            session_.selected = backward ? static_cast<int>(session_.windows.size()) - 1 : 0;
        } else {
            session_.selected = static_cast<int>(active - session_.windows.begin());
            Move(backward ? Direction::Previous : Direction::Next);
        }
        if (!SetTimer(window_, kSessionTimer, kSessionInterval, nullptr)) {
            FailOpen();
        }
        if (settings_.diagnostics) {
            Wh_Log(L"Prism session %llu: %zu windows in %llu ms",
                   static_cast<unsigned long long>(id), session_.windows.size(),
                   GetTickCount64() - session_.began);
        }
    }

    bool OriginStillFocused() const {
        const HWND foreground = GetForegroundWindow();
        return foreground == session_.origin ||
               (session_.originTask && TaskWindow(foreground) == session_.originTask);
    }

    void CheckSession() {
        if (runtime_.inputSession.load() != session_.id || !KeyDown(VK_MENU) || !OriginStillFocused()) {
            EndSession();
        }
    }

    void Move(Direction direction) {
        const int count = static_cast<int>(session_.windows.size());
        const int step = direction == Direction::Previous || direction == Direction::Up ? -1 : 1;
        for (int index = (session_.selected + step + count) % count;
             index != session_.selected; index = (index + step + count) % count) {
            const auto& candidate = session_.windows[index];
            if (candidate.Exists() && IsTaskSurface(candidate.hwnd)) {
                session_.selected = index;
                return;
            }
        }
    }

    void EndSession() {
        if (!session_.id) {
            return;
        }
        UINT_PTR expected = session_.id;
        runtime_.inputSession.compare_exchange_strong(expected, 0);
        KillTimer(window_, kSessionTimer);
        session_ = {};
    }

    void Commit() {
        const WindowId chosen = session_.windows[session_.selected];
        const HWND origin = GetForegroundWindow();
        const bool valid = OriginStillFocused() && chosen.Exists() && IsTaskSurface(chosen.hwnd);
        EndSession();
        if (!valid || TaskWindow(origin) == chosen.hwnd) {
            return;
        }

        restore_ = Restore{chosen, origin, runtime_.keyEpoch.load(),
                           GetTickCount64() + kRestoreBudget, false};
        if (IsIconic(chosen.hwnd)) {
            ShowWindowAsync(chosen.hwnd, SW_RESTORE);
        }
        TryActivate();
        if (restore_.window && !SetTimer(window_, kRestoreTimer, kRestoreInterval, nullptr)) {
            ClearRestore();
        }
    }

    void TryActivate() {
        const auto window = restore_.window;
        const HWND current = GetForegroundWindow();
        const HWND foregroundTask = TaskWindow(current);
        if (foregroundTask == window.hwnd && !IsIconic(window.hwnd)) {
            if (settings_.diagnostics) {
                Wh_Log(L"Prism activation confirmed");
            }
            ClearRestore();
            return;
        }
        if (!window.Exists() || !IsTaskSurface(window.hwnd) ||
            (current && current != restore_.origin && foregroundTask != window.hwnd) ||
            runtime_.keyEpoch.load() != restore_.keyEpoch || GetTickCount64() >= restore_.deadline) {
            if (settings_.diagnostics) {
                Wh_Log(L"Prism activation interrupted or timed out");
            }
            ClearRestore();
            return;
        }
        if (IsIconic(window.hwnd)) {
            return;
        }

        const HWND target = ActivationTarget(window.hwnd);
        if (!SetForegroundWindow(target) && !restore_.legacyTried && !IsHungAppWindow(target)) {
            restore_.legacyTried = true;
            using LegacySwitch = void(WINAPI*)(HWND, BOOL);
            const auto legacy = reinterpret_cast<LegacySwitch>(
                GetProcAddress(GetModuleHandleW(L"user32.dll"), "SwitchToThisWindow"));
            if (legacy) {
                legacy(target, TRUE);
            }
        }
        if (TaskWindow(GetForegroundWindow()) == window.hwnd) {
            if (settings_.diagnostics) {
                Wh_Log(L"Prism activation confirmed");
            }
            ClearRestore();
        }
    }

    void ClearRestore() {
        if (restore_.window) {
            KillTimer(window_, kRestoreTimer);
            restore_ = {};
        }
    }

    static inline Switcher* current_ = nullptr;
    Runtime& runtime_;
    Settings settings_;
    WindowCatalog catalog_;
    Session session_;
    Restore restore_;
    HWND window_ = nullptr;
    HANDLE keyboardThread_ = nullptr;
    HWINEVENTHOOK foregroundHook_ = nullptr;
    UINT taskbarCreated_ = 0;
    bool registered_ = false;
    bool sessionNotifications_ = false;
    bool suspended_ = false;
    bool failed_ = false;
};

}  // namespace

BOOL Wh_ModInit() {
    const DWORD process = ShellProcess();
    return !process || process == GetCurrentProcessId();
}

void Wh_ModAfterInit() {
    auto* runtime = new (std::nothrow) Runtime;
    if (!runtime) {
        return;
    }
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<PCWSTR>(&Wh_ModAfterInit), &runtime->module)) {
        delete runtime;
        return;
    }
    runtime->stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!runtime->stop) {
        delete runtime;
        return;
    }
    runtime->uiThread = CreateThread(nullptr, 0, Switcher::Run, runtime, 0, nullptr);
    if (!runtime->uiThread) {
        Wh_Log(L"Prism could not start the UI thread (%lu)", GetLastError());
        CloseHandle(runtime->stop);
        delete runtime;
        return;
    }
    g_runtime = runtime;
}

void Wh_ModSettingsChanged() {
    if (g_runtime) {
        if (const HWND window = g_runtime->window.load()) {
            PostMessageW(window, kSettingsChanged, 0, 0);
        }
    }
}

void Wh_ModBeforeUninit() {
    if (g_runtime) {
        g_runtime->accepting.store(false);
        SetEvent(g_runtime->stop);
        WaitForSingleObject(g_runtime->uiThread, INFINITE);
        CloseHandle(g_runtime->uiThread);
        CloseHandle(g_runtime->stop);
        delete g_runtime;
        g_runtime = nullptr;
    }
}
