# Testing

The long form of `CLAUDE.md`'s **Testing** section: what each harness covers, how
sharp it was shown to be, and the bugs and toolchains that shaped the gates.

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Debug \
      -DCPM_eacp_SOURCE=$HOME/Code/eacp-puredoom
cmake --build build
ctest --test-dir build --output-on-failure
```

121 tests, roughly forty seconds. **Run it before and after anything you change in
`src/DOOM`.**

Two binaries, and which one a test lives in is not cosmetic. **`SimTests`** boots
the engine, and only it links `Tests/TestMain.cpp`, which fetches the IWAD and
points `DOOMWADDIR` at it (`examples/EACP/Iwad.h`) — so **any test that boots
belongs there**. **`PrimitiveTests`** takes NanoTest's default `main` and covers
what needs no boot. A booting test put in `PrimitiveTests` finds the IWAD only when
the developer happens to have `DOOMWADDIR` set, and fails under ctest; that reads as
flakiness and is not.

| File | Binary | What it holds |
|---|---|---|
| `Sim/DemoTests.cpp` | SimTests | the three attract demos, world + frame goldens |
| `Sim/ReplayTests.cpp` | SimTests | replay-twice and load-a-second-demo; the per-level reset |
| `Sim/LevelTests.cpp` | SimTests | the loaded geometry is well-formed (every cross-reference lands in its vector) |
| `Sim/WadTests.cpp` | SimTests | all 1,264 lumps against `doom1.lumps` |
| `Sim/MenuTests.cpp` `Sim/AutomapTests.cpp` `Sim/FinaleTests.cpp` | SimTests | the three screens no demo reaches — plus, in `AutomapTests`, the automap's vector shape tables, which its *frame* golden cannot reach (they are drawn only under IDDT) |
| `Sim/IntermissionTests.cpp` | SimTests | the fourth screen: the real E1M1 → scoreboard → E1M2 transition, its state machine and its frame golden |
| `Sim/ScenarioTests.cpp` | SimTests | place a mobj, move it, assert |
| `Sim/SaveGameTests.cpp` | SimTests | the save/load round trip, and `readFile`'s owner |
| `Sim/OwnershipTests.cpp` | SimTests | that destroying an `Engine` gives the memory back |
| `Sim/PrimitiveTests.cpp` `Sim/MathTests.cpp` `Sim/GeometryTests.cpp` | PrimitiveTests | the arithmetic underneath the simulation — including the endian swaps, which matter out of proportion to their size because `littleEndian()` is the identity on every machine this builds on |
| `Sim/CheatTests.cpp` | PrimitiveTests | the cheat-sequence matcher |
| `Sim/EngineTests.cpp` | PrimitiveTests | the composition root, and that `resetEngine` is genuine |
| `Sim/StateClusterTests.cpp` | PrimitiveTests | the `Engine`'s state clusters and accessor identity |
| `Port/GeometryTests.cpp` `Port/AutomapTests.cpp` `Port/WipeTests.cpp` | SimTests | the *port's* own decisions — `Engine::buildGeometry`, `Engine::buildAutomap`, and the screen melt's composite rule — driven headlessly. See below |
| `Port/GenmidiTests.cpp` `Port/OplTests.cpp` | SimTests | the IWAD's OPL instrument bank, and the synth over it — the only part of the audio path anything can measure. See `docs/AUDIO.md` |

Run the binaries through ctest, not bare. NanoTest registers one ctest case per test
and re-runs the binary with `--test <name>`, so every test gets a fresh process —
which the engine needs. A bare `./SimTests` puts all of them in one process and only
the first can boot; it says so rather than quietly passing.

## The demo tests are the safety net

DOOM's simulation is exactly reproducible: fixed-point arithmetic, and a fixed
256-byte random table walked by an index. That is why demos work at all — a `.lmp`
is nothing but the player's input, one ticcmd per tic. Identical input against a
deterministic simulation must produce an identical world.

So a demo *is* the assertion. `Tests/Sim/DemoTests.cpp` replays the shareware WAD's
three attract demos (11,410 tics of real play: combat, damage, death, respawn,
doors, lifts, and a level's worth of monsters thinking), hashes the world after
every tic, and holds it against `Tests/Goldens/*.hashes`. On a mismatch it reports
**the first diverging tic**, with where the player was standing and what the random
index had reached.

It is extremely sharp. Changing `FRICTION` from `0xe800` to `0xe801` — one part in
59,392, invisible to any player — desyncs demo1 at tic 48.

`prndindex` is the canary. `P_Random` drives the simulation and `M_Random` does not,
and they keep separate indices for exactly that reason (the screen melt calls
`M_Random`, which is why a wipe cannot desync the game). Add, drop or reorder a
single `P_Random` call and everything after it shifts.

**When a change to behaviour was intended**, re-record with
`cmake --build build --target record-goldens`. The diff on `Tests/Goldens/` is then
the reviewable record. Re-recording to make a red suite go green is the one thing
that defeats the whole apparatus.

## The same replay watches the renderer

`D_DoomLoop` calls `D_Display` every tic, so the software renderer has been running
throughout the suite; now the replay hashes what it produces — `screens[0]`, the
finished 320x200 palette-indexed frame, together with the live palette (the damage,
pickup and invulnerability flashes are palette swaps). Every 4th tic, against
`Tests/Goldens/*.frames`.

They are **separate goldens on purpose**, and the failure says which moved. A
renderer refactor that desyncs the simulation is a very different bug from one that
merely draws it wrong. It is sharp: adding 1 to the light-level start map in
`R_SetViewSize` — one COLORMAP row — fails demo1 at tic 4 while the simulation
golden sails through.

**A second measurement of the same sharpness, worth knowing because it settles a
question that is otherwise pure reasoning.** `Doom::sortVisSprites` orders sprites
back-to-front, and vanilla selection-sorted with a strict `<`, so two sprites at
*equal* scale kept insertion order. Whether that stability is load-bearing depends
on whether equal fixed-point scales actually occur, which no amount of reading
answers. Substituting `std::sort` for `std::stable_sort` moves the **frame** golden
at demo2 tic 412 and demo3 tic 232 and leaves every simulation hash untouched — so
ties happen twice in three demos, the sort must stay stable, and the two golden
families separate exactly as designed.

Two things had to be true for it to work, and both were already true: **the melt
does not read the clock** (vanilla's `D_Display` busy-waits on `I_GetTime`;
PureDOOM's `D_UpdateWipe` advances one tic per call), and **the config is pinned**
(`M_LoadDefaults` reads the developer's real `~/.doomrc` unless given `-config`, and
`screenblocks` alone changes the shape of every frame — `SimProbe` boots against
`Tests/doom-tests.cfg`).

## The engine runs many scenarios per process

`Tests/Sim/ReplayTests.cpp` replays a demo a second time in one process (identical
tic for tic) and loads a *different* demo over the first. Together they prove the
per-level reset is clean — the thing that makes scenario tests possible and the only
test of `Doom::Level`'s reload path. `Tests/Sim/LevelTests.cpp` separately checks
that the geometry a loader wires together from raw WAD lump numbers is
well-formed after a load — every seg's vertexes/linedef/sidedef/sectors, every
subsector's seg range and sector, every sector's slice of the shared line buffer —
lands inside the vector it points into. (It used to check a *view* invariant, that
the loose `vertexes`/`numsegs`/… globals still equalled their `Level` vector's
`data()`/`size()`; those globals are gone, so that failure mode no longer exists.)

## What the tests do not cover

The engine's sound mixer and MUS reader, the port's `Audio` on top of them — the
device, the resampler, the mix — and `examples/EACP`'s GPU-bound half: `View`, the
shaders, the platform layer. **The music synth is no longer on this list**
(`Tests/Port/OplTests.cpp`), and the reason it could come off is worth generalising:
it renders into a caller's buffer on demand, so it needs no device and no clock.
What remains uncovered is what still insists on one. The stakes are higher than they
were, because this is live code now rather than dormant code: both defects listed
in `docs/AUDIO.md` were found by instrumenting a running game and reading the score
out of the WAD, because nothing in the suite could have. That is the whole list —
but it has been wrong twice, and the way it was wrong
each time is the lesson. **The cheat matcher** was live engine code with no gate over
it at all, and went unlisted because this section was organised around *screens* and
`checkCheat` is not a screen — so a category nobody had thought to name could not show
up as missing. **The port's automap transform** was worse: it was listed as uncovered,
correctly, and stayed broken for it (see `Tests/Port` below). **Before refactoring
anything, check what covers it by running the code, not by reading a list like this
one.**

The four screens a demo never reaches each have their own harness:

- **The menu** (`menu.frames`, via `Tests/MenuReplay.h`) — synthetic key events
  drive a scripted walk through the menus over the title screen, hashed every tic.
- **The automap** (`automap.frames`, via `Tests/AutomapReplay.h`) — loads E1M1
  directly, then walks the map (follow on and off, hand-panning, zoom, the big
  overview, the grid, marks), asserting the map actually opened at each transition
  rather than assuming a keypress landed.
- **The finale** (`finale.frames`, via `Tests/FinaleReplay.h`) — reached by calling
  `startFinale` after loading E1M8. Hashes the text crawl, the stage-transition wipe
  and the settled screen. The cast call and bunny scroll are DOOM II / episode-3
  only, so the test *asserts* the game mode is shareware.
- **The intermission** (`intermission.frames`, via `Tests/IntermissionReplay.h`) —
  unlike the other three it needs no direct entry-point call: `Doom::exitLevel()` is
  the real thing, so one script drives the genuine E1M1 → scoreboard → E1M2
  transition and **two tests read it differently** — `Sim/intermission` asserts the
  state machine and discards the frames, `Sim/intermissionFrames` holds them against
  the golden. That split is deliberate: a transition that stops happening is a
  different bug from a scoreboard that draws wrong, and only the second needs a
  golden to fail. The melts either side are warmed out unhashed, as the finale's
  entry wipe is; the 401 hashed tics are `drawIntermission`'s own output, including
  the last one, which draws *after* `endIntermission()` has unloaded.

  That last tic is where its first sanitizer run caught a real defect: `drawEL` read
  an `lnames` the unload had just cleared. Vanilla has the identical call order and
  survived it because `WI_unloadData` was `Z_ChangeTag(PU_CACHE)`, which left the
  memory readable. Fixed at `unloadIntermissionData`, and pinned twice.

  **The level clock is the only stat this harness can make non-zero**, and it is why
  the script spends 2,500 idle level tics before the exit. The player stands at
  E1M1's start, so kills, items and secrets all finish at 0 and their count-ups run
  without visibly rolling; the clock does not care what the player did. At 71 seconds
  against E1M1's 0:30 par, `sp_state` 8 counts both up three seconds a tic and
  `drawTime` draws a minutes digit. Ten tics — what the state test used before the
  golden existed — left the whole screen static but par, at 17 distinct frames out of
  401 rather than 30.

Each was demonstrated **sharp and non-redundant** when recorded: a one-palette-index
change to `WALLCOLORS` fails only `Sim/automap`, `TEXTSPEED` 3→4 fails only
`Sim/finale`, and moving `SP_STATSX` — the stats column's left edge — by one pixel
fails only `Sim/intermissionFrames`, each with the demo goldens green through it.
That matters — a golden recorded *after* a rewrite pins whatever the rewrite did, and
a golden that no plausible change would fail is worse than none, because it reads as
coverage.

The `-DPUREDOOM_BUILD_EACP_EXAMPLE=OFF` fast loop never builds the app target, so a
change there can break it with every test green. `EngineAccess.cpp` is the exception
and is covered — `SimTests` compiles it directly, see below — but `View.h`, the
shaders and the platform layer are not. Keep a second build directory with the app on
and treat its linking as a fourth gate — CI builds every row with the app on, so a
break there is caught on push, but not before it is pushed.

## `Tests/Port` covers the port's builders, and is why it exists

`EngineAccess.cpp` needs no GPU: it includes only the engine's headers and the
container vocabulary, and hands out plain data. So `Tests/CMakeLists.txt` compiles it
into `SimTests` — which makes an engine change that breaks it a build failure in the
ordinary suite, and lets `Engine::buildGeometry` and `Engine::buildAutomap` be driven
headlessly and their output inspected as data.

That coverage is not decorative. **Both port bugs found so far were invisible to
every other gate**, and for the same structural reason: the port re-implements the
engine's *decisions* as geometry, so the software renderer's frame goldens are green
whatever the port emits — they do not run a line of it.

- `Port/GeometryTests` grew out of the first Windows build's missing floors. It
  classifies triangles by their *vertices* rather than by texture id (a floor is the
  only horizontal triangle: walls are vertical quads and things are billboards), so
  it stays true through a rewrite of the emitter.

  `Port/spectresAreFuzzed` is the same test file's answer to the same problem one
  layer up: a spectre emitted as an ordinary sprite draws a perfectly solid demon on
  the GPU path and passes every other gate in the repository, the software renderer
  having fuzzed its own copy by hand in `drawFuzzColumn`. It spawns one into E1M1 —
  which holds none, so the counts move only for what was spawned — with an ordinary
  barrel as the control, and reads the split off the vertex counts. Demonstrated
  sharp: routing the spectre back to the textured runs fails it and nothing else.
- `Port/AutomapTests` grew out of the second, which is worth stating in full because
  it is the general hazard in its purest form. The map's transform read
  `((double) x1 - originX) * scale` with `x1` a raw `int` `fixed_t`. When `fixed_t`
  became a strong type, the sweep rewrote `(double) x1` as a whole-units conversion —
  correct in isolation, and it compiled clean — while `originX` beside it stayed in
  raw fixed-point. The two terms then disagreed by a factor of 65536, and the entire
  GPU automap collapsed to a point ninety pixels left of centre. That is exactly the
  lesson already recorded under **Read the warnings**, arriving without even a
  warning to ignore: *when a raw arithmetic type becomes a strong one, audit every
  site where the old type met a value of another kind, not only the ones that fail to
  compile.* Units are the ones that hide — nothing in the type system knows that one
  `double` is whole map units and the next is 65536ths of one. `Engine::Point` now
  says so in a comment at its declaration, and every `double` naming a map coordinate
  in that file is in whole units.

- `Port/WipeTests` is the third, and unlike the other two it was written before a
  bug rather than after one. The screen melt's composite is a *rule* the port and
  the engine both implement and neither shares — `doMelt` copies runs of rows into
  place as the columns move, and a fragment shader has to answer for one pixel with
  no memory of the last frame. `Port/meltCompositesLikeTheEngine` recomposites from
  what `Engine::buildWipe` and `Engine::wipeIncoming` hand over and holds it against
  `screens[0]`, every tic of a real melt, reached by loading E1M1 (a level load
  wipes exactly as any transition does).

  Its three vacuity guards are the interesting part: a melt between two *identical*
  screens composites correctly under any rule at all, so the test also asserts that
  the melt ran its full length, that the seam spent most of it inside the frame,
  and that the two screens differ over a quarter of it throughout. Demonstrated
  sharp three ways — the seam off by one (320 pixels disagree), the two screens
  swapped (63,878), and the negative-offset clamp dropped from `buildWipe`
  (37,513).

All three were demonstrated **sharp**, the same bar the frame goldens are held to,
and one of them failed the bar first: an earlier `automapSpansTheFrame` measured the
bounding box of the *whole* emitted map, which the arrow and the crosshair — drawn
from the camera and the frame, not from the map — held open on their own. It passed
with the bug reinstated. Measuring the walls alone fails by four orders of magnitude.
`Sim/automap`, the engine's own golden, passes with the bug in either way, which is
the non-redundancy demonstrated rather than assumed.

## `Sim/OwnershipTests.cpp` is the only test that can see a leak

The goldens hash the world and the picture, so memory that is never given back
changes nothing they measure until the process runs out. It installs a counting
`malloc`/`free` pair on `Doom::host()` and asserts that live blocks after
`resetEngine()` fall back to the post-boot figure — which is how the level pool's
missing destructor was found.

## The WAD directory has its own golden

`Tests/Sim/WadTests.cpp` walks all 1,264 lumps of `doom1.wad` and hashes each one's
bytes as `W_CacheLumpNum` hands them over, against `Tests/Goldens/doom1.lumps`. A
demo would notice a corrupt lump only as a desync at some tic with no explanation;
this names the lump.

## The primitive tests give locality

`Tests/Sim/PrimitiveTests.cpp` covers the arithmetic underneath the simulation. When
a demo desyncs at tic 48, these say *which primitive* stopped agreeing with itself.
Several pin things that look like bugs and are not — see rule 4 in `CLAUDE.md` —
and two more deserve their own note:

- **DOOM reads past the end of a lump — tutti-frutti — and it is preserved, not
  fixed.** A wall texture shorter than the column it fills makes the renderer draw
  whatever memory follows the patch. `WadFile::data` gives each lump a **256-byte**
  zero tail, so the over-read still happens but draws a deterministic zero
  everywhere. Do not "fix" the over-read in the renderer.

  **It was 64, and 64 was not enough — this is the worked example of why a bound
  should be read off the code rather than sampled.** `drawColumn` indexes `dc_source`
  with `frac.toInt() & 127`, so 128 is reachable *by inspection*, and
  `drawTranslatedColumn` does not mask at all (255). The measurement had been taken
  on macOS, where the bytes past the tail happened to be zero anyway — so the frame
  goldens recorded there were **correct**; they simply could not distinguish the
  guard from the allocator's luck. On Windows arm64 the same over-read found non-zero
  heap. Raising the tail to 256 made every test pass on both Windows toolchains
  **with no golden re-recorded**, which is the proof.

- **There are four side tests and they are four different formulae.** Three are in
  `Sim/MapGeometry.h` — `pointOnLineSide` shifts one factor of the cross product by
  `FRACBITS` and has no fast path; `pointOnDivlineSide` shifts *both* by 8 and has a
  sign-bit fast path; `pointOnPartitionSide` takes one of each (shift by `FRACBITS`,
  *and* the fast path) and is what the BSP descends by. The fourth, `Sim/Sight.cpp`'s
  `divlineSide`, returns 2 for "on" and multiplies as plain ints — and compares `x`
  against `origin.y` in one branch, which is vanilla's own typo and load-bearing.

  They answer the same for a point clearly off the line but not identically at the
  margins, and the collision/BSP/sight code depends on the specific one it calls.
  Merging any two desyncs the demos.

  What *was* merged, safely, is the pair that were already character-for-character
  identical: `R_PointOnSide` and `R_PointOnSegSide` were the same arithmetic over a
  node's partition and a seg's two endpoints. `Render/Main.cpp` keeps both names —
  they are the two ways of naming the line — and both forward to
  `pointOnPartitionSide`. Establish byte-identity before doing that again; three of
  the four look mergeable and are not.

Those are spot-checks, which is the right shape for a property and the wrong shape
for a transcription. So the tables are *also* checksummed whole — `finesine`,
`finetangent`, `tantoangle`, `rndtable`, `states[]` and `mobjinfo[]`, every entry. A
spot-check would happily pass over one mistyped digit in the middle of 16,000
numbers. A failure prints the new checksum, so you can see what you did and decide
whether you meant it. (`states[]` is hashed without its `action` pointer, which is a
function address and differs between builds.)

## Windows, and the four bugs it found

The engine builds and passes on **Windows arm64** under both **clang-cl** and
**MSVC**, in `Debug` and `Release`. Getting there was not a portability exercise: the
platform surfaced three genuine defects that macOS and Linux had been absorbing, and
**none was visible to any gate here**, because the goldens hash the world and the
picture and all three were correct right up until the heap gave out.

A fourth arrived later and is kept in its own section below, because it is a
different *kind* of defect and it walked through one more gate than these three
did — including the sanitizer this section recommends for exactly this situation.

- **A one-byte heap overflow, every boot.** `IdentifyVersion` sized seven WAD search
  paths by hand with the basename length written as a literal — and `"doomu.wad"` is
  nine characters counted as eight. On macOS the block's padding absorbed it; on
  Windows arm64 it corrupted the following block and demo1 and demo3 **segfaulted**.
  The literals are gone — `joinWadPath` measures the string it is about to write.
- **The tutti-frutti guard was too small** (above).
- **Three one-past-the-end `&arr[N]` subscripts** and one deliberate out-of-bounds
  write, all tripping MSVC's debug STL.

Two lessons generalise past Windows: **`Debug` and `Release` fail differently, and
`Debug` fails worse** (the debug CRT reports through a *modal dialog*, which under
ctest reaches no desktop, so the binary stops with no output, no exit code and no CPU
— flat CPU is the tell; `Tests/TestMain.cpp` now routes those reports to stderr); and
**run AddressSanitizer when a golden moves for no reason** (it found the overflow
immediately, with a stack, after an afternoon of reasoning had not). On Windows arm64
the LLVM toolchain ships no ASan runtime, but MSVC's does — build with
`cl /fsanitize=address` and `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL`.

`_WIN32` is the macro to test, never bare `WIN32`. `WIN32` is not a compiler macro at
all — it arrives from the Windows SDK or from a build system that adds `-DWIN32`,
which CMake happens to do for MSVC-style drivers.

## The fourth one: a lifetime bug, and what it walked through

**`Doom::host()` was being destroyed before the `Engine` whose destructor calls
it.** `Thinker::operator delete` goes through `host().free`, the `Engine` owns
every `Thinker`, and both were function-local statics — destroyed in reverse order
of construction, with the `Engine` constructed *first*. So every thinker in the
level was freed through a `std::function` whose lifetime had ended. `Host.cpp` now
never destroys it, and says at the site why an ordering fix would have been the
weaker answer.

The bug itself is ordinary. **How long it survived is the part to learn from: it
walked through four gates, each for a different reason, and one of them is the
tool this section tells you to reach for.**

- **The goldens could not see it.** They hash the world and the picture, and both
  were correct right up until `main` returned. Same blind spot as the three above,
  a different mechanism.
- **macOS could not see it.** The storage is still mapped and libc++ leaves the
  bytes alone, so the dead `std::function` still had a valid target and the call
  landed. It is UB that works.
- **AddressSanitizer could not see it** — and this is the one worth writing down,
  because the advice directly above is *"run AddressSanitizer when a golden moves
  for no reason."* That advice is still right; it is just not sufficient. **A
  lifetime violation is not a range violation.** Nothing read out of bounds, the
  object's storage was never unmapped, and all 120 tests passed clean under ASan
  with the bug live. When ASan comes back green and the failure is real, stop
  looking for a bad *index* and start looking at a bad *order* — of construction,
  of destruction, of who outlives whom.
- **CI saw it and nobody read it.** It had been failing every push for six days.

Three things about the *shape* of the failure did the actual work, and all three
generalise:

- **`0xC0000409` is not only a stack overrun.** `STATUS_STACK_BUFFER_OVERRUN` is
  also what the UCRT's `abort()` raises, which is where an unhandled
  `bad_function_call` ends up. Reading it as its name cost the first pass of the
  search, spent looking for a fixed-size buffer in the boot path.
- **The durations said "at exit".** Every crashing test ran for as long as its work
  takes — `Sim/demo1` for its full 1.65s replay, `Sim/wadDirectory` for 0.20s — and
  then died with no output, because `abort()` does not flush. A crash *at boot*
  would have taken the same few milliseconds in every case. That one reading turned
  the search around.
- **The survivors named the cause.** Of everything in `SimTests`, exactly
  `Port/genmidiRejectsRubbish` and `Port/oplRefusesABadBank` passed — the only two
  cases that never construct an `Engine`, and so never destroy one.
  `PrimitiveTests` is green for the same reason, and that had been read for days as
  "it boots nothing" without anyone asking what that implied. **When a suite fails
  in bulk, the passing tests carry more information than the failing ones.**

## Read the warnings — they are a fifth gate

The engine builds under `-Wall -Wextra -Wpedantic` with **zero warnings**. **Anything
at all is a regression.** That zero is measured on Apple Clang (`Debug` and
`Release`) and Windows arm64 with both clang-cl and MSVC — the configurations CI
builds. Real GCC and Ubuntu's gcc/clang are no longer a gate here (CI's matrix is
macOS and Windows only, and the local macOS GCC build is retired); `-Werror` waits on
that Linux work.

On Clang the zero includes **`-Wshorten-64-to-32`**, appended to `DOOM_WARNINGS_ON`.
The Xcode generator passes that flag on its own, which is how 15 `long`→`int`
narrowings sat visible in Xcode builds while every Ninja build read zero. Pinning it
makes the two generators agree on what zero means.

**The flags are chosen by the driver, not the compiler's name.** clang-cl's
`CMAKE_CXX_COMPILER_ID` is **`Clang`** with `CMAKE_CXX_COMPILER_FRONTEND_VARIANT`
**`MSVC`** — so selecting on the ID alone fed `-Wall` to an MSVC-style driver, where
**`-Wall` means `/Wall`, which clang implements as `-Weverything`**: ~44,000
warnings, and it silently dropped `-ffp-contract=off`, so the determinism the goldens
rest on was *not* in force on the one Windows toolchain most likely to contract. Ask
`CMAKE_CXX_COMPILER_FRONTEND_VARIANT`; clang-cl takes `/clang:-ffp-contract=off`.

**MSVC's `/W4` is not `-Wall -Wextra`, and six of its warnings are off on purpose**
(`/wd4244 /wd4267 /wd4459 /wd4457 /wd4702 /wd4805`). Each corresponds to a GCC/Clang
flag this project has deliberately not enabled, so leaving them on would make "zero
warnings" mean something different on each toolchain. 121 of the 136 were `C4244`,
DOOM's pervasive and load-bearing int→short/byte truncation. Raising that bar is a
real decision, and it should be taken for all compilers at once rather than arrived
at by accident on one.

**CI's five rows are five distinct configurations**, which they were not before: one
macOS universal build (AppleClang, `arm64;x86_64` — so the x86_64 half is compiled
though only the arm64 slice is run, the runner being Apple silicon and Rosetta not
installed on it), and Windows on **x64 and ARM64** under **both MSVC and clang-cl**.
All five are Ninja, `Release`, every target built and all 121 tests run. The earlier
matrix had a `macos-latest × gcc` row that was the clang row run twice: on a macOS
runner bare `gcc`/`g++` resolve to `/usr/bin`, which is Apple Clang wearing the name.

**They run on every branch**, not only `master`, and that was bought with six days
of red CI: the port work sat on a branch for fifteen commits and was never once
built on Windows or Linux, while a crash in every test that boots the engine failed
`master` 21 runs running. A branch nobody builds is a branch whose author is
guessing. The duplicate run a PR would otherwise cause is collapsed by a
`concurrency` group keyed on the branch name — which also cancels any run a newer
push has superseded, and at five configurations that is most of what would
otherwise be wasted.

Two Windows details the workflow depends on and states at its site: the MSVC command
line is set up by calling `vcvarsall.bat` (located through `vswhere`) and forwarding
`PATH`/`INCLUDE`/`LIB`/`LIBPATH` through `GITHUB_ENV`, since a step's environment
does not survive into the next; and clang-cl comes from the **standalone LLVM** on
the image rather than the Visual Studio generator's `ClangCL` toolset, which is a
separately installable VS component documented as present on the x64 image but not on
the ARM64 one.

The workflow has a **Report warning count** step that prints a per-configuration
count and fails on nothing.

Two things the first GCC build taught, neither visible from a Clang-only measurement:

- **A warning suppression is scoped to one compiler and spelled in its dialect**, so
  it fails silently in the direction that looks clean. Two generated tables carried
  `#pragma GCC diagnostic ignored "-Wwritable-strings"` — Clang's name for the flag.
  Clang went quiet; GCC did not recognise the option and then emitted **314** warnings
  the other compiler had never shown. Prefer fixing the type over naming the flag; if
  you must suppress, spell it per compiler and scope it tightly.
- **Nothing here is a C++20 module, but CMake scans for them anyway**, which puts
  `-fmodules-ts` on GCC's command line, makes `__has_feature(modules)` true, and
  leaves `rsize_t` undeclared in Apple's `<cstring>`. The root `CMakeLists.txt` sets
  `CMAKE_CXX_SCAN_FOR_MODULES OFF`.

**The goldens are compiler-independent**, checked rather than assumed: every test
passes built by GCC at `Release`. That is what `-ffp-contract=off` and the single
documented `double` in `fixedDivUnchecked` were supposed to buy. Also worth knowing: **CI
builds `Release` and the local instructions build `Debug`.** The goldens hold across
both, as they must, but run `Release` once before trusting a green `Debug` on
anything that touches optimisation-sensitive code.

This is not tidiness. The refactor's only real behaviour bug — `thintriangle_guy`,
the shape the automap draws every *thing* with, which silently collapsed to a point
when `fixed_t` became a strong type and `-.5 * FRACUNIT` started converting `-.5` to
`int` 0 — was named by the compiler in plain language in **every single build** and
went unread for months because 81 other warnings looked like scenery. The goldens
could not see it: the shape is drawn only under IDDT, which no demo and no test
script uses.

The general form: **when a raw arithmetic type becomes a strong one, the sites
needing an audit are not only the ones that fail to compile** — they are every site
where a *literal of another type* met the old one. Those compile, run, and warn in a
way that is easy to dismiss.

## Layers still to build

- **Scenario tests — started, not finished.** The pattern (load a level, place
  mobjs, run tics, assert) is live in `Tests/Sim/ScenarioTests.cpp`, with the probe
  surface it needs (`doomSimSpawnMobj`, `doomSimCheckPosition`, `doomSimTryMove`,
  `doomSimSetThingPosition`, `doomSimThingsInBlockOf`, …). Four cases run today.
  **Still uncovered**: `P_DamageMobj`, `P_CheckSight`, and the door and lift
  specials. Write them per-subsystem *as* you refactor it — they are how you get
  locality on code the demos only cover in aggregate.
- **Port-layer tests**: `View`'s tic/interpolation state machine is still not
  testable, because it lives inside a `GPU::GPUView` whose members construct GPU
  textures from `GPU::Device::shared()`. Extracting it into a plain GPU-free struct
  that `View` owns and delegates to is the prerequisite, and it is where the port's
  subtlest bugs have lived (the double-clock-read that drew frames a tic in the past,
  the five-tic input lag, mouse accumulate-and-flush).
