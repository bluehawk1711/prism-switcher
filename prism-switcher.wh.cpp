// ==WindhawkMod==
// @id              prism-switcher
// @name            Prism Switcher
// @description     A native Alt+Tab switcher with an optional Win+Tab Task View
// @version         0.5.0
// @author          Gourav
// @include         explorer.exe
// @architecture    amd64
// @compilerOptions -ld2d1 -ldwrite -ldwmapi -lwtsapi32 -lwindowscodecs -lole32 -luuid -lgdi32 -ladvapi32 -lruntimeobject -lcomctl32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Prism Switcher

Tap Alt+Tab to switch immediately. Hold Alt to browse live window previews.
Use Shift+Tab to reverse direction, the arrow keys to navigate, or click a
card. Release Alt or press Enter to select. Escape cancels.

The Settings tab controls the panel material, accent, preview mode, scale,
monitor scope, grid, and animations. Choose an accent preset or a custom
hex color. Panel motion, card navigation, and hover effects have separate
controls. Prism respects Windows transparency, high contrast, and animation
preferences.

Enable **Replace Windows Task View** in Settings on Windows 10 2004 through
22H2 to open Prism's desktop overview with Win+Tab. Use Tab to change sections
and the arrow keys to navigate. Drag windows onto desktop previews to move them.

Built for Windhawk 1.7.3 on Windows 10 x64. Keep one Alt+Tab replacement
enabled. Nimbus Menu uses separate Start and dock controls.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- theme: system
  $name: Theme
  $options:
  - system: Follow Windows
  - dark: Dark
  - light: Light
- accentPreset: automatic
  $name: Accent preset
  $description: Automatic follows Windows unless you enter a custom color below.
  $options:
  - automatic: Automatic or custom color
  - system: Windows accent
  - blue: Ocean Blue
  - violet: Prism Violet
  - teal: Lagoon Teal
  - emerald: Emerald
  - amber: Golden Amber
  - coral: Coral
  - pink: Rose Pink
  - slate: Slate
- accent: "system"
  $name: Custom accent color
  $description: Used with the automatic preset. Enter a hexadecimal color such as "#7AB2FF".
- material: acrylic
  $name: Panel material
  $options:
  - acrylic: Acrylic
  - solid: Solid
- tintOpacity: 78
  $name: Acrylic tint opacity (%)
  $description: 40 to 100. Windows transparency preferences still apply.
- thumbnails: true
  $name: Live window previews
  $description: Turn off to use a compact icon and title layout.
- minimizedThumbnails: false
  $name: Cached previews for minimized windows
  $description: Use DWM's cached preview if available. Some apps provide a blank image while minimized.
- animations: true
  $name: Animations
  $description: Enable panel, selection, and hover motion. Respects Windows animation preferences.
- panelMotion: slide
  $name: Panel motion style
  $description: Choose how the panel opens and closes.
  $options:
  - slide: Slide
  - linear: Linear
  - bouncy: Bouncy
  - rct: RCT (horizontal line reveal)
  - cinematic: Cinematic
- motionDuration: 125
  $name: Panel motion duration (ms)
  $description: 60 to 400. Dismissal takes less time.
- closeMotion: true
  $name: Animate panel dismissal
  $description: Animate after selecting a window or pressing Escape.
- expandSelection: false
  $name: Expand selected preview
  $description: Expand the selected card within Prism as the panel closes. Requires dismissal motion.
- navigationMotion: smooth
  $name: Card navigation style
  $options:
  - smooth: Smooth
  - linear: Linear
  - bouncy: Bouncy
- navigationDuration: 125
  $name: Card navigation duration (ms)
  $description: 60 to 320.
- hoverMotion: none
  $name: Hover motion
  $options:
  - none: None
  - lift: Lift
  - enlarge: Enlarge
  - liftEnlarge: Lift and enlarge
- motionRate: smooth
  $name: Motion frame rate
  $options:
  - smooth: Smooth (up to 60 fps)
  - balanced: Balanced (up to 30 fps)
- scale: 100
  $name: Interface scale (%)
  $description: 75 to 150, relative to the selected monitor's DPI.
- columns: 4
  $name: Maximum columns
  $description: 1 to 6. Prism fits fewer cards on narrow monitors.
- rows: 2
  $name: Maximum rows
  $description: 1 to 3. Additional windows appear on subsequent pages.
- cornerRadius: 20
  $name: Panel corner radius (DIP)
  $description: 0 to 28.
- holdDelay: 150
  $name: Overlay hold delay (ms)
  $description: 0 to 500. Releasing Alt before this delay switches windows immediately.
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
- taskViewEnabled: false
  $name: Replace Windows Task View
  $description: Use Win+Tab for Prism's fullscreen desktop overview on Windows 10 2004 through 22H2.
- diagnostics: false
  $name: Diagnostic timing
  $description: Log session timings and activation results when Windhawk logging is enabled.
*/
// ==/WindhawkModSettings==

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <servprov.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <winstring.h>
#include <wrl/client.h>
#include <wtsapi32.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cwctype>
#include <deque>
#include <initializer_list>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr wchar_t kOverlayClass[] = L"PrismSwitcher.Overlay";
constexpr wchar_t kTaskViewClass[] = L"PrismSwitcher.TaskView";
constexpr UINT kBeginForward = WM_APP + 1;
constexpr UINT kBeginBackward = WM_APP + 2;
constexpr UINT kNavigate = WM_APP + 3;
constexpr UINT kCommit = WM_APP + 4;
constexpr UINT kCancel = WM_APP + 5;
constexpr UINT kSettingsChanged = WM_APP + 6;
constexpr UINT kShellHotkey = WM_APP + 7;
constexpr UINT kTaskViewHotkey = WM_APP + 8;
constexpr UINT kTaskViewRename = WM_APP + 9;
constexpr ULONG_PTR kAltMenuInputTag = 0x50726973;
constexpr UINT_PTR kSessionTimer = 1;
constexpr UINT_PTR kRestoreTimer = 2;
constexpr UINT_PTR kShowTimer = 3;
constexpr UINT_PTR kDetailsTimer = 4;
constexpr UINT_PTR kMotionTimer = 5;
constexpr UINT kSessionInterval = 125;
constexpr UINT kRestoreInterval = 35;
constexpr ULONGLONG kRestoreBudget = 250;

enum class MonitorChoice { Foreground, Cursor, Primary };
enum class Direction { Next, Previous, Up, Down };
enum class ThemeChoice { System, Dark, Light };
enum class PanelMotion { Slide, Linear, Bouncy, Rct, Cinematic };
enum class NavigationMotion { Smooth, Linear, Bouncy };
enum class HoverMotion { None, Lift, Enlarge, LiftEnlarge };

struct Settings {
    MonitorChoice monitor = MonitorChoice::Foreground;
    ThemeChoice theme = ThemeChoice::System;
    PanelMotion panelMotion = PanelMotion::Slide;
    NavigationMotion navigationMotion = NavigationMotion::Smooth;
    HoverMotion hoverMotion = HoverMotion::None;
    DWORD accent = 0xFFFFFFFF;
    int scale = 100;
    int columns = 4;
    int rows = 2;
    int cornerRadius = 20;
    int holdDelay = 150;
    int tintOpacity = 78;
    int motionDuration = 125;
    int navigationDuration = 125;
    UINT motionInterval = 16;
    bool acrylic = true;
    bool thumbnails = true;
    bool minimizedThumbnails = false;
    bool animations = true;
    bool closeMotion = true;
    bool expandSelection = false;
    bool monitorOnly = false;
    bool taskViewEnabled = false;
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

template <typename Value>
Value ReadChoice(PCWSTR key, Value fallback,
                 std::initializer_list<std::pair<std::wstring_view, Value>> options) {
    const PCWSTR setting = Wh_GetStringSetting(key);
    if (!setting) {
        return fallback;
    }
    for (const auto& [name, value] : options) {
        if (name == setting) {
            fallback = value;
            break;
        }
    }
    Wh_FreeStringSetting(setting);
    return fallback;
}

DWORD ParseAccent(std::wstring_view value) {
    if (value.starts_with(L"#")) {
        value.remove_prefix(1);
    }
    DWORD result = 0xFFFFFFFF;
    if (value.size() == 6) {
        result = 0;
        for (wchar_t character : value) {
            character = static_cast<wchar_t>(std::towlower(character));
            if (character >= L'0' && character <= L'9') {
                result = (result << 4) | static_cast<DWORD>(character - L'0');
            } else if (character >= L'a' && character <= L'f') {
                result = (result << 4) | static_cast<DWORD>(character - L'a' + 10);
            } else {
                result = 0xFFFFFFFF;
                break;
            }
        }
    }
    return result;
}

DWORD ReadAccentSetting() {
    constexpr DWORD automatic = 0x1000000;
    const DWORD preset = ReadChoice<DWORD>(L"accentPreset", automatic, {
        {L"system", 0xFFFFFFFF}, {L"blue", 0x4A90F5}, {L"violet", 0x9B78EB},
        {L"teal", 0x22AFA7}, {L"emerald", 0x28A869}, {L"amber", 0xE1A22F},
        {L"coral", 0xEF745F}, {L"pink", 0xE670A5}, {L"slate", 0x8196B8},
    });
    if (preset != automatic) {
        return preset;
    }
    const PCWSTR setting = Wh_GetStringSetting(L"accent");
    const DWORD accent = ParseAccent(setting ? setting : L"");
    if (setting) {
        Wh_FreeStringSetting(setting);
    }
    return accent;
}

Settings ReadSettings() {
    Settings settings;
    if (StringSettingEquals(L"monitor", L"cursor")) {
        settings.monitor = MonitorChoice::Cursor;
    } else if (StringSettingEquals(L"monitor", L"primary")) {
        settings.monitor = MonitorChoice::Primary;
    }
    settings.monitorOnly = StringSettingEquals(L"scope", L"current");
    settings.taskViewEnabled = Wh_GetIntSetting(L"taskViewEnabled") != 0;
    if (StringSettingEquals(L"theme", L"dark")) {
        settings.theme = ThemeChoice::Dark;
    } else if (StringSettingEquals(L"theme", L"light")) {
        settings.theme = ThemeChoice::Light;
    }
    settings.accent = ReadAccentSetting();
    settings.scale = std::clamp(Wh_GetIntSetting(L"scale"), 75, 150);
    settings.columns = std::clamp(Wh_GetIntSetting(L"columns"), 1, 6);
    settings.rows = std::clamp(Wh_GetIntSetting(L"rows"), 1, 3);
    settings.cornerRadius = std::clamp(Wh_GetIntSetting(L"cornerRadius"), 0, 28);
    settings.holdDelay = std::clamp(Wh_GetIntSetting(L"holdDelay"), 0, 500);
    settings.acrylic = !StringSettingEquals(L"material", L"solid");
    settings.tintOpacity = std::clamp(Wh_GetIntSetting(L"tintOpacity"), 40, 100);
    settings.thumbnails = Wh_GetIntSetting(L"thumbnails") != 0;
    settings.minimizedThumbnails = Wh_GetIntSetting(L"minimizedThumbnails") != 0;
    settings.animations = Wh_GetIntSetting(L"animations") != 0;
    settings.panelMotion = ReadChoice(L"panelMotion", PanelMotion::Slide, {
        {L"linear", PanelMotion::Linear}, {L"bouncy", PanelMotion::Bouncy},
        {L"rct", PanelMotion::Rct}, {L"cinematic", PanelMotion::Cinematic},
    });
    settings.navigationMotion = ReadChoice(L"navigationMotion", NavigationMotion::Smooth, {
        {L"linear", NavigationMotion::Linear}, {L"bouncy", NavigationMotion::Bouncy},
    });
    settings.hoverMotion = ReadChoice(L"hoverMotion", HoverMotion::None, {
        {L"lift", HoverMotion::Lift}, {L"enlarge", HoverMotion::Enlarge},
        {L"liftEnlarge", HoverMotion::LiftEnlarge},
    });
    settings.motionDuration = std::clamp(Wh_GetIntSetting(L"motionDuration"), 60, 400);
    settings.navigationDuration = std::clamp(Wh_GetIntSetting(L"navigationDuration"), 60, 320);
    settings.closeMotion = Wh_GetIntSetting(L"closeMotion") != 0;
    settings.expandSelection = Wh_GetIntSetting(L"expandSelection") != 0;
    settings.motionInterval = StringSettingEquals(L"motionRate", L"balanced") ? 33 : 16;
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

DWORD CloakFlags(HWND hwnd) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) ? cloaked : 0;
}

// APPWINDOW lets an application explicitly expose an otherwise owned window.
bool IsTaskSurface(HWND hwnd, bool allowDesktopCloak = false) {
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
    if (name == kOverlayClass || name == kTaskViewClass || name == L"Progman" || name == L"WorkerW" ||
        name == L"Shell_TrayWnd" || name == L"Shell_SecondaryTrayWnd" ||
        name == L"TaskListThumbnailWnd" || name == L"MultitaskingViewFrame" ||
        name == L"TaskSwitcherWnd" || name == L"#32768" ||
        (name.starts_with(L"NimbusMenu_") && !(exStyle & WS_EX_APPWINDOW))) {
        return false;
    }

    RECT rect{};
    return (IsIconic(hwnd) ||
            (GetWindowRect(hwnd, &rect) && rect.right > rect.left && rect.bottom > rect.top)) &&
           !(CloakFlags(hwnd) & ~(allowDesktopCloak ? DWM_CLOAKED_SHELL : 0u));
}

HWND TaskWindow(HWND hwnd, bool allowDesktopCloak = false) {
    HWND root = GetAncestor(hwnd, GA_ROOT);
    for (unsigned depth = 0; root && depth < 32; ++depth) {
        HWND owner = GetWindow(root, GW_OWNER);
        if (!owner || (GetWindowLongPtrW(root, GWL_EXSTYLE) & WS_EX_APPWINDOW) ||
            !IsTaskSurface(owner, allowDesktopCloak)) {
            break;
        }
        root = owner;
    }
    return root && IsTaskSurface(root, allowDesktopCloak) ? root : nullptr;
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
        if (IsWindowVisible(popup) && IsWindowEnabled(popup) && !CloakFlags(popup) &&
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

    std::vector<WindowId> Collect(HMONITOR monitorFilter, bool allowDesktopCloak = false) const {
        struct Context {
            HMONITOR monitor;
            bool allowDesktopCloak;
            std::vector<WindowId> windows;
        } context{monitorFilter, allowDesktopCloak, {}};
        if (!EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
                auto& context = *reinterpret_cast<Context*>(param);
                if (context.monitor && MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) != context.monitor) {
                    return TRUE;
                }
                if (TaskWindow(hwnd, context.allowDesktopCloak) != hwnd) {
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
        return std::move(context.windows);
    }

private:
    std::deque<WindowId> history_;
};

struct Runtime {
    HMODULE module = nullptr;
    HANDLE stop = nullptr;
    HANDLE uiThread = nullptr;
    std::atomic<HWND> window{nullptr};
    std::atomic<HWND> focusProxy{nullptr};
    std::atomic<UINT_PTR> inputSession{0};
    std::atomic<UINT_PTR> pendingBegin{0};
    std::atomic<UINT_PTR> nextSession{0};
    std::atomic<DWORD> keyEpoch{0};
    std::atomic<bool> accepting{false};
    std::atomic<bool> keyboardReady{false};
    std::atomic<bool> taskViewReady{false};
    std::atomic<bool> taskViewPending{false};
    std::atomic<HWND> taskViewOrigin{nullptr};

    UINT_PTR NewSession() {
        const auto id = nextSession.fetch_add(1) + 1;
        return id ? id : nextSession.fetch_add(1) + 1;
    }
};

Runtime* g_runtime = nullptr;

DWORD IntegrityLevel(HANDLE process) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) {
        return 0;
    }
    alignas(TOKEN_MANDATORY_LABEL)
        BYTE buffer[sizeof(TOKEN_MANDATORY_LABEL) + SECURITY_MAX_SID_SIZE];
    DWORD written = 0;
    DWORD level = 0;
    if (GetTokenInformation(token, TokenIntegrityLevel, buffer, sizeof(buffer), &written)) {
        const PSID sid = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(buffer)->Label.Sid;
        level = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1);
    }
    CloseHandle(token);
    return level;
}

bool HasHigherIntegrity(HWND window) {
    const auto id = WindowId::Read(window);
    if (!id || id.process == GetCurrentProcessId()) {
        return false;
    }
    static const DWORD ownLevel = IntegrityLevel(GetCurrentProcess());
    if (!ownLevel) {
        return false;
    }
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id.process);
    if (!process) {
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    const DWORD level = IntegrityLevel(process);
    CloseHandle(process);
    return !level || level > ownLevel;
}

class ShellHotkeys {
public:
    void Install(Runtime& runtime) {
        if (hook_ || (!runtime.focusProxy.load() && !runtime.taskViewReady.load())) {
            return;
        }
        // Windows 10 names the host window instead of its message thread.
        for (PCWSTR name : {L"ApplicationManager_DesktopShellWindow",
                            L"ApplicationManager_ImmersiveShellWindow"}) {
            const auto shell = WindowId::Read(FindWindowW(name, nullptr));
            if (!shell || shell.process != GetCurrentProcessId()) {
                continue;
            }
            route_.store(&runtime);
            hook_ = SetWindowsHookExW(WH_GETMESSAGE, GetMessageHook, nullptr, shell.thread);
            if (hook_) {
                shell_ = shell;
                Wh_Log(L"Prism shell hotkey fallback installed on thread %lu", shell.thread);
                return;
            }
            route_.store(nullptr);
            Wh_Log(L"Prism shell hotkey hook failed (%lu)", GetLastError());
        }
    }

    void Stop() {
        route_.store(nullptr);
        if (!hook_) {
            return;
        }
        if (!UnhookWindowsHookEx(std::exchange(hook_, nullptr))) {
            Wh_Log(L"Prism shell hotkey hook removal failed (%lu)", GetLastError());
        }
        // Let the shell thread leave any already dispatched hook callback.
        if (shell_.Exists()) {
            DWORD_PTR result = 0;
            SendMessageTimeoutW(shell_.hwnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK,
                                250, &result);
        }
        for (auto count = callbacks_.load(); count; count = callbacks_.load()) {
            callbacks_.wait(count);
        }
    }

    static bool Forward(Runtime& runtime, const MSG& message) {
        const UINT modifiers = LOWORD(message.lParam);
        if (message.message != WM_HOTKEY || HIWORD(message.lParam) != VK_TAB ||
            !runtime.accepting.load()) {
            return false;
        }
        if (modifiers == MOD_WIN) {
            return ForwardTaskView(runtime, message);
        }
        if ((modifiers != MOD_ALT && modifiers != (MOD_ALT | MOD_SHIFT)) ||
            !runtime.keyboardReady.load() ||
            runtime.pendingBegin.load()) {
            return false;
        }
        const HWND proxy = runtime.focusProxy.load();
        const HWND target = runtime.window.load();
        const HWND origin = GetForegroundWindow();
        if (!proxy || !target || !origin) {
            return false;
        }
        if (origin == proxy) {
            if (!runtime.inputSession.load()) {
                return false;
            }
        } else if (runtime.inputSession.load() || !HasHigherIntegrity(origin) ||
                   !AllowSetForegroundWindow(GetCurrentProcessId())) {
            return false;
        }
        return PostMessageW(target, kShellHotkey, (modifiers & MOD_SHIFT) != 0,
                            reinterpret_cast<LPARAM>(origin)) != FALSE;
    }

    void ReplayTaskView(HWND target, WPARAM id) const {
        if (shell_.Exists() && GetWindowThreadProcessId(target, nullptr) == shell_.thread) {
            PostMessageW(target, WM_HOTKEY, id, MAKELPARAM(MOD_WIN, VK_TAB));
        }
    }

private:
    static bool ForwardTaskView(Runtime& runtime, const MSG& message) {
        const HWND target = runtime.window.load();
        if (!runtime.taskViewReady.load() || !message.hwnd || !target) {
            return false;
        }
        if (runtime.taskViewPending.exchange(true)) {
            return true;
        }
        const HWND origin = GetForegroundWindow();
        runtime.taskViewOrigin.store(origin);
        if (origin && AllowSetForegroundWindow(GetCurrentProcessId()) &&
            PostMessageW(target, kTaskViewHotkey, message.wParam, reinterpret_cast<LPARAM>(message.hwnd))) {
            return true;
        }
        runtime.taskViewPending.store(false);
        return false;
    }

    static LRESULT CALLBACK GetMessageHook(int code, WPARAM mode, LPARAM param) {
        callbacks_.fetch_add(1);
        if (code == HC_ACTION && mode == PM_REMOVE && param) {
            auto& message = *reinterpret_cast<MSG*>(param);
            if (auto* runtime = route_.load(); runtime && Forward(*runtime, message)) {
                message.message = WM_NULL;
            }
        }
        const auto result = CallNextHookEx(nullptr, code, mode, param);
        if (callbacks_.fetch_sub(1) == 1 && !route_.load()) {
            callbacks_.notify_all();
        }
        return result;
    }

    static inline std::atomic<Runtime*> route_{nullptr};
    static inline std::atomic<unsigned> callbacks_{0};
    WindowId shell_;
    HHOOK hook_ = nullptr;
};

void PumpMessages(HANDLE stop) {
    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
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
            TranslateMessage(&message);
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
        DWORD result = ERROR_SUCCESS;
        HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, runtime.module, 0);
        if (hook) {
            runtime.keyboardReady.store(true);
            Wh_Log(L"Prism keyboard hook installed");
            PumpMessages(runtime.stop);
            runtime.keyboardReady.store(false);
            if (!UnhookWindowsHookEx(hook)) {
                result = GetLastError();
                Wh_Log(L"Prism keyboard hook removal failed (%lu)", result);
            }
        } else {
            result = GetLastError();
            Wh_Log(L"Prism keyboard hook failed (%lu)", result);
        }
        current_ = nullptr;
        return result;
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
        if ((event.flags & LLKHF_INJECTED) && event.dwExtraInfo == kAltMenuInputTag) {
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
                if (!KeyDown(otherAlt)) {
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
                runtime_.pendingBegin.load() != 0 ||
                ShellProcess() != GetCurrentProcessId()) {
                return false;
            }
            const HWND foreground = GetForegroundWindow();
            if (foreground && foreground == runtime_.focusProxy.load()) {
                return false;
            }
            const auto id = runtime_.NewSession();
            runtime_.inputSession.store(id);
            runtime_.pendingBegin.store(id);
            const UINT command = KeyDown(VK_SHIFT) ? kBeginBackward : kBeginForward;
            if (Post(command, id, reinterpret_cast<LPARAM>(foreground))) {
                swallowed_[key] = true;
                return true;
            }
            runtime_.inputSession.store(0);
            runtime_.pendingBegin.store(0);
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
                End(kCancel, TRUE);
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

private:
    static LRESULT CALLBACK Hook(int code, WPARAM message, LPARAM param) {
        if (code == HC_ACTION && current_ &&
            current_->Handle(message, *reinterpret_cast<const KBDLLHOOKSTRUCT*>(param))) {
            return 1;
        }
        return CallNextHookEx(nullptr, code, message, param);
    }

    bool Post(UINT message, UINT_PTR session, LPARAM value = 0) const {
        const HWND window = runtime_.window.load();
        return window && PostMessageW(window, message, session, value) != FALSE;
    }

    void End(UINT command, LPARAM value = 0) {
        if (const auto session = runtime_.inputSession.exchange(0)) {
            Post(command, session, value);
        }
    }

    static inline Keyboard* current_ = nullptr;
    Runtime& runtime_;
    std::array<bool, 256> down_{};
    std::array<bool, 256> swallowed_{};
};


using Microsoft::WRL::ComPtr;

constexpr bool SupportsTaskViewVersion(DWORD major, DWORD minor, DWORD build) {
    return major == 10 && minor == 0 && build >= 19041 && build <= 19045;
}

namespace desktop10 {

// Versioned shell ABI for Windows 10 2004 through 22H2. Use these declarations
// only after verifying the OS version and querying the exact interface IDs.
constexpr GUID kShell = {0xc2f03a33, 0x21f5, 0x47fa, {0xb4, 0xbb, 0x15, 0x63, 0x62, 0xa2, 0xf2, 0x39}};
constexpr GUID kService = {0xc5e0cdca, 0x7b6e, 0x41b2, {0x9f, 0xc4, 0xd9, 0x39, 0x75, 0xcc, 0x46, 0x7b}};
constexpr GUID kManager = {0x0f3a72b0, 0x4566, 0x487e, {0x9a, 0x33, 0x4e, 0xd3, 0x02, 0xf6, 0xd6, 0xce}};
constexpr GUID kDesktop = {0xff72ffdd, 0xbe7e, 0x43fc, {0x9c, 0x03, 0xad, 0x81, 0x68, 0x1e, 0x88, 0xe4}};
constexpr GUID kNamedDesktop = {0x31ebde3f, 0x6ec3, 0x4cbd, {0xb9, 0xfb, 0x0e, 0xf6, 0xd0, 0x9b, 0x41, 0xf4}};
constexpr GUID kViews = {0x1841c6d7, 0x4f9d, 0x42c0, {0xaf, 0x41, 0x87, 0x47, 0x53, 0x8f, 0x10, 0xe5}};

struct Desktop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsViewVisible(IUnknown*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID*) = 0;
};

struct NamedDesktop : Desktop {
    virtual HRESULT STDMETHODCALLTYPE GetName(HSTRING*) = 0;
};

struct Manager : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetCount(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveView(IUnknown*, Desktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CanMoveView(IUnknown*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrent(Desktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetList(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAdjacent(Desktop*, int, Desktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE Switch(Desktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Create(Desktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE Remove(Desktop*, Desktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Find(GUID*, Desktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSwitchViews(Desktop*, IObjectArray**, IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetName(Desktop*, HSTRING) = 0;
};

struct Views : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetViews(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByZOrder(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByAppId(PCWSTR, IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewForWindow(HWND, IUnknown**) = 0;
};

struct ScopedName {
    HSTRING value = nullptr;
    ~ScopedName() { WindowsDeleteString(value); }
};

}  // namespace desktop10

struct DesktopInfo {
    GUID id{};
    std::wstring name;
    bool operator==(const DesktopInfo&) const = default;
};

struct DesktopSnapshot {
    GUID current{};
    std::vector<DesktopInfo> desktops;
    bool operator==(const DesktopSnapshot&) const = default;
};

class VirtualDesktops {
public:
    HRESULT Initialize() {
        using GetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
        const auto version = reinterpret_cast<GetVersion>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        OSVERSIONINFOW os{};
        os.dwOSVersionInfoSize = sizeof(os);
        if (!version || version(&os) != 0 ||
            !SupportsTaskViewVersion(os.dwMajorVersion, os.dwMinorVersion, os.dwBuildNumber)) {
            return HRESULT_FROM_WIN32(ERROR_OLD_WIN_VERSION);
        }
        ComPtr<IServiceProvider> shell;
        HRESULT hr = CoCreateInstance(desktop10::kShell, nullptr, CLSCTX_LOCAL_SERVER,
                                      IID_PPV_ARGS(shell.GetAddressOf()));
        if (SUCCEEDED(hr)) {
            hr = shell->QueryService(desktop10::kService, desktop10::kManager,
                                     reinterpret_cast<void**>(manager_.ReleaseAndGetAddressOf()));
        }
        if (SUCCEEDED(hr)) {
            hr = shell->QueryService(desktop10::kViews, desktop10::kViews,
                                     reinterpret_cast<void**>(views_.ReleaseAndGetAddressOf()));
        }
        if (SUCCEEDED(hr)) {
            hr = CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(windows_.ReleaseAndGetAddressOf()));
        }
        if (FAILED(hr)) {
            Reset();
        }
        return hr;
    }

    void Reset() {
        windows_.Reset();
        views_.Reset();
        manager_.Reset();
    }

    HRESULT Snapshot(DesktopSnapshot& result) const {
        DesktopSnapshot snapshot;
        HRESULT hr = Current(snapshot.current);
        if (FAILED(hr)) {
            return hr;
        }
        ComPtr<IObjectArray> desktops;
        hr = manager_->GetList(desktops.GetAddressOf());
        if (FAILED(hr) || !desktops) {
            return FAILED(hr) ? hr : E_UNEXPECTED;
        }
        UINT count = 0;
        hr = desktops->GetCount(&count);
        if (FAILED(hr) || !count || count > 256) {
            return FAILED(hr) ? hr : E_UNEXPECTED;
        }
        snapshot.desktops.reserve(count);
        bool foundCurrent = false;
        for (UINT i = 0; i < count; ++i) {
            ComPtr<desktop10::Desktop> desktop;
            hr = desktops->GetAt(i, desktop10::kDesktop, reinterpret_cast<void**>(desktop.GetAddressOf()));
            if (FAILED(hr) || !desktop) {
                return FAILED(hr) ? hr : E_UNEXPECTED;
            }
            DesktopInfo info;
            hr = desktop->GetId(&info.id);
            if (FAILED(hr)) {
                return hr;
            }
            foundCurrent |= info.id == snapshot.current;
            ComPtr<desktop10::NamedDesktop> named;
            desktop10::ScopedName name;
            if (SUCCEEDED(desktop->QueryInterface(desktop10::kNamedDesktop,
                                                  reinterpret_cast<void**>(named.GetAddressOf()))) &&
                named && SUCCEEDED(named->GetName(&name.value))) {
                UINT32 length = 0;
                const PCWSTR text = WindowsGetStringRawBuffer(name.value, &length);
                info.name.assign(text, std::min<UINT32>(length, 256));
            }
            if (info.name.empty()) {
                info.name = L"Desktop " + std::to_wstring(i + 1);
            }
            snapshot.desktops.push_back(std::move(info));
        }
        if (!foundCurrent) {
            return E_UNEXPECTED;
        }
        result = std::move(snapshot);
        return S_OK;
    }

    HRESULT Current(GUID& id) const {
        if (!manager_) {
            return E_NOINTERFACE;
        }
        ComPtr<desktop10::Desktop> desktop;
        const HRESULT hr = manager_->GetCurrent(desktop.GetAddressOf());
        return FAILED(hr) ? hr : desktop ? desktop->GetId(&id) : E_UNEXPECTED;
    }

    HRESULT WindowDesktop(WindowId window, GUID& id) const {
        return windows_ && window.Exists() ? windows_->GetWindowDesktopId(window.hwnd, &id) : E_INVALIDARG;
    }

    bool WindowIsCurrent(WindowId window) const {
        BOOL current = FALSE;
        return windows_ && SUCCEEDED(windows_->IsWindowOnCurrentVirtualDesktop(window.hwnd, &current)) && current;
    }

    HRESULT Create(GUID& id) const {
        if (!manager_) {
            return E_NOINTERFACE;
        }
        ComPtr<desktop10::Desktop> desktop;
        const HRESULT hr = manager_->Create(desktop.GetAddressOf());
        return FAILED(hr) ? hr : desktop ? desktop->GetId(&id) : E_UNEXPECTED;
    }

    HRESULT Rename(const GUID& id, std::wstring_view text) const {
        if (text.empty() || text.size() > 64) {
            return E_INVALIDARG;
        }
        ComPtr<desktop10::Desktop> desktop;
        HRESULT hr = Find(id, desktop);
        if (FAILED(hr)) {
            return hr;
        }
        desktop10::ScopedName name;
        hr = WindowsCreateString(text.data(), static_cast<UINT32>(text.size()), &name.value);
        return FAILED(hr) ? hr : manager_->SetName(desktop.Get(), name.value);
    }

    HRESULT Switch(const GUID& id) const {
        ComPtr<desktop10::Desktop> desktop;
        const HRESULT hr = Find(id, desktop);
        return FAILED(hr) ? hr : manager_->Switch(desktop.Get());
    }

    HRESULT Remove(const GUID& id, const GUID& fallback) const {
        if (id == fallback) {
            return E_INVALIDARG;
        }
        ComPtr<desktop10::Desktop> desktop, neighbor;
        HRESULT hr = Find(id, desktop);
        if (SUCCEEDED(hr)) {
            hr = Find(fallback, neighbor);
        }
        return FAILED(hr) ? hr : manager_->Remove(desktop.Get(), neighbor.Get());
    }

    HRESULT Move(WindowId window, const GUID& id) const {
        if (!views_ || !window.Exists()) {
            return E_INVALIDARG;
        }
        ComPtr<desktop10::Desktop> desktop;
        HRESULT hr = Find(id, desktop);
        if (FAILED(hr)) {
            return hr;
        }
        ComPtr<IUnknown> view;
        hr = views_->GetViewForWindow(window.hwnd, view.GetAddressOf());
        if (FAILED(hr) || !view) {
            return FAILED(hr) ? hr : E_UNEXPECTED;
        }
        BOOL canMove = FALSE;
        hr = manager_->CanMoveView(view.Get(), &canMove);
        if (FAILED(hr) || !canMove || !window.Exists()) {
            return FAILED(hr) ? hr : E_ACCESSDENIED;
        }
        return manager_->MoveView(view.Get(), desktop.Get());
    }

private:
    HRESULT Find(GUID id, ComPtr<desktop10::Desktop>& desktop) const {
        if (!manager_) {
            return E_NOINTERFACE;
        }
        const HRESULT hr = manager_->Find(&id, desktop.GetAddressOf());
        return SUCCEEDED(hr) && !desktop ? E_UNEXPECTED : hr;
    }

    ComPtr<desktop10::Manager> manager_;
    ComPtr<desktop10::Views> views_;
    ComPtr<IVirtualDesktopManager> windows_;
};

class PerMonitorDpi {
public:
    PerMonitorDpi() {
        set_ = reinterpret_cast<SetContext>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"));
        if (set_) {
            previous_ = set_(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            if (!previous_) {
                previous_ = set_(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
            }
        }
    }

    ~PerMonitorDpi() {
        if (previous_) {
            set_(previous_);
        }
    }

private:
    using SetContext = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);
    SetContext set_ = nullptr;
    DPI_AWARENESS_CONTEXT previous_ = nullptr;
};

UINT WindowDpi(HWND window) {
    using GetDpi = UINT(WINAPI*)(HWND);
    static const auto get = reinterpret_cast<GetDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (get) {
        if (const UINT dpi = get(window)) {
            return dpi;
        }
    }
    HDC screen = GetDC(nullptr);
    const int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) {
        ReleaseDC(nullptr, screen);
    }
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

DWORD PersonalizationValue(PCWSTR name, DWORD fallback) {
    DWORD value = fallback;
    DWORD bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     name, RRF_RT_REG_DWORD, nullptr, &value, &bytes) != ERROR_SUCCESS) {
        return fallback;
    }
    return value;
}

D2D1_COLOR_F SystemColor(int index) {
    const COLORREF color = GetSysColor(index);
    return D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f, GetBValue(color) / 255.0f);
}

D2D1_COLOR_F Mix(D2D1_COLOR_F base, D2D1_COLOR_F tint, float amount) {
    return D2D1::ColorF(
        std::lerp(base.r, tint.r, amount), std::lerp(base.g, tint.g, amount),
        std::lerp(base.b, tint.b, amount), std::lerp(base.a, tint.a, amount));
}

float SmoothStep(float t) {
    return t * t * (3 - 2 * t);
}

float EaseOut(float t) {
    const float remaining = 1 - t;
    return 1 - remaining * remaining * remaining;
}

float SpringStep(float t) {
    return 1 - (1 - t) * std::exp(-5.7f * t) * std::cos(10 * t);
}

float NavigationAt(NavigationMotion motion, float t) {
    switch (motion) {
        case NavigationMotion::Linear: return t;
        case NavigationMotion::Bouncy: return SpringStep(t);
        case NavigationMotion::Smooth: return SmoothStep(t);
    }
    return t;
}

struct PanelPose {
    float scaleX = 1;
    float scaleY = 1;
    float offset = 0;
    float opacity = 1;
    float expansion = 0;
};

PanelPose OpeningPose(PanelMotion motion, float t) {
    switch (motion) {
        case PanelMotion::Slide:
            return {1, 1, 8 * (1 - EaseOut(t)), 1};
        case PanelMotion::Linear:
            return {std::lerp(0.89f, 1.0f, t), std::lerp(0.89f, 1.0f, t), 0, t};
        case PanelMotion::Bouncy: {
            const float spring = SpringStep(t);
            const float scale = std::lerp(0.90f, 1.0f, std::min(spring, 1.0f));
            return {scale, scale, 30 * (1 - spring), EaseOut(t)};
        }
        case PanelMotion::Rct: {
            const float line = SmoothStep(std::min(1.0f, t * 3.2f));
            const float expand = SmoothStep(std::clamp((t - 0.15f) / 0.85f, 0.0f, 1.0f));
            return {std::lerp(0.28f, 1.0f, line), std::lerp(0.018f, 1.0f, expand), 0, expand};
        }
        case PanelMotion::Cinematic: {
            const float depth = EaseOut(t);
            const float drift = std::sin(t * 3.14159265f) * t * (1 - t) * 12;
            return {std::lerp(0.84f, 1.0f, depth), std::lerp(0.91f, 1.0f, depth),
                    14 * (1 - depth) - drift, EaseOut(std::min(1.0f, t * 1.35f))};
        }
    }
    return {};
}

PanelPose ClosingPose(PanelMotion motion, PanelPose shown, float t, bool expandSelection) {
    const PanelPose hidden = OpeningPose(motion, 0);
    const float progress = expandSelection ? std::clamp((t - 0.35f) / 0.65f, 0.0f, 1.0f) : t;
    float x = EaseOut(progress);
    float y = x;
    if (motion == PanelMotion::Linear) {
        x = y = progress;
    } else if (motion == PanelMotion::Rct) {
        x = SmoothStep(std::clamp((progress - 0.64f) / 0.36f, 0.0f, 1.0f));
        y = SmoothStep(std::min(1.0f, progress / 0.8f));
    } else if (motion == PanelMotion::Cinematic) {
        x = y = progress * progress;
    }
    return {std::lerp(shown.scaleX, hidden.scaleX, x),
            std::lerp(shown.scaleY, motion == PanelMotion::Slide ? 0.96f : hidden.scaleY, y),
            std::lerp(shown.offset, hidden.offset, y),
            shown.opacity * (1 - SmoothStep(progress)),
            expandSelection ? EaseOut(t) : 0};
}

D2D1_RECT_F TransformBox(const D2D1_RECT_F& box, const D2D1_MATRIX_3X2_F& matrix) {
    return {box.left * matrix._11 + matrix._31, box.top * matrix._22 + matrix._32,
            box.right * matrix._11 + matrix._31, box.bottom * matrix._22 + matrix._32};
}

bool SetDismissalInputPassthrough(HWND window, bool enabled) {
    constexpr LONG_PTR styles = WS_EX_LAYERED | WS_EX_TRANSPARENT;
    const auto previous = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!enabled) {
        SetWindowLongPtrW(window, GWL_EXSTYLE, previous & ~styles);
        return true;
    }
    SetWindowLongPtrW(window, GWL_EXSTYLE, previous | styles);
    if (SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA)) {
        return true;
    }
    SetWindowLongPtrW(window, GWL_EXSTYLE, previous);
    return false;
}

struct Palette {
    D2D1_COLOR_F surface;
    D2D1_COLOR_F card;
    D2D1_COLOR_F preview;
    D2D1_COLOR_F line;
    D2D1_COLOR_F text;
    D2D1_COLOR_F muted;
    D2D1_COLOR_F accent;
    bool dark;
    bool highContrast;

    static Palette Read(const Settings& settings) {
        HIGHCONTRASTW contrast{};
        contrast.cbSize = sizeof(contrast);
        if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
            (contrast.dwFlags & HCF_HIGHCONTRASTON)) {
            return {SystemColor(COLOR_WINDOW), SystemColor(COLOR_WINDOW), SystemColor(COLOR_WINDOW),
                    SystemColor(COLOR_WINDOWTEXT), SystemColor(COLOR_WINDOWTEXT),
                    SystemColor(COLOR_WINDOWTEXT), SystemColor(COLOR_HIGHLIGHT), false, true};
        }
        const bool dark = settings.theme == ThemeChoice::Dark ||
            (settings.theme == ThemeChoice::System && PersonalizationValue(L"AppsUseLightTheme", 1) == 0);
        Palette palette = dark ?
            Palette{D2D1::ColorF(0x1B1D24), D2D1::ColorF(0x272A33), D2D1::ColorF(0x191B22),
                    D2D1::ColorF(0x404550), D2D1::ColorF(0xF2F4F8), D2D1::ColorF(0xADB5C4),
                    D2D1::ColorF(0x96BCFF), true, false} :
            Palette{D2D1::ColorF(0xF3F5F8), D2D1::ColorF(0xFBFCFE), D2D1::ColorF(0xE6EAF0),
                    D2D1::ColorF(0xC5CBD5), D2D1::ColorF(0x202633), D2D1::ColorF(0x525F71),
                    D2D1::ColorF(0x255CA8), false, false};

        DWORD accent = settings.accent;
        if (accent == 0xFFFFFFFF) {
            BOOL opaque = FALSE;
            DWORD system = 0;
            if (SUCCEEDED(DwmGetColorizationColor(&system, &opaque))) {
                accent = system & 0xFFFFFF;
            }
        }
        if (accent != 0xFFFFFFFF) {
            palette.accent = D2D1::ColorF(accent);
            const bool lowContrast = std::abs((palette.accent.r - palette.card.r) * 0.21f +
                (palette.accent.g - palette.card.g) * 0.72f +
                (palette.accent.b - palette.card.b) * 0.07f) < 0.34f;
            if (lowContrast) {
                palette.accent = Mix(palette.accent, palette.text, 0.45f);
            }
        }
        return palette;
    }
};

struct Layout {
    static constexpr float padding = 16;
    static constexpr float gap = 10;
    static constexpr float header = 51;
    static constexpr float footer = 38;

    RECT bounds{};
    float scale = 1;
    float width = 0;
    float height = 0;
    float cardWidth = 0;
    float cardHeight = 0;
    float radius = 0;
    float cardLeft = padding;
    float cardTop = header;
    int columns = 1;
    int rows = 1;
    bool previews = true;

    int Capacity() const { return columns * rows; }
    int PixelWidth() const { return bounds.right - bounds.left; }
    int PixelHeight() const { return bounds.bottom - bounds.top; }

    static Layout Measure(const RECT& work, float preferredScale, int count, const Settings& settings) {
        constexpr float preferredWidth = 186;
        Layout layout;
        layout.previews = settings.thumbnails;
        layout.cardHeight = layout.previews ? 148.0f : 54.0f;
        const float width = static_cast<float>(work.right - work.left);
        const float height = static_cast<float>(work.bottom - work.top);
        const float margin = std::min({preferredScale * 20.0f, width * 0.07f, height * 0.07f});
        const float availableW = width - 2 * margin;
        const float availableH = height - 2 * margin;
        layout.scale = std::min({preferredScale, availableW / (2 * padding + 150),
                                availableH / (header + footer + layout.cardHeight)});
        const float usableW = availableW / layout.scale;
        const float usableH = availableH / layout.scale;
        layout.columns = std::min(count, std::clamp(
            static_cast<int>((usableW - 2 * padding + gap) / (preferredWidth + gap)), 1, settings.columns));
        layout.rows = std::min((count + layout.columns - 1) / layout.columns,
            std::clamp(static_cast<int>((usableH - header - footer + gap) / (layout.cardHeight + gap)),
                       1, settings.rows));
        layout.cardWidth = std::min(preferredWidth,
            (usableW - 2 * padding - gap * (layout.columns - 1)) / layout.columns);
        layout.width = 2 * padding + layout.columns * layout.cardWidth + (layout.columns - 1) * gap;
        layout.height = header + footer + layout.rows * layout.cardHeight + (layout.rows - 1) * gap;
        layout.radius = static_cast<float>(settings.cornerRadius);

        const int w = static_cast<int>(std::ceil(layout.width * layout.scale));
        const int h = static_cast<int>(std::ceil(layout.height * layout.scale));
        const int left = work.left + (static_cast<int>(width) - w) / 2;
        const int top = work.top + (static_cast<int>(height) - h) / 2;
        layout.bounds = {left, top, left + w, top + h};
        return layout;
    }

    D2D1_RECT_F Card(int slot) const {
        const float x = cardLeft + (slot % columns) * (cardWidth + gap);
        const float y = cardTop + (slot / columns) * (cardHeight + gap);
        return D2D1::RectF(x, y, x + cardWidth, y + cardHeight);
    }

    D2D1_RECT_F Preview(int slot) const {
        const auto card = Card(slot);
        return D2D1::RectF(card.left + 7, card.top + 7, card.right - 7, card.bottom - 36);
    }
};

enum class ViewPart {
    None, Close, Window, Desktop, NewDesktop, Rename, Remove,
    DesktopsBack, DesktopsNext, WindowsBack, WindowsNext,
};

struct ViewHit {
    ViewPart part = ViewPart::None;
    int index = -1;
    bool operator==(const ViewHit&) const = default;
};

bool Contains(const D2D1_RECT_F& box, D2D1_POINT_2F point) {
    return point.x >= box.left && point.x < box.right && point.y >= box.top && point.y < box.bottom;
}

struct TaskViewLayout {
    Layout grid;
    float margin = 32;
    float desktopWidth = 168;
    float desktopHeight = 116;
    float windowsHeading = 0;
    int desktopSlots = 1;

    static TaskViewLayout Measure(RECT screen, float scale, int count) {
        TaskViewLayout overview;
        auto& grid = overview.grid;
        grid.bounds = screen;
        grid.scale = std::min({scale, grid.PixelWidth() / 360.0f, grid.PixelHeight() / 420.0f});
        grid.width = grid.PixelWidth() / grid.scale;
        grid.height = grid.PixelHeight() / grid.scale;
        overview.margin = std::clamp(grid.width * 0.045f, 18.0f, 68.0f);
        const float width = grid.width - 2 * overview.margin;
        overview.desktopHeight = std::clamp(grid.height * 0.14f, 78.0f, 138.0f);
        overview.desktopSlots = std::clamp(static_cast<int>((width - 102) / 150), 1, 7);
        overview.desktopWidth = std::min(204.0f, (width - 100) / overview.desktopSlots - Layout::gap);
        overview.windowsHeading = 108 + overview.desktopHeight;

        const float gridTop = overview.windowsHeading + 38;
        const float height = grid.height - gridTop - 57;
        const int maxCols = std::clamp(static_cast<int>((width + Layout::gap) / 222), 1, 6);
        const int maxRows = std::clamp(static_cast<int>((height + Layout::gap) / 159), 1, 5);
        count = std::max(1, count);
        grid.columns = maxCols;
        grid.rows = maxRows;
        if (count <= maxCols * maxRows) {
            float bestArea = 0;
            for (int cols = 1; cols <= std::min(count, maxCols); ++cols) {
                const int rows = (count + cols - 1) / cols;
                if (rows > maxRows) {
                    continue;
                }
                const float cardWidth = std::min(480.0f, (width - Layout::gap * (cols - 1)) / cols);
                const float cardHeight = std::min(cardWidth * 0.69f, (height - Layout::gap * (rows - 1)) / rows);
                const float area = cardWidth * cardHeight;
                if (area > bestArea) {
                    bestArea = area;
                    grid.columns = cols;
                    grid.rows = rows;
                }
            }
        }
        grid.cardWidth = std::min(480.0f, (width - (grid.columns - 1) * Layout::gap) / grid.columns);
        grid.cardHeight = std::min(grid.cardWidth * 0.69f,
                                   (height - (grid.rows - 1) * Layout::gap) / grid.rows);
        grid.cardLeft = (grid.width - grid.cardWidth * grid.columns - Layout::gap * (grid.columns - 1)) / 2;
        const float usedHeight = grid.cardHeight * grid.rows + Layout::gap * (grid.rows - 1);
        grid.cardTop = gridTop + (height - usedHeight) / 2;
        return overview;
    }

    D2D1_RECT_F DesktopCard(int slot) const {
        const float left = margin + slot * (desktopWidth + Layout::gap);
        return D2D1::RectF(left, 94, left + desktopWidth, 94 + desktopHeight);
    }

    D2D1_RECT_F NewDesktop(int slot) const {
        auto box = DesktopCard(slot);
        box.right = box.left + 94;
        return box;
    }

    D2D1_RECT_F DesktopPreview(int slot) const {
        const auto box = DesktopCard(slot);
        return D2D1::RectF(box.left + 6, box.top + 6, box.right - 6, box.bottom - 32);
    }

    D2D1_RECT_F DesktopAction(int slot, bool remove) const {
        const auto box = DesktopCard(slot);
        const float right = box.right - (remove ? 5.0f : 31.0f);
        return D2D1::RectF(right - 24, box.bottom - 27, right, box.bottom - 4);
    }

    D2D1_RECT_F Close() const {
        return D2D1::RectF(grid.width - margin - 40, 18, grid.width - margin, 50);
    }

    D2D1_RECT_F PageButton(bool desktop, bool next) const {
        const float right = grid.width - margin - (next ? 0 : 84);
        const float top = desktop ? 59 : windowsHeading;
        return D2D1::RectF(right - 29, top, right, top + 27);
    }
};

HWND HostedAppWindow(HWND hwnd) {
    wchar_t name[64]{};
    if (GetClassNameW(hwnd, name, ARRAYSIZE(name)) &&
        std::wstring_view(name) == L"ApplicationFrameWindow") {
        return FindWindowExW(hwnd, nullptr, L"Windows.UI.Core.CoreWindow", nullptr);
    }
    return nullptr;
}

std::wstring WindowTitle(WindowId id) {
    wchar_t title[512]{};
    if (id.process == GetCurrentProcessId()) {
        DWORD_PTR copied = 0;
        SendMessageTimeoutW(id.hwnd, WM_GETTEXT, ARRAYSIZE(title), reinterpret_cast<LPARAM>(title),
                            SMTO_BLOCK | SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 16, &copied);
    } else {
        GetWindowTextW(id.hwnd, title, ARRAYSIZE(title));
    }
    std::wstring result(title);
    std::replace_if(result.begin(), result.end(),
        [](wchar_t ch) { return ch == L'\r' || ch == L'\n' || ch == L'\t'; }, L' ');
    const auto first = result.find_first_not_of(L' ');
    if (first != std::wstring::npos) {
        return result.substr(first, result.find_last_not_of(L' ') - first + 1);
    }

    if (const auto hosted = WindowId::Read(HostedAppWindow(id.hwnd))) {
        id = hosted;
    }
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id.process)) {
        wchar_t path[1024]{};
        DWORD length = ARRAYSIZE(path);
        const BOOL resolved = QueryFullProcessImageNameW(process, 0, path, &length);
        CloseHandle(process);
        if (resolved && length) {
            std::wstring_view name(path, length);
            const auto separator = name.find_last_of(L"\\/");
            if (separator != std::wstring_view::npos) {
                name.remove_prefix(separator + 1);
            }
            if (name.ends_with(L".exe") || name.ends_with(L".EXE")) {
                name.remove_suffix(4);
            }
            return std::wstring(name);
        }
    }
    return L"Untitled window";
}

HICON ReadWindowIcon(HWND hwnd, UINT dpi) {
    DWORD_PTR icon = 0;
    for (const WPARAM size : {ICON_BIG, ICON_SMALL2}) {
        if (!SendMessageTimeoutW(hwnd, WM_GETICON, size, dpi,
                                 SMTO_BLOCK | SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 16, &icon)) {
            break;
        }
        if (icon) {
            return reinterpret_cast<HICON>(icon);
        }
    }
    return nullptr;
}

class LiveThumbnail {
public:
    LiveThumbnail() = default;
    LiveThumbnail(const LiveThumbnail&) = delete;
    LiveThumbnail& operator=(const LiveThumbnail&) = delete;
    LiveThumbnail(LiveThumbnail&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)), fitted_(other.fitted_),
          pixels_(other.pixels_), opacity_(other.opacity_) {}

    ~LiveThumbnail() { Reset(); }

    explicit operator bool() const { return handle_ != nullptr; }

    void Reset() {
        if (const auto handle = std::exchange(handle_, nullptr)) {
            DwmUnregisterThumbnail(handle);
        }
    }

    void Attach(HWND destination, HWND source, const D2D1_RECT_F& area, bool minimizedAllowed) {
        DWORD affinity = WDA_NONE;
        const bool minimized = IsIconic(source) != FALSE;
        if ((minimized && !minimizedAllowed) ||
            (GetWindowDisplayAffinity(source, &affinity) && affinity != WDA_NONE) ||
            FAILED(DwmRegisterThumbnail(destination, source, &handle_))) {
            return;
        }
        SIZE size{};
        if (FAILED(DwmQueryThumbnailSourceSize(handle_, &size)) || size.cx <= 0 || size.cy <= 0) {
            Reset();
            return;
        }

        DWM_THUMBNAIL_PROPERTIES properties{};
        properties.dwFlags = DWM_TNP_VISIBLE;

        // A maximized window can have an invisible resize frame outside the monitor.
        RECT frame{}, visible{};
        if (!minimized && IsZoomed(source) && GetWindowRect(source, &frame) &&
            size.cx == frame.right - frame.left && size.cy == frame.bottom - frame.top &&
            SUCCEEDED(DwmGetWindowAttribute(source, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible))) &&
            IntersectRect(&visible, &visible, &frame)) {
            properties.dwFlags |= DWM_TNP_RECTSOURCE;
            properties.rcSource = {visible.left - frame.left, visible.top - frame.top,
                                   visible.right - frame.left, visible.bottom - frame.top};
            size = {visible.right - visible.left, visible.bottom - visible.top};
        }
        const float width = area.right - area.left;
        const float height = area.bottom - area.top;
        if (width <= 0 || height <= 0) {
            Reset();
            return;
        }
        const float scale = std::min(width / size.cx, height / size.cy);
        const float w = size.cx * scale;
        const float h = size.cy * scale;
        const float x = area.left + (width - w) / 2;
        const float y = area.top + (height - h) / 2;
        fitted_ = D2D1::RectF(x, y, x + w, y + h);
        pixels_ = {};
        opacity_ = 0;
        if (FAILED(DwmUpdateThumbnailProperties(handle_, &properties))) {
            Reset();
        }
    }

    void Present(const D2D1_MATRIX_3X2_F& transform, float alpha) {
        if (!handle_) {
            return;
        }
        const auto bounds = TransformBox(fitted_, transform);
        const RECT pixels{std::lround(bounds.left), std::lround(bounds.top),
                          std::lround(bounds.right), std::lround(bounds.bottom)};
        const BYTE opacity = IsRectEmpty(&pixels) ? 0 : static_cast<BYTE>(std::lround(alpha * 255));
        if (EqualRect(&pixels, &pixels_) && opacity == opacity_) {
            return;
        }
        DWM_THUMBNAIL_PROPERTIES properties{};
        properties.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
        if (opacity) {
            properties.dwFlags |= DWM_TNP_RECTDESTINATION;
            properties.rcDestination = pixels;
        }
        properties.fVisible = opacity != 0;
        properties.opacity = opacity;
        if (SUCCEEDED(DwmUpdateThumbnailProperties(handle_, &properties))) {
            pixels_ = pixels;
            opacity_ = opacity;
        } else {
            Reset();
        }
    }

private:
    HTHUMBNAIL handle_ = nullptr;
    D2D1_RECT_F fitted_{};
    RECT pixels_{};
    BYTE opacity_ = 0;
};

struct Tile {
    int index = 0;
    std::wstring title;
    ComPtr<ID2D1Bitmap> icon;
    LiveThumbnail preview;
    bool closed = false;
    bool previewAttempted = false;
    float emphasis = 0;
    float startEmphasis = 0;
    float hoverAmount = 0;
    float startHover = 0;
};

struct DesktopCardData {
    DesktopInfo info;
    std::array<WindowId, 2> samples{};
    int windowCount = 0;
    bool active = false;
    bool operator==(const DesktopCardData&) const = default;
};

struct DesktopTile {
    DesktopCardData data;
    int index = 0;
    LiveThumbnail preview;
    bool previewAttempted = false;
};

struct TaskViewFrame {
    int windowCount = 0;
    int desktopCount = 0;
    int windowSelection = -1;
    int desktopSelection = -1;
    int dropDesktop = -1;
    int editedDesktop = -1;
    ViewHit hover;
    std::wstring_view status;
    float emphasis = 1;
    float gridOpacity = 1;
};

class Overlay {
public:
    bool Initialize(HWND window, const Overlay* shared = nullptr) {
        window_ = window;
        if (shared) {
            factory_ = shared->factory_;
            write_ = shared->write_;
            imaging_ = shared->imaging_;
            heading_ = shared->heading_;
            label_ = shared->label_;
            detail_ = shared->detail_;
            count_ = shared->count_;
            return EnsureTarget();
        }
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) ||
            FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(write_.GetAddressOf())))) {
            return false;
        }
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(imaging_.GetAddressOf()));
        return MakeFormat(17, DWRITE_FONT_WEIGHT_SEMI_BOLD, heading_) &&
               MakeFormat(13, DWRITE_FONT_WEIGHT_SEMI_BOLD, label_) &&
               MakeFormat(11, DWRITE_FONT_WEIGHT_NORMAL, detail_) &&
               MakeFormat(11, DWRITE_FONT_WEIGHT_NORMAL, count_, DWRITE_TEXT_ALIGNMENT_TRAILING) &&
               EnsureTarget();
    }

    bool Configure(HMONITOR monitor, int total, const Settings& settings) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, &info)) {
            return false;
        }
        const auto& work = info.rcWork;
        const int width = work.right - work.left;
        const int height = work.bottom - work.top;
        if (width <= 0 || height <= 0) {
            return false;
        }
        if (MonitorFromWindow(window_, MONITOR_DEFAULTTONULL) != monitor &&
            !SetWindowPos(window_, nullptr, work.left + width / 2, work.top + height / 2,
                          1, 1, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER)) {
            return false;
        }

        dpi_ = WindowDpi(window_);
        layout_ = Layout::Measure(work, dpi_ / 96.0f * settings.scale / 100.0f, total, settings);
        palette_ = Palette::Read(settings);
        minimizedThumbnails_ = settings.minimizedThumbnails;
        hoverMotion_ = settings.hoverMotion;
        const auto bounds = layout_.bounds;
        RECT current{};
        GetWindowRect(window_, &current);
        if (!EqualRect(&bounds, &current) &&
            !SetWindowPos(window_, nullptr, bounds.left, bounds.top, layout_.PixelWidth(),
                          layout_.PixelHeight(), SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER)) {
            return false;
        }
        ApplyBackdrop(settings);
        SetPose({});
        return true;
    }

    bool ConfigureTaskView(HMONITOR monitor, int total, const Settings& settings) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, &info)) {
            return false;
        }
        const auto& bounds = info.rcMonitor;
        if (bounds.left >= bounds.right || bounds.top >= bounds.bottom ||
            !SetWindowPos(window_, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                          bounds.bottom - bounds.top, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER)) {
            return false;
        }
        dpi_ = WindowDpi(window_);
        previewLayout_ = TaskViewLayout::Measure(bounds, dpi_ / 96.0f * settings.scale / 100.0f, total);
        layout_ = previewLayout_.grid;
        fullscreen_ = true;
        palette_ = Palette::Read(settings);
        minimizedThumbnails_ = settings.minimizedThumbnails;
        hoverMotion_ = settings.hoverMotion;
        ApplyBackdrop(settings);
        SetPose({});
        return true;
    }

    const Layout& Grid() const { return layout_; }
    const PanelPose& Pose() const { return pose_; }
    int PageStart() const { return tiles_.empty() ? -1 : tiles_.front().index; }
    bool HighContrast() const { return palette_.highContrast; }
    const Palette& Colors() const { return palette_; }
    int DesktopSlots() const { return previewLayout_.desktopSlots; }
    void EnableCardMotion(bool enabled) { moveCards_ = enabled; }

    void SetPose(const PanelPose& pose) {
        pose_ = pose;
        if (fullscreen_) {
            return;
        }
        const auto transform = PanelTransform();
        const auto bounds = TransformBox(D2D1::RectF(0, 0, layout_.width, layout_.height), transform);
        const RECT shape{static_cast<LONG>(std::floor(bounds.left)), static_cast<LONG>(std::floor(bounds.top)),
                         static_cast<LONG>(std::ceil(bounds.right)), static_cast<LONG>(std::ceil(bounds.bottom))};
        const SIZE corners{std::lround(2 * layout_.radius * transform._11),
                           std::lround(2 * layout_.radius * transform._22)};
        if (EqualRect(&shape, &regionBounds_) && corners.cx == regionCorners_.cx &&
            corners.cy == regionCorners_.cy) {
            return;
        }
        const bool rounded = corners.cx > 1 && corners.cy > 1;
        const bool clip = rounded || pose.scaleX != 1 || pose.scaleY != 1;
        HRGN region = nullptr;
        if (rounded) {
            region = CreateRoundRectRgn(shape.left, shape.top, shape.right + 1, shape.bottom + 1,
                                        corners.cx, corners.cy);
        } else if (clip) {
            region = CreateRectRgn(shape.left, shape.top, shape.right, shape.bottom);
        }
        if ((!clip || region) && SetWindowRgn(window_, region, FALSE)) {
            regionBounds_ = shape;
            regionCorners_ = corners;
        } else if (region) {
            DeleteObject(region);
        }
    }

    void SetPage(int selected, int total) {
        tiles_.clear();
        loaded_ = 0;
        const int capacity = layout_.Capacity();
        const int start = selected / capacity * capacity;
        const int end = std::min(total, start + capacity);
        tiles_.reserve(static_cast<size_t>(end - start));
        for (int index = start; index < end; ++index) {
            Tile tile{};
            tile.index = index;
            tiles_.push_back(std::move(tile));
        }
    }

    void SetDesktopPage(const std::vector<DesktopCardData>& desktops, int start) {
        desktopTiles_.clear();
        start = std::clamp(start, 0, static_cast<int>(desktops.size()));
        const int end = std::min(static_cast<int>(desktops.size()), start + DesktopSlots());
        desktopTiles_.reserve(static_cast<size_t>(end - start));
        for (int i = start; i < end; ++i) {
            DesktopTile tile{};
            tile.data = desktops[i];
            tile.index = i;
            desktopTiles_.push_back(std::move(tile));
        }
    }

    void PrimeSelection(const std::vector<WindowId>& windows, int selected) {
        for (size_t slot = 0; slot < tiles_.size(); ++slot) {
            auto& tile = tiles_[slot];
            tile.startEmphasis = tile.emphasis;
            if (tile.index == selected) {
                PreparePreview(tile, static_cast<int>(slot), windows[selected]);
            }
        }
    }

    void PrimeHover() {
        for (auto& tile : tiles_) {
            tile.startHover = tile.hoverAmount;
        }
    }

    bool LoadDetail(const std::vector<WindowId>& windows, int selected) {
        if (loaded_ >= tiles_.size()) {
            return false;
        }
        // Resolve the highlighted title first, then fill the rest of the page.
        auto next = std::find_if(tiles_.begin(), tiles_.end(),
            [&](const Tile& tile) { return tile.title.empty() && tile.index == selected; });
        if (next == tiles_.end()) {
            next = std::find_if(tiles_.begin(), tiles_.end(),
                [](const Tile& tile) { return tile.title.empty(); });
        }
        if (next == tiles_.end()) {
            return false;
        }
        const WindowId id = windows[next->index];
        next->closed = !id.Exists() || !IsTaskSurface(id.hwnd);
        next->title = next->closed ? L"Window closed" : WindowTitle(id);
        if (next->closed) {
            next->preview.Reset();
        } else {
            PreparePreview(*next, static_cast<int>(next - tiles_.begin()), id);
            next->icon = IconFor(id);
        }
        ++loaded_;
        return loaded_ < tiles_.size();
    }

    int HitTest(int x, int y) const {
        const auto panel = PanelTransform();
        for (size_t slot = 0; slot < tiles_.size(); ++slot) {
            const auto& tile = tiles_[slot];
            const auto card = layout_.Card(static_cast<int>(slot));
            for (const auto& transform : {panel, CardTransform(card, tile, false) * panel}) {
                const auto rect = TransformBox(card, transform);
                if (x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom) {
                    return tile.index;
                }
            }
        }
        return -1;
    }

    ViewHit HitTaskView(int x, int y, int desktopCount, int windowCount) const {
        const auto panel = PanelTransform();
        const D2D1_POINT_2F point{(x - panel._31) / panel._11, (y - panel._32) / panel._22};
        if (Contains(previewLayout_.Close(), point)) {
            return {ViewPart::Close};
        }
        if (desktopCount > DesktopSlots()) {
            if (Contains(previewLayout_.PageButton(true, false), point)) {
                return {ViewPart::DesktopsBack};
            }
            if (Contains(previewLayout_.PageButton(true, true), point)) {
                return {ViewPart::DesktopsNext};
            }
        }
        if (windowCount > layout_.Capacity()) {
            if (Contains(previewLayout_.PageButton(false, false), point)) {
                return {ViewPart::WindowsBack};
            }
            if (Contains(previewLayout_.PageButton(false, true), point)) {
                return {ViewPart::WindowsNext};
            }
        }
        for (size_t slot = 0; slot < desktopTiles_.size(); ++slot) {
            const int index = desktopTiles_[slot].index;
            if (desktopCount > 1 && Contains(previewLayout_.DesktopAction(static_cast<int>(slot), true), point)) {
                return {ViewPart::Remove, index};
            }
            if (Contains(previewLayout_.DesktopAction(static_cast<int>(slot), false), point)) {
                return {ViewPart::Rename, index};
            }
            if (Contains(previewLayout_.DesktopCard(static_cast<int>(slot)), point)) {
                return {ViewPart::Desktop, index};
            }
        }
        if (desktopCount < 256 && Contains(previewLayout_.NewDesktop(static_cast<int>(desktopTiles_.size())), point)) {
            return {ViewPart::NewDesktop};
        }
        const int window = HitTest(x, y);
        return window >= 0 ? ViewHit{ViewPart::Window, window} : ViewHit{};
    }

    RECT DesktopNameBounds(int index) const {
        const auto tile = std::find_if(desktopTiles_.begin(), desktopTiles_.end(),
                                      [index](const DesktopTile& t) { return t.index == index; });
        if (tile == desktopTiles_.end()) {
            return {};
        }
        const auto box = previewLayout_.DesktopCard(static_cast<int>(tile - desktopTiles_.begin()));
        const float scale = layout_.scale;
        return {std::lround((box.left + 6) * scale), std::lround((box.bottom - 28) * scale),
                std::lround((box.right - 5) * scale), std::lround((box.bottom - 5) * scale)};
    }

    void Clear() {
        tiles_.clear();
        desktopTiles_.clear();
        loaded_ = 0;
    }

    bool MarkClosed(const std::vector<WindowId>& windows) {
        bool changed = false;
        for (auto& tile : tiles_) {
            if (tile.title.empty() || tile.closed) {
                continue;
            }
            const auto& id = windows[tile.index];
            if (!id.Exists() || !IsTaskSurface(id.hwnd)) {
                tile.closed = true;
                tile.title = L"Window closed";
                tile.preview.Reset();
                changed = true;
            } else if (tile.preview && !minimizedThumbnails_ && IsIconic(id.hwnd)) {
                tile.preview.Reset();
                changed = true;
            }
        }
        return changed;
    }

    bool HasPendingDetails() const { return loaded_ < tiles_.size(); }

    void Detach() {
        Clear();
        ResetTarget();
        window_ = nullptr;
    }

    bool Draw(int selected, int hover, int total, float emphasis, float hoverProgress = 1) {
        return Paint([&] { DrawPanel(selected, hover, total, emphasis, hoverProgress); });
    }

    bool DrawTaskView(const TaskViewFrame& frame) {
        return Paint([&] { DrawOverview(frame); });
    }

private:
    template <typename Draw>
    bool Paint(Draw draw) {
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!EnsureTarget()) {
                ResetTarget();
                continue;
            }
            target_->BeginDraw();
            target_->Clear(canvas_);
            draw();
            if (SUCCEEDED(target_->EndDraw())) {
                return true;
            }
            ResetTarget();
        }
        return false;
    }

    enum class Backdrop { None, System, Accent };

    D2D1::Matrix3x2F PanelTransform() const {
        const float x = layout_.width * (1 - pose_.scaleX) * layout_.scale / 2;
        const float y = (layout_.height * (1 - pose_.scaleY) / 2 + (fullscreen_ ? pose_.offset : 0)) * layout_.scale;
        return D2D1::Matrix3x2F::Scale(layout_.scale * pose_.scaleX, layout_.scale * pose_.scaleY) *
               D2D1::Matrix3x2F::Translation(x, y);
    }

    D2D1::Matrix3x2F CardTransform(const D2D1_RECT_F& card, const Tile& tile, bool active) const {
        const float centerX = (card.left + card.right) / 2;
        const float centerY = (card.top + card.bottom) / 2;
        const float emphasis = moveCards_ ? std::clamp(tile.emphasis, -0.2f, 1.25f) : 0;
        const float hover = moveCards_ ? tile.hoverAmount : 0;
        float x = 0;
        float y = -3.5f * emphasis;
        float scale = 1 + 0.012f * emphasis;
        if (hoverMotion_ == HoverMotion::Lift || hoverMotion_ == HoverMotion::LiftEnlarge) {
            y -= 4 * hover;
        }
        if (hoverMotion_ == HoverMotion::Enlarge || hoverMotion_ == HoverMotion::LiftEnlarge) {
            scale += 0.035f * hover;
        }
        if (active && pose_.expansion > 0) {
            const float limit = std::min({1.55f, (layout_.width - 2 * Layout::padding) / layout_.cardWidth,
                                         (layout_.height - 54) / layout_.cardHeight});
            scale = std::lerp(scale, std::max(1.0f, limit), pose_.expansion);
            x = (layout_.width / 2 - centerX) * pose_.expansion;
            y = std::lerp(y, layout_.height / 2 - centerY, pose_.expansion);
        }
        return D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(centerX, centerY)) *
               D2D1::Matrix3x2F::Translation(x, y);
    }

    void PreparePreview(Tile& tile, int slot, const WindowId& id) {
        if (!layout_.previews || tile.previewAttempted || !id.Exists() || !IsTaskSurface(id.hwnd)) {
            return;
        }
        tile.previewAttempted = true;
        const auto area = layout_.Preview(slot);
        const auto inset = D2D1::RectF(area.left + 3, area.top + 3, area.right - 3, area.bottom - 3);
        tile.preview.Attach(window_, id.hwnd, inset, minimizedThumbnails_);
    }

    void ApplyBackdrop(const Settings& settings) {
        struct AccentPolicy {
            DWORD state;
            DWORD flags;
            DWORD tint;
            DWORD animation;
        };
        struct CompositionAttribute {
            DWORD attribute;
            const void* data;
            SIZE_T bytes;
        };
        using SetComposition = BOOL(WINAPI*)(HWND, const CompositionAttribute*);
        static const auto setComposition = reinterpret_cast<SetComposition>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));

        // The published composition API has no SDK declaration for the legacy accent policy.
        const auto setAccent = [&](DWORD state, DWORD tint) {
            constexpr DWORD kAccentPolicy = 19;
            const AccentPolicy accent{state, 0, tint, 0};
            const CompositionAttribute attribute{kAccentPolicy, &accent, sizeof(accent)};
            return setComposition && setComposition(window_, &attribute);
        };
        if (backdrop_ == Backdrop::System) {
            const DWM_SYSTEMBACKDROP_TYPE none = DWMSBT_NONE;
            DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &none, sizeof(none));
            const MARGINS zero{};
            DwmExtendFrameIntoClientArea(window_, &zero);
        } else if (backdrop_ == Backdrop::Accent) {
            setAccent(0, 0);
        }
        backdrop_ = Backdrop::None;
        canvas_ = palette_.surface;
        if (!settings.acrylic || settings.tintOpacity == 100 || palette_.highContrast ||
            !PersonalizationValue(L"EnableTransparency", 1) || GetSystemMetrics(SM_REMOTESESSION)) {
            return;
        }
        SYSTEM_POWER_STATUS power{};
        if (GetSystemPowerStatus(&power) && power.SystemStatusFlag) {
            return;
        }

        const BOOL dark = palette_.dark;
        DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        const DWM_SYSTEMBACKDROP_TYPE acrylic = DWMSBT_TRANSIENTWINDOW;
        if (SUCCEEDED(DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &acrylic, sizeof(acrylic)))) {
            const MARGINS full{-1, -1, -1, -1};
            if (SUCCEEDED(DwmExtendFrameIntoClientArea(window_, &full))) {
                backdrop_ = Backdrop::System;
                canvas_.a = settings.tintOpacity / 200.0f;
                return;
            }
            const DWM_SYSTEMBACKDROP_TYPE none = DWMSBT_NONE;
            DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &none, sizeof(none));
        }

        constexpr DWORD kEnableAcrylic = 4;
        const auto channel = [](float value) { return static_cast<DWORD>(std::lround(value * 255)); };
        const DWORD tint = (channel(settings.tintOpacity / 100.0f) << 24) |
            (channel(canvas_.b) << 16) | (channel(canvas_.g) << 8) | channel(canvas_.r);
        if (setAccent(kEnableAcrylic, tint)) {
            backdrop_ = Backdrop::Accent;
            canvas_.a = 0.0f;
        }
    }

    struct CachedIcon {
        WindowId window;
        UINT dpi;
        ULONGLONG expires;
        ComPtr<ID2D1Bitmap> bitmap;
    };

    bool MakeFormat(float size, DWRITE_FONT_WEIGHT weight, ComPtr<IDWriteTextFormat>& format,
                    DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING) {
        wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"en-US";
        GetUserDefaultLocaleName(locale, ARRAYSIZE(locale));
        if (FAILED(write_->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                   DWRITE_FONT_STRETCH_NORMAL, size, locale, format.GetAddressOf()))) {
            return false;
        }
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetTextAlignment(alignment);
        DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(write_->CreateEllipsisTrimmingSign(format.Get(), ellipsis.GetAddressOf()))) {
            format->SetTrimming(&trimming, ellipsis.Get());
        }
        return true;
    }

    bool EnsureTarget() {
        RECT rect{};
        GetClientRect(window_, &rect);
        const auto size = D2D1::SizeU(std::max(1L, rect.right), std::max(1L, rect.bottom));
        if (target_) {
            const auto previous = target_->GetPixelSize();
            if (previous.width == size.width && previous.height == size.height) {
                return true;
            }
            if (SUCCEEDED(target_->Resize(size))) {
                return true;
            }
            ResetTarget();
        }
        const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(factory_->CreateHwndRenderTarget(properties,
                   D2D1::HwndRenderTargetProperties(window_, size), target_.GetAddressOf())) ||
            FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0), brush_.GetAddressOf()))) {
            ResetTarget();
            return false;
        }
        target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return true;
    }

    void ResetTarget() {
        for (auto& tile : tiles_) {
            tile.icon.Reset();
            tile.title.clear();
        }
        loaded_ = 0;
        icons_.clear();
        brush_.Reset();
        target_.Reset();
    }

    ComPtr<ID2D1Bitmap> IconFor(WindowId id) {
        if (!imaging_ || !target_) {
            return {};
        }
        const ULONGLONG now = GetTickCount64();
        std::erase_if(icons_, [&](const CachedIcon& entry) { return entry.expires <= now; });
        auto found = std::find_if(icons_.begin(), icons_.end(),
            [&](const CachedIcon& entry) { return entry.window == id && entry.dpi == dpi_; });
        if (found != icons_.end()) {
            return found->bitmap;
        }

        HWND hosted = HostedAppWindow(id.hwnd);
        HICON borrowed = ReadWindowIcon(id.hwnd, dpi_);
        if (!borrowed && hosted) {
            borrowed = ReadWindowIcon(hosted, dpi_);
        }
        if (!borrowed) {
            HWND iconWindow = hosted ? hosted : id.hwnd;
            borrowed = reinterpret_cast<HICON>(GetClassLongPtrW(iconWindow, GCLP_HICON));
            if (!borrowed) {
                borrowed = reinterpret_cast<HICON>(GetClassLongPtrW(iconWindow, GCLP_HICONSM));
            }
        }

        ComPtr<ID2D1Bitmap> bitmap;
        if (borrowed) {
            // Application and class icons are borrowed handles.
            ComPtr<IWICBitmap> source;
            ComPtr<IWICBitmapSource> premultiplied;
            if (SUCCEEDED(imaging_->CreateBitmapFromHICON(borrowed, source.GetAddressOf())) &&
                SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, source.Get(),
                                                 premultiplied.GetAddressOf()))) {
                UINT width = 0, height = 0;
                premultiplied->GetSize(&width, &height);
                constexpr UINT limit = 96;
                const UINT side = std::max(width, height);
                ComPtr<IWICBitmapScaler> scaler;
                if (side > limit && SUCCEEDED(imaging_->CreateBitmapScaler(scaler.GetAddressOf())) &&
                    SUCCEEDED(scaler->Initialize(premultiplied.Get(),
                        std::max(1U, width * limit / side), std::max(1U, height * limit / side),
                        WICBitmapInterpolationModeFant))) {
                    target_->CreateBitmapFromWicBitmap(scaler.Get(), bitmap.GetAddressOf());
                } else if (side <= limit) {
                    target_->CreateBitmapFromWicBitmap(premultiplied.Get(), bitmap.GetAddressOf());
                }
            }
        }
        if (icons_.size() == 96) {
            icons_.erase(icons_.begin());
        }
        icons_.push_back({id, dpi_, now + (bitmap ? 60000 : 5000), bitmap});
        return bitmap;
    }

    void Text(std::wstring_view text, IDWriteTextFormat* format, D2D1_RECT_F rect, D2D1_COLOR_F color) {
        brush_->SetColor(color);
        target_->DrawTextW(text.data(), static_cast<UINT32>(text.size()), format, rect, brush_.Get(),
                           D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    void Fill(D2D1_RECT_F rect, float radius, D2D1_COLOR_F color) {
        brush_->SetColor(color);
        target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush_.Get());
    }

    void Border(D2D1_RECT_F rect, float radius, D2D1_COLOR_F color, float weight) {
        brush_->SetColor(color);
        target_->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush_.Get(), weight);
    }

    void DrawIcon(ID2D1Bitmap* icon, D2D1_RECT_F rect) {
        if (icon) {
            target_->DrawBitmap(icon, rect, brush_->GetOpacity());
            return;
        }
        const float inset = (rect.right - rect.left) * 0.18f;
        rect.left += inset;
        rect.right -= inset;
        rect.top += inset;
        rect.bottom -= inset;
        Border(rect, 2.0f, palette_.muted, 1.25f);
        brush_->SetColor(palette_.muted);
        target_->DrawLine(D2D1::Point2F(rect.left, rect.top + 3),
                          D2D1::Point2F(rect.right, rect.top + 3), brush_.Get(), 1.0f);
    }

    void DrawPanel(int selected, int hover, int total, float emphasis, float hoverProgress) {
        const auto panel = PanelTransform();
        target_->SetTransform(panel);
        brush_->SetOpacity(pose_.opacity);
        const float width = layout_.width;
        const float height = layout_.height;
        constexpr float pad = Layout::padding;
        Border(D2D1::RectF(0.65f, 0.65f, width - 0.65f, height - 0.65f),
               layout_.radius, palette_.line, 1.1f);
        const auto position = std::to_wstring(selected + 1) + L" / " + std::to_wstring(total);
        const auto selectedTile = std::find_if(tiles_.begin(), tiles_.end(),
            [&](const Tile& tile) { return tile.index == selected; });
        const bool haveTitle = selectedTile != tiles_.end() && !selectedTile->title.empty();
        Text(haveTitle ? std::wstring_view(selectedTile->title) : L"Switch windows", heading_.Get(),
             D2D1::RectF(pad + 1, 7, width - 70, 43), palette_.text);
        Text(position, count_.Get(), D2D1::RectF(width - 67, 7, width - pad, 43), palette_.muted);

        DrawCards(selected, hover, emphasis, hoverProgress);
        const int pages = (total + layout_.Capacity() - 1) / layout_.Capacity();
        const bool showPage = pages > 1 && width >= 340;
        const float legendRight = width - pad - (showPage ? 94 : 0);
        const std::wstring_view legend = legendRight >= 340 ?
            L"\x2190 \x2191 \x2193 \x2192  Navigate     Enter  Select     Esc  Cancel" :
            L"Enter  Select     Esc  Cancel";
        Text(legend, detail_.Get(), D2D1::RectF(pad + 1, height - 31, legendRight, height - 7),
             palette_.muted);
        if (showPage) {
            const auto page = L"Page " + std::to_wstring(selected / layout_.Capacity() + 1) +
                              L" of " + std::to_wstring(pages);
            Text(page, count_.Get(), D2D1::RectF(legendRight + 8, height - 31, width - pad, height - 7),
                 palette_.muted);
        }
    }

    void DrawCards(int selected, int hover, float emphasis, float hoverProgress, float gridOpacity = 1) {
        const auto panel = PanelTransform();
        const auto drawCard = [&](size_t slot) {
            Tile& tile = tiles_[slot];
            const auto rect = layout_.Card(static_cast<int>(slot));
            const bool active = tile.index == selected;
            tile.emphasis = std::lerp(tile.startEmphasis, active ? 1.0f : 0.0f, emphasis);
            const bool hovered = tile.index == hover && !active;
            tile.hoverAmount = std::lerp(tile.startHover, hovered ? 1.0f : 0.0f, hoverProgress);
            const float highlight = std::clamp(tile.emphasis, active ? 0.38f : 0.0f, 1.0f);
            const float opacity = gridOpacity * pose_.opacity *
                (active ? 1 : 1 - std::min(1.0f, pose_.expansion * 1.3f));
            const auto card = CardTransform(rect, tile, active) * panel;
            tile.preview.Present(card, opacity);
            if (opacity == 0) {
                return;
            }
            target_->SetTransform(card);
            brush_->SetOpacity(opacity);
            const auto fill = Mix(palette_.card, palette_.text, 0.07f * tile.hoverAmount);
            Fill(rect, 11, Mix(fill, palette_.accent, 0.14f * highlight));
            Border(rect, 11, Mix(palette_.line, palette_.accent, highlight),
                   std::lerp(0.8f, palette_.highContrast ? 2.5f : 1.8f, highlight));

            if (layout_.previews) {
                const auto preview = layout_.Preview(static_cast<int>(slot));
                Fill(preview, 6, palette_.preview);
                if (!tile.preview) {
                    const float cx = (preview.left + preview.right) * 0.5f;
                    const float cy = (preview.top + preview.bottom) * 0.5f;
                    DrawIcon(tile.icon.Get(), D2D1::RectF(cx - 18, cy - 18, cx + 18, cy + 18));
                }
            }
            const float cyLabel = layout_.previews ? rect.bottom - 19 : (rect.bottom + rect.top) * 0.5f;
            const float iconSize = layout_.previews ? 9 : 12;
            DrawIcon(tile.icon.Get(), D2D1::RectF(rect.left + 12, cyLabel - iconSize,
                                               rect.left + 12 + 2 * iconSize, cyLabel + iconSize));
            if (!tile.title.empty()) {
                Text(tile.title, label_.Get(), D2D1::RectF(rect.left + 20 + 2 * iconSize, cyLabel - 15,
                     rect.right - 10, cyLabel + 15), tile.closed ? palette_.muted : palette_.text);
            }
        };
        for (size_t slot = 0; slot < tiles_.size(); ++slot) {
            if (!pose_.expansion || tiles_[slot].index != selected) {
                drawCard(slot);
            }
        }
        if (pose_.expansion) {
            const auto selection = std::find_if(tiles_.begin(), tiles_.end(),
                                                [&](const Tile& tile) { return tile.index == selected; });
            if (selection != tiles_.end()) {
                drawCard(static_cast<size_t>(selection - tiles_.begin()));
            }
        }
        target_->SetTransform(panel);
        brush_->SetOpacity(pose_.opacity);
    }

    void OverviewButton(D2D1_RECT_F box, PCWSTR symbol, bool highlighted) {
        Fill(box, 6, highlighted ? Mix(palette_.card, palette_.accent, 0.23f) : palette_.card);
        Border(box, 6, highlighted ? palette_.accent : palette_.line, 0.9f);
        box.left = (box.left + box.right) / 2 - 4;
        Text(symbol, label_.Get(), box, palette_.text);
    }

    void OverviewPager(bool desktop, int page, int pages, ViewHit hover) {
        if (pages <= 1) {
            return;
        }
        const auto back = previewLayout_.PageButton(desktop, false);
        const auto next = previewLayout_.PageButton(desktop, true);
        OverviewButton(back, L"\x2039", hover.part == (desktop ? ViewPart::DesktopsBack : ViewPart::WindowsBack));
        OverviewButton(next, L"\x203a", hover.part == (desktop ? ViewPart::DesktopsNext : ViewPart::WindowsNext));
        Text(std::to_wstring(page) + L" / " + std::to_wstring(pages), detail_.Get(),
             D2D1::RectF(back.right + 8, back.top, next.left - 4, back.bottom), palette_.muted);
    }

    void DrawDesktopPreview(DesktopTile& tile, D2D1_RECT_F area) {
        Fill(area, 5, palette_.preview);
        const auto& samples = tile.data.samples;
        if (!samples[0].Exists()) {
            tile.preview.Reset();
            Text(L"No windows", detail_.Get(),
                 D2D1::RectF(area.left + 8, area.top, area.right - 5, area.bottom), palette_.muted);
            return;
        }
        const float left = area.left + 6;
        const float top = area.top + 5;
        const float right = area.right - 7;
        const float bottom = area.bottom - 5;
        auto preview = D2D1::RectF(left, top, right, bottom);
        if (samples[1].Exists()) {
            const float shiftX = (right - left) * 0.19f;
            const float shiftY = (bottom - top) * 0.24f;
            const auto behind = D2D1::RectF(left, top, right - shiftX, bottom - shiftY);
            Fill(behind, 4, palette_.card);
            Border(behind, 4, palette_.line, 0.8f);
            preview.left += shiftX;
            preview.top += shiftY;
        }
        Fill(preview, 4, palette_.card);
        Border(preview, 4, palette_.line, 0.8f);
        if (!tile.previewAttempted) {
            tile.previewAttempted = true;
            if (tile.data.active && !CloakFlags(samples[0].hwnd)) {
                const auto inside = D2D1::RectF(preview.left + 2, preview.top + 2,
                                               preview.right - 2, preview.bottom - 2);
                tile.preview.Attach(window_, samples[0].hwnd, inside, minimizedThumbnails_);
            }
        }
        tile.preview.Present(PanelTransform(), pose_.opacity);
        if (!tile.preview) {
            const auto icon = IconFor(samples[0]);
            const float x = (preview.left + preview.right) / 2;
            const float y = (preview.top + preview.bottom) / 2;
            DrawIcon(icon.Get(), D2D1::RectF(x - 8, y - 8, x + 8, y + 8));
        }
    }

    void DrawOverview(const TaskViewFrame& frame) {
        target_->SetTransform(PanelTransform());
        brush_->SetOpacity(pose_.opacity);
        const float left = previewLayout_.margin;
        const float right = layout_.width - left;
        const float shelf = previewLayout_.windowsHeading;
        Text(L"Task View", heading_.Get(), D2D1::RectF(left, 17, right - 58, 49), palette_.text);
        OverviewButton(previewLayout_.Close(), L"\x00d7", frame.hover.part == ViewPart::Close);
        Text(L"Desktops", label_.Get(), D2D1::RectF(left, 60, right - 120, 86), palette_.text);
        const int deskPage = desktopTiles_.empty() ? 1 : desktopTiles_.front().index / DesktopSlots() + 1;
        const int deskPages = (frame.desktopCount + DesktopSlots() - 1) / DesktopSlots();
        OverviewPager(true, deskPage, deskPages, frame.hover);

        for (size_t slot = 0; slot < desktopTiles_.size(); ++slot) {
            auto& tile = desktopTiles_[slot];
            const int row = static_cast<int>(slot);
            const bool selected = frame.desktopSelection == tile.index;
            const bool drop = frame.dropDesktop == tile.index;
            const bool outlined = selected || drop || tile.data.active;
            const auto rect = previewLayout_.DesktopCard(row);
            Fill(rect, 11, outlined ? Mix(palette_.card, palette_.accent, drop ? 0.27f : 0.12f) : palette_.card);
            Border(rect, 11, outlined ? palette_.accent : palette_.line, outlined ? 1.7f : 0.9f);
            DrawDesktopPreview(tile, previewLayout_.DesktopPreview(row));
            if (frame.editedDesktop == tile.index) {
                continue;
            }
            const auto rename = previewLayout_.DesktopAction(row, false);
            const auto remove = previewLayout_.DesktopAction(row, true);
            if (tile.data.active) {
                Fill(D2D1::RectF(rect.left + 9, rect.bottom - 18, rect.left + 15, rect.bottom - 12),
                     3, palette_.accent);
            }
            Text(tile.data.info.name, label_.Get(),
                 D2D1::RectF(rect.left + (tile.data.active ? 21 : 9), rect.bottom - 30,
                              rename.left - 4, rect.bottom - 2), palette_.text);
            OverviewButton(rename, L"\x270e", frame.hover == ViewHit{ViewPart::Rename, tile.index});
            if (frame.desktopCount > 1) {
                OverviewButton(remove, L"\x00d7", frame.hover == ViewHit{ViewPart::Remove, tile.index});
            }
        }

        if (frame.desktopCount < 256) {
            const auto box = previewLayout_.NewDesktop(static_cast<int>(desktopTiles_.size()));
            const bool focused = frame.desktopSelection == frame.desktopCount ||
                                 frame.hover.part == ViewPart::NewDesktop;
            Fill(box, 11, focused ? Mix(palette_.card, palette_.accent, 0.16f) : palette_.preview);
            Border(box, 11, focused ? palette_.accent : palette_.line, 1.1f);
            Text(L"+", heading_.Get(), D2D1::RectF(box.left + 40, box.top + 5, box.right - 6, box.bottom - 26),
                 palette_.accent);
            Text(L"New desktop", detail_.Get(),
                 D2D1::RectF(box.left + 10, box.bottom - 29, box.right - 5, box.bottom - 3), palette_.text);
        }

        Text(L"Windows  " + std::to_wstring(frame.windowCount), label_.Get(),
             D2D1::RectF(left, shelf, right - 120, shelf + 28), palette_.text);
        const int windowPages = (frame.windowCount + layout_.Capacity() - 1) / layout_.Capacity();
        OverviewPager(false, std::max(0, PageStart()) / layout_.Capacity() + 1, windowPages, frame.hover);
        if (frame.windowCount) {
            DrawCards(frame.windowSelection, frame.hover.part == ViewPart::Window ? frame.hover.index : -1,
                      frame.emphasis, 1, frame.gridOpacity);
        } else {
            Text(L"No open windows on this desktop", heading_.Get(),
                 D2D1::RectF(left, layout_.height * 0.58f, right, layout_.height * 0.58f + 40), palette_.muted);
        }
        Border(D2D1::RectF(left, layout_.height - 48, right, layout_.height - 47), 0, palette_.line, 0.8f);
        const std::wstring_view help = layout_.width >= 650 ?
            L"Tab  Change section     Enter  Select     F2  Rename     Delete  Remove desktop     Ctrl+M  Move window     Esc  Close" :
            L"Tab  Change section     Enter  Select     Esc  Close";
        Text(frame.status.empty() ? help : frame.status, detail_.Get(),
             D2D1::RectF(left, layout_.height - 44, right, layout_.height - 10), palette_.muted);
    }

    HWND window_ = nullptr;
    UINT dpi_ = 96;
    Layout layout_;
    TaskViewLayout previewLayout_;
    PanelPose pose_;
    Palette palette_{};
    D2D1_COLOR_F canvas_{};
    RECT regionBounds_{};
    SIZE regionCorners_{};
    Backdrop backdrop_ = Backdrop::None;
    HoverMotion hoverMotion_ = HoverMotion::None;
    bool moveCards_ = false;
    bool minimizedThumbnails_ = false;
    bool fullscreen_ = false;
    std::vector<Tile> tiles_;
    std::vector<DesktopTile> desktopTiles_;
    size_t loaded_ = 0;
    std::vector<CachedIcon> icons_;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> write_;
    ComPtr<IWICImagingFactory> imaging_;
    ComPtr<IDWriteTextFormat> heading_;
    ComPtr<IDWriteTextFormat> label_;
    ComPtr<IDWriteTextFormat> detail_;
    ComPtr<IDWriteTextFormat> count_;
    ComPtr<ID2D1HwndRenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
};

class TaskView {
public:
    TaskView(Runtime& runtime, const WindowCatalog& catalog) : runtime_(runtime), catalog_(catalog) {}
    ~TaskView() { Shutdown(); }

    void Configure(const Settings& settings, const Overlay& shared) {
        Shutdown();
        settings_ = settings;
        if (!settings.taskViewEnabled) {
            return;
        }
        DesktopSnapshot probe;
        HRESULT hr = desktops_.Initialize();
        if (SUCCEEDED(hr)) {
            hr = desktops_.Snapshot(probe);
        }
        if (FAILED(hr)) {
            Wh_Log(L"Prism Task View unavailable on this Windows shell (0x%08lX)", static_cast<DWORD>(hr));
            desktops_.Reset();
            return;
        }
        WNDCLASSEXW klass{};
        klass.cbSize = sizeof(klass);
        klass.hInstance = runtime_.module;
        klass.lpszClassName = kTaskViewClass;
        klass.lpfnWndProc = WindowProc;
        klass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        registered_ = RegisterClassExW(&klass) != 0;
        shared_ = &shared;
        if (!registered_ || !CreatePanelWindow()) {
            Wh_Log(L"Prism Task View could not initialize its fullscreen panel");
            Shutdown();
            return;
        }
        DestroyPanelWindow();
        runtime_.taskViewReady.store(true);
    }

    bool IsOpen() const { return open_; }

    bool Toggle(HWND origin) {
        if (busy_) {
            return true;
        }
        if (open_) {
            Close(true);
            return true;
        }
        if (!runtime_.taskViewReady.load()) {
            return false;
        }
        const Busy guard(busy_);
        origin_ = WindowId::Read(origin);
        monitor_ = ChooseMonitor(settings_.monitor, origin);
        if (!CreatePanelWindow() || !Reload(true)) {
            DestroyPanelWindow();
            return false;
        }
        BOOL animation = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animation, 0);
        animate_ = settings_.animations && animation && !panel_.HighContrast();
        panel_.EnableCardMotion(animate_);
        GoToWindows();
        if (animate_) {
            opening_ = GetTickCount64();
            panel_.SetPose(OpeningPose(settings_.panelMotion, 0));
            if (!StartMotionTimer()) {
                FinishMotion();
            }
        }
        open_ = true;
        if (!SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                          SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW) ||
            !SetForegroundWindow(window_) || GetForegroundWindow() != window_) {
            Close(true);
            return false;
        }
        SetTimer(window_, kRefresh, 750, nullptr);
        QueueDetails();
        Redraw();
        UpdateWindow(window_);
        return open_;
    }

    void OnForegroundChanged() {
        if (open_ && !busy_ && GetForegroundWindow() != window_) {
            Close(false);
        }
    }

    void Close(bool restoreFocus) {
        if (!open_) {
            return;
        }
        open_ = false;
        KillTimer(window_, kRefresh);
        KillTimer(window_, kDetailsTimer);
        detailsScheduled_ = false;
        FinishMotion();
        ClearPointer();
        CloseEdit();
        if (restoreFocus && GetForegroundWindow() == window_ && origin_.Exists()) {
            SetForegroundWindow(origin_.hwnd);
        }
        ShowWindow(window_, SW_HIDE);
        DestroyPanelWindow();
        windows_.clear();
        cards_.clear();
        origin_ = {};
        moveWindow_ = {};
        hover_ = {};
        status_.clear();
        desktopPage_ = 0;
        desktopSelection_ = 0;
        windowSelection_ = 0;
        wheelDelta_ = 0;
    }

    void Shutdown() {
        runtime_.taskViewReady.store(false);
        Close(true);
        DestroyPanelWindow();
        if (registered_) {
            UnregisterClassW(kTaskViewClass, runtime_.module);
            registered_ = false;
        }
        desktops_.Reset();
        shared_ = nullptr;
    }

    void Fail() {
        Shutdown();
        Wh_Log(L"Prism returned Win+Tab to the native Task View");
    }

private:
    struct Busy {
        explicit Busy(bool& flag) : flag_(flag) { flag_ = true; }
        ~Busy() { flag_ = false; }
        bool& flag_;
    };
    static constexpr UINT_PTR kRefresh = 6;
    static constexpr UINT_PTR kDragPage = 7;

    bool CreatePanelWindow() {
        // A new top-level window belongs to the active virtual desktop.
        window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kTaskViewClass,
                                  L"Prism Task View", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 80, 64,
                                  nullptr, nullptr, runtime_.module, this);
        if (!window_ || !panel_.Initialize(window_, shared_)) {
            return false;
        }
        const BOOL yes = TRUE;
        DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &yes, sizeof(yes));
        DwmSetWindowAttribute(window_, DWMWA_EXCLUDED_FROM_PEEK, &yes, sizeof(yes));
        return true;
    }

    void DestroyPanelWindow() {
        panel_.Detach();
        if (window_) {
            DestroyWindow(std::exchange(window_, nullptr));
        }
    }

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* view = reinterpret_cast<TaskView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (view) {
            try {
                return view->OnMessage(hwnd, message, wParam, lParam);
            } catch (...) {
                view->Fail();
                return 0;
            }
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    bool Reload(bool opening) {
        DesktopSnapshot snapshot;
        const HRESULT hr = desktops_.Snapshot(snapshot);
        if (FAILED(hr)) {
            Wh_Log(L"Prism Task View snapshot failed (0x%08lX)", static_cast<DWORD>(hr));
            return false;
        }
        if (!opening && current_ != snapshot.current) {
            Close(false);
            return true;
        }
        std::vector<DesktopCardData> cards;
        cards.reserve(snapshot.desktops.size());
        for (auto& desktop : snapshot.desktops) {
            DesktopCardData card;
            card.active = desktop.id == snapshot.current;
            card.info = std::move(desktop);
            cards.push_back(std::move(card));
        }
        const auto active = std::find_if(cards.begin(), cards.end(), [](const auto& card) { return card.active; });
        std::vector<WindowId> windows;
        for (const auto window : catalog_.Collect(nullptr, true)) {
            const bool uncloaked = !CloakFlags(window.hwnd);
            GUID id{};
            auto desktop = cards.end();
            if (SUCCEEDED(desktops_.WindowDesktop(window, id))) {
                desktop = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return card.info.id == id; });
            }
            if (uncloaked && (desktop == cards.end() || desktop == active || desktops_.WindowIsCurrent(window))) {
                windows.push_back(window);
                desktop = active;
            }
            if (desktop != cards.end()) {
                if (desktop->windowCount < static_cast<int>(desktop->samples.size())) {
                    desktop->samples[desktop->windowCount] = window;
                }
                ++desktop->windowCount;
            }
        }
        if (!opening && !open_) {
            return true;
        }
        const bool layoutChanged = opening || windows.size() != windows_.size();
        if (layoutChanged && !panel_.ConfigureTaskView(monitor_, static_cast<int>(windows.size()), settings_)) {
            return false;
        }
        const bool windowsChanged = layoutChanged || windows != windows_;
        if (windowsChanged) {
            const auto selected = opening ? WindowId::Read(TaskWindow(origin_.hwnd)) : SelectedWindow();
            const auto it = std::find(windows.begin(), windows.end(), selected);
            windowSelection_ = it != windows.end() ? static_cast<int>(it - windows.begin()) :
                               std::clamp(windowSelection_, 0, std::max(0, static_cast<int>(windows.size()) - 1));
            windows_ = std::move(windows);
            RefreshWindowPage();
        }
        const bool desktopsChanged = layoutChanged || cards != cards_;
        if (desktopsChanged) {
            const GUID selected = IsDesktopIndex(desktopSelection_) ? cards_[desktopSelection_].info.id : snapshot.current;
            const auto it = std::find_if(cards.begin(), cards.end(), [&](const auto& card) { return card.info.id == selected; });
            desktopSelection_ = static_cast<int>((it != cards.end() ? it : active) - cards.begin());
            cards_ = std::move(cards);
            RefreshDesktopPage();
            hover_ = {};
        }
        current_ = snapshot.current;
        if (windowsChanged || desktopsChanged) {
            Redraw();
        }
        return true;
    }

    bool IsDesktopIndex(int index) const { return index >= 0 && index < static_cast<int>(cards_.size()); }

    WindowId SelectedWindow() const {
        return windowSelection_ >= 0 && windowSelection_ < static_cast<int>(windows_.size())
            ? windows_[windowSelection_] : WindowId{};
    }

    void RefreshWindowPage() {
        panel_.SetPage(windowSelection_, static_cast<int>(windows_.size()));
        windowMotion_ = 0;
        gridTransition_ = false;
        emphasis_ = 1;
        panel_.PrimeSelection(windows_, desktopFocus_ || windows_.empty() ? -1 : windowSelection_);
        QueueDetails();
    }

    void RefreshDesktopPage() {
        const int closest = std::clamp(desktopSelection_, 0, std::max(0, static_cast<int>(cards_.size()) - 1));
        desktopPage_ = closest / panel_.DesktopSlots() * panel_.DesktopSlots();
        panel_.SetDesktopPage(cards_, desktopPage_);
    }

    void QueueDetails() {
        if (open_ && !detailsScheduled_ && panel_.HasPendingDetails()) {
            detailsScheduled_ = SetTimer(window_, kDetailsTimer, 15, nullptr) != 0;
        }
    }

    void Redraw() const {
        if (open_) {
            InvalidateRect(window_, nullptr, FALSE);
        }
    }

    bool StartMotionTimer() const {
        return SetTimer(window_, kMotionTimer, settings_.motionInterval, nullptr) != 0;
    }

    void FinishMotion() {
        KillTimer(window_, kMotionTimer);
        opening_ = 0;
        windowMotion_ = 0;
        gridTransition_ = false;
        emphasis_ = 1;
        panel_.SetPose({});
    }

    void StepMotion() {
        const auto now = GetTickCount64();
        if (opening_) {
            const float progress = std::min(1.0f, (now - opening_) / static_cast<float>(settings_.motionDuration));
            panel_.SetPose(OpeningPose(settings_.panelMotion, progress));
            if (progress >= 1) {
                opening_ = 0;
            }
        }
        if (windowMotion_) {
            const float progress = std::min(1.0f, (now - windowMotion_) / static_cast<float>(settings_.navigationDuration));
            emphasis_ = NavigationAt(settings_.navigationMotion, progress);
            if (progress >= 1) {
                windowMotion_ = 0;
                gridTransition_ = false;
            }
        }
        if (!opening_ && !windowMotion_) {
            KillTimer(window_, kMotionTimer);
        }
        Redraw();
    }

    void Paint() {
        std::wstring_view help = status_;
        if (dragging_ || moveWindow_) {
            help = dragging_ ? L"Drop the window onto a desktop" : L"Select a destination desktop and press Enter";
        }
        if (!panel_.DrawTaskView({static_cast<int>(windows_.size()), static_cast<int>(cards_.size()),
                                  desktopFocus_ || windows_.empty() ? -1 : windowSelection_,
                                  desktopFocus_ ? desktopSelection_ : -1, dragging_ ? DesktopAt(hover_) : -1,
                                  edit_ ? editIndex_ : -1, hover_, help, emphasis_,
                                  gridTransition_ ? std::lerp(0.3f, 1.0f, std::clamp(emphasis_, 0.0f, 1.0f)) : 1})) {
            Fail();
        } else if (panel_.HasPendingDetails()) {
            QueueDetails();
        }
    }

    ViewHit Hit(POINT point) const {
        return panel_.HitTaskView(point.x, point.y, static_cast<int>(cards_.size()), static_cast<int>(windows_.size()));
    }

    static int DesktopAt(ViewHit hit) {
        return hit.part == ViewPart::Desktop || hit.part == ViewPart::Rename || hit.part == ViewPart::Remove
            ? hit.index : -1;
    }

    LRESULT OnMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    void HandleKey(WPARAM key);
    void RunAction(ViewHit hit);
    void SelectDesktop(int index);
    void SelectWindow(int index);
    void GoToWindows();
    void Page(bool desktops, int direction);
    void MoveTo(WindowId window, int destination);
    void SwitchTo(int index);
    void AddDesktop();
    void RemoveDesktop(int index);
    void BeginRename(int index);
    void EndRename(bool save);
    void CloseEdit();
    void ClearPointer();

    Runtime& runtime_;
    const WindowCatalog& catalog_;
    Settings settings_;
    VirtualDesktops desktops_;
    Overlay panel_;
    const Overlay* shared_ = nullptr;
    HWND window_ = nullptr;
    HWND edit_ = nullptr;
    HFONT editFont_ = nullptr;
    HBRUSH editBrush_ = nullptr;
    GUID editId_{};
    int editIndex_ = -1;
    HMONITOR monitor_ = nullptr;
    WindowId origin_;
    GUID current_{};
    std::vector<WindowId> windows_;
    std::vector<DesktopCardData> cards_;
    ViewHit hover_;
    ViewHit pressed_;
    POINT pressPoint_{};
    WindowId pressedWindow_;
    WindowId moveWindow_;
    std::wstring status_;
    ULONGLONG opening_ = 0;
    ULONGLONG windowMotion_ = 0;
    float emphasis_ = 1;
    int windowSelection_ = 0;
    int desktopSelection_ = 0;
    int desktopPage_ = 0;
    int wheelDelta_ = 0;
    bool registered_ = false;
    bool open_ = false;
    bool busy_ = false;
    bool animate_ = false;
    bool desktopFocus_ = false;
    bool dragging_ = false;
    bool detailsScheduled_ = false;
    bool gridTransition_ = false;
};

void TaskView::SelectDesktop(int index) {
    const int count = static_cast<int>(cards_.size());
    if (index < 0 || index > count || (index == count && count >= 256)) {
        return;
    }
    desktopFocus_ = true;
    desktopSelection_ = index;
    const int onPage = std::min(index, count - 1);
    if (onPage < desktopPage_ || onPage >= desktopPage_ + panel_.DesktopSlots()) {
        RefreshDesktopPage();
    }
    panel_.PrimeSelection(windows_, -1);
    windowMotion_ = 0;
    gridTransition_ = false;
    emphasis_ = 1;
    Redraw();
}

void TaskView::SelectWindow(int index) {
    if (index < 0 || index >= static_cast<int>(windows_.size())) {
        return;
    }
    desktopFocus_ = false;
    windowSelection_ = index;
    const int capacity = panel_.Grid().Capacity();
    const bool newPage = index / capacity * capacity != panel_.PageStart();
    if (newPage) {
        RefreshWindowPage();
    } else {
        panel_.PrimeSelection(windows_, index);
    }
    if (animate_ && open_) {
        gridTransition_ = newPage;
        windowMotion_ = GetTickCount64();
        emphasis_ = 0;
        if (!StartMotionTimer()) {
            FinishMotion();
        }
    }
    Redraw();
}

void TaskView::GoToWindows() {
    if (windows_.empty()) {
        SelectDesktop(desktopSelection_);
    } else {
        SelectWindow(windowSelection_);
    }
}

void TaskView::Page(bool desktops, int direction) {
    const int capacity = desktops ? panel_.DesktopSlots() : panel_.Grid().Capacity();
    const int size = static_cast<int>(desktops ? cards_.size() : windows_.size());
    const int pages = (size + capacity - 1) / capacity;
    if (pages <= 1) {
        return;
    }
    const int from = (desktops ? desktopPage_ : std::max(0, panel_.PageStart())) / capacity;
    const int index = ((from + pages + direction) % pages) * capacity;
    if (desktops) {
        SelectDesktop(index);
    } else {
        SelectWindow(index);
    }
}

void TaskView::MoveTo(WindowId window, int destination) {
    if (!window.Exists() || !IsDesktopIndex(destination)) {
        return;
    }
    const Busy guard(busy_);
    const GUID id = cards_[destination].info.id;
    GUID current{};
    if (SUCCEEDED(desktops_.WindowDesktop(window, current)) && current == id) {
        status_ = L"The window is already on that desktop.";
    } else {
        const HRESULT hr = desktops_.Move(window, id);
        status_ = SUCCEEDED(hr) ? L"Window moved" : L"Windows could not move this window.";
        if (FAILED(hr)) {
            Wh_Log(L"Prism Task View could not move a window (0x%08lX)", static_cast<DWORD>(hr));
        } else if (!Reload(false)) {
            Fail();
        }
    }
    Redraw();
}

void TaskView::SwitchTo(int index) {
    if (!IsDesktopIndex(index)) {
        return;
    }
    if (moveWindow_) {
        MoveTo(std::exchange(moveWindow_, WindowId{}), index);
        return;
    }
    const GUID id = cards_[index].info.id;
    if (id == current_) {
        Close(true);
        return;
    }
    const Busy guard(busy_);
    if (SUCCEEDED(desktops_.Switch(id))) {
        Close(false);
    } else {
        status_ = L"Windows could not switch to this desktop.";
        Redraw();
    }
}

void TaskView::AddDesktop() {
    if (cards_.size() >= 256 || moveWindow_) {
        return;
    }
    const Busy guard(busy_);
    GUID id{};
    if (FAILED(desktops_.Create(id))) {
        status_ = L"Windows could not create a desktop.";
        Redraw();
        return;
    }
    if (!Reload(false)) {
        Fail();
        return;
    }
    const auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& card) { return card.info.id == id; });
    if (found != cards_.end()) {
        SelectDesktop(static_cast<int>(found - cards_.begin()));
    }
}

void TaskView::RemoveDesktop(int index) {
    if (!IsDesktopIndex(index) || cards_.size() <= 1 || moveWindow_) {
        return;
    }
    const Busy guard(busy_);
    const GUID id = cards_[index].info.id;
    const GUID fallback = cards_[index > 0 ? index - 1 : 1].info.id;
    if (FAILED(desktops_.Remove(id, fallback))) {
        status_ = L"Windows could not remove this desktop.";
        Redraw();
    } else if (id == current_) {
        Close(false);
    } else if (!Reload(false)) {
        Fail();
    }
}

LRESULT CALLBACK RenameEditProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
                               UINT_PTR subclass, DWORD_PTR) {
    if (message == WM_KEYDOWN && (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB)) {
        if (!(lParam & (1LL << 30))) {
            PostMessageW(GetParent(hwnd), kTaskViewRename, wParam != VK_ESCAPE, reinterpret_cast<LPARAM>(hwnd));
        }
        return 0;
    }
    if (message == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB)) {
        return 0;
    }
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, RenameEditProc, subclass);
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

COLORREF ToColorRef(D2D1_COLOR_F color) {
    return RGB(std::lround(color.r * 255), std::lround(color.g * 255), std::lround(color.b * 255));
}

void TaskView::BeginRename(int index) {
    if (!IsDesktopIndex(index) || edit_ || moveWindow_) {
        return;
    }
    SelectDesktop(index);
    FinishMotion();
    const RECT box = panel_.DesktopNameBounds(index);
    if (IsRectEmpty(&box)) {
        return;
    }
    edit_ = CreateWindowExW(0, L"EDIT", cards_[index].info.name.c_str(),
                            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                            box.left, box.top, box.right - box.left, box.bottom - box.top,
                            window_, nullptr, runtime_.module, nullptr);
    if (!edit_ || !SetWindowSubclass(edit_, RenameEditProc, 1, 0)) {
        CloseEdit();
        status_ = L"Prism could not open the desktop name field.";
        Redraw();
        return;
    }
    editIndex_ = index;
    editId_ = cards_[index].info.id;
    editFont_ = CreateFontW(-std::max(1L, std::lround(13 * panel_.Grid().scale)), 0, 0, 0,
                            FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    editBrush_ = CreateSolidBrush(ToColorRef(panel_.Colors().card));
    if (editFont_) {
        SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);
    }
    SendMessageW(edit_, EM_SETLIMITTEXT, 64, 0);
    SendMessageW(edit_, EM_SETSEL, 0, -1);
    SetFocus(edit_);
    status_ = L"Enter  Save name     Esc  Cancel";
    Redraw();
}

void TaskView::CloseEdit() {
    if (edit_) {
        DestroyWindow(std::exchange(edit_, nullptr));
    }
    if (editFont_) {
        DeleteObject(std::exchange(editFont_, nullptr));
    }
    if (editBrush_) {
        DeleteObject(std::exchange(editBrush_, nullptr));
    }
    editIndex_ = -1;
}

void TaskView::EndRename(bool save) {
    if (!edit_) {
        return;
    }
    wchar_t buffer[65]{};
    GetWindowTextW(edit_, buffer, ARRAYSIZE(buffer));
    const GUID id = editId_;
    CloseEdit();
    if (open_ && GetForegroundWindow() == window_) {
        SetFocus(window_);
    }
    status_.clear();
    if (save) {
        std::wstring_view text(buffer);
        const auto first = text.find_first_not_of(L" \t");
        if (first == std::wstring_view::npos) {
            status_ = L"Enter a name for the desktop.";
        } else {
            text = text.substr(first, text.find_last_not_of(L" \t") - first + 1);
            const Busy guard(busy_);
            if (FAILED(desktops_.Rename(id, text))) {
                status_ = L"Windows could not rename this desktop.";
            } else if (!Reload(false)) {
                Fail();
            }
        }
    }
    Redraw();
}

void TaskView::ClearPointer() {
    pressed_ = {};
    pressedWindow_ = {};
    dragging_ = false;
    if (window_) {
        KillTimer(window_, kDragPage);
    }
    if (GetCapture() == window_) {
        ReleaseCapture();
    }
}

void TaskView::RunAction(ViewHit hit) {
    switch (hit.part) {
        case ViewPart::Close:
            Close(true);
            return;
        case ViewPart::Window:
            if (hit.index >= 0 && hit.index < static_cast<int>(windows_.size())) {
                const auto window = windows_[hit.index];
                if (window.Exists() && IsTaskSurface(window.hwnd)) {
                    if (IsIconic(window.hwnd)) {
                        ShowWindowAsync(window.hwnd, SW_RESTORE);
                    }
                    if (SetForegroundWindow(ActivationTarget(window.hwnd))) {
                        Close(false);
                    } else {
                        status_ = L"Windows could not activate this window.";
                        Redraw();
                    }
                }
            }
            return;
        case ViewPart::Desktop:
            SwitchTo(hit.index);
            return;
        case ViewPart::NewDesktop:
            AddDesktop();
            return;
        case ViewPart::Rename:
            BeginRename(hit.index);
            return;
        case ViewPart::Remove:
            RemoveDesktop(hit.index);
            return;
        case ViewPart::DesktopsBack:
        case ViewPart::DesktopsNext:
            Page(true, hit.part == ViewPart::DesktopsNext ? 1 : -1);
            return;
        case ViewPart::WindowsBack:
        case ViewPart::WindowsNext:
            Page(false, hit.part == ViewPart::WindowsNext ? 1 : -1);
            return;
        case ViewPart::None:
            return;
    }
}

void TaskView::HandleKey(WPARAM key) {
    if (KeyDown(VK_LWIN) || KeyDown(VK_RWIN)) {
        return;
    }
    const bool ctrl = KeyDown(VK_CONTROL);
    if (key == 'M' && ctrl && SelectedWindow() && !desktopFocus_) {
        moveWindow_ = SelectedWindow();
        const auto active = std::find_if(cards_.begin(), cards_.end(), [](const auto& card) { return card.active; });
        SelectDesktop(static_cast<int>(active - cards_.begin()));
        return;
    }
    if (ctrl) {
        return;
    }
    switch (key) {
        case VK_ESCAPE:
            if (moveWindow_) {
                moveWindow_ = {};
                GoToWindows();
            } else {
                Close(true);
            }
            return;
        case VK_TAB:
            if (desktopFocus_ && !moveWindow_ && !windows_.empty()) {
                GoToWindows();
            } else {
                SelectDesktop(desktopSelection_);
            }
            return;
        case VK_RETURN:
            if (desktopFocus_) {
                if (desktopSelection_ < static_cast<int>(cards_.size())) {
                    SwitchTo(desktopSelection_);
                } else {
                    AddDesktop();
                }
            } else {
                RunAction({ViewPart::Window, windowSelection_});
            }
            return;
        case VK_F2:
            if (desktopFocus_) BeginRename(desktopSelection_);
            return;
        case VK_DELETE:
            if (desktopFocus_) RemoveDesktop(desktopSelection_);
            return;
        case VK_PRIOR:
        case VK_NEXT:
            Page(desktopFocus_, key == VK_NEXT ? 1 : -1);
            return;
    }
    if (desktopFocus_) {
        if (key == VK_DOWN && !moveWindow_) {
            GoToWindows();
        } else if (key == VK_LEFT || key == VK_RIGHT) {
            const int max = static_cast<int>(cards_.size()) - (moveWindow_ || cards_.size() >= 256 ? 1 : 0);
            SelectDesktop(std::clamp(desktopSelection_ + (key == VK_RIGHT ? 1 : -1), 0, std::max(max, 0)));
        }
    } else if (key == VK_UP && windowSelection_ < panel_.Grid().columns) {
        SelectDesktop(desktopSelection_);
    } else if (key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN) {
        const auto columns = panel_.Grid().columns;
        const int step = key == VK_LEFT ? -1 : key == VK_RIGHT ? 1 : key == VK_UP ? -columns : columns;
        SelectWindow(std::clamp(windowSelection_ + step, 0, std::max(0, static_cast<int>(windows_.size()) - 1)));
    }
}

LRESULT TaskView::OnMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    switch (message) {
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            if (open_) {
                Paint();
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_CLOSE:
            Close(true);
            return 0;
        case WM_TIMER:
            if (!open_) {
                return 0;
            }
            if (wParam == kMotionTimer) {
                StepMotion();
            } else if (wParam == kDetailsTimer) {
                if (!panel_.LoadDetail(windows_, desktopFocus_ ? -1 : windowSelection_)) {
                    KillTimer(window_, kDetailsTimer);
                    detailsScheduled_ = false;
                }
                Redraw();
            } else if (wParam == kDragPage && dragging_) {
                if (hover_.part == ViewPart::DesktopsBack || hover_.part == ViewPart::DesktopsNext) {
                    Page(true, hover_.part == ViewPart::DesktopsNext ? 1 : -1);
                } else {
                    KillTimer(window_, kDragPage);
                }
            } else if (wParam == kRefresh && !busy_ && !edit_ && pressed_.part == ViewPart::None) {
                const Busy guard(busy_);
                if (!Reload(false)) {
                    Fail();
                }
            }
            return 0;
        case WM_KEYDOWN:
            if (!open_ || busy_) {
                return 0;
            }
            if (!(lParam & (1LL << 30)) || (wParam >= VK_LEFT && wParam <= VK_DOWN)) {
                HandleKey(wParam);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (open_ && !busy_) {
                const auto hit = Hit(point);
                if (hover_.part == ViewPart::None && hit.part != ViewPart::None) {
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
                    TrackMouseEvent(&track);
                }
                const bool wasDragging = dragging_;
                if (pressedWindow_ &&
                    (std::abs(point.x - pressPoint_.x) >= GetSystemMetrics(SM_CXDRAG) ||
                     std::abs(point.y - pressPoint_.y) >= GetSystemMetrics(SM_CYDRAG))) {
                    dragging_ = true;
                }
                if (hit != hover_ || wasDragging != dragging_) {
                    hover_ = hit;
                    if (dragging_ && (hit.part == ViewPart::DesktopsBack || hit.part == ViewPart::DesktopsNext)) {
                        SetTimer(hwnd, kDragPage, 500, nullptr);
                    } else {
                        KillTimer(hwnd, kDragPage);
                    }
                    Redraw();
                }
            }
            return 0;
        case WM_MOUSELEAVE:
            hover_ = {};
            Redraw();
            return 0;
        case WM_LBUTTONDOWN:
            if (open_ && !busy_) {
                if (edit_) {
                    EndRename(false);
                }
                pressed_ = Hit(point);
                pressPoint_ = point;
                if (pressed_.part == ViewPart::Window) {
                    pressedWindow_ = windows_[pressed_.index];
                }
                if (pressed_.part != ViewPart::None) {
                    SetCapture(hwnd);
                    if (GetCapture() != hwnd) {
                        ClearPointer();
                    }
                }
            }
            return 0;
        case WM_LBUTTONUP:
            if (open_ && !busy_) {
                const ViewHit hit = Hit(point);
                const ViewHit pressed = pressed_;
                const auto dragged = dragging_ ? pressedWindow_ : WindowId{};
                ClearPointer();
                if (dragged) {
                    MoveTo(dragged, DesktopAt(hit));
                } else if (hit == pressed) {
                    RunAction(hit);
                }
                Redraw();
            }
            return 0;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            ClearPointer();
            Redraw();
            return 0;
        case WM_MOUSEWHEEL:
            if (open_ && !busy_ && !edit_) {
                POINT client = point;
                ScreenToClient(hwnd, &client);
                const auto hit = Hit(client);
                const bool inDesktops = DesktopAt(hit) >= 0 || hit.part == ViewPart::NewDesktop ||
                                        hit.part == ViewPart::DesktopsBack || hit.part == ViewPart::DesktopsNext;
                if (!dragging_ || inDesktops) {
                    wheelDelta_ += GET_WHEEL_DELTA_WPARAM(wParam);
                    if (std::abs(wheelDelta_) >= WHEEL_DELTA) {
                        Page(inDesktops, wheelDelta_ > 0 ? -1 : 1);
                        wheelDelta_ %= WHEEL_DELTA;
                    }
                }
            }
            return 0;
        case kTaskViewRename:
            if (!busy_ && edit_ && reinterpret_cast<HWND>(lParam) == edit_) {
                EndRename(wParam != 0);
            }
            return 0;
        case WM_CTLCOLOREDIT:
            if (editBrush_) {
                const HDC dc = reinterpret_cast<HDC>(wParam);
                SetTextColor(dc, ToColorRef(panel_.Colors().text));
                SetBkColor(dc, ToColorRef(panel_.Colors().card));
                return reinterpret_cast<LRESULT>(editBrush_);
            }
            break;
        case WM_DISPLAYCHANGE:
        case WM_DWMCOMPOSITIONCHANGED:
        case WM_DPICHANGED:
            if (open_ && !busy_) {
                Close(true);
            }
            return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

struct Session {
    UINT_PTR id = 0;
    HWND origin = nullptr;
    HWND originTask = nullptr;
    HMONITOR monitor = nullptr;
    std::vector<WindowId> windows;
    int selected = 0;
    ULONGLONG began = 0;
    bool shellHotkey = false;
};

struct Restore {
    WindowId window;
    HWND origin = nullptr;
    DWORD keyEpoch = 0;
    ULONGLONG deadline = 0;
    bool legacyTried = false;
};

struct Dismissal {
    ULONGLONG started = 0;
    PanelPose from;
    int selected = 0;
    int total = 0;
    bool expand = false;
};

class Switcher {
public:
    explicit Switcher(Runtime& runtime) : runtime_(runtime), taskView_(runtime, catalog_) {}

    ~Switcher() {
        runtime_.accepting.store(false);
        shellHotkeys_.Stop();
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
        taskView_.Shutdown();
        runtime_.window.store(nullptr);
        runtime_.focusProxy.store(nullptr);
        if (focusProxy_) {
            DestroyWindow(focusProxy_);
        }
        if (sessionNotifications_) {
            WTSUnRegisterSessionNotification(window_);
        }
        overlay_.Detach();
        if (window_) {
            DestroyWindow(window_);
        }
        if (registered_) {
            UnregisterClassW(kOverlayClass, runtime_.module);
        }
    }

    static DWORD WINAPI Run(void* context) {
        const PerMonitorDpi dpi;
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        try {
            auto& runtime = *static_cast<Runtime*>(context);
            Switcher switcher(runtime);
            if (switcher.Initialize()) {
                PumpMessages(runtime.stop);
            }
        } catch (...) {
            Wh_Log(L"Prism initialization failed");
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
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
        const BOOL disableDwmTransitions = TRUE;
        DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &disableDwmTransitions,
                              sizeof(disableDwmTransitions));
        if (!overlay_.Initialize(window_)) {
            Wh_Log(L"Prism Direct2D or DirectWrite initialization failed");
            return false;
        }

        taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
        current_ = this;
        foregroundHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                          nullptr, ForegroundEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
        if (!foregroundHook_) {
            Wh_Log(L"Prism foreground observer failed (%lu)", GetLastError());
            return false;
        }
        sessionNotifications_ = WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION) != FALSE;
        // The native hotkey lets us take keyboard focus for this gesture.
        // Keep that focus separate from the delayed visual overlay.
        focusProxy_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED |
                                         WS_EX_TRANSPARENT,
                                     L"Static", L"", WS_POPUP, 0, 0, 1, 1,
                                     nullptr, nullptr, runtime_.module, nullptr);
        if (focusProxy_ && !SetLayeredWindowAttributes(focusProxy_, 0, 0, LWA_ALPHA)) {
            DestroyWindow(focusProxy_);
            focusProxy_ = nullptr;
        }
        runtime_.focusProxy.store(focusProxy_);
        runtime_.window.store(window_);
        settings_ = ReadSettings();
        ConfigureTaskView();
        catalog_.Record(GetForegroundWindow());
        StartInput();
        return true;
    }

    void StartInput() {
        if (failed_ || ShellProcess() != GetCurrentProcessId()) {
            return;
        }
        if (!keyboardThread_) {
            keyboardThread_ = CreateThread(nullptr, 0, Keyboard::Run, &runtime_, 0, nullptr);
            if (!keyboardThread_) {
                Wh_Log(L"Prism could not start the input thread (%lu)", GetLastError());
                return;
            }
            runtime_.accepting.store(!suspended_);
        }
        shellHotkeys_.Install(runtime_);
    }

    static void CALLBACK ForegroundEvent(HWINEVENTHOOK, DWORD, HWND hwnd, LONG object,
                                         LONG child, DWORD, DWORD) {
        if (!current_ || object != OBJID_WINDOW || child != 0) {
            return;
        }
        try {
            current_->catalog_.Record(hwnd);
            current_->taskView_.OnForegroundChanged();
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
        runtime_.pendingBegin.store(0);
        EndSession();
        ClearRestore();
        taskView_.Shutdown();
        Wh_Log(L"Prism returned keyboard switching to Windows after an internal error");
    }

    void ConfigureTaskView() {
        try {
            taskView_.Configure(settings_, overlay_);
        } catch (...) {
            taskView_.Fail();
        }
    }

    void HandleTaskViewHotkey(HWND nativeWindow, WPARAM nativeId) {
        const HWND origin = runtime_.taskViewOrigin.exchange(nullptr);
        if (!origin || !runtime_.taskViewPending.load()) {
            return;
        }
        if (runtime_.accepting.load() && origin == GetForegroundWindow()) {
            EndSession();
            ClearRestore();
            try {
                if (!taskView_.Toggle(GetForegroundWindow())) {
                    taskView_.Fail();
                    shellHotkeys_.ReplayTaskView(nativeWindow, nativeId);
                }
            } catch (...) {
                taskView_.Fail();
                shellHotkeys_.ReplayTaskView(nativeWindow, nativeId);
            }
        }
        runtime_.taskViewPending.store(false);
    }

    LRESULT OnMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
        if (taskbarCreated_ && message == taskbarCreated_) {
            StartInput();
            return 0;
        }
        switch (message) {
            case kBeginForward:
            case kBeginBackward:
                if (wParam && runtime_.pendingBegin.load() == wParam) {
                    Begin(wParam, reinterpret_cast<HWND>(lParam), message == kBeginBackward);
                    runtime_.pendingBegin.store(0);
                }
                return 0;
            case kShellHotkey:
                BeginShellSession(reinterpret_cast<HWND>(lParam), wParam != 0);
                return 0;
            case kTaskViewHotkey:
                HandleTaskViewHotkey(reinterpret_cast<HWND>(lParam), wParam);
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
                    EndSession(false, lParam != 0);
                }
                return 0;
            case kSettingsChanged:
                EndSession();
                ClearRestore();
                settings_ = ReadSettings();
                ConfigureTaskView();
                StartInput();
                return 0;
            case WM_TIMER:
                if (wParam == kSessionTimer && session_.id) {
                    CheckSession();
                } else if (wParam == kRestoreTimer && restore_.window) {
                    TryActivate();
                } else if (wParam == kShowTimer && session_.id) {
                    KillTimer(window_, kShowTimer);
                    ShowOverlay();
                } else if (wParam == kDetailsTimer && visible_) {
                    if (!overlay_.LoadDetail(session_.windows, session_.selected)) {
                        KillTimer(window_, kDetailsTimer);
                        detailsScheduled_ = false;
                    }
                    InvalidateRect(window_, nullptr, FALSE);
                } else if (wParam == kMotionTimer && (visible_ || dismissal_.started)) {
                    StepMotion();
                }
                return 0;
            case WM_PAINT: {
                ValidateRect(hwnd, nullptr);
                if (visible_) {
                    if (!overlay_.Draw(session_.selected, hover_, static_cast<int>(session_.windows.size()),
                                       selectionEmphasis_, hoverProgress_)) {
                        FailOpen();
                    } else {
                        QueueDetails();
                    }
                } else if (dismissal_.started &&
                           !overlay_.Draw(dismissal_.selected, -1, dismissal_.total, 1)) {
                    FinishDismissal();
                }
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEMOVE:
                if (visible_) {
                    SetHover(overlay_.HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)));
                }
                return 0;
            case WM_MOUSELEAVE:
                pressedTile_ = -1;
                SetHover(-1);
                return 0;
            case WM_LBUTTONDOWN:
                if (visible_) {
                    pressedTile_ = overlay_.HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                }
                return 0;
            case WM_LBUTTONUP:
                if (visible_ && pressedTile_ >= 0 &&
                    pressedTile_ == overlay_.HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                    session_.selected = pressedTile_;
                    Commit();
                }
                pressedTile_ = -1;
                return 0;
            case WM_MOUSEWHEEL:
                if (visible_) {
                    wheelDelta_ += GET_WHEEL_DELTA_WPARAM(wParam);
                    if (std::abs(wheelDelta_) >= WHEEL_DELTA) {
                        Move(wheelDelta_ > 0 ? Direction::Previous : Direction::Next);
                        wheelDelta_ %= WHEEL_DELTA;
                    }
                }
                return 0;
            case WM_DISPLAYCHANGE:
            case WM_SETTINGCHANGE:
            case WM_THEMECHANGED:
            case WM_DWMCOMPOSITIONCHANGED:
                EndSession();
                return 0;
            case WM_DPICHANGED:
                if (visible_ || dismissal_.started) {
                    EndSession();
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
                    taskView_.Close(false);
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

    void BeginShellSession(HWND origin, bool backward) {
        if (!runtime_.accepting.load() || !focusProxy_ || !origin) {
            return;
        }
        if (session_.shellHotkey && runtime_.inputSession.load() == session_.id &&
            GetForegroundWindow() == focusProxy_) {
            if (origin == focusProxy_ || origin == focusOrigin_.hwnd) {
                Move(backward ? Direction::Previous : Direction::Next);
            }
            return;
        }
        if (GetForegroundWindow() == origin && origin != focusProxy_ &&
            !runtime_.pendingBegin.load() && !runtime_.inputSession.load()) {
            Begin(runtime_.NewSession(), origin, backward, true);
        }
    }

    bool TakeFocus(HWND origin) {
        focusOrigin_ = WindowId::Read(origin);
        if (!focusOrigin_ || GetForegroundWindow() != origin) {
            focusOrigin_ = {};
            return false;
        }
        ShowWindow(focusProxy_, SW_SHOWNOACTIVATE);
        if (SetForegroundWindow(focusProxy_) && GetForegroundWindow() == focusProxy_) {
            return true;
        }
        ReleaseFocus();
        Wh_Log(L"Prism could not take keyboard focus from the shell hotkey");
        return false;
    }

    void ReleaseFocus() {
        const auto origin = std::exchange(focusOrigin_, WindowId{});
        if (origin) {
            if (GetForegroundWindow() == focusProxy_ && origin.Exists()) {
                SetForegroundWindow(origin.hwnd);
            }
            ShowWindow(focusProxy_, SW_HIDE);
        }
    }

    void Begin(UINT_PTR id, HWND origin, bool backward, bool shellHotkey = false) {
        if (!runtime_.accepting.load()) {
            return;
        }
        if (taskView_.IsOpen()) {
            taskView_.Close(true);
            origin = GetForegroundWindow();
        }
        EndSession();
        ClearRestore();
        if (shellHotkey) {
            if (!TakeFocus(origin)) {
                return;
            }
            runtime_.inputSession.store(id);
        }

        session_.id = id;
        session_.origin = origin;
        session_.originTask = TaskWindow(origin);
        session_.began = GetTickCount64();
        session_.shellHotkey = shellHotkey;
        if (!OriginStillFocused()) {
            EndSession();
            return;
        }
        if (!shellHotkey) {
            MaskBareAltRelease();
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
        // A quick tap can release Alt before the focus transfer completes.
        if (shellHotkey && runtime_.inputSession.load() == id && !KeyDown(VK_MENU)) {
            Commit();
            return;
        }
        if (!SetTimer(window_, kSessionTimer, kSessionInterval, nullptr)) {
            FailOpen();
            return;
        }
        const auto elapsed = GetTickCount64() - session_.began;
        if (elapsed >= static_cast<ULONGLONG>(settings_.holdDelay)) {
            ShowOverlay();
        } else if (!SetTimer(window_, kShowTimer, settings_.holdDelay - static_cast<UINT>(elapsed), nullptr)) {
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
        if (session_.shellHotkey) {
            return foreground == focusProxy_;
        }
        return foreground == session_.origin ||
               (session_.originTask && TaskWindow(foreground) == session_.originTask);
    }

    void MaskBareAltRelease() {
        if (runtime_.inputSession.load() != session_.id || !KeyDown(VK_MENU) ||
            KeyDown(VK_CONTROL) || KeyDown(VK_LWIN) || KeyDown(VK_RWIN)) {
            return;
        }
        // A swallowed Tab leaves the app with a bare Alt press. Use the unassigned
        // virtual key so the subsequent Alt release does not open the app menu.
        INPUT key{};
        key.type = INPUT_KEYBOARD;
        key.ki.wVk = 0xE8;
        key.ki.dwExtraInfo = kAltMenuInputTag;
        INPUT pair[2]{key, key};
        pair[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(ARRAYSIZE(pair), pair, sizeof(INPUT));
    }

    void CheckSession() {
        if (runtime_.inputSession.load() != session_.id || !OriginStillFocused()) {
            EndSession();
        } else if (!KeyDown(VK_MENU)) {
            if (session_.shellHotkey) {
                Commit();
            } else {
                EndSession();
            }
        } else if (visible_ && overlay_.MarkClosed(session_.windows)) {
            InvalidateRect(window_, nullptr, FALSE);
        }
    }

    void ShowOverlay() {
        if (visible_ || runtime_.inputSession.load() != session_.id || !KeyDown(VK_MENU) ||
            !OriginStillFocused() || (session_.windows.size() == 1 &&
                session_.windows.front().hwnd == session_.originTask)) {
            return;
        }
        const auto elapsed = GetTickCount64() - session_.began;
        if (elapsed < static_cast<ULONGLONG>(settings_.holdDelay)) {
            if (!SetTimer(window_, kShowTimer, settings_.holdDelay - static_cast<UINT>(elapsed), nullptr)) {
                FailOpen();
            }
            return;
        }
        const int total = static_cast<int>(session_.windows.size());
        if (!overlay_.Configure(session_.monitor, total, settings_)) {
            EndSession();
            return;
        }
        // Positioning and device initialization can outlast a quick release.
        if (runtime_.inputSession.load() != session_.id || !KeyDown(VK_MENU) || !OriginStillFocused()) {
            return;
        }
        overlay_.SetPage(session_.selected, total);
        BOOL systemAnimations = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &systemAnimations, 0);
        animate_ = settings_.animations && systemAnimations && !overlay_.HighContrast();
        overlay_.EnableCardMotion(animate_);
        const auto& grid = overlay_.Grid();
        overlay_.SetPose(animate_ ? OpeningPose(settings_.panelMotion, 0) : PanelPose{});
        openTime_ = animate_ ? GetTickCount64() : 0;
        y_ = grid.bounds.top + static_cast<int>(std::lround(overlay_.Pose().offset * grid.scale));
        visible_ = true;
        if (!SetWindowPos(window_, HWND_TOPMOST, grid.bounds.left, y_, 0, 0,
                          SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER)) {
            FailOpen();
            return;
        }
        if (animate_ && !StartMotionTimer()) {
            FinishMotion();
        }
        overlay_.PrimeSelection(session_.windows, session_.selected);
        InvalidateRect(window_, nullptr, FALSE);
        UpdateWindow(window_);
        if (settings_.diagnostics && visible_) {
            Wh_Log(L"Prism overlay presented after %llu ms", GetTickCount64() - session_.began);
        }
    }

    void PositionFrame(int y) {
        if (y != y_) {
            const auto& bounds = overlay_.Grid().bounds;
            if (SetWindowPos(window_, nullptr, bounds.left, y, 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER)) {
                y_ = y;
            }
        }
    }

    void FinishMotion() {
        KillTimer(window_, kMotionTimer);
        openTime_ = 0;
        selectionTime_ = 0;
        hoverTime_ = 0;
        selectionEmphasis_ = 1;
        hoverProgress_ = 1;
        ApplyPose({});
    }

    bool StartMotionTimer() {
        return SetTimer(window_, kMotionTimer, settings_.motionInterval, nullptr) != 0;
    }

    void ApplyPose(const PanelPose& pose) {
        overlay_.SetPose(pose);
        const auto& grid = overlay_.Grid();
        PositionFrame(grid.bounds.top + static_cast<int>(std::lround(pose.offset * grid.scale)));
    }

    bool BeginDismissal(bool expand) {
        if (!animate_ || !settings_.closeMotion || !SetDismissalInputPassthrough(window_, true)) {
            return false;
        }
        if (!StartMotionTimer()) {
            SetDismissalInputPassthrough(window_, false);
            return false;
        }
        dismissal_ = {GetTickCount64(), overlay_.Pose(), session_.selected,
                      static_cast<int>(session_.windows.size()), expand};
        InvalidateRect(window_, nullptr, FALSE);
        return true;
    }

    void FinishDismissal() {
        if (dismissal_.started) {
            dismissal_ = {};
            KillTimer(window_, kMotionTimer);
            ShowWindow(window_, SW_HIDE);
            SetDismissalInputPassthrough(window_, false);
            overlay_.Clear();
        }
    }

    void StepMotion() {
        const ULONGLONG now = GetTickCount64();
        const auto progress = [&](ULONGLONG start, int duration) {
            return std::min(1.0f, (now - start) / static_cast<float>(duration));
        };
        if (dismissal_.started) {
            const int duration = std::clamp(settings_.motionDuration * (dismissal_.expand ? 9 : 7) / 10,
                                            60, 240);
            const float t = progress(dismissal_.started, duration);
            if (t >= 1) {
                FinishDismissal();
            } else {
                ApplyPose(ClosingPose(settings_.panelMotion, dismissal_.from, t, dismissal_.expand));
                InvalidateRect(window_, nullptr, FALSE);
            }
            return;
        }
        bool repaint = selectionTime_ || hoverTime_;
        if (openTime_) {
            const float t = progress(openTime_, settings_.motionDuration);
            ApplyPose(OpeningPose(settings_.panelMotion, t));
            repaint |= settings_.panelMotion != PanelMotion::Slide;
            if (t >= 1) {
                openTime_ = 0;
            }
        }
        if (selectionTime_) {
            const float t = progress(selectionTime_, settings_.navigationDuration);
            selectionEmphasis_ = NavigationAt(settings_.navigationMotion, t);
            if (t >= 1) {
                selectionTime_ = 0;
            }
        }
        if (hoverTime_) {
            const float t = progress(hoverTime_, 115);
            hoverProgress_ = EaseOut(t);
            if (t >= 1) {
                hoverTime_ = 0;
            }
        }
        if (repaint) {
            InvalidateRect(window_, nullptr, FALSE);
        }
        if (!openTime_ && !selectionTime_ && !hoverTime_) {
            KillTimer(window_, kMotionTimer);
        }
    }

    void QueueDetails() {
        if (!detailsScheduled_ && overlay_.HasPendingDetails()) {
            detailsScheduled_ = SetTimer(window_, kDetailsTimer, 10, nullptr) != 0;
        }
    }

    void SetHover(int index) {
        if (!visible_ || hover_ == index) {
            return;
        }
        if (hover_ < 0 && index >= 0) {
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, window_, 0};
            TrackMouseEvent(&tracking);
        }
        hover_ = index;
        if (animate_ && settings_.hoverMotion != HoverMotion::None) {
            overlay_.PrimeHover();
            hoverTime_ = GetTickCount64();
            hoverProgress_ = 0;
            if (!StartMotionTimer()) {
                FinishMotion();
            }
        }
        InvalidateRect(window_, nullptr, FALSE);
    }

    void Move(Direction direction) {
        const int count = static_cast<int>(session_.windows.size());
        const int columns = visible_ ? overlay_.Grid().columns : 1;
        const int rows = (count + columns - 1) / columns;
        const bool vertical = (direction == Direction::Up || direction == Direction::Down) && rows > 1;
        const int step = direction == Direction::Previous || direction == Direction::Up ? -1 : 1;
        const int column = session_.selected % columns;
        int next = session_.selected;
        for (int examined = 0; examined < (vertical ? rows : count); ++examined) {
            if (vertical) {
                const int row = (next / columns + step + rows) % rows;
                next = std::min(row * columns + column, count - 1);
            } else {
                next = (next + step + count) % count;
            }
            if (next == session_.selected) {
                break;
            }
            const auto& candidate = session_.windows[next];
            if (candidate.Exists() && IsTaskSurface(candidate.hwnd)) {
                session_.selected = next;
                if (visible_) {
                    const int capacity = overlay_.Grid().Capacity();
                    if (next / capacity * capacity != overlay_.PageStart()) {
                        overlay_.SetPage(next, count);
                        hover_ = -1;
                        pressedTile_ = -1;
                        hoverTime_ = 0;
                        hoverProgress_ = 1;
                    }
                    overlay_.PrimeSelection(session_.windows, next);
                    if (animate_) {
                        selectionTime_ = GetTickCount64();
                        selectionEmphasis_ = 0;
                        if (!StartMotionTimer()) {
                            FinishMotion();
                        }
                    }
                    InvalidateRect(window_, nullptr, FALSE);
                }
                return;
            }
        }
    }

    void EndSession(bool keepFocus = false, bool animateDismissal = false) {
        if (!session_.id) {
            FinishDismissal();
            return;
        }
        UINT_PTR expected = session_.id;
        runtime_.inputSession.compare_exchange_strong(expected, 0);
        KillTimer(window_, kSessionTimer);
        KillTimer(window_, kShowTimer);
        KillTimer(window_, kDetailsTimer);
        KillTimer(window_, kMotionTimer);
        openTime_ = 0;
        selectionTime_ = 0;
        hoverTime_ = 0;
        selectionEmphasis_ = 1;
        hoverProgress_ = 1;
        detailsScheduled_ = false;
        const bool dismiss = visible_ && animateDismissal &&
                             BeginDismissal(keepFocus && settings_.expandSelection);
        if (visible_) {
            visible_ = false;
            if (!dismiss) {
                ShowWindow(window_, SW_HIDE);
            }
        }
        hover_ = -1;
        pressedTile_ = -1;
        wheelDelta_ = 0;
        if (!dismiss) {
            overlay_.Clear();
        }
        session_ = {};
        if (!keepFocus) {
            ReleaseFocus();
        }
    }

    void Commit() {
        const WindowId chosen = session_.windows[session_.selected];
        const HWND origin = GetForegroundWindow();
        const bool switching = OriginStillFocused() && chosen.hwnd != session_.originTask &&
                               chosen.Exists() && IsTaskSurface(chosen.hwnd);
        EndSession(switching, true);
        if (!switching) {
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
            FinishRestore();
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
            FinishRestore();
        }
    }

    void FinishRestore() {
        if (settings_.diagnostics) {
            Wh_Log(L"Prism activation confirmed after %llu ms",
                   GetTickCount64() - (restore_.deadline - kRestoreBudget));
        }
        ClearRestore();
    }

    void ClearRestore() {
        if (restore_.window) {
            KillTimer(window_, kRestoreTimer);
            restore_ = {};
            ReleaseFocus();
        }
    }

    static inline Switcher* current_ = nullptr;
    Runtime& runtime_;
    Settings settings_;
    WindowCatalog catalog_;
    TaskView taskView_;
    Session session_;
    Restore restore_;
    Dismissal dismissal_;
    Overlay overlay_;
    ShellHotkeys shellHotkeys_;
    HWND window_ = nullptr;
    HWND focusProxy_ = nullptr;
    WindowId focusOrigin_;
    HANDLE keyboardThread_ = nullptr;
    HWINEVENTHOOK foregroundHook_ = nullptr;
    UINT taskbarCreated_ = 0;
    bool registered_ = false;
    bool sessionNotifications_ = false;
    bool suspended_ = false;
    bool failed_ = false;
    bool visible_ = false;
    bool detailsScheduled_ = false;
    bool animate_ = false;
    int y_ = 0;
    ULONGLONG openTime_ = 0;
    ULONGLONG selectionTime_ = 0;
    ULONGLONG hoverTime_ = 0;
    float selectionEmphasis_ = 1;
    float hoverProgress_ = 1;
    int hover_ = -1;
    int pressedTile_ = -1;
    int wheelDelta_ = 0;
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
