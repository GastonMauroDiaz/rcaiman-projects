# Input Diagnostics

Start the application with `--input-diagnostics` to collect lightweight input
and rendering measurements. The mode is off by default and does not change
mouse or pen handling, tablet tracking, tools, or rendering settings.

In Qt Creator, select the Release configuration and open **Projects > Run
Settings**. Add `--input-diagnostics` to **Command line arguments**, then run
normally, without the debugger. Messages appear in **Application Output**.
Remove the argument and restart the application to disable measurements.
No rebuild is needed to switch modes after this feature has been compiled.

## Comparing Mouse and Pen

Keep the same project, active layer, visible layers, and starting zoom. Try
each operation separately: pan, drag zoom with Z, and Navigator interaction.

1. Wait for about five seconds without interacting.
2. Use the mouse for about ten seconds, then stop for five seconds.
3. Repeat comparable movements with the pen for about ten seconds, then stop.
4. Copy the `[input-diag]` output and note the approximate switching times.

No screen recording is required. Recording software can add CPU load.

## Reading the Output

There is one summary per second and a final summary on normal application
exit. `t` is elapsed time since diagnostic startup. `window_ms` is the actual
measurement interval; rates are calculated from it, even when a busy interface
delays a report. `ui_late_max_ms` estimates lateness of a 100 ms interface timer.

- `viewer` and `navigator` count deliveries to their registered input widgets.
- Mouse and tablet streams are separate. Do not add them as distinct physical
  actions: a tablet event can also produce a synthesized mouse event.
- `source[native,system,qt,app]` describes the mouse-event source reported by Qt.
- `device[mouse,pen,other]` describes the Qt device on mouse move events. A driver
  may emulate a mouse, so this label alone cannot identify the physical tool.
- `hover` counts moves with no buttons down. `same_pixel` counts consecutive
  mouse moves at the same rounded widget pixel.
- Press, release, and wheel counters help identify the delivered input sequence.
- Work entries report call counts and total, average, and maximum elapsed
  milliseconds. `viewer_pan` measures scrolling; `viewer_zoom` measures drag
  zoom; paint entries measure synchronous widget painting. Coordinate and
  Properties updates are timed separately.

Timings are **elapsed wall time, not CPU percentages**. They include synchronous
callbacks and can overlap: work inside `viewer_move` may also appear under
`viewer_pan` or `coordinates`. Do not sum the timings. Asynchronous GPU or
compositor work is not measured directly.

The report contains counters and timings, not image contents, filenames,
coordinates, pressure samples, or typed text. It writes only to the application
output and does not create diagnostic files or send telemetry.
