# Argos skin format

A skin is a folder containing one `.ini`-style config file (plain text,
`key=value`, no scripting) plus any assets it uses. This document is the
whole format -- if you can author an `.ini` file, you can author a skin.
The config file itself has no mandated filename -- the bundled fixtures use
`skin.ini` by convention, but `LoadSkin` accepts any path.

Section names and keys are case-sensitive: `x=40` does nothing (it must be
`X=40`), and `[widget]` is not the same section as `[Widget]`.

## `[Widget]` (required, exactly one)

Controls where the widget appears and how it behaves.

| Key | Type | Default | Meaning |
|---|---|---|---|
| `Monitor` | integer | `0` | Index into the monitor list (0 = primary/first enumerated). |
| `X` | integer | `40` | Horizontal offset in pixels from the target monitor's top-left corner. |
| `Y` | integer | `40` | Vertical offset in pixels from the target monitor's top-left corner. |
| `UpdateInterval` | integer | `1000` | Milliseconds between measure updates/redraws. |
| `ClickThrough` | `0`/`1`/`true` | `0` | If `1` or `true`, clicks pass through the widget to the desktop underneath. |

## Measures

A measure is a live data source. Declare one per section, giving the
section any name you like, with a `Measure=` key naming its class:

```ini
[MeasureClock]
Measure=Clock
```

| Class | Extra keys | `ValueText()` | `ValueFraction()` |
|---|---|---|---|
| `Clock` | none | `HH:MM:SS`, 24-hour, local time | always `0` |
| `CPUUsage` | none | `NN%` system-wide CPU usage | `0.0`-`1.0` |
| `MemoryUsage` | none | `NN%` physical memory in use | `0.0`-`1.0` |
| `DiskUsage` | `Drive` (single letter, default `C`) | `NN%` of that drive's capacity in use | `0.0`-`1.0` |

`CPUUsage` is a delta measure: it has no prior sample on the very first
`Update()` call after a skin loads, so it reads `0%` for that first
`UpdateInterval` tick before settling into real values.

## Meters

A meter is a drawable element bound to one measure by name. Every meter
needs geometry (`X`/`Y`/`W`/`H`, integers, DIPs relative to the widget's
top-left corner) and `MeasureName=` naming the measure section it reads:

```ini
[MeterClockText]
Meter=Text
MeasureName=MeasureClock
X=12
Y=10
W=236
H=24
Font=Segoe UI
Size=18
Color=FFFFFFFF
```

| Class | Extra keys | Renders |
|---|---|---|
| `Text` | `Font` (default `Segoe UI`), `Size` (DIPs, device-independent pixels, default `14`), `Color` (`AARRGGBB` hex, default `FFFFFFFF`) | The bound measure's `ValueText()` |
| `Bar` | `FillColor`, `TrackColor` (`AARRGGBB` hex, default a light blue fill / faint white track) | A filled bar sized to the bound measure's `ValueFraction()` |

Colors are 8 hex digits: **A**lpha, **R**ed, **G**reen, **B**lue, each
`00`-`FF`. `FFFFFFFF` is opaque white; `80000000` is 50%-opaque black.

## A minimal skin

```ini
[Widget]
Monitor=0
X=40
Y=40
UpdateInterval=1000

[MeasureClock]
Measure=Clock

[MeterClockText]
Meter=Text
MeasureName=MeasureClock
X=12
Y=10
W=200
H=24
```

## Errors

A skin that fails to load — a bad line, a missing `[Widget]` section, an
unknown measure/meter class, or a meter's `MeasureName=` pointing at
nothing — never crashes Argos. The failure reason names the offending
section or line number; the manager application (a later component) shows
it next to that skin instead of loading it.

## v1.1 manager and skin options

- Measure=GPUUsage displays percent. GPUTemp displays Celsius and fills at 100 C. VRAMUsage displays used MiB and divides by total VRAM. These use NVML device zero through the system DLL. If unavailable, VRAMUsage can show DXGI local process MiB divided by the process budget on the first supported hardware adapter. Missing readings show N/A and zero fill.
- Measure=Clock accepts Format=%Y-%m-%d %H:%M:%S or another pattern up to 128 characters using percent directives from aAbBcdHIjmMpSUwWxXyY% (default %H:%M:%S). Output is limited to 511 UTF-16 code units.
- Meter=Graph (alias Sparkline) uses Samples=60 (2 to 4096). Meter=Arc (aliases Radial and Ring) draws clockwise from noon. Both take MeasureName, FillColor and StrokeWidth=2. Arc also accepts TrackColor.
- Put Meter=RoundRect before foreground meters for a backdrop. It needs no MeasureName. Use FillColor, CornerRadius=10, BorderColor and BorderWidth=0. All shapes use X/Y/W/H and AARRGGBB colors.
- The manager watches the skin directory recursively with a 150 ms quiet period. The manager prefers skin.ini and otherwise chooses the lexically first INI path. Saving the selected file refreshes an enabled widget. An invalid edit leaves the previous skin running.
- Every two seconds the manager checks for D3D fullscreen or a running game. Set ARGOS_GAME_PROCESSES before launch to replace the default semicolon-separated executable names ffxiv_dx11.exe;MonsterHunterWilds.exe. Widgets hide and stop their update timers until both signals clear. Automatic refresh resumes then too.
## Phase 2A Manager widgets

Omit Layout for the original fixed X/Y canvas. For a single stack, declare
meters in display order. Widget X/Y still select the screen position.

```ini
[Widget]
Layout=VStack
AutoSize=1
Gap=6
Padding=12
Align=Stretch
Background=@bg
Radius=@radius
OnMiddleClick=toggle-lock

[Usage]
Measure=CPUUsage

[Reading]
Meter=Text
MeasureName=Usage
Font=@font
Color=@text
OnClick=copy-text:CPU usage

[Space]
Meter=Spacer
H=4

[Gauge]
Meter=Bar
MeasureName=Usage
FillColor=@accent
TrackColor=@surface
```

HStack runs horizontally and VStack vertically. Align accepts Start, Center,
End or Stretch across the stack. Dimensions are DIPs. Omitted W/H hug
content by default, with text measured on each sample and bars defaulting
to 100 by 8. AutoSize=0 defaults to 260 by 140. Explicit widget W/H
constrain either axis. Spacers share positive space left on the main axis.

Place theme.ini directly inside the skins root, alongside the skin folders.
Use Refresh after editing. For example,

```ini
[Theme]
Preset=Tokyo Night
radius=12
label=@muted
```

Presets are Argos Indigo (default), Catppuccin Mocha, Tokyo Night and High
Contrast. Windows High Contrast takes priority over custom colors. Built-ins
provide @bg, @surface, @border, @text, @muted, @accent, @danger, @radius
and @font. Contrast tests cover preset colors on bg and surface. Overrides
need independent checks. Unknown tokens remain literal. Cycles trigger
a warning and retry with preset defaults. Click a Manager row marked
[details] to inspect diagnostics. The square still toggles the skin.

Widget and meter events OnClick, OnMiddleClick, OnScrollUp and OnScrollDown
accept toggle-skin, reload-skin, open-skin-folder, toggle-lock or
copy-text:literal text. All operations target the current skin. Only
registered actions run. Tab and Shift+Tab cycle click targets. Enter or
Space activates one. Arrow keys move an unlocked widget by one physical
pixel, or ten with Shift. L toggles the lock. Apps or Shift+F10 opens the
widget menu. Click-through windows cannot receive pointer focus.

### Desktop sources

Use `Measure=Workspace`, `ActiveWindow`, `Media`, `Network`, `AudioVolume` or
`Battery`. Missing data reads as `Unavailable`. Workspace brackets the foreground
desktop in Explorer order. If Explorer does not expose its optional ID list,
the known desktop is shown alone. ActiveWindow caches foreground and title
events on the message-loop thread. Media is asynchronous and may need another
update before a player responds. Media, AudioVolume and Battery expose bar
fractions for track progress, master level and charge. Network totals the
non-loopback interfaces that are up, including virtual adapters. Its first
sample establishes a baseline.
