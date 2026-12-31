# v0.9.5
- Add a **Back up saved paths** toggle to the Paths popup and a persistent `backup-paths` setting, on by default. Enabling it immediately refreshes the primary and backup stores; disabling it stops future backup writes without deleting existing copies, which can still be used for recovery.
- Prevent large path stores from disappearing after an interrupted save. Primary and backup files are now written through size-checked temporary files and atomically replaced on every platform, including Android, and the loader recovers from `paths.bin.bak` if the primary store is missing or damaged. Path serialization now reserves its exact output size and reports memory failure without replacing the previous store.
- Fix **Only show recorded on death** leaving paths visible after a respawn, especially in platformer mode. Repeated death notifications no longer reset the new-attempt debounce, and recorded paths hide immediately once the respawned player is alive again.
- Add recorded-path visibility filters for **Only show in practice mode** and **Only show in StartPos**. Both default off, can be combined with **Only show recorded on death**, and leave recording and the live current trail unchanged.
- Make the accurate current-attempt trail a separate live overlay instead of one of the recorded path types. It has its own **Render current trail** toggle and color swatch, always renders during an attempt when enabled even if **Record paths** is off, and is never stored with saved paths. Recorded paths now use only the Released, Holding, and Died colors.
- Use the approved Weave artwork as the mod icon, framed by a thick pastel outline that runs from mint through aqua and blue to lavender. A dark inner separator and a slim bevel highlight keep the rim clear around the original ink tile and mint routes.
- Move the Paths pause-menu button into Node IDs' right-hand button column as a compact icon, so the shared layout places it alongside other mod buttons without squeezing the column; add `geode.node-ids` as a dependency.
- Replace the old **P** button with a regular Geometry Dash green button carrying only the outlined Weave symbol: the pale mint-white front braid and arrival square with a deep pine outline, on the game's native green texture.

# v0.9.4
- Update for Geometry Dash 2.2091 and Geode 6.1.0.

# v0.9.3
- Publish builds for Windows, macOS, Android32 and Android64. iOS is not built for now because Geode's iOS bindings fail to compile (`FMOD_RESULT` types missing).

# v0.9.2
- Fix Android builds by indexing the level string instead of using a range-for loop over `gd::string`.

# v0.9.1
- Place recorded trails beneath the vanilla player trail effects too: find the lowest z-order among the player and Geometry Dash's own trail nodes in the object layer (regular trail, ship streak, wave trail, ghost trail, trailing particles), then draw live/history just below it.

# v0.9.0
- Optimize history rendering: simplify display polylines with Ramer–Douglas–Peucker (0.6-unit tolerance) while preserving base input states and original sample indices; raw stored paths remain unchanged.
- Add a Render Point Budget setting (default 30,000 simplified points, 0 = unlimited). History is drawn newest-first up to the budget, so older off-budget attempts stay saved but are not converted to geometry.
- Cache each attempt's simplified display path in memory; the reversible died-tail still uses original sample indices.

# v0.8.0
- Add a Record paths checkbox at the top of the Paths list and a persistent record-paths setting. Turning it off stops recording new attempts without clearing existing paths.
- Make the Died tail range retroactive and reversible: saved death attempts store base states plus a died flag, and rendering derives the died-colored tail from the current slider value both ways.
- Upgrade the path store to format v3; v2 files are migrated by inferring the died flag and restoring base states for the old died-colored tail, and v1 remains loadable.

# v0.7.0
- Draw both trail nodes immediately below the player's z-order so the icon is always on top of its own trail.
- Draw the in-progress attempt in a separate adjustable Current color. When the attempt ends, its saved path switches to the Released/Holding/Died colors.
- Add a Died tail slider (1–600 samples, default 1): the final N samples of a death attempt use the Died color.
- Move the Paths popup controls down slightly and extend the scroll page for the new slider and fourth color swatch.

# v0.6.4
- Trim the scroll content's top padding so the count row sits close to the title; raise the scroll viewport slightly.
- Add a Cancel/Clear confirmation dialog before removing oldest paths, showing how many will be deleted.

# v0.6.3
- Place the scroll content's CCMenu at the page center using a zero-sized menu, so its buttons and color swatches line up with the labels inside the scroll viewport.

# v0.6.2
- Center the ScrollLayer using its actual anchor instead of treating its bottom-left as the center; this keeps the options inside the popup.

# v0.6.1
- Put all Paths popup options into a vertical ScrollLayer with scrollbar, so the larger settings list fits on smaller screens.
- Give the inner menu and both sliders higher touch priority than the scroll layer so clicks and drags still reach them.

# v0.6.0
- Classify each recorded position sample as Released, Holding, or Died.
- Track jump input state per player via GJBaseGameLayer::handleButton; the final sample of a death attempt is recolored Died.
- Add pickable Released, Holding and Died sample colors in the Paths popup and in Geode's mod settings.
- Persist sample states in paths.bin (format v2), while loading existing v1 files as Released-colored paths.
- Add a "Clear oldest paths" count field and Clear button for the current level.

# v0.5.1
- Fix the Render paths and Only show on death checkboxes drifting out of sync with the real toggle state: they now use explicit on/off check sprites controlled directly by the setting value, so one click equals one state change.

# v0.5.0
- Add Stroke Thickness (0.5–10.0, default 2.5) and Stroke Opacity (0–100%, default 88%) settings with sliders in the Paths popup.
- Redraw live and saved paths immediately when thickness or opacity changes; endpoint dots scale with thickness.
- Style values persist between sessions through Geode's mod settings.

# v0.4.1
- Clarify the level-entry log: it now says how many saved paths belong to this level instead of calling them paths from this session.

# v0.4.0
- Add an Only show on death toggle to the Paths popup (also a mod setting): hide the live/history trails while an attempt is active and reveal them when it ends.
- Persist recorded paths per level to the mod save directory in a compact binary file; load them at startup and save on every finished attempt. Traces now accumulate across game restarts.
- Guard loaded data with magic/version validation and a drawable-segment filter.

# v0.3.6
- Remove temporary trace logging. Keep the normal save/discard attempt logs and the debug attempt summaries.

# v0.3.5
- Debounce the post-death player-alive fallback by eight postUpdate frames so the death animation no longer creates a burst of one-frame fake attempts.
- Discard two-point teleport artifacts by saving an attempt only when it has at least one drawable segment.

# v0.3.3
- Mark the player as dead directly in destroyPlayer, because postUpdate does not run during a held death screen. The first live frame after a MegaHack restart now starts a fresh recording.

# v0.3.2
- Detect a new attempt when the player becomes alive again after death, so restarts from MegaHack or other mods start recording even when they bypass vanilla reset hooks.

# v0.3.1
- Hook PlayLayer::resumeAndRestart so manual restart from the pause menu ends the previous attempt and starts recording the next one.

# v0.3.0
- Add temporary trace logging of postUpdate sample counts and player positions.
- Also treat resetLevelFromStart as an attempt boundary.

# v0.2.3
- Remove pre-start player-position seeding that produced fake two-point paths on instant deaths.
- Record the first actual postUpdate position as the start of each path.

# v0.2.2
- Mirror Editor Trail In-Game's live trail setup exactly: a CCDrawNode on the object layer, cleared per attempt.
- Add a second world-space CCDrawNode for previously recorded attempts so all paths stay visible across the level and across retries.
- Skip paused frames, re-assert trail visibility every frame, and include start/end coordinates and paused-frame counts in logs.

# v0.2.1
- Sample icon motion once per rendered frame so short or fast-moving attempts produce a visible trail.
- Draw an endpoint dot for each saved attempt.
- Move the Paths button out of the crowded right-side column to the bottom-center strip; removed the Node IDs dependency.

# v0.2.0
- Record player paths from icon motion during each attempt.
- Render all recorded paths for the current level as in-game trails.
- Add a Paths button to the pause menu with a render toggle.

# v0.1.0
- First prototype: replay a GDR2 macro and draw its path in-game.
