# Argos transient memory

Windows x64 Release, base b7d279de784e29c1b6f53ce5207c254a6f4ded05 to candidate.
Memory in MiB, base / candidate. Idle is one sample after indexing.
Other rows are independent column medians of three cycles per process.

| Phase | Private WS | Total WS | Private commit | Handles | GDI | USER |
|---|---:|---:|---:|---:|---:|---:|
| Idle | 3.31 / 3.24 | 9.30 / 9.12 | 3.88 / 3.79 | 70 / 70 | 0 / 0 | 1 / 1 |
| Populated | 10.76 / 9.27 | 25.32 / 17.48 | 12.74 / 11.06 | 153 / 152 | 4 / 4 | 1 / 1 |
| Closed before trim | 10.72 / 5.43 | 25.29 / 11.39 | 12.74 / 7.27 | 153 / 125 | 4 / 0 | 1 / 1 |
| Settled | 10.72 / 0.08 | 25.29 / 0.21 | 12.74 / 7.27 | 153 / 125 | 4 / 0 | 1 / 1 |

The 5.47 MiB lower median closed private commit includes cache limits and resource release.
Trimming changes residency only. Subsequent opens can fault pages back in.
Earlier trims also influence later cycles. First close before any trim was
12.02 / 7.14 MiB private commit. The three cycles do not establish long-run stability.

Release sizes in decimal MB were 0.679936 / 0.682496 for argos_bar.exe and
0.781824 / 0.783360 for ArgosManager.exe. All 19 original CTests and
argos_transient_test passed serially. Peak observed host RAM was 82.9% across guarded
builds, tests and benchmarks (200 ms sampling, 86.5% stop threshold).

## Scope and reproduction

Use the same candidate bench directory for each checkout. From the candidate root
run the following in a disposable PowerShell process at BelowNormal priority,
substituting absolute checkout paths and distinct build directories.

```powershell
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
$env:MSBUILDDISABLENODEREUSE = '1'
$env:CL = '/MP1'
cmake -S bench -B $build "-DARGOS_ROOT=$checkout"
cmake --build $build --config Release -j 2
$dir = (New-Item -ItemType Directory -Path (Join-Path $build ([guid]::NewGuid()))).FullName
$env:APPDATA = $env:LOCALAPPDATA = $env:USERPROFILE = $env:TEMP = $env:TMP = $dir
& "$build/Release/transient_bench.exe"
```

The harness exercises Launcher search with window enumeration stubbed out,
Inbox with an injected provider, PaintedRows, PresentedMedia and a software D2DContext
backed by a memory DC. It combines 4,096 apps, 512 generated notifications and
one 824 x 536 media surface. It mirrors close sequencing explicitly, including
candidate release and trim, with 350 ms before each sample. No HWND creation,
real desktop sources, shell integration, live GPU probes or user configuration.
This synthetic combined load does not measure interactive app memory, message
delivery, timing of animation or actual taskbar behavior. The final timer edits
were outside the benchmarked components. Raw CSV below lists base then candidate.

```csv
cycle,phase,private_ws,total_ws,commit,handles,gdi,user
0,idle,3.31,9.30,3.88,70,0,1
1,open,10.76,25.32,12.64,152,4,1
1,closed,10.14,24.71,12.02,152,4,1
1,settled,10.14,24.71,12.02,152,4,1
2,open,10.72,25.29,12.74,153,4,1
2,closed,10.72,25.29,12.74,153,4,1
2,settled,10.72,25.29,12.74,153,4,1
3,open,11.05,25.62,13.38,153,4,1
3,closed,11.05,25.62,13.38,153,4,1
3,settled,11.05,25.62,13.38,153,4,1
cycle,phase,private_ws,total_ws,commit,handles,gdi,user
0,idle,3.24,9.12,3.79,70,0,1
1,open,9.18,23.54,10.96,152,4,1
1,closed,5.23,17.16,7.14,125,0,1
1,settled,0.09,0.23,7.14,125,0,1
2,open,9.27,17.39,11.06,152,4,1
2,closed,5.43,11.22,7.27,125,0,1
2,settled,0.08,0.21,7.27,125,0,1
3,open,9.36,17.48,11.26,152,4,1
3,closed,5.60,11.39,7.74,125,0,1
3,settled,0.08,0.21,7.74,125,0,1
```
