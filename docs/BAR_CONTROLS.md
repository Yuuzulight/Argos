# Bar controls and verification

Open AI usage or Quick settings from the bar. From the configured Search hotkey, Tab moves to AI usage and Shift+Tab moves to Quick settings. Both directions skip hidden triggers. If neither trigger fits, Search keeps focus. Enter or Space opens the focused button. Inside a drawer, Tab and Shift+Tab move between actions and Escape dismisses it. Use arrows, Page Up/Down and Home/End on a slider.

## Local status feed

Write UTF-8 JSON to `%LOCALAPPDATA%\MashironLabs\Argos\status\<source>.json`. Use one writer per source. Flush and close a sibling temporary file before atomically replacing the snapshot. Every snapshot replaces that source's quotas and alerts. The bar never signs in to a provider. It only displays data a local producer supplies.

Example for `example.json` using illustrative dates. Supply current UTC dates for live data.

```json
{
  "schemaVersion": 1,
  "source": "example",
  "label": "Example",
  "updatedAt": "2026-12-27T04:00:00Z",
  "ttlSeconds": 900,
  "quotas": [{
    "id": "daily", "label": "Daily", "limit": 200, "used": 70,
    "windowStart": "2026-12-27T00:00:00Z",
    "resetAt": "2026-12-28T00:00:00Z"
  }],
  "alerts": [{
    "id": "review-17", "agent": "Reviewer", "state": "needs-you",
    "summary": "Review benchmark results", "occurredAt": "2026-12-27T03:58:00Z"
  }]
}
```

Use lowercase ASCII identifiers of 1–64 characters, starting with a letter or digit. Subsequent characters can also include hyphens and underscores. Use unique IDs per collection. Limits are 32 files, 64 KiB each, 16 quotas and 64 alerts per source. Labels and agent names allow 64 UTF-16 units and summaries allow 160. TTL is 30–86400 whole seconds. Window bounds may be absent or null. Pace compares usage to elapsed time at the snapshot date. A reset requires a new snapshot. Use a new event ID when changing from `needs-you` to `done`. Mark read only records local IDs in the sibling `status-read.txt` outside the feed folder. Remove resolved events in the next snapshot.

## Audio behavior

The existing volume pill keeps its wheel adjustment and click-to-mute gestures when space permits. The bar samples volume only when the bar is visible and the remaining space fits the compact pill. A muted value can collapse to **Muted**. If the endpoint is unavailable, the visible pill shows **N/A** and ignores gestures until a successful sample. The separate speaker button opens Quick settings. Quick settings reads the default multimedia render endpoint. Change in Windows opens `ms-settings:sound`. No validated system-default switching adapter was found in the base tree. Outputs are listed for reference. Reopen the drawer to check the actual default. Some apps keep a separate route. The bar never changes routing or opens a microphone. A group command targets the displayed session instances, and mute is independent of scalar volume. Closing drains accepted adjustments and reads back the result before the worker releases the endpoint. A partial failure stays visible until Retry or dismissal.

## Acceptance audit

Base `1a8a4fdcfd736e316175eda1edcb5b0214e44971`. Windows x64, Visual Studio 18, Release, below-normal priority. Run from the project root.

```powershell
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
cmake -S . -B build
cmake --build build --config Release -j 2 -- /nr:false
ctest --test-dir build -C Release -j 1 --output-on-failure
```

All 21 tests passed. The following evidence comes from `argos_controls_test` and source inspection.

| Gate | Result | Scope |
|---|---|---|
| Feed logic | Pass | Example gives 65% left and +18.3 points. Four source IDs, sorting, priority, invalid fields, duplicate keys/events, invalid UTF-8, tiny fractions, overage, TTL, clock skew and reset. |
| Isolated files | Pass | Empty directory, older update, retry, invalid replacement, recovery, removal, read-marker pruning and source overflow. |
| Live file notifications | Untested | Concurrent producer races, watcher recovery, sleep and system clock broadcasts require integration testing. |
| Feed execution | Pass by inspection | Text goes to labels and local IDs. Shell destinations are the fixed status directory and Windows Sound settings. |
| Mixer model | Pass | Two mock endpoint IDs with identical names, mixed groups, distinct app identities, removed and new sessions, stale endpoint rejection, partial failure and unchanged mute. |
| Hidden controls | Pass | Invisible native windows, slider position and page step, final drag command, replacement snapshot, stale generation rejection, repeated close and child HWND destruction. No endpoint opened. |
| Live audio | Untested | Hardware unplug, role changes, external volume, service restart, callbacks and Settings return need an isolated interactive host. Direct switching is unavailable. |
| Accessibility and presentation | Untested | Native control roles and keyboard handling implemented. Narrator announcements, end-to-end UI Automation discovery, focus visuals, touch, DPI, long names, monitor edges, High Contrast and actual contrast over wallpaper need interactive review. Drawers use opaque neutral surfaces and native focus indicators. No screenshots or measured contrast. |
| Leak benchmark | Untested | No benchmark clearance. No 100-cycle test, GDI/USER counts, callback-retention measurement or private-commit series. Hidden-window destruction alone does not establish leak freedom. |

## Review regressions against 5b516297

The Release suite ran serially with MSBuild node reuse disabled for the build invocation. These cases run in `argos_controls_test` without opening Argos or a real audio device.

| Finding | Regression evidence |
|---|---|
| P1 final drag on close | `hiddenTest` blocks the running worker in its first mock query, then closes via Escape or shutdown immediately after end-track. A third case closes with the last update throttled. Each case observes one write, two queries, 73% final backend readback and unchanged mute. |
| P2 partial errors | `errorTest` removes one member, publishes a clean snapshot before consumption and defers consumption during drag. `hiddenTest` checks that a later notification preserves the warning until Retry. |
| P2 malformed sources | `fileTests` introduces two malformed files 200 ms apart and checks independent 250 ms deadlines across intervening scans. |
| P2 hidden triggers | `hiddenTest` injects each single-visible-button case and the neither-visible case for both traversal directions. |
| P2 expanded state | `expansionTest` queries the attached UI Automation provider on hidden Done and grouped-session buttons, expands and collapses both, and checks that a detached provider rejects requests. |
| P2 volume gestures | `hiddenTest` records the wheel-up, wheel-down and click actions against a fake control. Live hit testing remains unverified. |

## Volume visibility regression against 0c1685eb

`argos_desktop_test` uses the production bar sampling functions with an injected endpoint reader and synthetic text widths. Narrow startup plus ten narrow ticks produced zero reads. The first visible tick produced one read and showed 42%. A compact muted tick brought the total to two. Ten more narrow ticks and one hidden-bar tick kept it at two. Reappearance immediately showed the changed 17% value on read three. Hiding again kept it at three. The battery reader ran on all 26 updates. A separate visible endpoint-loss and recovery pair produced reads four and five. Wheel and mute commands used a mock control. Live device access, DirectWrite measurements and desktop transitions were outside this test.
