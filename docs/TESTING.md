# Test checklist

Target Windows 10 Pro 22H2 x64 (19045), Windhawk 1.7.3 and its bundled LLVM MinGW compiler. Run Windows 11 and additional setup cases where shown.

| Area | Verification | Status |
| --- | --- | --- |
| Build | Compile and link the single source with the bundled x64 compiler and Windhawk 1.7.3 import library. | Pending |
| First switch | Open three distinct windows. Tap Alt+Tab and verify A → B → A with no flash. Hold Alt and verify the first card choice and steady MRU ordering across repeated Tab. | Pending |
| Direction and exit | Check Alt+Shift+Tab, arrows, Enter, Esc, releasing the last of two Alt keys and quick repeats. Confirm the origin stays focused until selection. | Pending |
| Mouse | Hover tiles, wheel through a page boundary, click a thumbnail or its title, and move focus to a different app during an active session. | Pending |
| Windows | Check classic Win32, a 32-bit app, Explorer folders, Store/UWP windows, modal dialogs, minimized and maximized windows, and closing a selected window mid-session. | Pending |
| Filtering | Inspect hidden, cloaked, tool and utility windows. Switch virtual desktops and check that other-desktop windows are absent. | Pending |
| Fullscreen and elevation | Test borderless and exclusive fullscreen, foreground elevated apps, and activation of an elevated app. Record any native fallback. | Pending |
| Shortcut coexistence | Test Alt+F4, Alt+Space, Ctrl+Space, Ctrl+Alt+Tab, Win+Tab, AltGr, keyboard layout changes, Ctrl+Shift+Esc, and Ctrl+Alt+Delete. | Pending |
| Displays | Test negative coordinates, mixed 100/150/200% DPI, portrait work area, current-monitor scope and unplugging a monitor while open. | Pending |
| Materials | Check system/light/dark, custom and system accent, acrylic and solid, multiple DPIs, high contrast, and Windows animation/transparency settings. | Pending |
| Previews | Test resizing, minimized and protected-content fallback, title ellipsis, app icons, and rapid page changes with many windows. | Pending |
| Lifecycle | Disable during a held chord, enable again, lock/unlock, restart Explorer, and check no duplicate hooks, overlays or stale selections. | Pending |
| Nimbus Menu | Run with the installed local 2.0.0 build. Exercise Start, dock, taskbar work areas, previews, notification UI and launching 32/64-bit apps. | Pending |
| Other mods | Test alongside taskbar and window-animation mods and record the mod versions. Only one replacement should own Alt+Tab during this check. | Pending |
| Windows 11 | Verify windows on 21H2 and on a 22621+ build with the official backdrop. Check behavior with native browser-tab integration enabled. | Pending |
| Performance | Measure Alt-down to completed first frame and release to foreground. Sample idle and active CPU, private bytes, user/GDI handles and 100-session resource deltas in Explorer. | Pending |
