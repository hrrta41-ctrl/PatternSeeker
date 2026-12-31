# PatternSeeker visual identity

A small, local creative workspace for PatternSeeker. Start with the **Icon Studio**: an interactive, vector-based sketchbook for the mod's mark.

![PatternSeeker Icon Studio showing the Weave direction](previews/studio.png)

## Open the studio

Open [`studio/index.html`](studio/index.html) in a modern browser (Edge, Firefox, Chrome, Safari). No install, build step, account, or internet connection is required. Fonts are bundled locally, and nothing you do in the studio is uploaded.

The studio is a separate design workspace; the mod does not load its files. The chosen Weave direction now ships with the mod as the PatternSeeker icon.

## The shipped direction: Weave

![Three brighter routes in front of five fainter earlier passes, all converging on a softly rounded square](previews/weave.png)

**Weave — Many attempts, one direction.**

- Three clear routes braid through the ink tile. Their crossings give the mark its energy.
- Earlier passes gather behind them in a fainter fan. At the default of five, fifteen older routes trail the three bright ones. Each pass gets quieter as it recedes, suggesting accumulated attempts without competing with the front braid.
- The routes settle on a softly rounded **square**: the Geometry Dash player icon waiting at the end of the line. A tile-colored gap separates it from the oncoming paths. Its subtle highlight is enough to read as a little tile without adding a face or extra props.

The studio opens on Weave with this starting point:

| Setting | Value |
| --- | --- |
| Direction | `weave` |
| Stroke | 30 |
| Arrival point | 36 |
| Arrival shape | `square` |
| Earlier passes | 5 |
| Corner softness | 92 |
| Route light | `#7FF1D4` (Mint) |
| Tile | `ink` (Deep ink) |

Two other starting points remain available for comparison, with their original round markers and shapes:

| Direction | Idea | Shape |
| --- | --- | --- |
| **Trace** | One route, found. | A single continuous stroke turns through the tile in a loose S-curve. The quietest, and closest to the mod's purpose. |
| **Orbit** | Practice comes around. | A single route winds inward to its head. The echo rings read as repeated attempts around the same path. |

## Shape it

- **Direction cards** switch between the three starting points. Each direction starts with its own geometry recipe; color and tile carry over as shared choices. **Reset** returns to the Weave starting point.
- **Stroke** and **Arrival point** resize the front routes and the square or circle at the end.
- **Arrival point** also has a **Circle / Square** choice, on every direction. Square is Weave's default; circle is the round marker used by Trace and Orbit.
- **Earlier passes** (called **Echoes** in Trace and Orbit) add faint history behind Weave's front braid, from 0 up to 6 passes. Each pass is a set of three routes that fans out farther behind the braid and gets thinner and quieter as it recedes. Trace and Orbit use echoes as whole-mark rings, from 0 to 3.
- **Corner softness** changes the tile's corner radius, from crisper to rounder.
- **Route light** offers six swatches. Click the hex value to type any color (`#7FF1D4`, `7ff1d4`, or `#7f4`).
- **Tile** changes the background gradient: Deep ink, Midnight, or Slate.
- **At actual size** shows the live mark at 52 px in a round avatar crop, 44 px on a dark bar, and 40 px on a light surface. Judge the shape here — especially when choosing how many earlier passes to keep. At small sizes the faintest passes read as a soft shadow behind the square and the three bright routes.

Keyboard users can Tab to a control; arrow keys change a focused direction card, arrival shape, swatch, or tile option (Home and End jump to the first or last).

## Carry a version forward

- **Copy SVG** copies the current illustration as clean vector SVG. Paste it in chat to ask for direct refinements to those exact shapes.
- **Download SVG** saves a standalone `patternseeker-{direction}.svg` (512 × 512 viewBox, transparent outside the tile). It contains only vector shapes and gradients; no fonts, scripts, or images. The SVG draws each route's echo as its own explicit path, so it opens in any vector editor without running the studio's code.
- **Copy settings** copies a short line with the direction and control values. Paste it in chat to resume from that exact combination, even after closing the studio. The values are also listed below.

| Control | Allowed range | Weave default | Trace / Orbit default |
| --- | --- | --- | --- |
| Stroke | 16–44 | 30 | 30 |
| Arrival point | 16–46 | 36 | 34 |
| Arrival shape | `circle` or `square` | `square` | `circle` |
| Earlier passes / Echoes | 0–6 for Weave, 0–3 for Trace / Orbit | 5 | 2 |
| Corner softness | 32–120 | 92 | 92 |
| Route light | any six-digit hex color | `#7FF1D4` | `#7FF1D4` |
| Tile | `ink`, `midnight`, or `slate` | `ink` | `ink` |
| Direction | `trace`, `orbit`, or `weave` | `weave` | — |

These studio SVGs are working drafts. The approved artwork and its shipping derivatives are kept in [`icon/`](icon/); the copy and download actions do not modify the mod.

## Shipped icon and pause button

- **[Weave icon source](icon/patternseeker-weave.svg)** — the approved artwork, preserved byte-for-byte as supplied. Its ink tile, 21 routes and arrival square are the basis for the shipping icon.
- **[Outlined icon master](icon/patternseeker-weave-outline.svg)** — the source for the shipping [`logo.png`](../logo.png), rendered at 512 × 512 RGBA with transparency outside the rounded frame. It keeps the supplied layers unchanged and adds a thick pastel rim running from mint through aqua and blue to lavender, with a slim white bevel highlight, a dark inner separator and a deep-navy outer silhouette. This keeps the original ink tile and mint routes crisp inside the brighter outline.
- **[Outlined Weave symbol master](icon/patternseeker-weave-symbol.svg)** — the transparent pause-button overlay. It contains only the solid front braid and arrival square from Weave: near-white mint `#F2FFF9` over a deep-pine `#05251C` outline that extends 11.5 units beyond the routes and rounded square. The earlier echo passes and the ink tile are removed. The vector master carries no green background; the mod draws it over Geometry Dash’s own `GJ_button_01.png` green button texture, which is not copied into the package.
- The packaged symbol raster is [`resources/weave-symbol.png`](../resources/weave-symbol.png), rendered from the master at `144 × 144` RGBA. Only the symbol pixels carry alpha. Geode generates lower-density variants at package time, and the game selects the variant for the display.
- **[Green button on deep navy](previews/weave-button.png)** — an illustrative enlargement of the outlined symbol over Geometry Dash’s native UHD green texture, on a representative pause-menu navy; it is not a gameplay screenshot. [Preview on transparency](previews/weave-button-alpha.png) shows the `512 × 512` symbol alone.

## Files

- [`studio/index.html`](studio/index.html) — studio layout and controls.
- [`studio/studio.css`](studio/studio.css) — interface styling, bundled fonts, responsive layout.
- [`studio/studio.js`](studio/studio.js) — local controls, live previews, copy and download.
- [`studio/marks.js`](studio/marks.js) — dependency-free vector drawing for all three directions, including earlier Weave passes and both arrival markers.
- [`previews/studio.png`](previews/studio.png) — clean preview of the studio at its default Weave settings.
- [`previews/weave.png`](previews/weave.png) — the Weave mark on its own.
- [`previews/weave-button.png`](previews/weave-button.png) — illustrative green-button composition on deep navy at 512 × 512.
- [`previews/weave-button-alpha.png`](previews/weave-button-alpha.png) — transparent outlined Weave symbol on transparency at 512 × 512.
- [`icon/patternseeker-weave.svg`](icon/patternseeker-weave.svg) — approved icon source, byte-for-byte as supplied.
- [`icon/patternseeker-weave-outline.svg`](icon/patternseeker-weave-outline.svg) — rimmed icon master used for the shipping icon.
- [`icon/patternseeker-weave-symbol.svg`](icon/patternseeker-weave-symbol.svg) — transparent outlined symbol master used for the pause button.
- [`fonts/`](fonts/) — Instrument Serif and Manrope (SIL Open Font License; license texts included). Studio interface only; exported icons do not use them.

## Keep exploring

1. Tune Weave in the studio. Try **Earlier passes** at a few values: more history adds depth but also more texture behind the square. Share the settings or SVG, and describe what you see.
2. Compare at 40–52 px as well as large. Refine the number of passes, how quickly they fade, the square's size and softness, or the balance of negative space.
3. The rimmed icon and outlined green-button symbol are now in place. The studio remains available for later variants or identity pieces such as an avatar, banner, thumbnail, or animation.
