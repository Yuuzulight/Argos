# Argos

**Windows 10 / 11** &nbsp; / &nbsp; C++17 + Direct2D &nbsp; / &nbsp; [v1.0.0 release](https://github.com/Yuuzulight/Argos/releases/tag/v1.0.0) &nbsp; / &nbsp; [Skin format](docs/SKIN_FORMAT.md) &nbsp; / &nbsp; [Mashiron-1.0](LICENSE)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/argos-architecture-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/argos-architecture-light.svg">
  <img src="docs/assets/argos-architecture-light.svg" width="760" alt="Argos source overview. Wallpaper colors, desktop measures and skin settings feed the C++17 engine. The desktop bar, popout drawers and Manager use native Windows surfaces.">
</picture>

A native C++/Win32 desktop widget/skin engine for Windows — draws
transparent, optionally always-on-top "widgets" showing live system data (clock,
CPU/RAM/disk usage), configured via plain-text skin files. Not a taskbar
replacement; Argos never touches, injects into, or patches `explorer.exe`
or any other process — every widget is Argos's own window, drawn with
standard Win32/Direct2D APIs.

## Using the v1.0 portable build

Extract the whole ZIP to a stable folder on Windows 10 or 11 and run
`ArgosManager.exe`. Keep the adjacent `skins` folder. The executable is
unsigned and SmartScreen may warn on first launch. Verify the source before
choosing **More info** and **Run anyway**.

On startup Argos copies missing Clock, CPU, RAM and Disk folders into
`%LOCALAPPDATA%\Argos\Skins`. The translucent indigo cards use the existing Text and Bar meters.
Existing folders are left alone, including
renamed or edited INIs. To restore one sample, exit Argos, move its folder
outside Skins and restart. See [the skin format](docs/SKIN_FORMAT.md).

- Click a row to enable or disable a widget. Drag the widget to move it.
  Edges snap within 10 DIPs of the work area or nearby widgets. Hold Shift
  while dragging to bypass snapping. Refresh rescans folders and reloads changed files.
- Right-click a widget to lock its position, toggle click-through or always
  on top, open its INI, reload just that skin, or hide it. The same menu
  remains accessible through the tray when click-through is enabled.
- Close hides the manager. Left-click its tray icon to reopen. Right-click
  for Open, Reload, Start at login, per-widget Click through and Always on
  top, or Exit. Turn off click-through before dragging.
- Argos stores enabled flags, monitor-relative pixel offsets, click-through
  and topmost settings in `%LOCALAPPDATA%\Argos\state.ini`. Saved settings
  override skin defaults. Exit and move the file aside to reset. Check
  `argos.log` in the same directory for load and save errors.
  If startup cannot read the file, changes stay in memory for that session.
  Unlock or repair the file and restart to resume saving. After a successful
  load, Argos retries failed writes on exit even with no widgets enabled.
- Start at login is opt-in. It sets the `Argos` value under
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` to the quoted
  executable path plus `--tray`. Toggle it off before moving or removing
  the program. You can also delete just that value manually. Exit before
  deleting the extracted files. Your local profile remains.
- Pass a custom directory, e.g. `ArgosManager.exe skins`, to preview
  other skins without seeding or reading/writing the default state.

## Building

Requires Visual Studio 2022 Build Tools (or Visual Studio 2022) with the
"Desktop development with C++" workload, and CMake 3.20+ (VS Build Tools
ships its own, under
`Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`).

From a "Developer Command Prompt for VS 2022" (this also puts VS's own
bundled Ninja on `PATH`, so `-G Ninja` below works without installing
Ninja separately):

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
ctest --test-dir build --output-on-failure -j 1
```

Ninja is a single-config generator, so `CMAKE_BUILD_TYPE` has to be
chosen at configure time -- use `Debug` in place of `Release` above for a
debug build.

The 16 headless suites cover desktop data, bar and drawer logic, Chroma,
Manager settings, pack validation, snapping, parsing, directory scans, persistence with
mocked login settings, and skin installation in temporary directories.
Assertions remain active in Release. The two demo executables are graphical
and are excluded from CTest and the package.

## Packaging

From the Release build directory run `cpack -G ZIP -C Release`. The archive
includes ArgosManager.exe and argos_bar.exe with the static MSVC runtime,
four starter skins, README, LICENSE, NOTICE, CHANGELOG and the skin format guide. The Windows workflow builds, tests and
packages on pull requests and main. Manual runs and the `v1.0.0` tag also
upload the ZIP as an Actions artifact for review. Publishing a GitHub
release is a separate step.

### Optional desktop bar

Run `argos_bar.exe` separately to reserve the top edge of the primary monitor.
The default is Acrylic and always-on-top. Use `--mica` or `--solid` for
material and `--normal` or `--bottom` for window order. Right-click any
pill to quit and release the reservation. Click volume to toggle mute. Scroll over volume or media
to step volume or skip tracks. Click the clock, CPU or media pill for its drawer.
The bar passively receives device-wide GPU and VRAM percentages from active
Argos skin measures. Missing or older than five seconds reads as Unavailable.
The bar does no GPU polling.

Middle-click to switch between Floating Pills and the 30 DIP concave notch
(`--notch` at startup). Shift-middle-click cycles Numbers, Morphing Dots and
Kanji. Use `--dots` or `--kanji` to choose at startup. The bar reads
`%LOCALAPPDATA%\Argos\settings.ini` every second. Choose Chroma (Wallpaper)
in Manager and Apply to follow wallpaper changes. Windows High Contrast takes priority.

### Search, notifications and optional taskbar replacement

Press **Alt+Space** or click **Search**. Type a window title, process name or
application name. Use the arrow keys or wheel, Enter or click to activate,
Backspace to edit and Esc to close. Argos indexes Start Menu links and local
PATH executables once per launch. If another app owns the shortcut, use Search.
In [Layout], switcher_modifiers defaults to 1 and switcher_key to 32. Use decimal
Win32 modifier bits (Alt 1, Ctrl 2, Shift 4, Win 8) and a decimal virtual key.
For example, Ctrl+Shift+K uses 6 and 75.

**Alerts** requests Windows notification access on first click. The badge counts
notifications unseen in this session. Opening the drawer marks the list read.
Dismiss or Delete removes the selected toast from Windows. Previews may be
visible on the bar. Windows can deny access or require package identity and
the userNotificationListener capability. The portable build shows an unavailable
state when it cannot use the listener.

**Replace Windows taskbar** in Manager takes effect on Apply while the bar runs.
The [Layout] setting replace_taskbar defaults to false. With true, Start invokes
Ctrl+Esc. Argos keeps its top reservation and hides visible Explorer taskbars
only after an independent copy of argos_bar.exe in --recover mode signals ready.
If launch or acknowledgement fails, Windows taskbars stay in place. Toggle off
and reapply to retry. Close the bar normally or disable replacement to restore.
Do not end both processes together. The helper needs to survive to recover
from a bar crash. Explorer auto-hide settings are left alone.

In the existing `[Layout]` section, set `WorkspaceBackend` to `Auto` (default),
`GlazeWM`, `Komorebi` or `WindowsVirtualDesktop`. Auto tries GlazeWM on
`127.0.0.1:6123` first, then Komorebi on its default local socket and a
private notification pipe. It keeps the connected manager until disconnect.
Windows desktops appear while reconnecting, with retries up to 30 seconds
apart. Numbers mode shows workspace names when available. Dots and Kanji
show positions one through ten and switch to text for later selections.

The bar draws through a software Direct2D DC. Windows controls final DWM
composition and whether glass effects are visible. High Contrast uses opaque
system colors. Unavailable sources and pills too wide to fit are omitted.

## License

Argos is distributed under [Mashiron License 1.0 (Mashiron-1.0)](LICENSE). See [NOTICE](NOTICE) for attribution.
