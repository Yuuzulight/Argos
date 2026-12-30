# Argos

**Windows 10 / 11** &nbsp; / &nbsp; C++17 + Direct2D &nbsp; / &nbsp; [v1.3.0 candidate notes](CHANGELOG.md#v130-candidate) &nbsp; / &nbsp; [Skin format](docs/SKIN_FORMAT.md) &nbsp; / &nbsp; [Mashiron-1.0](LICENSE)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/argos-architecture-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/argos-architecture-light.svg">
  <img src="docs/assets/argos-architecture-light.svg" width="760" alt="Argos source overview. Wallpaper colors, desktop measures and skin settings feed the C++17 engine. The desktop bar, popout drawers and Manager use native Windows surfaces.">
</picture>

Argos adds desktop widgets and an optional top bar to Windows. Use Manager
to choose skins, import `.argos` packs or match your wallpaper with Chroma.
Windows keeps its taskbar unless you opt in to replacement.

[Published v1.2.0](https://github.com/Yuuzulight/Argos/releases/tag/v1.2.0) · This branch is a v1.3.0 candidate.

## Get started

Extract the whole portable ZIP and keep `defaults\skins` under the app folder.
Run Manager to enable Clock, CPU, RAM or Disk. Drag a widget to move it,
hold Shift to bypass snapping or right-click for lock and click-through.
Closing Manager hides it in the tray. Use the tray menu to exit or turn off
**Start at login** before moving the folder.

Manager seeds missing samples in `%LOCALAPPDATA%\Argos\Skins`.
Edit a [skin file](docs/SKIN_FORMAT.md) and refresh to reload it.
Widget state lives in `state.ini` under `%LOCALAPPDATA%\Argos`.
Check `argos.log` there for load and save errors.

### Updating the portable app

Exit Manager from the tray and quit the bar. Extract the new ZIP into a
fresh directory outside your profile. Before moving the app, turn off Start at
login in the old Manager and enable it again from the new location.
Keep the old folder until you have verified your widgets. To roll back,
exit both programs and launch the old copy. Older versions may reject
newer fields, so back up your profile before changing settings.

Manager and the bar read `%LOCALAPPDATA%\Argos\settings.ini`. Manager
also loads `state.ini`, `Skins\theme.ini` and widget folders there.
Launching Manager with a custom skins folder uses that folder's
`settings.ini` and skips default seeding and widget state persistence.
Keep any custom folder when removing an old app directory.

This revision changes the install rules and Manager startup to put bundled
samples in `defaults\skins`, away from earlier releases' `skins` directory.
Treat `defaults` as replaceable. Missing sample folders in the normal profile
are seeded on startup. Existing folders, including empty ones, are left alone.
Manager now retains
unrecognized INI fields on save. No conversion runs at startup. Unchanged
profiles need no rewrite. If a file fails validation, fix it and restart.

### Optional desktop bar

Run `argos_bar.exe` to reserve the primary monitor's top edge. Click the clock,
CPU or media pill for Calendar, System or Media. Drag the scrubber to seek
when supported. Middle-click to change the bar layout, Shift-middle-click
to change workspace indicators and right-click a pill to quit.

In `%LOCALAPPDATA%\Argos\settings.ini`, the `[Layout]` setting
`WorkspaceBackend=Auto` tries GlazeWM, then Komorebi, with Windows virtual
desktops as fallback. Windows controls glass effects. High Contrast uses
opaque system colors. Some pills may disappear when space is tight.

## What's new in v1.2

### Glass Window Switcher and App Launcher

Press **Alt+Space** or click **Search** if another app owns the shortcut.
Type part of a window title, process name or app name. Use the arrows or
wheel to select, then Enter or a click to switch or launch. Esc closes Search.
Actions target the row you saw even if results refresh. The launcher indexes
up to 4,096 Start Menu shortcuts and local `PATH` executables combined.
To remap the shortcut, edit `switcher_modifiers` and `switcher_key` in `[Layout]`.

### WinRT Notification Pill

Click **Alerts** to request Windows notification access. Windows may deny
access or require package identity and the `userNotificationListener`
capability. If the listener is unavailable, the drawer says so.
Argos sets a 15-second request deadline and ignores stale responses.

The badge counts unseen items in this session. Viewing the list marks them
seen in Argos. The cache holds up to 128 recent alerts and previews can
appear on the bar. **Dismiss** or **Delete** asks Windows to remove the
selected notification too.

### Taskbar Replacement (off by default)

In Manager, select **Replace Windows taskbar while Argos Bar runs** and
**Apply**. Start sends Ctrl+Esc. Argos keeps its top bar and hides visible
Explorer taskbars only when Start is displayed and a separate `--recover`
helper is ready. If the helper fails to start or misses the 2.5-second
readiness wait, the taskbars stay in place.

To restore them, clear the option and apply, or quit the bar normally.
Argos checks visibility for up to 10 attempts within a 1.5-second retry
budget. If confirmation fails, replacement stays disabled for that process
and the bar reports exit code 2 on shutdown. A surviving helper keeps
retrying after stop or a bar crash. **Do not end both processes together.**
The budget covers the bar's checks only. Recovery has no guaranteed deadline.

### Memory and build size

The bar uses software Direct2D. Drawers allocate drawing resources on demand.
Closing drawers and overlays releases surfaces and temporary buffers.
After the last closes, Argos requests a working-set trim.

The [Windows x64 Release fixture](https://github.com/Yuuzulight/Argos/blob/b202445d060d2b8aae9feec71fb8d868bf23d24d/bench/README.md)
recorded these three-cycle medians after close and before trimming.

| Measurement | Before #23 | With #23 |
| --- | ---: | ---: |
| Private working set | 10.72 MiB | 5.43 MiB |
| Private commit | 12.74 MiB | 7.27 MiB |
| GDI objects | 4 | 0 |

The synthetic fixture reached 0.08 MiB median private working set after
trimming. Pages can return on reopen. These figures do not predict live
desktop RAM or animation latency. The same report lists these executable
sizes for those builds, in bytes.

| Executable | Before #23 | With #23 |
| --- | ---: | ---: |
| `argos_bar.exe` | 679,936 | 682,496 |
| `ArgosManager.exe` | 781,824 | 783,360 |

## Build and test

Use a Visual Studio 2022 Developer Command Prompt with Desktop development
with C++, Ninja and CMake 3.20 or newer.

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
ctest --test-dir build --output-on-failure -j 1
```

[#22](https://github.com/Yuuzulight/Argos/pull/22) reported 19 serial tests passing.
[#23](https://github.com/Yuuzulight/Argos/pull/23) added the transient resource test
and reported all 20 passing. These runs do not establish live Windows
notification access or taskbar recovery on your machine.

Run `cpack -G ZIP -C Release` from the build directory for a local package.
Only a tag matching the project version (currently `v1.3.0`) can upload an
Actions artifact. Branch and manual branch builds test the portable ZIP locally
on the runner. CI checks the tested ZIP hash again before upload and after
downloading the artifact. This workflow does not publish GitHub releases.

## License

Argos is distributed under [Mashiron License 1.0 (Mashiron-1.0)](LICENSE). See [NOTICE](NOTICE) for attribution.
