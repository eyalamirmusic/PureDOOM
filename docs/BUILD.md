# Build

The long form of `CLAUDE.md`'s **Build** section: why the dependencies are wired
the way they are, and how the shareware WAD arrives.

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target PureDoomEACP

./build/examples/EACP/PureDoomEACP.app/Contents/MacOS/PureDoomEACP
```

Targets: `doom-engine`, `PureDoomEACP`, `SimTests` and `PrimitiveTests`,
`record-goldens`, `port-bench` (the renderer's CPU cost — see **Measuring the
renderer** in `docs/RENDERER.md`), `nuked-opl3` (the emulated OPL3 the music runs
on, linked by the app *and* by `SimTests`), and `doom-sim-probe` (the static library
holding `Tests/SimProbe.cpp`, which both test binaries link so the shim is compiled
once). Three build options: `PUREDOOM_BUILD_TESTS`, `PUREDOOM_BUILD_EACP_EXAMPLE`
and `PUREDOOM_UNITY_BUILD` (below).

The tests need **no GPU**, so `-DPUREDOOM_BUILD_EACP_EXAMPLE=OFF` gives a fast loop.
CI does *not* use it: it builds every target, app included, because compiling the app
needs no GPU either — only running it does — and the app is otherwise ungated.
Both the tests and the engine link **`eacp-core`** for
platform work they would otherwise hand-roll per OS (today
`<eacp/Core/Utils/Environment.h>` — reading and writing an environment variable has
no portable spelling, and `std::getenv` is deprecated by Microsoft's CRT). With the
flag `OFF` the root `CMakeLists.txt` passes `EACP_BUILD_GRAPHICS OFF`, so eacp
compiles Core, SIMD and Network and stops. `doom-engine` links `eacp-core`
**PRIVATE**: `DOOM.h` stays a standard-library-only header with no eacp type in it.

**MakeASound** is fetched by `examples/EACP/CMakeLists.txt` rather than at the root,
because only the app needs it (see `docs/AUDIO.md`). It brings miniaudio, RtMidi and
Miro with it; CPM dedupes by NAME, so its `EADataStructures` — reached through Miro —
is the one the root already added, and nothing is fetched twice.

The build dirs in use are CLion's `cmake-build-debug` and `cmake-build-release`
(both Ninja, neither setting `CPM_eacp_SOURCE`); `build` above is the generic
spelling.

eacp is fetched from GitHub via CPM at **`GIT_TAG develop`** (root
`CMakeLists.txt`), and MakeASound likewise at `develop`. Everything the app uses,
`GPU::RenderPass::bind` (the gap log's **I1**) included, is in eacp `develop`, so
the old pin to eacp's `puredoom` branch is gone.

**`-DCPM_eacp_SOURCE` is not required.** To co-develop against a local checkout,
pass `-DCPM_eacp_SOURCE=$HOME/Code/eacp`. Use `$HOME`, not `~` — CMake does not
expand tildes, and a quoted `~/...` path silently configures against a
non-existent directory.

**Pinning the branch in `CMakeLists.txt` rather than leaving it to the flag is the
point.** A developer pointing the flag at a local checkout cannot tell the
difference either way; CI has no local checkout and fails every row if the app
needs something the fetched branch lacks. The only place that can be *checked* is
the build that fetches rather than points.

`doom-engine` and the tests were never affected either way — they link `eacp-core`
only, which is why the `-DPUREDOOM_BUILD_EACP_EXAMPLE=OFF` loop builds against any
checkout.

## Unity builds and ccache

`-DPUREDOOM_UNITY_BUILD=ON` compiles every target as a CMake unity build: ours
(`doom-engine`, `PureDoomEACP`, the test binaries, `port-bench`) and every
dependency's. It is named and defaulted the way eacp's `EACP_UNITY_BUILD`,
MakeASound's `MAKEASOUND_UNITY_BUILD`, Miro's and ESIMD's are — **off**, because a
unity build recompiles a whole batch per edit, the wrong trade for an edit-compile
loop. Turned on, the root `CMakeLists.txt` sets `CMAKE_UNITY_BUILD` (which reaches
the targets of dependencies that never ask for it: nuked-opl3, NanoTest, miniaudio,
glslang) and sets those four projects' own flags, as normal variables so turning it
off again undoes all of it.

What it asks of the sources:

- **Each test file's contents live in a namespace named for the file**
  (`SimMathTests`, `PortGeometryTests`, …), with its `using namespace` lines inside
  it. A batch is one translation unit, so a file-scope `using namespace Doom` met
  another file's `using namespace PureDoom` (`Engine` became ambiguous), and
  anonymous-namespace names repeated across files (`e1`, `m1`, `skillMedium`,
  `one`, `half`, the `t…` test variables) collided.
- **`gsLevel` is defined once**, in `Tests/DemoReplay.h`, rather than in each of the
  automap, finale and intermission replay headers.
- **The engine's warning flags are set on the target**, not per file: CMake keeps a
  source with its own `COMPILE_OPTIONS` out of every batch.
- **`Host/Host.cpp` stays out of the batches** (`SKIP_UNITY_BUILD_INCLUSION`): on
  Windows it defines `_CRT_SECURE_NO_WARNINGS` and `NOMINMAX`, which only work
  ahead of the first CRT header, and includes `<windows.h>`.

A non-unity build is unchanged. Batches follow source-list order, so adding a file
can move a collision into view; the fix is the same kind as above.

**CI builds unity, under ccache**, on every row of `tests.yml` and in `pages.yml`,
set up the way eacp's CI does it: `hendrikmuhs/ccache-action` (pinned to the same
commit), one cache per row keyed by compiler and architecture, 1 GB each with
`evict-old-files: job`, `CCACHE_DEPEND=1`, ccache as `CMAKE_<LANG>_COMPILER_LAUNCHER`
(Objective-C++ too on macOS), ccache's own binary release on Windows (with eacp's
`unzip` shim for the images that lack one), and `CCACHE_COMPILERCHECK` naming the
Emscripten release on the web build. **Only a push to master saves a cache**; every
other run, pull requests included, restores master's. The action prints the hit
rate at the end of each job.

## The shareware WAD is fetched, not shipped

There is no WAD in the repository. `examples/EACP/Iwad.h` asks eacp's
`OnlineResource` for upstream PureDOOM's own `doom1.wad` — byte-identical to the
file this repository forked with, so every golden still describes what arrives —
and keeps it at `<Application Support>/PureDoomEACP/Resources/doom1.wad`. The
app, `SimTests` and `port-bench` all go through the same `ensureIwad()`, and the
directory is spelled out there so the three share one copy rather than each
keeping one under its own name. PureDOOM has no `-iwad` argument — it locates
WADs via `DOOMWADDIR` (falling back to the current directory) — so `ensureIwad`
points `DOOMWADDIR` at that directory, unless the user already set it, in which
case nothing is fetched and their WAD is used. Other classic DOOM arguments
(`-warp`, `-skill`, `-episode`, …) pass straight through.

Three decisions in that header are deliberate:

- **A copy on disk is trusted** (`Freshness::trust`), never revalidated. The
  shareware WAD is the last shareware there will be, and a machine that is offline
  must still boot — `OnlineResource` refuses a copy whose revalidation *fails*, so
  `Freshness::check` would turn no network into no game (eacp gap log, entry 14).
  `Info::version` is the lever for a re-fetch, should one ever be needed.
- **The fetch is blocking and happens before anything else** — before the engine
  boots and before the app's own event loop, which is the contract
  `OnlineResource::fetch` states for itself. First launch takes the download's
  length with no window up; every later launch finds the file and fetches nothing.
- **The tests fetch too, once per machine.** Every test is its own process, so
  `TestMain` calls `ensureIwad` every time; the first downloads and the rest find
  the copy. CI's runners have the network, and a fetch that fails is an honest
  failure of every booting test rather than a mysterious one.

## The web build

eacp and MakeASound both build for WebAssembly through Emscripten, so the app
does too: the engine and `PureDoomEACP` compiled to wasm32, drawing through
eacp's WebGPU backend (the shader EDSL emits WGSL there, so no shader changed),
with sound through MakeASound's Web Audio backend. With emsdk installed
(`./emsdk install 7.0.0 && ./emsdk activate 7.0.0`, the release eacp's CI uses):

```bash
source <emsdk>/emsdk_env.sh
emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --target puredoom-web
python3 -m http.server -d build-web/web-site 8000   # then open localhost:8000
```

`puredoom-web` lays out `build-web/web-site/` — the game's page (`index.html`,
from `examples/EACP/Web/`) and `PureDoomEACP.js`, which carries the wasm and the
IWAD inside it — and is what `.github/workflows/pages.yml` deploys to GitHub
Pages. eacp's generic page for the app, `PureDoomEACP.html`, is written beside
the `.js` in `build-web/examples/EACP/`, and `PureDoomEACP-run` opens it. The
page needs a browser with WebGPU; only headless Chrome has run it so far.

What is different there, all in `examples/EACP/Web/Web.cmake` unless named:

- **The IWAD is fetched at configure time**, from the URL `Iwad.h` uses, checked
  against the same SHA-1, kept in `build-web/iwad/` and embedded with
  `--embed-file` at `/doom/doom1.wad` in the in-memory file system. A page has no
  Application Support to keep a download in, and `OnlineResource::fetch` blocks,
  which on the web needs JSPI. `ensureIwad()` points `DOOMWADDIR` at `/doom` when
  `PUREDOOM_WEB_IWAD_DIR` is defined, and the native path is unchanged.
- **`-fwasm-exceptions` is set at the root**, before any target: every object in
  a web link needs the same exception model, and eacp and MakeASound each set it
  for their own subtree only (eacp gap log, entry 15).
- **The tests are off by default** (`PUREDOOM_BUILD_TESTS` follows
  `EMSCRIPTEN`): they fetch the IWAD over the network and run every case in a
  process of its own.
- **The loop is the browser's.** `Apps::run` hands control back to the page
  and the app is constructed on the loop's first turn; `main()` keeps nothing in
  a local the app needs (the engine copies `argv`), so nothing changed there.
  The `GPUView`'s continuous rendering is paced by `requestAnimationFrame`.
- **Audio is pulled on the main thread already**, which is the only thread a
  page has: the ScriptProcessor callback runs on it between frames, and the SPSC
  queue works unchanged. The browser starts the `AudioContext` on the first
  click or key press. Music is the OPL, as natively; MIDI out is MakeASound's
  null backend. MakeASound reports the Web Audio device with no channels, which
  `Audio.cpp` works around (MakeASound gap log in `docs/AUDIO.md`, entry 6).
- **Files are Emscripten's in-memory file system**: `~/.doomrc` and savegames
  work for the session and are gone on reload.
- **A phone or a tablet gets on-screen touch controls** where the browser says
  its primary pointer is coarse; `?touch=1` on the page's address forces them on
  and `?touch=0` off (`docs/RENDERER.md`, "Touch controls"). The page opts into
  `viewport-fit=cover`, so the safe area eacp reads is the notch's and the home
  indicator's.
