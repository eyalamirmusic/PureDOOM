# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with
code in this repository. It holds the rules; the reasons and history live in
`docs/` (see **Further reading**).

## Project Overview

A fork of [Daivuk/PureDOOM](https://github.com/Daivuk/PureDOOM) that runs DOOM on
[eacp](https://github.com/eyalamirmusic/eacp)'s application, GPU and input stack,
with audio through [MakeASound](https://github.com/eyalamirmusic/MakeASound). It no
longer tracks upstream: **this repository owns `src/DOOM`** and changes it freely;
nothing needs to be upstreamable. Goals: run DOOM on eacp, surface what eacp is
missing (`docs/EACP_GAPS.md`), and keep the engine modern C++ behind the demo
goldens. **The C++ refactor is finished** — `REFACTOR.md` records the end state,
what remains, the preserved 1993 defects and the traps; read it before a large
change.

## The four rules that matter most

Breaking one silently defeats the whole apparatus.

1. **A refactor never re-records a *simulation* golden** (`*.hashes`). A red
   `*.hashes` suite means the refactor was wrong, not that the golden is stale.
   *Frame* goldens (`*.frames`) hold to the same bar (one measured exception, in
   `REFACTOR.md`). `record-goldens` is only for intended behaviour changes.
2. **The simulation probe's hash is append-only.** `Tests/SimProbe` may change
   *how* it finds state, never *what* it mixes or in what order.
3. **Nothing is exempt from `-Wall -Wextra -Wpedantic` or from clang-format.**
   New code is written to the strict flags without asking. Zero warnings
   (including `-Wshorten-64-to-32` on Clang) is a state to hold; any warning is a
   regression.
4. **Some things that look like bugs are load-bearing and must survive.**
   `fixedDivUnchecked` goes through `double`; the trig tables are sampled at bucket
   centres; `slopeDiv` gives up under 512; `pointToAngle2` lands one unit below
   north; `BBox::add` is `else if`, not an independent min and max.
   `Tests/Sim/PrimitiveTests.cpp` and `Tests/Sim/MathTests.cpp` pin them; "fixing"
   any desyncs every demo. The *preserved defects* in `REFACTOR.md` are the same
   rule: documented at their sites, not fixed.

## Layout

- `src/DOOM/` — the engine, built as the `doom-engine` static library that both the
  app and the tests link. C++20, all in `namespace Doom`. Top level holds only
  `DOOM.h` (the embedder's public interface), `doomtype.h` (`byte` + enum helpers)
  and `Containers.h`. Subdirectories:

  | Dir | What it is |
  |---|---|
  | `Sim/` | the playsim: movement, map actions, enemies, player, weapons, sight, specials, `Thinker`/`ThinkerList`, `Tick`, `Setup`, `SaveGame`, `Info`, `Random`, `Level`, `MapGeometry` |
  | `Thinkers/` | `Mobj` and the eight specials, one type per file, each with its own `tick()` |
  | `Game/` | game loop, netcode, config, args, sound dispatch, most `Engine` state clusters |
  | `UI/` | menu, HUD, status bar, automap, intermission, finale, melt, cheats |
  | `Render/` | the software renderer (`Main`, `BSP`, `Segs`, `Planes`, `Things`, `Draw`, `Data`, `Sky`, `Video`, `Drawers`) |
  | `Math/` | `Fixed`, `Angle`, `Trig`, `BBox`, `Vec`, `Swap` |
  | `Host/` | the platform boundary: `Video`, `System`, `Sound`, `Net`, `Api`, `Host`, `Text` |
  | `Wad/` | `WadFile`, `MapFormat` |
  | `Engine/` | `Engine`, the composition root |

- **`Engine/Engine.h` is the composition root**: ~83 state clusters reached through
  free accessors (`level()`, `graphicsData()`, `drawState()`, `menuState()`,
  `gameSession()`, …) on one `engine()` instance. Hoist a cluster reference once per
  function (`auto& draw = drawState();`) — never call an accessor per access in a
  loop, in the engine *or* the port. The Engine is constructed, not booted.
- **`Doom::host()`** holds the host callbacks (`host().print`, `host().malloc`,
  `host().flags`, …) as `std::function`s with working defaults. It is a separate
  immortal singleton: never reset it with the Engine, never destroy it.
- Exported for the port: `UI/AutomapTypes.h`, `UI/Wipe.h`, `Render/Data.h`,
  `Sim/Random.h`. Export the next thing the same way rather than reaching around it.
- `examples/EACP/` — the eacp port, `namespace PureDoom` (unrelated to
  `Doom::Engine`). `Main.cpp` boots; `View.h/.cpp` is the platform layer and GPU
  renderer; `EngineAccess.h/.cpp` (`PureDoom::Engine`) is the GPU-free snapshot
  interface to engine internals, nothing DOOM-typed leaking out of the `.h`;
  `Audio`, `Genmidi`, `OplPlayer` are sound and the OPL synth; shaders share
  `DoomShader.h` (`DoomShader`, `ScreenQuadShader`, `WorldViewShader`).
  `EngineAccess`, `Genmidi` and `OplPlayer` are also compiled into `SimTests`.
  Vertex layouts and uniforms use `std::array<float, N>` (eacp's `ShaderValueOf`
  requires it). Design: `docs/RENDERER.md`, `docs/AUDIO.md`.
- `Tests/` — see **Testing**.
- **There is no WAD in the repository.** `examples/EACP/Iwad.h`'s `ensureIwad()`
  fetches shareware `doom1.wad` to `<Application Support>/PureDoomEACP/Resources/`
  and points `DOOMWADDIR` at it (unless already set).

## Greppable invariants

Each of these greps clean today; keep it that way.

- **No `extern`** anywhere (outside comments / `extern "C"` prose). Former globals
  are `Engine` cluster members or free accessor functions (`states()`,
  `mobjinfo()`, `finesine()`, `defaults()`, …).
- **Every enum is an `enum class`** with PascalCase enumerators. Combine flags with
  `doomtype.h`'s named helpers — `toIndex`, `flagBits`, `hasFlag` (ANY-of),
  `withFlags`, `withoutFlags`, `toggledFlags` — never operator overloads. Flag
  *words* stay plain `int` (memcpy'd / on the wire). Names nothing ever holds as a
  type are `constexpr int`. Switches over a small enum list every case with no
  `default:`.
- **One `namespace Doom` block per file**, and **no engine file writes `Doom::`**.
  No `using namespace Doom`. At `::` scope only: `byte`, `doom_abs`/`doom_memset`/
  `doom_memcpy`, `myargv()`/`myargCount()`, `mixbuffer()`, and unavoidable
  `#define`s (a hoisted `#define` takes its comment with it). `Tests/` and
  `examples/EACP/` qualify engine names.
- **No `fixed_t`, `angle_t`, `doom_boolean`**, and no vanilla type or function
  names: types are PascalCase (`Mobj`, `Line`, `Player`), `Fixed`/`Angle` are the
  strong types, a boolean is `bool` (four deliberate `int`s are commented at site).
- **`Vec2`/`Vec3`/`Vec2i` (`Math/Vec.h`) stay aggregates** — no user-declared
  constructors (brace init everywhere; `Mobj` is memcpy'd). `Vertex`/`MapPoint`
  alias `Vec2`. `DegenMobj::pos` must stay at `Mobj::pos`'s offset.
- **Containers come from `Containers.h`** (`Array`, `Vector`, `OwnedVector`,
  `OwningPointer`, `makeOwned`, unqualified in `namespace Doom`).
- **`DOOM.h` stays standard-library-only** (no eacp type; `doom-engine` links
  `eacp-core` PRIVATE).
- A never-null pointer parameter is a reference; pointers remain only where null
  is a real value (table in `docs/ENGINE_NOTES.md`).

## Hazards

Each compiles cleanly and fails silently. Full story in the file named.

- **`EA::Array` value-initializes** (a raw array did not), **does not decay to
  `T*`** (use `.data()`), and **`&arr[N]` asserts in MSVC's debug STL** — write
  `.data() + N`. `EA::Array<char, N>` is not an aggregate. *ENGINE_NOTES*
- **`VisPlane::top`/`bottom` are indexed out of bounds on purpose** (the `0xff`
  sentinel at `[minx-1]`/`[maxx+1]`, padded, `static_assert`-pinned). *ENGINE_NOTES*
- **Some `Array`s must not become `Vector`s**: pools handing out interior pointers
  (`visplanes`, `openings`, `drawsegs`, `vissprites`, `solidsegs`, `intercepts`),
  anything `memcpy`/`memset` with `sizeof`, ring buffers, slot-indexed save tables,
  fixed domains. Grep the struct for `memcpy`/`memset`/`sizeof`/`reinterpret_cast`/
  `&…[` first. Some raw C arrays must stay raw (WAD overlays, memcpy'd `Player`,
  `NetPacket`). *ENGINE_NOTES*
- **The thinker list (`OwnedVector<Thinker>`)**: `runThinkers` and any mutating walk
  iterate **by index, re-reading `size()`**; erase with order-preserving `removeAt`,
  **never swap-and-pop**; never hold a reference to a slot across a `tick()`; create
  with `addThinker<T>()` — `Thinker`'s `operator new`/`delete` go through
  `host().malloc`/`free`, so never plain `new Mobj`. Mobj type test is `asMobj()`.
  *ENGINE_NOTES*
- **A `bool` explicitly cast to an enum compiles silently** (it once sent every
  melee monster into an infinite loop). After a comparison rewrite, grep that it
  never appears outside a conditional. *ENGINE_NOTES*
- **An overflow guard must test the same constant that sizes the array** — the
  cluster's own (`maxVisplanes`, `maxDrawSegs`, …), never a second spelling or a
  bare literal. Cross-subsystem agreement is a `static_assert`. A `constexpr` is
  parenthesized where vanilla macro bodies were not. *ENGINE_NOTES*
- **`std::string_view` from a null pointer is UB**, and the null often arrives as a
  literal `0`: grep writers for `0` as well as `nullptr`. *ENGINE_NOTES*
- **8-byte WAD names are not NUL-terminated when full** — use `nameView(ptr, 8)`.
  On-disk fixed-width fields use `fillField`. *ENGINE_NOTES*
- **Capturing a reference parameter by value in a lambda copies the object**
  (`[line]` then `&line` never matches). After a pointer→reference sweep, grep every
  capture list. *ENGINE_NOTES*
- **`sortVisSprites` must stay stable** (`std::stable_sort`); equal scales occur in
  the demos and the frame goldens fail otherwise. *TESTING*
- **Tutti-frutti is preserved**: each lump has a **256-byte** zero tail
  (`WadFile::data`) because the column drawers read up to 255 past the end. Don't
  shrink it or "fix" the over-read. *TESTING*
- **The four side tests are four formulae** (`pointOnLineSide`,
  `pointOnDivlineSide`, `pointOnPartitionSide`, `Sight.cpp`'s `divlineSide` with its
  load-bearing `x`/`origin.y` typo). Never merge them. *TESTING*
- **A test that boots the engine belongs in `SimTests`**, never `PrimitiveTests`
  (only `SimTests` links `TestMain`, which fetches the IWAD). *TESTING*
- **When a raw arithmetic type becomes a strong one, audit every site where it met
  a literal or value of another kind or unit**, not just the compile errors — and
  read the warnings. *TESTING*
- **Use `_WIN32`, never `WIN32`.** Choose compiler flags by
  `CMAKE_CXX_COMPILER_FRONTEND_VARIANT`, not the compiler ID (clang-cl). *TESTING*
- **A shader change has no golden.** Verify with the picture *and* a silent
  validation layer under `MTL_DEBUG_LAYER=1`, and/or dump
  `ShaderProgram::source()`. Never blend or linearly filter a palette index before
  the resolve (no MSAA, no `TextureFilter::Linear` on world textures). *RENDERER*

## Build

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target PureDoomEACP
./build/examples/EACP/PureDoomEACP.app/Contents/MacOS/PureDoomEACP
```

- The build dirs in use are CLion's `cmake-build-debug` and `cmake-build-release`
  (Ninja, no `CPM_eacp_SOURCE`); substitute one for `build` here and below.
- CPM fetches eacp (root `CMakeLists.txt`) and MakeASound
  (`examples/EACP/CMakeLists.txt`) at their `develop` branches. To build against
  a local eacp checkout, add `-DCPM_eacp_SOURCE=$HOME/Code/eacp` (optional; use
  `$HOME`, not `~` — CMake does not expand tildes).
- Targets: `doom-engine`, `PureDoomEACP`, `SimTests`, `PrimitiveTests`,
  `record-goldens`, `port-bench`, `nuked-opl3`, `doom-sim-probe`.
- Options: `PUREDOOM_BUILD_TESTS`, `PUREDOOM_BUILD_EACP_EXAMPLE`,
  `PUREDOOM_UNITY_BUILD` (off; unity-builds every target, dependencies included —
  test files keep their contents in a per-file namespace for it).
  `-DPUREDOOM_BUILD_EACP_EXAMPLE=OFF` is the fast test loop (no GPU), but it never
  builds the app — keep a second build dir with the app on.
- CI builds **Release**, every target, on macOS (universal), Windows x64/ARM64
  under MSVC and clang-cl, and Linux ARM64 under GCC, on every branch — as unity
  builds under ccache (eacp's setup; only master pushes save the cache). Run
  `Release` once before trusting a green `Debug`.
- **Web**: `emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release`, then
  target `puredoom-web` lays out `build-web/web-site/` (WebGPU, IWAD embedded,
  tests off). `.github/workflows/pages.yml` builds it on PRs and deploys it to
  GitHub Pages from `master`. Web-only code goes behind `__EMSCRIPTEN__` or
  `examples/EACP/Web/Web.cmake`. Details: `docs/BUILD.md`, "The web build".
- Details: `docs/BUILD.md`.

## Testing

```bash
cmake --build build
ctest --test-dir build --output-on-failure
cmake --build build --target record-goldens   # intended behaviour changes only
cmake --build build --target port-bench && ./build/Tests/port-bench   # Release
```

- **Run the suite before and after any change to `src/DOOM`.** ~121 tests, ~40s.
- Run through ctest, never a bare `./SimTests` (each test needs its own process).
- Goldens in `Tests/Goldens/`: `*.hashes` (the world, every tic of the three
  attract demos), `*.frames` (the software frame + palette), plus the menu,
  automap, finale and intermission harnesses and `doom1.lumps`. A failure names the
  first diverging tic; `prndindex` is the canary.
- `Tests/Port/` covers the port's builders (`buildGeometry`, `buildAutomap`, the
  melt composite) as data; the frame goldens never run port code.
- Not covered: the engine mixer and MUS reader, the port's `Audio`, `View`, the
  shaders, the platform layer. Check coverage by running code, not by reading lists.
- On a mystery golden move run ASan; if ASan is green, suspect a lifetime/order bug.
- Per-harness detail, sharpness evidence, Windows and CI history: `docs/TESTING.md`.

## Porting Rules

- **eacp and MakeASound are never modified from this repository.** Work around the
  gap here and record it — eacp in `docs/EACP_GAPS.md`, MakeASound in
  `docs/AUDIO.md`. Changes land in their repos and arrive via `CPM_eacp_SOURCE`.
- **The engine is ours to change**; what holds you back is the demo goldens.
- **The engine is single-threaded**: `initGame`, `updateGame`, `framebuffer`, input
  and audio all run on the main thread. **Audio is pulled on the main thread**
  (`soundBuffer()` mixes on call) and finished frames cross to the device through a
  wait-free SPSC queue — never call the mixer from the audio callback.
- Host contract (mouse once per tic, bind keys after `initGame`, read the tic clock
  once per frame, interpolate between tics): `docs/ENGINE_NOTES.md`.

## Code Style

Applies to everything here; there is no vendored code left.

Always use the most modern C++ and RAII practices. Use `auto` for variables whenever
possible; do not use `auto` for functions and member functions.

Don't use comments unless absolutely needed — use named functions to make code self
documenting. The exception is a note explaining why something non-obvious must stay
as it is. Those earn their place.

Give `std::function` members a non-null default — a no-op lambda, or one returning an
empty value — so call sites invoke them directly without null checks.

Member variables use plain names (no trailing underscores); constructor parameters
that would shadow a member get a `ToUse` suffix. Pass by `const T&` whenever possible.

Use eacp's own containers as they are meant to be used. `Vector<T>` is deliberately
**`int`-indexed and `int`-sized** — call `resize`, `assign`, `size` and `operator[]`
on it directly and index it with plain `int`. Reaching through `getVector()` for the
underlying `std::vector`, or casting indices to `std::size_t`, is working against it.

Enforced via `.clang-format` (copied from eacp):
- Allman brace style
- 85 column limit
- 4-space indentation (no tabs)
- Pointer alignment: left (`int* ptr`)
- Break constructor initializers before comma

**Always run clang-format on edited files.**

## Further reading

| File | What it holds |
|---|---|
| `REFACTOR.md` | the refactor's end state, what is left, preserved defects, traps |
| `EACP_PLAN.md` | the eacp rendering plan and full gap write-ups |
| `docs/ENGINE_NOTES.md` | full layout; the Engine/host design; enums, namespaces, types, `Vec`, `Array`, thinker list, constants, strings, references; porting rules; input; what the engine expects of its host |
| `docs/RENDERER.md` | the GPU renderer: world target, supersampling, fuzz, automap, overlay, melt, screen size; measuring the renderer |
| `docs/AUDIO.md` | audio design, the OPL/GENMIDI music, audio tests and defects, the MakeASound gap log |
| `docs/TESTING.md` | every harness, sharpness demonstrations, coverage gaps, the Windows and lifetime bugs, warnings and CI |
| `docs/BUILD.md` | dependency wiring, the eacp branch pin, the IWAD fetch |
| `docs/EACP_GAPS.md` | the eacp gap log and interface findings |
