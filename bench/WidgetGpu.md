# Experimental widget renderer

This experiment changes the files listed below. It uses Windows APIs and
contains no Aurallis Core code. The [v2 release](https://github.com/hamu-Aurallis/AurallisCore/releases/tag/v2.0.0)
inspired the experiment.

* D2DContext and LayeredWindow (.cpp and .h), plus meters/Visual.inl, add
  opt-in hardware drawing and failure handling for layered widgets.
* Both CMakeLists.txt files link D3D11. The root adds tests and a benchmark.
* .github/workflows/build.yml skips ZIP creation on the experiment PR.

From a Windows x64 developer PowerShell at the repository root, build Release
and open a separate Manager using the build's copy of the bundled skins.

~~~powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
ctest --test-dir build --output-on-failure -j 1
$env:ARGOS_WIDGET_RENDERER = 'gpu'
& .\build\ArgosManager.exe "$PWD\build\skins"
~~~

Enable Clock in Manager. Exit through the tray, remove the variable with
`Remove-Item Env:ARGOS_WIDGET_RENDERER`, then relaunch to restore software.
Only the exact value `gpu` opts in at widget construction. The bar, drawers
and Manager's own surface keep their existing paths.

Each opted-in window creates a hardware D3D11 device and a Direct2D 1.1
target. Software adapters (including WARP) and remote adapters are rejected.
Remote sessions at startup or draw time, failed GPU initialization/resize,
device removal, failed readback or presentation select software for the
remaining window lifetime. A failed GPU frame is retried once using the
already bound DC. Both paths require a working DIB, DC and layered window.
This retains alpha hit testing and click-through. Per-window devices, staging
memory, synchronous readback and the CPU copy can outweigh faster drawing.

## Controlled comparison

On an authorized local Windows desktop, keep monitor, DPI, driver, power
mode and foreground workload fixed. Record the commit, GPU and driver.
Avoid remote sessions. Use a fresh process per trial and alternate order.

~~~powershell
foreach ($mode in 'software','gpu','gpu','software','software','gpu') {
    $env:ARGOS_WIDGET_RENDERER = $mode
    Write-Host "Requested $mode"
    & .\build\argos_widget_bench.exe
    if ($LASTEXITCODE) { throw 'Discard incomplete or mixed run' }
}
Remove-Item Env:ARGOS_WIDGET_RENDERER
~~~

One 260 x 140 DIP layered window draws a translucent card, text and bar.
After 60 warm-up draws and 2 s settling, each trial measures 10 s without
redraws, then 600 deterministic frames paced at 60 Hz. Report median values
across runs separately for each phase and **actual** backend. Discard
fallback trials for GPU comparisons. CPU uses process time divided by elapsed
time (100% = one core). Working set and private commit are end snapshots.
Redraw p50/p95 include drawing, readback and UpdateLayeredWindow, excluding
pacing and display latency. Idle timings of -1 mean no samples. Check
wall_ms for overruns. These measurements exclude Manager and live measures.

Where available, log Windows Performance Monitor GPU Engine utilization
and GPU Process Memory dedicated/shared usage at 1 s intervals throughout
the run. Filter instances by the printed PID and separate engines and phases.
Report unavailable counters as missing. Keep hosted or virtual runs separate.

Compare both modes at 100%, 150% and 200% scaling on light and dark backgrounds.
Inspect corners, text, bar edges and translucent pixels. In Manager drag a
widget between displays, resize via a skin edit, refresh colors, toggle
click-through and verify clicks reach the window below. Check the same
interactions after remote reconnect. The Manager smoke tests launch the
actual executable, click the first skin and send a theme change. They check
window survival and layered style only. They cannot prove hardware use,
pixel equivalence or driver recovery.
