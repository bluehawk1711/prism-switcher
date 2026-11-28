# Changelog

## 0.5.0

- Added an optional fullscreen Task View for Win+Tab on Windows 10 builds 19041 through 19045.
- Added live window cards, desktop previews, and controls to create, rename, switch and remove desktops. Move windows by dragging or with Ctrl+M.
- Reused Prism’s renderer and added a Win+Tab route through Explorer’s existing hotkey. Initialization failures return the shortcut to Windows.

## 0.4.1

- Fixed the panel staying on screen when animated dismissal is enabled. The timer now finishes the animation after selecting a window or pressing Escape.

## 0.4.0

- Added Linear, Bouncy, RCT and Cinematic panel motion alongside Slide. Choose separate Smooth, Linear or Bouncy card navigation, hover lift and enlargement, and a frame rate.
- Added animated dismissal and optional expansion of the selected preview. Window activation proceeds while the panel dismisses.
- Added eight accent presets and kept custom hex colors and the Windows accent.

## 0.3.1

- Handle Alt+Tab and Alt+Shift+Tab from elevated windows such as the Windhawk 1.7.3 editor. Prism can start from Explorer's existing system hotkey when its keyboard hook cannot see the Tab press.
- Return focus to the original window when an elevated session is cancelled or the mod is disabled. Quick taps still skip the overlay.

## 0.3.0

- Added live DWM previews with selected-first loading, aspect-fit placement, and icon fallbacks for minimized and protected windows.
- Added acrylic and solid materials, motion preferences, and animated selection borders. The grid stays stationary as the selection changes.
- Added a standalone Win32 smoke test and a reproducible Windhawk 1.7.3 build. Deferred render-target resizing until paint to prevent allocations for hidden layout changes.
- Reviewed the local CoverTabby fork for preview priority and selection feedback. Prism uses independent rendering and input code.

## 0.2.0

- Added a delayed, DPI-aware Direct2D and DirectWrite grid with mouse navigation, themes, accent settings, and a bounded icon cache.

## 0.1.0

- Implemented the foreground MRU catalog, task window filtering, scoped keyboard hook and activation flow.
- Added session cancellation, foreground-change handling, and minimized-window restore with bounded retries.
- Compiled and linked the x64 switching core with Windhawk 1.7.3 and its bundled Clang 20.1.3.

## Research milestone

- Researched Windhawk 1.7.3 and the Windows Alt+Tab, DWM and DPI APIs.
- Reviewed Simple Window Switcher, OverhauldedWin Alt+Tab, Alt+Tab Flip 3D, and both local copies of Nimbus Menu 2.0.0.
- Documented the Explorer process boundary, input dispatch, MRU and rendering design, and release checklist.
