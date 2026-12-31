# PatternSeeker

[![Build Geode Mod](https://github.com/hrrta41-ctrl/PatternSeeker/actions/workflows/multi-platform.yml/badge.svg)](https://github.com/hrrta41-ctrl/PatternSeeker/actions/workflows/multi-platform.yml)

PatternSeeker records the path your Geometry Dash icon takes during each attempt and draws your saved attempts over the level, so you can compare routes and timing. It records **only path data** taken from the icon's motion — it does not record clicks, inject inputs, or replay macros.

## Installation

1. Install [Geode](https://geode-sdk.org/) for Geometry Dash.
2. Download the latest `.geode` file from [Releases](https://github.com/hrrta41-ctrl/PatternSeeker/releases).
3. Open the package (or drop it into your Geometry Dash `geode/mods` folder), then restart the game.

**Compatibility:** Geode 6.1.0, Geometry Dash 2.2091. Requires Node IDs (Geode installs it automatically). Developed and tested on Windows.

Still on Geometry Dash 2.2081? Use the [2.2081 release branch](https://github.com/hrrta41-ctrl/PatternSeeker/tree/dev-2.2081) for Geode 5.11.2.

Open the green **Weave** button in the pause menu to access recording, visibility and styling.

## Current behavior

- On each attempt, the icon's world position is sampled once per rendered gameplay frame, after the game updates it. Duplicate positions are skipped, sampling is independent of the game's physics tick-rate setting, and paused frames are not sampled.
- Each position kept for a recorded path is classified as **Released** (no jump button held) or **Holding** (jump input held). Segment color follows the state of its ending sample.
- While an attempt is in progress, an accurate live trail follows the icon through its sampled positions. This **current trail** is a separate overlay, not one of the recorded path types, and is never written to the path store. It has its own **Render current trail** toggle and color swatch (white by default).
- If an attempt ends in death, its final **Died tail** samples are colored Died (the last sample is included). The tail length is adjustable from 1 to 600 samples (default 1); changing it retroactively recolors every saved death attempt both ways.
- Recorded paths use three sample colors: green `#39FF14` for Released, yellow `#FFD23F` for Holding, and red `#FF4040` for Died. They can be picked from the **Recorded path colors** swatches in the Paths popup. The live current trail defaults to white `#FFFFFF` and has a separate swatch beside its toggle.
- In dual mode both players use the same state palette; sample states are still stored per player.
- Stroke thickness (default 2.5, range 0.5–10.0) and opacity (default 88%, range 0–100%) apply to both the live current trail and recorded paths; existing trails redraw immediately when either value changes.
- The first actual postUpdate position starts the live geometry and any saved capture; attempts with no drawable movement segment are discarded. With **Record paths** on, every attempt with at least one non-teleport movement segment is saved for the current level.
- Live current-attempt geometry is drawn into a `CCDrawNode` named `pattern-seeker-current`, rebuilt when its style changes, and cleared at every attempt start, death, completion, restart, and level exit. It is tracked even when **Record paths** is off. Completed or ended captures are copied into the sibling node `pattern-seeker-history`; the live overlay itself is never saved.
- Both trail nodes are placed just below the player and below Geometry Dash's own trail nodes (regular trail, ship streak, wave trail, ghost trail, trailing particles) in the object layer, so the icon and vanilla trail effects draw in front of the recorded paths.
- Saved history is drawn newest-first under a **Render Point Budget** (default 30,000 simplified points; 0 = unlimited). Attempts over the budget stay saved but are not converted to geometry.
- Recorded-path display polylines are simplified with Ramer–Douglas–Peucker at a 0.6-unit tolerance, split at input-state boundaries and teleports. The simplified result is cached in memory per attempt; raw recorded samples are never changed, and died-tail coloring still uses original sample indices.
- Paths from earlier attempts remain visible while a new attempt is drawn over them.
- Recorded paths can be limited to practice mode or to attempts started from a StartPos object with **Only show in practice mode** and **Only show in StartPos**. Both default off, can be combined with **Only show recorded on death**, and never affect recording or the independent live current trail.
- A dot marks the final recorded position of each saved attempt.
- Paths are saved on disk per level in the mod save directory (`paths.bin` in this mod's Geode save folder). They survive leaving and re-entering a level and across game restarts. Unfinished attempts are not written until they end or you leave the level.
- Deaths, restarts, completions, and leaving the level all finish the current attempt path. Each saved path records a completion flag and a died flag.
- Restarts from the pause menu and from mods such as MegaHack are detected too. If a restart bypasses the game's reset hooks, PatternSeeker notices the player becoming alive again after death; an eight-frame debounce prevents the death animation from creating fake attempts.
- Recorded paths are still captured while recorded-path rendering is hidden, provided **Record paths** is on. The live current trail is independent of that toggle.
- Turning **Record paths** off stops new captures and drops the in-progress captured segment without clearing saved paths or interrupting the live current trail. Turning it back on starts a saved capture from the current position (or the next attempt); the live overlay continues either way.
- Recording is on by default and can be toggled from the first row of the Paths popup or the `record-paths` setting.

## Pause-menu interface

While in a level, pause and select the green **Weave** button at the top of the right-hand button column. It is a regular Geometry Dash green button with only the outlined Weave symbol on its face: the pale mint-white front braid and arrival square, edged in deep pine for contrast. Geometry Dash supplies the native green texture; the outlined symbol is packaged with the mod. It joins the Node IDs right-hand column, so the shared button layout places it alongside other mods' pause-menu buttons. The popup shows, in this order:

- a **Record paths** checkbox (the first row) to start/stop recording new attempts;
- how many paths have been saved for this level, including the in-progress saved capture when it already has a segment (a live-only trail is not counted);
- all controls are inside a vertically scrollable area with a scrollbar;
- a **Render recorded paths** toggle, which shows or hides saved attempt paths immediately without affecting the live current trail;
- a **Render current trail** toggle with an adjacent color swatch. While an attempt is active, turning this on always shows the accurate live trail, regardless of **Record paths**, **Render recorded paths**, or **Only show recorded on death**;
- an **Only show recorded on death** toggle, which hides recorded traces while an attempt is active, reveals them once it ends, and hides them again as soon as the respawned player is alive, without hiding the live current trail;
- an **Only show in practice mode** toggle, which hides recorded paths while playing outside practice mode without affecting recording or the live current trail;
- an **Only show in StartPos** toggle, which hides recorded paths unless the current attempt started from a StartPos object;
- a **Back up saved paths** toggle, which keeps the primary store and its validated `paths.bin.bak` copy refreshed on startup and after every save. Enabling it immediately refreshes the backup; disabling it stops future backup writes without deleting existing copies;
- **Thickness** and **Opacity** sliders with live preview and numeric readouts;
- a **Render budget** slider for the number of simplified history points drawn (0 = unlimited);
- a **Died tail** slider showing the number of final death samples colored Died;
- **Released**, **Holding**, and **Died** recorded-path color swatches that open the color picker; the current-trail color swatch sits beside **Render current trail**;
- a **Clear oldest paths** count field and **Clear** button for this level, with a confirmation dialog before deleting;
- a note that paths are saved between sessions.

All controls are also mod settings (`record-paths`, `render-current-trail`, `render-paths`, `only-show-on-death`, `only-show-in-practice-mode`, `only-show-in-startpos`, `backup-paths`, `trail-thickness`, `trail-opacity`, `render-point-budget`, `died-tail-samples`, `current-color`, `released-color`, `holding-color`, `died-color`), so their values persist between game launches.

## Storage

Paths are stored per level in `paths.bin` under this mod's Geode save folder. Each saved attempt stores its point lists, per-point base states (Released/Holding), sample count, completion flag, and died flag. The live current trail is never stored there. The Died tail is derived at draw time from the died flag and the current slider value, which is why the setting is reversible for saved attempts. The current format is version 3. Version 2 files are migrated by inferring each attempt's died flag from its stored Died states and converting those samples back to base states; version 1 files load with Released base states.

Saving is crash-safe on Windows, macOS and Android. Each write goes to a temporary file, is checked for the expected size, and then atomically replaces its destination. With **Back up saved paths** enabled (the default), the mod keeps a second validated copy at `paths.bin.bak`, refreshed on startup and after every save. If `paths.bin` is missing or damaged, the next launch recovers the backup and repairs the primary copy; an existing backup is still used for recovery if automatic backups were later disabled. A failed write or out-of-memory error leaves the existing store untouched, and turning backups off does not delete existing backups.

PatternSeeker does not use the network or send telemetry. Recorded paths and settings stay on your computer, and raw path data is kept when display simplification or the render budget hides geometry.

## Build

Run this from the project folder:

```bat
scripts\build.cmd
```

Building v0.9.5 requires Geode SDK 6.1.0 and Geode CLI 4.0.2 or newer. The script loads the Visual Studio C++ environment via `vswhere`, then runs `geode build --ninja`. It installs the package into the active Geode profile. If your Visual Studio installation is in a custom location, set `VSINSTALL` to its directory before running the script. If the project already has a cached bindings checkout under `build\_deps\bindings-src`, the script points Geode at it so a build does not need to update bindings over the network.

## Try it

1. Launch Geometry Dash as usual and enter any level.
2. Play an attempt as normal. The live current trail follows the icon in its own color. When the attempt is recorded and ends, its saved copy uses the Released/Holding colors, with the final Died tail samples colored Died.
3. Retry, then pause and select the green **Weave** button. Scroll through the popup to adjust style, colors, visibility toggles, and the Clear oldest paths control.
4. Toggle **Render current trail** off and back on to verify that the live overlay hides and returns without affecting saved paths. Toggle **Render recorded paths** off and back on to verify that only recorded histories hide and return. With **Record paths** off, the live current trail should still appear while **Render current trail** is on.
5. Enable **Only show in practice mode**, then check normal and practice mode: recorded paths should display only in practice. Enable **Only show in StartPos**, then start normally and from a StartPos object: recorded paths should display only for the StartPos attempt. The live current trail should remain visible under its own toggle.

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
- `logo.png` — the shipped Weave mod icon, with a luminous mint-to-blue-to-lavender rim around the supplied artwork. Source: `branding/icon/patternseeker-weave-outline.svg`; the supplied original is preserved at `branding/icon/patternseeker-weave.svg`.
- `resources/weave-symbol.png` — the transparent `144 × 144` source for the pale, deep-pine-outlined Weave braid and arrival square overlaid on the native green pause button. Geode generates its density variants at package time. Vector source: `branding/icon/patternseeker-weave-symbol.svg`. The green button texture is supplied by Geometry Dash, not included in the mod.

## Credits

- Built with the [Geode SDK](https://geode-sdk.org/).
- Inspired by [Editor Trail In-Game](https://github.com/Zilko/editor-trail-in-game) for in-level trail rendering behavior.

## License

[MIT](LICENSE) © 2026 A41
