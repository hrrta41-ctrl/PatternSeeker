# PatternSeeker

PatternSeeker records the path your Geometry Dash icon takes during each attempt and draws your saved attempts over the level so you can compare routes and timing.

## Features

- Per-level path history saved between game launches
- Configurable, automatically refreshed path-store backups with recovery from `paths.bin.bak`
- Accurate live current trail with its own render toggle and color, separate from the three **Released**, **Holding** and **Died** recorded-path colors
- Adjustable stroke thickness, opacity and a reversible Died-tail range
- Independent live-trail and recorded-path rendering, recording, and **Only show recorded on death**, **Only show in practice mode**, and **Only show in StartPos** filters
- Clear oldest paths with confirmation
- Smooth display rendering using cached RDP simplification and a newest-first render point budget
- Records only the icon's motion; no clicks, macros or network access

Open the green **Weave** button in the pause menu to access all controls. The regular Geometry Dash green button carries only the Weave braid and arrival square, in pale mint-white with a deep pine outline.

Works with **Geode 5.11.2** and **Geometry Dash 2.2081**. Developed and tested on Windows.
