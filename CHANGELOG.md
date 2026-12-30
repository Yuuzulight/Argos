# Argos changelog

## v1.3.0 candidate

- Adds [local status and Quick Settings](docs/BAR_CONTROLS.md).
- Protects custom skins and preserves unknown profile fields on updates.
- Requires the portable ZIP upgrade checks from #28 before release.

## v1.2.0

- **Window and app switcher.** Press Alt+Space or click Search to find
  open windows by title or process name and launch apps from Start Menu
  shortcuts or local PATH entries.
- **Alerts.** Click Alerts to request Windows notification access. The badge
  counts unseen notifications for this session. Dismissing a toast removes
  it from Windows. The drawer shows when access is unavailable.
- **Optional taskbar replacement.** Enable Replace Windows taskbar in
  Manager and click Apply. Argos waits for its recovery helper before
  hiding Explorer taskbars. Leave the helper running so it can restore
  them if the bar crashes.
- **Memory use.** Hidden panels release drawing resources. Argos limits
  the launcher index to 4,096 apps and retained alert history to 128 items.

## v1.0.0

Argos v1.0.0 is licensed under [Mashiron License 1.0 (Mashiron-1.0)](LICENSE).

- **Widgets.** The Win32 and Direct2D engine renders transparent, DPI-aware
  widgets from INI files. Start with Clock, CPU, RAM and Disk. Combine text,
  bars, sparklines, arcs and rounded rectangles. Live reload keeps the last
  working skin when an edit fails.
- **Manager v2.** Preview themes, scale and tint. Select a layout before
  applying changes.
  Toggle Edit Mode guides with Win+Alt+E and undo layout changes in the
  current session. Argos Chroma extracts a palette from the wallpaper and
  follows changes. Palette tests check WCAG AA text contrast (4.5:1).
  Windows High Contrast takes priority.
- **Desktop bar.** The standalone AppBar reserves the top edge. Switch
  between end-4-style floating pills and a Caelestia-style concave notch.
  Show workspaces as numbers, morphing dots or kanji. A circular vinyl
  media pill reflects playback. Open Calendar, Media and System popout
  drawers from the clock, media and CPU pills.
- **Desktop data.** Six measures expose Workspace, ActiveWindow, Media,
  Network, AudioVolume and Battery. NVML supplies GPU usage, temperature
  and VRAM usage. The DXGI VRAM fallback reports process usage against
  its budget. The bar only displays fresh device-wide telemetry forwarded
  by active measures.
- **Gaming.** Fullscreen detection or an enabled game process automatically
  pauses widget updates and hides widgets until both conditions clear.
- **Packs and hardening.** The .argos stream API validates paths, limits
  payloads to 8 MiB and checks requested actions against granted permissions
  before replacing an in-memory bundle. It does not extract files or run
  commands. Manager has no pack file picker.
