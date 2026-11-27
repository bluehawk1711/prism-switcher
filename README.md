# Prism Switcher

Prism is a native Alt+Tab replacement for Windhawk 1.7.3 on Windows 10 x64. It uses a delayed, non-activating Direct2D panel with live DWM thumbnails and a most-recently-used window list.

## Use in Windhawk

Create a new local mod in Windhawk and replace the editor contents with [prism-switcher.wh.cpp](prism-switcher.wh.cpp). Select **Compile Mod** and enable Prism. Keep a single Alt+Tab replacement enabled. Nimbus Menu can stay enabled.

| Input | Action |
| --- | --- |
| Tap Alt+Tab | Switch to the next window without opening the panel. |
| Hold Alt and press Tab | Open the panel after the hold delay and cycle forward. |
| Alt+Shift+Tab | Cycle backward. |
| Arrows or mouse wheel | Browse the visible grid and its subsequent pages. |
| Release Alt, press Enter, or click a card | Activate the selected window. |
| Escape | Dismiss the panel. |

Use the mod's **Settings** tab to change the theme, accent, acrylic tint, panel scale, corner radius, grid, hold delay, animation timing, and display scope. Disabling live previews enables a compact icon-and-title layout. Minimized windows use icons by default. Enable cached minimized previews if your applications supply usable DWM images.

## Motion and color

| Setting | Choices |
| --- | --- |
| Panel motion style | Slide, Linear, Bouncy, RCT with a horizontal line reveal, or Cinematic. |
| Card navigation style | Smooth, Linear, or Bouncy. |
| Hover motion | None, Lift, Enlarge, or Lift and enlarge. |
| Motion frame rate | Smooth at about 60 fps or Balanced at about 30 fps. |
| Accent preset | Windows accent, Ocean Blue, Prism Violet, Lagoon Teal, Emerald, Golden Amber, Coral, Rose Pink, or Slate. The Automatic option accepts a custom hex color. |

Panel and card navigation durations are independent. **Expand selected preview** enlarges the card within Prism during dismissal. Prism begins activating the selected app as soon as you confirm, and a quick Alt+Tab still skips the panel. Turning off **Animations** disables motion. Windows reduced motion and high contrast settings also disable motion.

The panel switches to solid colors when Windows transparency is disabled, energy saver is active, or high contrast is enabled. Windows 11 build 22621 and newer can use the system acrylic backdrop. Windows 10 uses the compatibility acrylic policy when supported.

Disable the mod in Windhawk to return to Windows Alt+Tab. Enable Windhawk logging and Prism's **Diagnostic timing** setting to capture startup, session and activation messages.

## Build and verify

Run the build script with your Windhawk 1.7.3 installation directory. Add the smoke flag from an interactive Windows desktop to check the keyboard state machine, hook lifecycle, enumeration and DWM rendering with temporary windows.

```powershell
.\tests\build.ps1 -WindhawkRoot 'C:\Program Files\Windhawk' -Smoke
```

The script writes its outputs to a temporary directory. [Architecture and references](docs/ARCHITECTURE.md) · [Test results and manual checklist](docs/TESTING.md) · [Changelog](CHANGELOG.md)
