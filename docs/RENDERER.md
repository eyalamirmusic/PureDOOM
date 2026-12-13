# The GPU renderer

How `examples/EACP` draws DOOM, and how its cost is measured. Moved out of
`CLAUDE.md`, which keeps only the rules; this is the design record.

## Renderer status

Two paths, toggled at runtime with **Shift+F8**:

- **Software frame** (Stage A): the engine's palette-indexed framebuffer as an R8
  texture, palette looked up in the fragment shader. No CPU pixel conversion.
- **GPU world** (Stages B1-B3): the level drawn as real hardware 3D, at the
  window's resolution rather than 320x200.
  - Geometry is re-read from the live level every frame, so moving sectors, doors,
    animated textures and moving monsters need no invalidation. Walls come from the
    linedefs (both sides, with vanilla's pegging rules); floors and ceilings come
    from subsector polygons reconstructed by clipping a large square down the BSP,
    because vanilla nodes carry only split planes and the segs alone would leave
    holes at BSP cuts; every thing is a camera-facing billboard using the same
    eight-rotation frame the engine would pick.
  - Textures are composed from their patches, which is what makes a masked
    texture's holes come out as holes: the engine's cached columns are post data,
    not pixels, for exactly those textures. Masked textures and sprites carry
    coverage in alpha and are alpha-tested in the shader.
  - Shading is DOOM's own, not an imitation: the texture yields a palette index,
    the COLORMAP row chosen by sector light and distance remaps it, and the palette
    resolves the colour. Light banding, diminishing, fullbright frames and palette
    flashes all come out exact.

    A powerup can take that choice away: `R_SetupFrame` reads
    `player->fixedcolormap` and puts everything through one row with no light and
    no distance — the invulnerability sphere's inverse map (row 32), the visor's
    brightest row (row 1). The whole COLORMAP lump is therefore uploaded, all 34
    rows, and each vertex carries not just its row but *how much of the distance
    term applies*. Which is also why that is a vertex attribute rather than a
    uniform: **the sky is exempt from the powerups** and stays on row 0, a vanilla
    quirk its own source calls out.
  - The sky is a cylinder pinned to the camera, its texture repeating four times
    around, mapped so a screen row lands where the engine would put it.
  - The weapon and muzzle flash are drawn in screen space over the world. The
    weapon is **not** lit at its sector's start map, and lighting it that way draws
    it far too dark in almost every room: `R_DrawPSprite` reads
    `spritelights[MAXLIGHTSCALE-1]` — the *nearest* entry, the weapon being right
    against the camera — which is 23 rows brighter than the start map at a
    320-column view.
  - Geometry is grouped by texture into one draw per texture; textures upload
    lazily on first use (a WAD holds well over a thousand sprite lumps).
  - **The world is rendered into a texture, not onto the screen** — and what it
    writes there is DOOM's own frame, one palette index per pixel, resolved to
    colour by a full-screen pass afterwards (`ResolveShader`). Spectre fuzz is why
    (below): a pass cannot sample the target it is drawing into, so the world has to
    be finished before anything can read it. Keeping it in index space to that point
    is what makes the fuzz vanilla's own arithmetic rather than an imitation of it
    in colour space.

    The target is RGBA8 with the index in red and the fuzz mark in green, at the
    window's pixel size times `supersampleFactor`, rebuilt only when either
    changes. Its depth buffer is its own (`TextureDescriptor::depth`, eacp's E1),
    and it is single-sampled — so the two pipelines that draw into it are built at
    sample count 1 and name the target's format, which is what
    `View::prepareTargetShader` exists to say.

    **It is single-sampled because of the index, not because of eacp.**
    `TextureDescriptor::sampleCount` multisamples a texture target and resolves it
    at the end of the pass, and eacp has had it for a while — but a resolve
    *averages*, and the mean of index 100 and index 200 is index 150, an unrelated
    colour. The same fact rules out `TextureFilter::Linear` on every world texture,
    and mipmapping through eacp's own CPU filter. Nothing that blends an index is
    available to this renderer at any point before the resolve.
  - **Supersampling** (Shift+F6, on by default) is therefore the one form of
    antialiasing the design admits, and it works by moving the average to the far
    side of the palette lookup. The world target is allocated at
    `supersampleFactor` times the window's pixels on each axis, and `ResolveShader`
    reads the square of that many texels per screen pixel, takes each one through
    its own COLORMAP row and the palette, and averages the *colours*. No index is
    ever blended; what is blended is what the software renderer would have put on
    the screen.

    Four things about it are worth keeping:

    - **The tap pattern is unrolled into the shader**, so the sample count is part
      of the program rather than a uniform. `View` therefore holds two
      `ResolveShader`s — a 1-tap and a `supersampleFactor`-tap — built at startup,
      and the toggle picks between them. Switching costs no compile mid-game.
    - **`worldSamplesPerAxis` is not the same question as the setting.** A window
      large enough that the oversized target would pass `maxTargetDimension` gets 1
      whatever the toggle says, because a target neither backend will make is a
      missing world rather than a quality setting. The resolve reads the applied
      number, not the setting, so the tap pattern and the target cannot disagree.
    - **The fuzz table is sampled once per fragment, not once per tap.** Its grain
      is quantised to DOOM's 320x200 frame on purpose, and supersampling it would
      blur the one thing about a spectre that is meant to look like 1993. The
      spectre's *silhouette* is the mark in the target and is read per tap, so its
      edge antialiases like everything else.
    - **The capture target stays at the window's size.** The resolve has already
      averaged the world down into it, so drawing it larger would cost the memory
      and buy a second scaling of a picture that is already at the right
      resolution.

    Verified as a shader change here always is — the picture, and a silent
    validation layer under `MTL_DEBUG_LAYER=1` — plus the generated Metal, which is
    the sharpest gate available for this one and needs no GPU: dump
    `ShaderProgram::source()` for both programs and the 4-tap one shows four
    `texture0.read` calls at the four corners of the `floor`-snapped block, four
    independent COLORMAP and palette lookups, one shared fuzz offset, and a final
    `/ 4.0`. The 1-tap program's arithmetic is unchanged from before the feature.

    **What it costs is not measured.** The renderer's only numbers here are
    CPU-side (`port-bench`, and the app's own timings), and supersampling is
    entirely fill rate. eacp reports per-pass GPU time through
    `Device::lastFrameTimings()` for any pass given a label in its
    `RenderPassDescriptor`, and none of the port's five `beginPass` calls passes
    one — so labelling the world pass and the resolve is the missing measurement,
    and it is small.
- **Spectre fuzz** (B4): what DOOM does with a thing carrying `MF_SHADOW`, which is
  not to draw it. `R_DrawFuzzColumn` fills the sprite's shape with the pixels
  already in the frame behind it, one row up or down, remapped through COLORMAP row
  6 — so the sprite supplies only a silhouette.

  Three pieces, and the awkward one is preserving what is underneath:
  - `Engine::buildGeometry` hands the spectres back as their own runs
    (`WorldGeometry::fuzzDraws`) of the same vertex buffer.
  - `FuzzShader` draws them last, into the world target, **additively** — which is
    what leaves the index the world wrote in red exactly as it was while raising the
    mark in green. Overwriting it with a silhouette would leave nothing to distort.
    Depth is the world's, so a spectre behind a wall is not marked at all; drawing
    them last is what makes both true at once.
  - `ResolveShader` replaces a marked pixel with its neighbour a frame-row away,
    through row 6. Which neighbour comes from `drawFuzzColumn`'s own 50-entry table,
    indexed by the pixel's place in DOOM's 320x200 frame rather than in the window's
    — so the grain stays the size it was in 1993 however large the window is. The
    phase is the engine's own `fuzzpos` (`Engine::fuzzPhase`), read once a tic: the
    software renderer is still drawing the same spectres, and its walk advances a
    step per fuzz pixel it lays down, so the animation is content-driven exactly as
    vanilla's is and stands still when nothing in view is fuzzed. What cannot be
    reproduced is *where* in the table a given column starts — vanilla's cursor runs
    down one column and on into the next, which a fragment shader cannot know — so
    the column contributes a fixed step instead.

  The **weapon** is the same effect on the player's own sprite while the
  invisibility sphere is up (`drawPSprite` nulls the colormap before it looks at the
  light or at a powerup's fixed one, so it outranks both, and blinks as the sphere
  runs out). `HudFuzzShader` marks it into the world target with the spectres rather
  than drawing it over the screen with the rest of the HUD, so it needs no second
  copy of any of the above.
- **GPU automap**: the map as geometry rather than a rasterized frame. What it
  draws and the colour it picks are `AM_Drawer`'s own choices, mirrored in
  `Engine::buildAutomap`; only its Bresenham walk is replaced, by a quad per line
  the vertex shader widens, and its Cohen-Sutherland clip, by the scissor rect the
  draw is bounded with — the map window is routinely smaller than the level, so
  without that bound the lines beyond it spill over the status bar. Two things vanilla's rasterizer cannot do come out of
  it: the lines keep their real endpoints instead of snapping to whole pixels, and
  the map is recentred on the *interpolated* view rather than the player's last
  tic, so it glides at the display's rate instead of crawling at 35Hz.

  **The one place the port departs from vanilla on purpose**
  (`Engine::revealAutomap`). A wall is revealed as a *side effect of being drawn*:
  `R_StoreWallRange` sets `ML_MAPPED` as the software renderer lays it down. But
  `D_Display` skips `R_RenderPlayerView` entirely while the automap is up, so
  vanilla's map stops filling in the moment you look at it. Most source ports
  quietly fix this, and so does this one: the BSP is walked once a tic while the map
  is up. It stops there — the planes and sprites are never drawn, and
  `R_RenderPlayerView`'s four `NetUpdate` calls are not wanted, as they drain the
  event queue. The walls it *does* draw land in the frame the automap had just drawn
  itself into (the column drawers write through `ylookup`, aimed at `screens[0]`),
  so the map is drawn again afterwards to put it back.
- **Overlay** (`Engine::buildOverlay`): the layers the engine draws over the view
  in software and nothing else reproduces — HUD messages, the level name, PAUSE,
  the menu, the automap's marks. The engine offers no way to draw them anywhere but
  over the frame it has just rendered, so they are captured: `screens[0]` is pointed
  at scratch, those drawers alone are run, and the real frame is put back. Coverage
  cannot be read off one pass — a pixel the menu legitimately drew may hold whatever
  the scratch was primed with — so each layer is drawn twice over two differently
  primed buffers and counts as covered exactly where the two agree. They are pure
  (the skull blinks on `M_Ticker`, not `M_Drawer`).

  It is captured as *two* layers, because a menu darkens the frame it finds and
  then draws itself over it: a message, the level name and PAUSE dim with the world,
  while the menu stays bright. The green channel says which.
- **Menu darkening** is applied to the GPU view rather than to a framebuffer: one
  extra COLORMAP lookup in the world, automap, weapon and overlay shaders. That is
  exactly what `M_Drawer` does to its 64000 pixels, and it leaves the world at full
  resolution behind the menu. Row 0 is the identity, so playing costs the lookup and
  nothing else. The status bar needs none of this: the engine darkens its own frame,
  which is where the strip is sampled from.
- **The frame is composited into a texture and blitted**, rather than drawn
  straight onto the drawable, whenever the GPU renderer owns the view. Not for the
  picture — the blit is the identity — but so that the finished frame is still
  somewhere at the window's resolution *after* it has been presented, which is the
  only thing that makes the melt below full-resolution. Nothing is composited into
  it while a melt is running, which is what leaves it holding the frame the melt
  began over. Measured: the display holds 120.0 refreshes a second with the extra
  pass and 120.0 without it.
- **Screen melt**: drawn over the frame the renderer produced rather than instead
  of it. What it composites is

      column c, row r = the outgoing frame's row (r - offset[c]) when
                        r >= offset[c], and the incoming frame's row r otherwise

  which is `doMelt`'s own rule written the other way round — the engine copies
  runs of rows into place as the columns move, and a shader has to answer for one
  pixel with no memory of the last frame. `Tests/Port/WipeTests.cpp` holds the two
  against each other every tic of a real melt, which is the only gate either has
  ever had.

  **The outgoing frame comes from one of two places, and which one is the whole
  point.** A melt out of the title, an intermission or the finale is sliding away
  320x200 artwork, and `Engine::buildWipe`'s copy of it is exactly right. A melt
  out of a *level* — the end of every level, and every `IDCLEV` or load — is
  sliding away a frame this renderer drew, and that is the capture above.

  Getting there needed one thing the shape of the port did not offer. A melt out
  of a level runs with `gamestate` already moved on to the intermission, so
  `Engine::viewActive()` is false and the whole transition is on the **software
  path**, where `screens[0]` is the engine's own 320x200 composite of *both*
  halves — which is why the level used to drop to 320x200 at the instant it
  started sliding, and why nothing about the GPU melt path could have fixed it.
  `Engine::wipeIncoming` exports the incoming screen (`screens[3]`) so the port
  can draw that half alone and put the capture over it. Drawing the capture over
  the engine's composite instead would leave the copy it replaces showing wherever
  the two disagreed by a pixel.

  One departure from vanilla, at `CaptureShader`: the engine slides palette
  *indices* and resolves them through whatever palette is current, while the
  capture was resolved when it was taken. The two differ only if the palette
  changes during a melt — a damage flash on a level's last tic, which entering the
  intermission clears — and the captured answer is the one that matches what was
  on the screen.

  Two things it has to respect. The engine raises `is_wiping_screen` at the end of
  the frame that renders the incoming screen and only sets the melt up on the *next*
  one, so on that first frame there is no column table yet. And `wipe_exitMelt`
  frees the column table without clearing the pointer, so `go` is the only safe
  thing to test.
- **Screen size** (the menu's, which persists in `~/.doomrc` — default **9**, not
  10, so this is never hypothetical). The GPU renderer honours the two layouts that
  change what is on the screen: with the status bar (the 168 rows above it) and
  without it (screenblocks 11, the whole frame). At a *smaller* size it keeps
  drawing the full-width view rather than shrinking it into a border, that having
  been a concession to 1993 hardware.

  Ignoring 11 was not an option, only a bug: the engine then renders the view over
  all 200 rows and `ST_Drawer` draws no bar at all, so the strip composited from the
  software frame stops being the status bar and becomes a slice of the world. A
  taller view also wants a wider vertical field of view, which is one more scale on
  the projected y — the horizontal 90 degrees is unchanged.
- Anything outside a level (title, intermission, finale) falls back to the software
  frame automatically, which is right — those screens *are* 320x200 — and the status
  bar is always composited from it.

**Nothing on this list has a golden over it.** `Tests/Port` covers the *builders*
(`Engine::buildGeometry`, `Engine::buildAutomap`, and now the spectre split) as
data, and the frame goldens run the software renderer, which does not execute a line
of any shader here. A shader change is eyeball-verified, and the standing measurement
for one is a window capture with `MTL_DEBUG_LAYER=1` on: on Apple silicon a depth
test appears to work with no attachment at all, so a picture that looks right is only
half the evidence and a silent validation layer is the other half.

## Touch controls

On a phone or a tablet the port draws its own controls over the frame and plays
by them. They are on where `Graphics::primaryPointerIsTouch()` says a finger is
how the device is worked (iOS and Android; on the web, a browser whose primary
pointer is coarse - a phone's or a tablet's, not a desktop's with a touch
screen), asked every refresh because a browser's answer can change under it. A
desktop never sees them unless asked:

- **`PUREDOOM_TOUCH_CONTROLS=1`** in the environment forces them on, `0` off,
  whatever the device says. On a desktop the mouse is then one finger, so every
  control can be tried with it (one at a time).
- **`?touch=1`** / **`?touch=0`** on the web page's address does the same, and
  wins over the environment.

The layout (`layoutTouchControls`) is laid out inside the view's safe area and
sized off its shorter side, so portrait and landscape get controls of one size:

- **Left half: a floating stick.** A finger anywhere there puts the stick's centre
  under it. Up and down hold DOOM's forward and back keys (W and S, as
  `configureDefaults` binds them), with hysteresis; left and right **turn**,
  analog and squared past a deadzone, fed into the mouse's movement so it reaches
  the engine once a tic through `flushMouse` like the mouse's does, and the aim
  prediction runs ahead on it the same way. A second finger on the left looks.
- **Right half: drag to turn**, by the horizontal distance; and the thumb's
  cluster at the bottom right - **FIRE** (Ctrl), **USE** (Space), **WPN** (the
  next owned weapon's number key, from `Engine::weaponSlots`) and **RUN** (a
  toggle holding Shift, drawn amber while on).
- **Top corners: MENU** (Escape) and **MAP** (Tab).
- **In the menu** the stick steps the arrows, repeating as a held key does, and
  any tap that did not step chooses (Enter). A message waiting for y or n shows
  **YES** and **NO** instead, and nothing else answers it. Outside a level and
  the menu - the attract loop, the intermission, the finale - a finger holds
  Space for as long as it is down, which is what opens the menu from the title
  and what the intermission and the finale read off the tic's command to skip.

Fingers are tracked by eacp's touch id, so the stick, a look drag and the
buttons all work at once; a key two fingers hold comes up when the last one
lifts. Any change of mode lets go of every key the controls hold and leaves the
fingers that are down inert until they lift, so the finger that opened the menu
does not also choose in it. While the controls are on, the mouse never locks
and never fires.

The split is the usual one: `TouchControls` (`TouchControls.h/.cpp`) is the
whole state machine and the layout as data, touching neither the GPU nor the
engine - it turns fingers into `TouchKeyAction`s and a turn, which `View`
posts as the keyboard's keys are posted - and `Tests/Port/TouchTests.cpp`
drives it with made-up fingers. `TouchOverlay` draws it: one `TouchShader` quad
per control, a rounded rect (a circle for the round ones) with a one-point
antialiased ring and its label from a 5x7 bitmap font sampled nearest. It is the
one shader here that draws in colour from the start, so it is drawn **last, in
the pass that presents** - after the resolve, after the capture is blitted, never
into the capture, so a melt slides away the frame and not the controls - and
alpha-blended over a frame that holds no palette index any more. It has no golden,
like every shader here.

## Measuring the renderer

```bash
cmake --build build --target port-bench && ./build/Tests/port-bench   # Release
```

`Tests/Bench/GeometryBench.cpp` builds a frame of world geometry three times per
tic through all three attract demos and reports what it cost. It is a **benchmark,
not a test** — ctest never runs it, it asserts nothing, and the output is a number
to read. It needs no GPU for the same reason `Tests/Port` does not, so the one part
of a real frame it cannot see is the upload.

**Build it in Release.** A Debug figure is a measurement of the standard library's
bounds checks.

Three things about it are worth keeping.

- **It carries its own correctness gate**, and that is what made acting on it safe.
  Every run hashes every vertex and every draw it emitted, so an optimisation is
  honest exactly when the hash is unchanged. Nothing else could say: the frame
  goldens run the software renderer, which never executes a line of the port, so
  "faster" and "quietly emitting less" would otherwise read identically. A benchmark
  wants a correctness gate as much as a test does.
- **It reports the walk separately from the stores.** Asking for a frame with a
  one-vertex buffer makes every run fail the layout's bounds check, so the emitter
  walks the whole world twice and writes none of it — which is how the double pass
  (count, then write) was priced without instrumenting the emitter at all. The
  stores are 7-10µs of it; the rest is the walk, done twice.
- **The app is the other half, and its absolute numbers are not to be trusted.**
  Everything in a frame scales together by up to 3x depending which core the
  display-link thread lands on, which is Apple silicon's scheduler rather than the
  renderer. The **proportions** hold: `buildGeometry` ~45-55% of `render()`'s CPU,
  submitting the per-texture draws ~26-31%, the upload 2.2-2.5%. The display holds
  120.5Hz without dropping a frame, and `render()` uses a few hundred microseconds
  of an 8.33ms refresh.

**What it found, and the rule it is a case of.** Just over half of `buildGeometry`
was the engine's *state accessors* rather than geometry: `Doom::level()`,
`Doom::graphicsData()`, `Doom::skyState()`, `Doom::playerState()` and
`Doom::lighting()` are out-of-line calls over a function-local static, each
reaching `Doom::engine()` and its guard, and `EngineAccess.cpp` can inline none of
them. The emitter asked per line, per side, per texture band, then walked the world
again — tens of thousands of calls a frame, **51.7% of the builder's disjoint self
time** against a fifth for the arithmetic they were fetching operands for. Hoisting
one reference per walk and passing it down cut `buildGeometry` by **43%** (80.9 →
45.7µs on demo1) with every geometry hash bit-identical.

That is the rule stated under **The `Engine` is the composition root**
(`docs/ENGINE_NOTES.md`) — hoist a cluster's reference once per function rather
than calling the accessor per access — which had been written for the engine's
per-pixel drawers and never applied to the port. **It applies to anything that
reaches engine state in a loop.** The port is the worst case for it, being a
separate translation unit where not one accessor can be inlined.

Two things generalise past this measurement, both recorded in `EACP_PLAN.md`: the
item that pays is rarely the item on the list — three plan entries had been written
against a cost none of them had measured, and the real answer was in none of the
three — and the whole exercise found nothing a player could see, because the
renderer has 95% of its frame spare.
