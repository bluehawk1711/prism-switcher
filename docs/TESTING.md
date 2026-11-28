# Test checklist

## Verified on Windows 10

The host ran Windows 10 Pro 22H2 x64, build 19045, and Windhawk 1.7.3 with bundled Clang 20.1.3. The x64 mod compiled and linked against the installed Windhawk import library with warnings treated as errors. The standalone fixtures executed on the interactive desktop with the local Nimbus Menu 2.0.0 dock active.

| Area | Evidence |
| --- | --- |
| Input state machine | Drove the actual hook handler with fixture key states and a Win32 message queue. Verified forward and reverse order, paired releases, arrow navigation, Enter, Escape, dual Alt, pending-message backpressure, and pass-through for Ctrl/Win/AltGr, injected Tab, Alt+Space, and Alt+F4. |
| Hook and UI lifecycle | Installed and removed a real low-level keyboard hook with capture disabled during the fixture. Tested creation and shutdown of the hidden UI through the mod callbacks in a standalone process. |
| Elevated foreground fallback | Observed Windows 10 deliver its native Alt+Tab hotkey to Explorer's application manager thread and confirmed it can grant foreground permission there. The standalone fixture models the foreground change and verifies quick commit without opening the panel, Escape returning focus, and cleanup when unloading while Alt is held. |
| Window catalog | Verified MRU ordering, minimized windows, owned dialogs, explicit application windows, and exclusions for hidden, cloaked and tool windows. The real Nimbus dock stayed outside the catalog. |
| Layout and rendering | Checked high-DPI portrait and small work area geometry, a light icon-only page, actual Direct2D/DirectWrite output, foreground preservation and physical-pixel hit testing. Visually inspected the dark panel with fixture windows. |
| Motion | Sampled the five panel styles and three card motion curves. Rendered all five panel styles and checked the transformed hit targets, live thumbnail placement, and mouse pass-through during dismissal. The standalone switcher also runs the dismissal timer after both Escape and Alt release, and verifies that the panel hides and clears its layered style without another input. |
| DWM previews | Changed the pixels in a visible source window and observed the same change inside Prism without repainting the panel. Checked icon fallback for minimized and capture-protected sources. |
| Performance | In one 0.3.0 fixture run, configuration took 0.66 ms and the first frame took 26.21 ms from the start of configuration, including a DWM flush. Those timings exclude the hold delay and the input-to-activation path. The input thread recorded 0 ms CPU in a 500 ms idle sample in 0.4.0. After 100 hidden layout changes, private bytes, 10 GDI objects and 16 USER objects were unchanged. |

The host's Windows transparency setting was off during these tests, so the rendered panel used the solid fallback. The build script does not install the mod or change Windhawk settings.

## Task View on Windows 10 build 19045

`tests/build.ps1 -TaskView` runs the existing Alt+Tab suite and adds an opt-in test against the live desktop service. It creates one temporary desktop, drives the standalone overview with Win32 keyboard and mouse messages, and restores the original desktop list. It does not rename or remove any preexisting desktop.

| Area | Evidence |
| --- | --- |
| Shortcut route | A thread-scoped probe observed the actual Explorer Win+Tab hotkey while Nimbus Menu was enabled. A simulated repeated Tab press generated one hotkey. Suppressing that command in the probe kept both native Task View and Nimbus Start closed. |
| Layout and previews | Checked fullscreen placement and pagination geometry on small and portrait workspaces, and sampled pixels from an actual live window thumbnail in the overview. |
| Desktop operations | Tested creating a desktop through the shell service, renaming it in the inline editor, dragging a fixture window to it, switching with Enter, reopening on that desktop, and removing it. A separate probe moved a window owned by a different process. |
| Lifecycle | Checked activation and Escape handling, the disabled readiness gate, teardown of the overview window, and eight open and close cycles with no growth in GDI or USER handles. The Alt+Tab smoke suite continued to pass. |

Install the updated source and turn on **Replace Windows Task View** for the remaining physical checks. Test Win+Tab with the editor focused, hold the keys, then try Win+Tab, Escape, Alt+Tab, and a bare Windows key. Check Nimbus Start, Win+Ctrl+Left and Right, dragging across shelf pages, the **New desktop** button, and **Ctrl+M**. Turn off the setting and confirm the native Task View returns. The live smoke test does not load this version into Explorer through Windhawk. Windows 11 keeps its native Win+Tab route.

## End-to-end and compatibility checklist

| Area | Verification | Status |
| --- | --- | --- |
| Windhawk install and first switch | Install into Windhawk 1.7.3. Tap physical Alt+Tab between three windows, confirm A → B → A without a flash, then hold Alt and repeat Tab. Record release-to-foreground latency. | Pending |
| Direction and exit | Use physical reverse, arrows, Enter and Escape. Test holding both Alt keys, menu behavior after Alt release, and rapid sessions. | Pending |
| Mouse | Hover and click live previews, wheel across a page boundary, and switch focus externally while the panel is open. | Pending |
| Window types | Test foreground activation for a 32-bit app, Explorer folders, UWP windows, modal dialogs, iconic and maximized windows. Close a selected window mid-session. | Pending |
| Filtering | Switch between virtual desktops and verify absence of other-desktop windows. Test taskbar flyouts and menus. | Pending |
| Fullscreen and elevation | Test borderless and exclusive fullscreen, foreground elevated apps, and activation of an elevated app. Record native fallback behavior. | Pending |
| Windhawk editor | From the Windhawk 1.7.3 editor, tap Alt+Tab, hold it, navigate both ways, confirm, and try Escape. Disable Prism with a held session and check that Windows Alt+Tab returns. | Native hotkey routing and standalone focus lifecycle verified. Installed editor check pending. |
| Shortcut coexistence | On physical input, test Alt+F4, Nimbus Alt+Space or Ctrl+Space, Ctrl+Alt+Tab, Win+Tab, AltGr, layout changes, Ctrl+Shift+Esc and Ctrl+Alt+Delete. | Pending |
| Displays | Test multiple physical monitors with negative coordinates and mixed 100/150/200% DPI. Check current-monitor scope and unplugging a monitor while open. | Pending |
| Materials | View Windows 10 acrylic with Windows transparency enabled. Confirm Windows high contrast, reduced motion, and real light/dark and system theme changes. | Pending |
| Previews | Resize a source, cycle many pages and test DWM's cached minimized images, mixed-script titles, and packaged app icons. | Pending |
| Lifecycle | Test a Windhawk disable while Alt is held, enable, lock/unlock and Explorer restart. Confirm the native switcher returns on disable. | Pending |
| Nimbus Menu | With Prism enabled in Windhawk, operate the active local Nimbus Menu version and test Start, dock previews, app launching and notification UI. | Pending |
| Other mods | Test alongside taskbar and window-animation mods and record their versions. Keep one Alt+Tab replacement enabled. | Pending |
| Windows 11 | Verify 21H2 and build 22621 or later, including the official acrylic backdrop and excluded browser tabs. | Pending |
| Profiling | Sample Explorer private bytes, idle and active CPU, and window/GDI handle counts across 100 complete desktop sessions using the installed mod. | Pending |
