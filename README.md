# PatternSeeker

[![Build Geode Mod](https://github.com/hrrta41-ctrl/PatternSeeker/actions/workflows/multi-platform.yml/badge.svg)](https://github.com/hrrta41-ctrl/PatternSeeker/actions/workflows/multi-platform.yml)

PatternSeeker records the path your Geometry Dash icon takes during each attempt and draws your saved attempts over the level, so you can compare routes and timing. It records **only path data** taken from the icon's motion — it does not record clicks, inject inputs, or replay macros.

## Installation

1. Install [Geode](https://geode-sdk.org/) for Geometry Dash.
2. Download the latest `.geode` file from [Releases](https://github.com/hrrta41-ctrl/PatternSeeker/releases).
3. Open the package (or drop it into your Geometry Dash `geode/mods` folder), then restart the game.

**Compatibility:** Geode 6.1.0, Geometry Dash 2.2091. Developed and tested on Windows.

Still on Geometry Dash 2.2081? Use [PatternSeeker v0.9.3](https://github.com/hrrta41-ctrl/PatternSeeker/releases/tag/v0.9.3).

Open the **Paths** button in the pause menu to access recording, visibility and styling.

## Current behavior

- On each attempt, the icon's world position is sampled once per rendered gameplay frame, after the game updates it. Duplicate positions are skipped, sampling is independent of the game's physics tick-rate setting, and paused frames are not sampled.
- Each position sample is classified as **Released** (no jump button held) or **Holding** (jump input held). Segment color follows the state of its ending sample.
- A separate **Current** color is used for the whole in-progress attempt. When the attempt ends, its saved path switches to the Released/Holding colors.
- If an attempt ends in death, its final **Died tail** samples are colored Died (the last sample is included). The tail length is adjustable from 1 to 600 samples (default 1); changing it retroactively recolors every saved death attempt both ways.
- Default colors are white `#FFFFFF` for Current, green `#39FF14` for Released, yellow `#FFD23F` for Holding, and red `#FF4040` for Died. All four can be picked from swatches in the Paths popup.
- In dual mode both players use the same state palette; sample states are still stored per player.
- Stroke thickness (default 2.5, range 0.5–10.0) and opacity (default 88%, range 0–100%) are adjustable; existing trails redraw immediately when either value changes.
- The first actual postUpdate position starts the attempt path; attempts with no drawable movement segment are discarded. Every attempt with at least one non-teleport movement segment is saved for the current level.
- Current-attempt geometry is drawn into a `CCDrawNode` named `pattern-seeker-current`, cleared on every attempt. Finished paths are copied into a second sibling node, `pattern-seeker-history`, so old paths remain for the whole level.
- Both trail nodes are placed just below the player and below Geometry Dash's own trail nodes (regular trail, ship streak, wave trail, ghost trail, trailing particles) in the object layer, so the icon and vanilla trail effects draw in front of the recorded paths.
- Saved history is drawn newest-first under a **Render Point Budget** (default 30,000 simplified points; 0 = unlimited). Attempts over the budget stay saved but are not converted to geometry.
- Display polylines are simplified with Ramer–Douglas–Peucker at a 0.6-unit tolerance, split at input-state boundaries and teleports. The simplified result is cached in memory per attempt; raw recorded samples are never changed, and died-tail coloring still uses original sample indices.
- Paths from earlier attempts remain visible while a new attempt is drawn over them.
- A dot marks the final recorded position of each saved attempt.
- Paths are saved on disk per level in the mod save directory (`paths.bin` in this mod's Geode save folder). They survive leaving and re-entering a level and across game restarts. Unfinished attempts are not written until they end or you leave the level.
- Deaths, restarts, completions, and leaving the level all finish the current attempt path. Each saved path records a completion flag and a died flag.
- Restarts from the pause menu and from mods such as MegaHack are detected too. If a restart bypasses the game's reset hooks, PatternSeeker notices the player becoming alive again after death; an eight-frame debounce prevents the death animation from creating fake attempts.
- Paths are still recorded while rendering is hidden, provided **Record paths** is on.
- Turning **Record paths** off stops new captures and drops the in-progress path without clearing saved paths. Turning it back on starts recording from the current position (or the next attempt).
- Recording is on by default and can be toggled from the first row of the Paths popup or the `record-paths` setting.

## Pause-menu interface

While in a level, pause and press **Paths**. Its button sits by itself at the bottom center, above the bottom coin/start-position row, so it does not compete with the left/right columns of mod buttons. The popup shows, in this order:

- a **Record paths** checkbox (the first row) to start/stop recording new attempts;
- how many paths have been recorded for this level, including the in-progress attempt when it already has a segment;
- all controls are inside a vertically scrollable area with a scrollbar;
- a **Render paths** toggle, which shows or hides all trails immediately;
- an **Only show on death** toggle, which hides recorded traces while an attempt is active and reveals them once it ends;
- **Thickness** and **Opacity** sliders with live preview and numeric readouts;
- a **Render budget** slider for the number of simplified history points drawn (0 = unlimited);
- a **Died tail** slider showing the number of final death samples colored Died;
- **Current**, **Released**, **Holding**, and **Died** color swatches that open the color picker;
- a **Clear oldest paths** count field and **Clear** button for this level, with a confirmation dialog before deleting;
- a note that paths are saved between sessions.

All controls are also mod settings (`record-paths`, `render-paths`, `only-show-on-death`, `trail-thickness`, `trail-opacity`, `render-point-budget`, `died-tail-samples`, `current-color`, `released-color`, `holding-color`, `died-color`), so their values persist between game launches.

## Storage

Paths are stored per level in `paths.bin` under this mod's Geode save folder. Each attempt stores its point lists, per-point base states (Released/Holding), sample count, completion flag, and died flag. The Died tail is derived at draw time from the died flag and the current slider value, which is why the setting is reversible for saved attempts. The current format is version 3. Version 2 files are migrated by inferring each attempt's died flag from its stored Died states and converting those samples back to base states; version 1 files load with Released base states. Saving writes a temporary file and atomically replaces the old store.

PatternSeeker does not use the network or send telemetry. Recorded paths and settings stay on your computer, and raw path data is kept when display simplification or the render budget hides geometry.

## Build

Run this from the project folder:

```bat
scripts\build.cmd
```

Building v0.9.4 requires Geode SDK 6.1.0 and Geode CLI 4.0.2 or newer. The script loads the Visual Studio C++ environment via `vswhere`, then runs `geode build --ninja`. It installs the package into the active Geode profile. If your Visual Studio installation is in a custom location, set `VSINSTALL` to its directory before running the script. If the project already has a cached bindings checkout under `build\_deps\bindings-src`, the script points Geode at it so a build does not need to update bindings over the network.

## Try it

1. Launch Geometry Dash as usual and enter any level.
2. Play an attempt as normal. The live path is the Current color. After the attempt ends it changes to the Released/Holding colors, with the final Died tail samples colored Died.
3. Retry, then pause and press **Paths**. Scroll through the popup to adjust style, colors, visibility toggles, and the Clear oldest paths control.
4. Toggle **Render paths** off and back on to verify that all trails hide and return.

Useful Geode log messages (in `<Geometry Dash>\geode\logs`):

```text
[PatternSeeker] Recording paths on '<level>' (... saved path(s) for this level, rendering on).
[PatternSeeker] Saved attempt path #1 (death): ... P1 pts, ... P2 pts, ... sampled frames (... paused frames skipped); P1 (startX, startY) -> (endX, endY).
```

## Deliberately not here yet

- No click/input recording or macro playback.
- No automatic pruning or size cap on the saved path store; only the manual Clear oldest paths action removes entries.
- No click-to-segment links or optimizer yet; only completion/died flags and per-sample input state are stored.
- Practice runs, start positions, and dual-mode transitions are not specially handled; the recorder follows the positions the game actually gives it.
- The manual clear action is per current level and cannot be undone.

The GDR2 reader from the earlier macro experiment remains under `src/core/gdr2.hpp`, `src/core/gdr2.cpp`, and its test under `tests/`. It is not used by the current recording/rendering code and is kept only as groundwork for later click-related work.

## Files

- `src/main.cpp` — path sampling, sample-state classification, on-disk attempt store, CCDrawNode rendering, pause-menu button, and PatternSeeker popup.
- `scripts/build.cmd` — Visual Studio environment loader plus `geode build --ninja`.
- `src/core/gdr2.*`, `tests/gdr2_tests.cpp` — dormant GDR2 parser and test from the first experiment.

## Credits

- Built with the [Geode SDK](https://geode-sdk.org/).
- Inspired by [Editor Trail In-Game](https://github.com/Zilko/editor-trail-in-game) for in-level trail rendering behavior.

## License

[MIT](LICENSE) © 2026 A41
