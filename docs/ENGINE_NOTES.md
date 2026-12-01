# Engine notes

The long form of `CLAUDE.md`'s layout, invariants and hazards: how `src/DOOM` is
organised, why each idiom is the shape it is, and what the engine expects of the
host driving it. `CLAUDE.md` keeps the one-line rules; the reasons live here.

## Layout in full

- `src/DOOM/` — **the engine, and the code we own.** Built as the `doom-engine`
  static library, which both the app and the tests link, so a change to the
  simulation reaches both and neither can run code the other is not.

  It is C++20. There is no C left anywhere in the repository, no flat layer, and
  no vanilla naming: `src/DOOM` holds exactly three files at top level —
  `DOOM.h` (the public interface an embedder includes, a plain C++ header in
  `namespace Doom`), `doomtype.h` (the `byte` foundation plus the enum helpers
  below), and `Containers.h` (the container vocabulary). Zero `.cpp` files.

  **The containers are unqualified `Doom::` names.** `Containers.h` mirrors
  eacp's own `<eacp/Core/Utils/Containers.h>` — it pulls in the four
  `ea_data_structures` headers and re-exports `Array`, `Vector`, `OwnedVector`,
  `OwningPointer` and `makeOwned` into `namespace Doom`, so a signature reads
  `Vector<T>&`. Include it rather than the individual headers.

  One carve-out. **`DOOM.h` stays standard-library-only** and spells its argument
  vector `std::vector` — an embedder should not need eacp's containers to call
  `initGame`. **There
  are no `extern` variables anywhere in the repository** — a grep for a bare
  `extern` (outside comments and `extern "C"` prose) comes back empty, and it
  should stay that way. What used to be an `extern` global is now either a member
  of an `Engine` state cluster reached through its accessor (`level().sectors`,
  `graphicsData().textures`, `automapView().m_origin`, `videoState().screens`,
  `wipeState().meltRunning`, …) or, for the generated/config data tables that stay
  defined in one `.cpp`, a free accessor function (`states()`, `mobjinfo()`,
  `finesine()`, `S_sfx()`, `defaults()`, …).

  **The nine subdirectories *are* the engine**, all real C++ in `namespace Doom`:

  | Directory | Files | What it is |
  |---|---|---|
  | `Sim/` | 69 | the whole playsim — `Movement`, `MapAction`, `Enemy`, `Player`, `Weapon`, `Sight`, `Interaction`, the specials' spawners/handlers, `Thinker`/`ThinkerList`, `Tick`, `Setup`, `SaveGame`, `Info`, plus `Random`/`Level`/`MapGeometry` |
  | `Thinkers/` | 18 | the nine things that act once a tic, one type per file — `Mobj` and the eight specials (`FireFlicker`, `LightFlash`, `Strobe`, `Glow`, `Plat`, `Door`, `Ceiling`, `FloorMove`), each carrying its own `tick()` |
  | `Game/` | 56 | game loop, netcode, config, args, sound dispatch, and most of the `Engine`'s state clusters |
  | `UI/` | 42 | menu, HUD, status bar, automap, intermission, finale, screen melt, cheats |
  | `Render/` | 38 | the software renderer, all eight units — `Main`, `BSP`, `Segs`, `Planes`, `Things`, `Draw`, `Data`, `Sky`, plus `Video`, and the `Drawers` drawer-selection cluster |
  | `Math/` | 12 | `Fixed`, `Angle`, `Trig`, `BBox`, `Vec` (`Vec2`/`Vec3`/`Vec2i`), `Swap` |
  | `Host/` | 12 | the platform boundary — `Video`, `System`, `Sound`, `Net`, `Api`, `Host` |
  | `Wad/` | 3 | `WadFile` |
  | `Engine/` | 2 | `Engine`, the composition root |

  `src/DOOM/CMakeLists.txt` still splits compile flags between a "vanilla" bucket
  and a "rewritten" one. That split has finished moving — the vanilla glob matches
  two top-level headers and no translation unit at all — so everything compiled is
  under the strict flags. Keep the machinery; it costs nothing and documents the
  rule.

- `examples/EACP/` — the eacp port. `Main.cpp` boots the engine, `View.h` is the
  eacp platform layer and GPU renderer, `Audio.h/.cpp`, `Genmidi.h/.cpp` and
  `OplPlayer.h/.cpp` are the sound device and the music synth (the three files here
  that need no GPU besides `EngineAccess`, and are compiled into the test binary for
  it), and `EngineAccess.h/.cpp` is the snapshot interface to engine internals. `EngineAccess.cpp` is an ordinary translation unit
  that includes the engine's headers; nothing DOOM-typed leaks out through the `.h`,
  and the renderer never sees a `fixed_t`.

  **It is `namespace PureDoom::Engine`, and it is ordinary C++** — `Engine::camera`,
  `Engine::buildGeometry`, `Engine::hudSprites`, not the `eacpDoom*` free functions
  and `typedef struct`s it began as. Read the name as "ask the engine"; it is this
  port's *view* of the engine, and has nothing to do with `Doom::Engine`, the
  engine's own composition root, which is always spelled with its namespace. The
  vocabulary is the rest of the repository's: `Vector`/`Array` (re-exported into
  `namespace PureDoom` by `EngineAccess.h`, the way `src/DOOM/Containers.h` does it),
  `bool` where a `bool` is meant, references where null is not a value, and
  `std::span` for the out-parameters — eacp has no span, and a view onto a caller's
  buffer is the one thing the EA containers do not spell.

  Two carve-outs, both forced by eacp rather than chosen. The **vertex layouts**
  (`WorldVertex`, `AutomapVertex`) hold `std::array<float, N>`, because
  `GPU::ShaderValueOf` — which is what turns `vertexInput(&WorldVertex::position)`
  into a `Float3` — is specialised for `std::array<float, N>` and raw `float[N]` and
  for nothing else. And the shader uniforms are assigned `std::array` for the same
  reason.

  The nine shaders share `DoomShader.h`, which holds all three bases: `DoomShader`
  resolves a palette index the way the software renderer does (index → COLORMAP row
  → palette) or writes the index out unresolved (`setIndexFragment`, which is what
  the world target holds); `ScreenQuadShader` adds the screen-space quad the
  full-frame passes draw; and `WorldViewShader` adds the camera and the projection,
  shared by the two shaders that draw off the world's vertex buffer — the surfaces,
  and the spectres' silhouettes marked over them, which have to agree to the pixel.
  Every shader is the difference from those, and nothing else.
- **There is no WAD in the repository.** The shareware `doom1.wad` is fetched
  through eacp's `OnlineResource` on first launch (`examples/EACP/Iwad.h`, see
  `docs/BUILD.md`) and kept under the app's support directory.

Upstream's SDL reference port used to live in `examples/SDL` and was the best worked
example of how the engine expects to be driven. It was deleted with the single
header; what it knew is written down under **What the engine expects of its host**
below. `git log -- examples/SDL` still has it.

## The `Engine` is the composition root

`Engine/Engine.h` aggregates ~83 state clusters reached through free accessors
into the one `engine()` instance — `randomness()`/`wad()`/`level()`, the
renderer's (`viewPoint`, `graphicsData`, `drawState`, `spriteState`, …), the UI's
(`menuState`, `automapView`, `hudState`, `statusBarState`, `wipeState`, …) and the
game's (`gameSession`, `playerState`, `demoState`, `netState`, …). `doomstat.h`,
`r_state.h` and `p_local.h` do not exist.

Readers reach a cluster through its owner, hoisting a local reference once per
function (`auto& draw = drawState();`) rather than calling the out-of-line accessor
per access, which matters in the per-pixel drawers. The `Engine` is **constructed**,
not booted; `Engine/resetEngineMakesAFreshInstance` proves it.

**The host callbacks live on `Doom::host()`**, a deliberately separate immortal
singleton that must *not* be reset with a fresh Engine. The `doom_print` /
`doom_malloc` / … reference-aliases that used to stand in front of them are gone;
call sites reach the members directly (`host().print(...)`, `host().malloc(...)`),
and `doom_flags` moved onto the same singleton as `host().flags`. The members are
`std::function`s constructed with working defaults (stdio, `gettimeofday`,
`eacp::getEnv` — `Host/Host.cpp`); an embedder overrides them by assigning
`Doom::host().print = …` directly. String-shaped hooks take `std::string_view`
(`getenv` returns `std::optional<std::string>`).

**The loose pointer-and-count views are gone.** `vertexes`/`numsegs`/`sectors`/…
were views onto `Doom::Level` refreshed by each loader; readers index the vectors
directly now (`level().sectors[i]`, `level().segs.size()`), so a count cannot drift
from the thing it counts and the view cannot go stale. The same happened to
`GraphicsData`'s (`textures`/`sprites`/`textureheight`/… are `graphicsData()`
members) and `Math/Trig`'s (`finesine`/`finecosine`/… are `finesine()`-style
accessors over tables now file-local to `Trig.cpp`). The **drawer function
pointers** are gone too: `colfunc`/`spanfunc`/`fuzzcolfunc`/… were raw
`void(*)()` globals and are now `std::function` members of the `Drawers` cluster
(`Render/Drawers.h`), reached as `drawers().column()` / `drawers().span()` — the
per-column indirection was measured and the demo suite's wall clock did not move.
The automap's vector shapes and the melt's state are deliberate exported
carve-outs (`UI/AutomapTypes.h`, `UI/Wipe.h`, both including their state clusters)
that the eacp compositor reads through accessors (`mapShapes()`, `automapView()`,
`wipeState()`). Being exported does not mean being at `::` scope: everything
`UI/AutomapTypes.h` declares — the `MapLine` shapes, the colour indices, the line
counts — is in `namespace Doom`, and `examples/EACP` qualifies them.

Three constraints died with the single header and the code may rely on their
absence: **two files may share a file-scope name**, a source file may include a
system header, and the header include graph need not be acyclic.

## Enums are all scoped

**Every enum in the repository is an `enum class` with PascalCase enumerators.**
A grep for a raw `enum` comes back empty, and it should stay that way.

`doomtype.h` carries the two helper families the conversion rests on:

```cpp
template <typename E> requires std::is_enum_v<E>
constexpr int toIndex(E value);              // the integer an enum value names

constexpr int  flagBits(E...);               // OR several flags together
constexpr bool hasFlag(int bits, E...);      // ANY-of test
constexpr int  withFlags(int bits, E...);    // set
constexpr int  withoutFlags(int bits, E...); // clear
constexpr int  toggledFlags(int bits, E...); // ^
```

Five things to know before touching them:

- **They are functions, not operator overloads, deliberately.** Overloading `&`
  and `|` would make enum-to-int implicit again, which is the thing `enum class`
  is here to prevent. A named call says at each site that a bit operation is
  happening. `hasFlag` is an ANY-of test, which is what `bits & MASK` meant at
  every call site here.

- **The flag *words* stay plain `int`.** `Mobj` and `MobjInfo` are memcpy'd whole
  by the savegame, `Ticcmd::buttons` goes onto the wire, and `mobjinfo[]` composes
  flag sets at compile time. The enum types the individual flags; the helpers
  spell the combination. `flagBits` is variadic over *heterogeneous* enums, which
  is what lets `cmd.buttons = flagBits(ButtonCode::Special, SpecialCommand::Pause)`
  read naturally — those two occupy different bits of the same byte.

- **`toIndex`'s enum constraint is load-bearing.** Wrapping a non-enum is a hard
  error, which makes a mechanical sweep self-checking. It is what caught
  `givePower`'s `int /*PowerType*/ power` and `setPsprite`'s `int position`, both
  of which had been carrying their real type in a comment.

- **Not everything that was an `enum` became an `enum class`.** Where nothing ever
  *holds* the type and the names are only ever positions or magnitudes, they are
  `constexpr int`: `PowerDuration`'s tic counts (assigned into `powers[]` and
  counted down), `Math/BBox.h`'s `boxTop`..`boxRight` (they only subscript a raw
  `fixed_t[4]`), `Wad/MapFormat.h`'s `mapLumpLabel`..`mapLumpBlockmap` (only ever
  added to a lump number), and the mask/shift members prised out of the flag enums
  — `mobjTranslationMask`/`Shift`, `buttonSpecialMask`, `buttonWeaponMask`/`Shift`,
  `buttonSaveMask`/`Shift`. The test is whether a variable, parameter or field ever
  has the type. If none does, it is a set of constants, not a type.

  The converse also holds, and the compiler tells you which: `UI/Menu.cpp`'s
  fourteen menu-item enums went to `constexpr` first and raised
  `-Wunused-const-variable` for every item no menu indexes by name. Enumerators do
  not warn when unused, and that is the evidence a closed enumeration was the right
  shape.

- **`ButtonCode` is split in two.** Vanilla's single enum hid that `BT_*` and
  `BTS_*` are different vocabularies for the same byte — `BTS_PAUSE` and
  `BT_ATTACK` are both bit 0, and which applies depends on whether `BT_SPECIAL` is
  set. They are `ButtonCode` and `SpecialCommand`.

**Switches over a small enum list their cases**, with no `default:`, so `-Wswitch`
is what notices a new enumerator. Where a `default:` survives it is for one of
three reasons, all legitimate: the switch is over a plain `int` (`line.special`,
`gamemap`, a keypress); it is over one of the generated-table enums, where listing
968 `StateNum`s would be worse than the default; or it decodes a byte read from a
savegame, where the default is the corrupt-file error path.

Two hazards when converting or extending an enum:

- **A `bool` explicitly cast to an enum compiles silently.** A sweep that rewrote
  `if (x->meleestate)` into a `!= StateNum::Null` comparison also caught *value*
  contexts, producing `static_cast<StateNum>(x->meleestate != StateNum::Null)` —
  which sent every melee-capable monster to state 1 and hung the playsim in an
  infinite `setMobjState` loop. Zero warnings. After any such rewrite, grep that
  the comparison never appears outside a conditional. The explicit cast you added
  for safety is exactly what silences the type system.
- **The generated tables are checksum-pinned**, which is what makes a 1,400-name
  rename safe: `Info/stateTableIsIntact` and `Info/mobjInfoTableIsIntact` mix the
  enum fields as their integer values, so the checksums are unchanged by scoping
  and still pin the transcription.

## One `namespace Doom` per file, and the engine never qualifies itself

**Every file that opens `namespace Doom` opens it exactly once**, and **no engine
file writes `Doom::`**. Both are greppable invariants, and they are the same
invariant: a `Doom::` inside the engine only ever appeared because the declaration
had been left at `::` scope, so the prefix was *required* rather than redundant.
There were 170 namespace blocks across 37 files (`Sim/MapTypes.h` had 11,
`Wad/MapFormat.h` 18, `Game/StringsEnglish.h` 23) and 158 `Doom::` occurrences, and
**not one of the 158 was redundant** — the reopening and the prefix were two
symptoms of one cause.

The blocks were split so that *comments* could sit between them, which is what a
mechanical namespace-wrapping sweep leaves behind. Merging them is not cosmetic:
while a file is in pieces there is no single place a declaration belongs, so the
next one lands at `::` scope and needs a prefix again.

Four things to know before touching this:

- **`using namespace Doom;` is gone from every file** (it was in `Sim/Info.cpp`,
  `Sim/Items.cpp` and `Game/SoundData.cpp`, each so a verbatim 1993 table could name
  `MF_*`/`S_*`/`SPR_*` unqualified while sitting at `::` scope). The tables are
  inside the namespace now and name those enumerators directly. **A namespace-block
  scanner must exclude `using namespace Doom`** — matching it makes the *next* `{`,
  which is a table's opening brace, look like the namespace's, and the merge then
  eats the table's closing `};`. That mis-parse silently corrupted exactly those
  three files, and it is the reason to run the scanner's own output past a build
  rather than trusting it.
- **What deliberately stays at `::` scope**, and it is a short list: `doomtype.h`'s
  `byte`, `Host/Platform.h`'s `doom_abs`/`doom_memset`/`doom_memcpy` (the memory
  primitives), `Game/Args.h`'s `myargv()`/`myargCount()`, `Host/Sound.h`'s
  `mixbuffer()`, and the `#define`s that cannot leave the preprocessor. Everything
  else is in the namespace.
- **A `#define` hoisted out of a merged block must take its comment with it.** Three
  files (`Game/Strings.h`, `Game/StringsEnglish.h`, `Game/GameDefs.h`) keep macros
  whose whole justification is a comment explaining why they cannot become
  `constexpr`; moving the macro and stranding the rationale is how that comment stops
  being read. An `#include` between two blocks is the harder case and must be hoisted
  above the first block, never swallowed into the namespace.
- **The prefix moves outward, not away.** `Tests/` and `examples/EACP/` are outside
  `namespace Doom` and now qualify what they previously got for free — the automap's
  colour constants, `NUMPLYRLINES`, `FRACUNIT`/`FixedMul`/`FixedDiv`,
  `defaults()`/`numdefaults()`. That is the correct direction: the engine reads
  cleanly and its consumers say whose names they are using. `Math/FixedPoint.h`
  carried a comment asserting the opposite ("deliberately at `::` scope" so the tests
  could read `FRACUNIT` bare); letting a *test's* convenience decide an engine
  header's scope is the tail wagging the dog, and that comment is gone.

Two things this sweep found, both of which the goldens could not have: six files
carried a `// Global-scope data that was X.cpp. It stays at :: scope because these
are the vanilla names other translation units (and the eacp port) still link
against.` banner over a section that was **entirely comments** — every declaration
had migrated to the `Engine` long before, so the banner asserted a rule that
governed nothing, and `UI/Hud.cpp`'s identical banner was what justified keeping
three live tables outside the namespace (nothing outside the engine reads any of
them). And nine `nullptr` pointer globals in `Render/Data.cpp`, `Render/Things.cpp`
and `Render/Draw.cpp` were **dead** — vestiges of the view-removal sweep, each
survived by a same-named `GraphicsData`/`DrawState` member, each still carrying a
comment describing how `initTextures` refreshed it. Deleting them is
compiler-verified: a reader would have become an undeclared identifier.

## Types, containers and idiom

**The vanilla types and function names are gone.** All 107 types are PascalCase in
`namespace Doom` (`mobj_t`→`Mobj`, `line_t`→`Line`, `player_t`→`Player`, …), and
every call site calls the namespaced function (`drawPlanes`, `tryMove`,
`displayFrame`, `fatalError`, `cacheLumpNum`). No prefixed
spelling survives; do not go looking for one. The state-action adapter layer is
gone: `Sim/Info.cpp`'s `states[]` used to store every action through one
type-erased `void(*)(void*)` and a `Sim/Actions.{h,cpp}` forwarding shim, and now
`State::action` (`Sim/ActionFunc.h`) carries **two typed function pointers** — a
`void(*)(Mobj&)` and a `void(*)(Player&, PspDef&)`, only one set per state — so the
table names the real playsim/weapon functions directly with no cast on the call
path.

**`Fixed` and `Angle` are the strong types, spelled by their own names
everywhere.** The `using fixed_t = Doom::Fixed;` / `using angle_t = Doom::Angle;`
aliases that used to stand in for them are retired — a grep for `fixed_t`/`angle_t`
finds only the comments recording that they are gone. `FixedMul`/`FixedDiv` survive
as thin operator wrappers for readability.

### Points are `Vec2` / `Vec3` / `Vec2i`, not loose pairs

`Math/Vec.h` holds all three: `Vec2` (two `Fixed`, the map plane), `Vec3` (three,
with `.xy()` and `setXY` — the playsim is mostly two-dimensional and z is carried
along), and `Vec2i` (two `int`, a screen pixel). **`Vertex` and `MapPoint` are
aliases of `Vec2`**, which is what lets `line.pointSide(*seg.v1)` take an endpoint
straight from the map. A `Mobj` holds `pos` and `mom`; a `Line` holds `delta`; a
`Node` holds a whole `DivLine partition`, so the cast vanilla used to reach it with
has nothing left to do.

**They are aggregates and must stay aggregates.** Every site builds one with
`{x, y}` and the savegame still `memcpy`s a whole `Mobj`, so a user-declared
constructor would break both at once.

What deliberately stays a loose pair, and why — the rule is whether the two numbers
are one *quantity*:

| Stays loose | Why |
|---|---|
| `Wad/MapFormat.h`'s `short x, y` | `reinterpret_cast` onto raw WAD lump bytes |
| `Blockmap::contains`/`index`, `forEach*InBlock` | `bx`/`by` are loop counters over a cell *range* derived from a box's four edges, not a point. `blockOf(Vec2)` exists for the sites that do convert a point |
| `VisSprite::gz`/`gzt` | the two ends of a vertical extent, not `gpos`'s third component |
| `DOOM.h`'s `mouseMove(int, int)` | the embedder's public interface; the pair is a delta an untyped caller supplies |

`DegenMobj` must keep `pos` at the same offset as `Mobj`'s — the sound code casts
one to the other. That is not a `static_assert` (both are polymorphic, so `offsetof`
would draw `-Winvalid-offsetof`); `Tests/Sim/StateClusterTests.cpp` puts the actual
cast through its paces instead, and inserting a field before `pos` fails it.

**`doom_boolean` is gone**; a boolean is a `bool`. Four declarations **stay `int`**
on purpose, each saying so at its site, because each is storage that only *looks*
like a flag: `Render/Data.cpp`'s `MapTexture::masked` (overlaid on raw `TEXTURE1`
bytes), `Game/GameSession.h`'s `deathmatch` (tri-state: 0 coop, 1 deathmatch, 2
altdeath), `Sim/Specials.cpp`'s `AnimDef::istexture` (its table ends on a `-1`
sentinel that would read as `true`), and `Host/Net.cpp`'s `trueval` (its address
goes to `ioctl(FIONBIO)`, which reads a whole word back through it).

### `Array<T, N>` — five things that bite

The fixed-size C arrays are `Array<T, N>`. **19 are deliberately still raw**, and
the distinction is by *struct*, not by file:

| Still raw | Why |
|---|---|
| `Wad/MapFormat.h`'s 8 structs | `reinterpret_cast` onto raw WAD lump bytes |
| `Render/RenderTypes.h`'s `Patch::columnofs` | the same — and a *flexible* array, declared `[8]` but indexed to `[width]`, with pixel data starting at `&columnofs[width]` |
| `Game/PlayerTypes.h`'s 9 | `Player` is `memcpy`'d whole by `Sim/SaveGame.cpp`; `IntermissionStart`/`IntermissionPlayer` are `memcpy`'d to the `-statcopy` address |
| `Game/NetTypes.h`'s `NetPacket::cmds` | packed onto the wire, checksummed through a `reinterpret_cast<unsigned*>` |

- **`EA::Array` value-initializes; a raw C array does not.** Its sole member is
  `ContainerType container {}`, so `EA::Array<char, N> x;` zeroes where
  `char x[N];` left garbage. "I left the `= {}` off, so nothing changed" is false.
- **It adds no storage**, so it is layout- and size-identical to the raw array —
  an implementation fact about eacp, not a language guarantee. One place depends on
  it: **`VisPlane::top`/`bottom` are indexed out of bounds on purpose**,
  `Render/Planes.cpp` writing a `0xff` sentinel at `[minx - 1]` and `[maxx + 1]` so
  the span loop needs no bounds test. That is what `pad1`..`pad4` are for, and
  `RenderTypes.h` pins it with a `static_assert`.
- **`EA::Array` does not decay to `T*`.** Sites using the bare array as a pointer
  need `.data()`; `&arr[i]` is fine. The pointer-*difference* idiom is the one that
  hides — `player - players_.players` computes a player index in four places.
- **`&arr[N]` — the one-past-the-end pointer — is the exception, and no compiler
  catches it.** On a raw C array it is the ordinary way to write an end pointer; on
  `EA::Array` it is `std::array::operator[]` out of range, and **MSVC's debug STL
  asserts on it** — a *runtime* failure, in `Debug` only, on one toolchain, in code
  that runs correctly everywhere else. Use `.data() + N`. Its cousin is the
  deliberate out-of-bounds subscript (the `VisPlane` sentinel above), which needs
  `.data()` for the same reason.
  `grep -nE '&[A-Za-z_.>-]+\[[A-Za-z_:]*(max|MAX|NUM)'` finds the family.
- **`EA::Array<char, N>` is not an aggregate**, so a bare string literal in a table
  stops binding. Verify any bulk string change by extracting every literal before
  and after and diffing them.

**What must not become a `Vector`.** An `Array` earns a `Vector` only when its
length is *data* — decided by the WAD or the map — so the cap, the companion count
and any terminator collapse into `size()`. The renderer's pools look like the same
shape and are not:

| Stays `Array` | Why a `Vector` breaks it |
|---|---|
| `PlaneScratch::visplanes`/`openings`, `BSPScratch::drawsegs`, `SpriteState::vissprites`, `SolidSegs::solidsegs`, `Clip::intercepts` | each hands out **interior pointers** that outlive the statement — `openings` worst of all, storing a *biased* pointer (`lastopening - start`) inside a `DrawSeg` |
| anything `memcpy`'d or `memset` with `sizeof(container)` | `sizeof` silently becomes the vector's three pointers, and **no compiler warns** |
| `VisPlane::top`/`bottom` | the deliberate out-of-bounds sentinel writes |
| ring buffers (`events`, `itemrespawnque`, `bodyque`, `chatchars`) | head/tail are wrap cursors, not a live count |
| slot-indexed tables (`activeplats`, `activeceilings`, `buttonlist`) | the save game archives **by slot**; slot identity is the meaning |
| `StatusBarWidgets`' arrays | the STlib widgets hold `&w_arms[i]` |
| fixed domains (256 palette entries, `MAXPLAYERS`, 8 rotations, the trig tables) | the size is the domain, and several are type-punned |

Before converting one, `grep` the owning struct for `memcpy`, `memset`, `sizeof`,
`reinterpret_cast` and `&…[`, and ask whether any pointer into it outlives the
expression.

### The thinker list is an `OwnedVector<Thinker>`

Vanilla's `thinkercap` — the circular doubly linked list every mobj and moving-sector
special hangs on — is gone, and so is `LevelPool`, the *second* intrusive list that
owned the same blocks purely so a level reload could free them. `Sim/ThinkerList.h`
is `using ThinkerList = OwnedVector<Thinker>;` and it is both: it holds the order and
it holds the ownership. `Thinker::prev`/`next`, `addThinker(Thinker&)`, `levelAlloc`,
`levelFree`, `freeLevelAllocations`, `initThinkers`, `LevelChunk` and `LevelPool` all
went with them; allocation and registration are one call, `addThinker<T>()`
(`Sim/Tick.h`), and the level reset is `thinkerList().clear()`.

The list earned none of its linked-ness — nothing walked it backwards, and nothing
unlinked from the middle, removal being the lazy `removed` flag with the only unlink
at `runThinkers`' own cursor. **`OwnedVector` is `Vector<OwningPointer<T>>`, so the
elements never move**, which is the load-bearing fact: every `Mobj*` held elsewhere
(a `target`, `player->mo`, a sector's `soundtarget`/`specialdata`, the
`activeplats`/`activeceilings` slots, the blockmap and sector links) survives an
append. A by-value `Vector<Thinker>` could not exist, and that distinction is what
the old "a container is not available at any price" note in `REFACTOR.md` missed.

Five things to respect:

- **`runThinkers` iterates by index, re-reading `size()`.** A `tick()` spawns
  thinkers, which append here, and vanilla ran those in the *same* tic; an index loop
  reproduces that exactly. A range-for or cached iterator does not, and the append
  reallocates the buffer under it.
- **Erase at the cursor with `removeAt`** — an order-preserving `erase`. Never
  swap-and-pop: the order *is* the simulation, and the demo goldens fail on the tic.
- **Never bind a reference into the vector's buffer across a `tick()`.** `*thinkers[i]`
  is safe because it is the object, not the slot. `thinkers[i]` is not.
- **A walk that mutates must be by index too.** `Line::teleport` spawns fog mid-walk
  and only survives a range-for because every such path `return`s first; it is written
  as an index loop so that stays true. The read-only walks (`Enemy`, `SaveGame`,
  `Render/Data`, the port, `SimProbe`) are plain range-fors over `OwningPointer<Thinker>&`.
- **`Thinker` declares its own `operator new`/`operator delete` over
  `host().malloc`/`free`,** because `DOOM.h` lets an embedder replace those and
  `Tests/Sim/OwnershipTests.cpp` counts blocks through exactly that pair. A plain
  `new Mobj` compiles and runs and makes the leak test measure nothing.

`Thinker` is abstract (`tick()` is pure) — the sentinel head was the only thing that
needed a concrete base. That promptly caught `DegenMobj`, a sector's sound origin,
which inherits `Thinker` only so its `pos` sits at `Mobj::pos`'s offset and is the one
`Thinker` never *in* the list; its `tick()` is empty and never called.

### There is no thinker type tag

`ThinkerKind` — the `enum class` that replaced vanilla's function-pointer identity
test — is gone too, and the reason generalises past this hierarchy. **A discriminator
plus a cast is two independent statements of one type, and no compiler checks either
against the other.** `kind() == ThinkerKind::Ceiling` sitting next to
`archiveSectorThinker<Ceiling>` compiles just as happily with the wrong type in the
second half. The tag was also answering two unrelated questions:

| Question | Asked by | Now |
|---|---|---|
| "is this a `Mobj`?" | `Sim/Enemy` ×4, `Sim/Teleport`, `Render/Data`, `Sim/SaveGame` ×2, `examples/EACP`, `Tests/SimProbe` | `virtual Mobj* asMobj()` on `Thinker`, `return this` in `Mobj`, overridden nowhere else. It hands back the *typed pointer*, so a caller cannot test one type and cast to another |
| "which special is this?" | `Sim/SaveGame`'s `archiveSpecials`, once per save | `dynamic_cast`, via `archiveSpecialIfType<T>` |

`asMobj()` is a plain virtual rather than a `dynamic_cast` because it is genuinely
hot: `Engine::emitSprites` asks it of every thinker on every frame, and `SimProbe`
hashes through it every tic. `archiveSpecials` is the opposite — once per save — and
is the only place that needs the *static* type, to size the record it `memcpy`s. What
stays paired there is a type and its **wire tag** (`SpecialClass::Ceiling`), and that
pairing is the file format; it cannot be derived from anything.

**Its coverage is partial, and measured.** `Sim/saveLoadPreservesTheWorld` fails if the
`LightFlash`/`Strobe`/`Glow` branches go (E1M1 spawns those at load) and passes with
`Ceiling`, `Door`, `Floor` or `Plat` deleted — nothing in the suite saves a game with a
door open or a lift moving. That gap predates the `dynamic_cast` and is unchanged by
it, but it is the sharpest remaining hole in `p_saveg`.

### Constants, and the guard/bound rule

**Every overflow guard must test the same constant that sizes the array**, not a
second one of equal value — otherwise raising the bound moves the array and leaves
the guard behind, silently and with no diagnostic. Fixed-size members are sized by
their own cluster's constant (`PlaneScratch::maxVisplanes`/`maxOpenings`,
`SpriteState::maxVisSprites`, `BSPScratch::maxDrawSegs`, `SolidSegs::maxSegs`,
`DrawTables::maxWidth`/`maxHeight`, `SwitchList::maxSwitches`,
`AnimatedSurfaces::maxAnims`/`maxLineAnims`, `AutomapView::numMarkPoints`,
`Clip::maxSpecialCross`). Do not add a second spelling of any of these. The
enum-derived counts follow the same rule: `numAmmo` is `toIndex(AmmoType::NumAmmo)`,
so a count and its enum cannot drift.

Where two constants must agree across a subsystem boundary, the fix is a
`static_assert`, not a third spelling and not a comment. `Game/Game.cpp`'s
`SAVESTRINGSIZE == menuSaveStringSize` and `Host/Host.cpp`'s `SeekOrigin` ↔
`SEEK_*` check are the worked examples — the latter pins an assumption vanilla
relied on silently, that DOOM's seek values match the C library's.

**The real category is "the guard and the array bound are not the same token"**,
which is wider than "a macro with a `constexpr` twin". `Sim/Mobj.cpp` bounded an
array sized `MAX_DM_STARTS` with a bare literal `10` — no second spelling existed,
so no grep for duplicate constants could have found it.

The constant *macros* are closed (629 → 240 across `src/DOOM`, of which 199 is
`Game/StringsFrench.h`, which no build compiles — so 41 in everything that
compiles). What remains is deliberate: the string families that cannot leave the
preprocessor because adjacent-literal concatenation happens at translation phase 6
(`PRESSKEY`, `DOSY`, `DEVDATA`, `DEVMAPS`), and the feature toggles read by
`#ifdef` (`RANGECHECK`, `Host/Platform.h`'s three, and the three `_CRT_*`/
`_WINSOCK_*` toggles that MSVC's own headers read — those three *look* unused to
any grep and are not).

**The dead-in-both-eras macros are gone** — 62 of them, deleted rather than
converted, which was always the choice on offer: converting one produces a
`[[maybe_unused]] constexpr`, an attribute whose only job is to silence the
diagnostic saying the thing is dead. Two things that sweep taught, both general:

- **The dead set is a fixed point, not one pass.** `ST_MAPWIDTH`'s only mention
  was inside `ST_MAPTITLEX`'s body, and `ST_MAPTITLEX` was itself dead; a second
  round found it. Iterate until a round adds nothing.
- **Deleting dead code can delete a live check with it.** `ST_NUMFACES` held the
  face count a third time, and `StatusBarGraphics.h` claimed a compile-time check
  against it — but that check had been a reference-to-array binding the alias sweep
  retired, silently, months earlier. `UI/Hud.h`'s `HU_FONTSIZE` against
  `HudFont::fontSize` was the same shape. Both are now `static_assert`s at
  `UI/StatusBar.cpp` and `UI/Hud.cpp`. When a comment claims a guard, check the
  guard is still there before trusting it — and prefer the `static_assert`, which
  cannot be retired by accident.

**A `constexpr` is implicitly parenthesized and several vanilla macro bodies are
not** (`PLAYERRADIUS 16 * FRACUNIT`), so equivalence is a fact to establish per
call site. What breaks is dividing by, or taking `.`/`->`/`[]` off, a bare macro.

The function-like macros are gone. One family survives on purpose: `Host/Net.cpp`'s
`ntohl`/`ntohs`/`htonl`/`htons` sit inside `#if defined(I_NET_ENABLED) &&
!defined(DOOM_APPLE)`, so **no build here compiles them** and no gate could check a
change to them.

### Strings

The C string layer is gone. `Host/Text.h` replaced it — `concat(parts...)`,
variadic `print(...)`/`printTo(handle, ...)`, variadic `fatalError(...)`
(`Host/System.h`), `hexString`, `toUpper`/`equalsIgnoreCase`, and
`parseInt`/`parseHex` (exact ports of `doom_atoi`/`doom_atox`, sign handling and
all — the goldens pin their no-sign behaviour). Lump-name composition
(`"STTNUM"+i`, `"WIMAP"+epsd`, `E?M?`) is `concat(...)` straight into the WAD
lookups, which take `std::string_view`.

Five things to know:

- **An 8-byte WAD name field is NOT NUL-terminated when full**, and a
  `std::string_view` built from a bare `const char*` runs `strlen` off its end.
  `nameView(ptr, 8)` (`Host/Text.h`) is the bounded view; `WadFile.h` and
  `Render/Data.h` say so at their lookup declarations.
- **A `std::string_view` built from a null pointer is UB, and the null arrives as
  a literal `0` that no grep for `nullptr` will find.** This hazard hit twice, and
  both times the failure was a segfault a long way from the edit. Before converting
  a pointer that carries a string, grep its writers for a bare `0` as well as for
  `nullptr` — and remember a null guard (`if (prefix)`) becomes `.empty()`.
- **Fixed-width on-disk fields stay fixed-width**: the savegame's 24-byte
  description and 16-byte version fields are written with `fillField`
  (zero-padded, deterministic) and read back bounded.
- **A message pointer needs storage that outlives the frame.** `Player::message`
  is a `std::string_view`; everything assigned to it is a string constant or an
  Engine-owned/static `std::string`, reassigned in the same breath and never freed.
  **The constraint is trivially copyable, not `const char*`** — `Player` is memcpy'd
  whole, which rules out an *owning* type but not a view. `unArchivePlayers` clears
  it right after the memcpy.
- **What deliberately stays raw, and the rule that decides it.** The question is
  never "is this a `char*`" but **"does it carry text"**. Every survivor answers no:
  the WAD overlay structs and `WadFile`'s `matches` (a `memcmp` over 8 raw directory
  bytes), `Game/PlayerTypes.h`'s memcpy'd arrays, `doom_memset`/`doom_memcpy`,
  `nameView`/`fillField`'s own raw parameters (they are the primitives that *bound*
  raw bytes into a view), `Host/Net.cpp`'s `setsockopt` casts, `main`'s
  `char** argv` and the `initGame` overload that receives it, `UI/Hud.cpp`'s
  `shiftxform` (a 128-entry translation *table*), the PNAMES lump walk in
  `Render/Data.cpp`, and `Host/Sound.cpp`'s PCM and MUS cursors (11kHz 8-bit
  samples — the thing that most *looks* like a string and is furthest from one).

**The command line owns itself.** `myargv` is a `std::vector<std::string>`
(`Game/Args.h`), and `initGame` copies what the host hands it rather than keeping
the pointer — `DOOM.h` carries a `std::vector<std::string>` overload for hosts not
forwarding `main()`. The tokeniser keeps vanilla's own character class (a token runs
while the byte is `>= ' '+1` and `<= 'z'`), empty leading token included.
`myargCount()` returns `myargv.size()`, so the count and the container cannot drift.

### References vs pointers

**A pointer parameter that can never be null is a reference — 108 functions are.**
The whole specials family, the playsim core (`tryMove`, `checkPosition`,
`setMobjState`, `removeMobj`, `removeThinker`, `touchSpecialThing`, `changeSector`,
`slideMove`, `lineAttack`, the `give*` family), the seven `Event*` responders, the
`Ticcmd` path, and the automap's line helpers. Nullability was established per call
site, not assumed.

**What deliberately stays a pointer, because null is a real value it carries:**

| Stays `T*` | Why |
|---|---|
| `damageMobj`'s `inflictor` and `source` | `MapAction.cpp`'s crush and `Specials.cpp`'s slime pass a literal null; the body tests both |
| `radiusAttack`'s `source` | `explode()` passes `thingy.target` unguarded, and the path is *designed* to accept null |
| `spawnMissile`'s `dest` | the `fatAttack1/2/3` family passes `actor.target` with no guard |
| `checkSight`'s `t1`, `aimLineAttack`'s `t1` | `fire()` and `bfgSpray` pass `.target` unguarded |
| `killMobj`'s `source` | inherits `damageMobj`'s |
| `Render/Planes`' `checkPlane` | `BSP.cpp` nulls `floorplane`/`ceilingplane` outright |
| `drawMaskedColumn`, `drawColumnInCache` | the parameter is a loop *cursor*, reassigned to walk posts |
| `startIntermission` | it **stores** the pointer well past the call |
| the `drawPatch` family | ~45 call sites pass `cacheLumpName(...)` straight in; the real fix is a `Patch&`-returning lookup |

`SaveGame.cpp` nulls **every** mobj's `target` on load, which is what turns those
unguarded `.target` reads from theoretical into reachable. That single fact holds up
most of the column.

Three things that bite:

- **Capturing a now-reference parameter *by value* in a lambda copies the whole
  object, and the goldens will not see it.** `Sim/Switches.cpp`'s `startButton` had
  `[line](const Button& b) { return b.line == &line; }` — with `line` a `Line&`,
  `&line` is the address of the closure's *copy*, so the test could never match. It
  compiled, and **all tests passed with it in**. After any pointer→reference sweep,
  grep every lambda capture list in the touched files.
- **`sizeof` is the one place this does *not* bite.** `sizeof(*ptr)` becomes
  `sizeof(ref)`, and a reference's `sizeof` is the referent's.
- **Rewriting `param->` to `param.` over-reaches on `other->param->`.** Harmless:
  a pointer member reached with `.` is always a compile error.

## Porting rules in full

- eacp is never modified from this repository. When the port hits something eacp
  cannot do, implement a workaround here and record it in the gap log
  (`docs/EACP_GAPS.md`). eacp changes happen in the eacp repo and get picked up via
  `CPM_eacp_SOURCE`.
- **The engine is ours to change.** `src/DOOM` is edited directly. What holds you
  back is the engine's behaviour, which the demo tests pin exactly — the simulation
  *and* the frames drawn of it.

  The engine's headers are also the interface, and several things a renderer needs
  were `static` in a `.c` and only reachable because the single-header build made one
  translation unit of everything. Those are exported properly now
  (`UI/AutomapTypes.h` has the automap's state and shapes, `UI/Wipe.h` the melt's,
  `Render/Data.h` the texture composition types, `Sim/Random.h` the two random
  indices). Export the next one the same way rather than reaching around it.

  One older fix predates all this (`Game/Net.cpp`, `netUpdate`). PureDOOM runs with
  `singletics = true`, whose loop builds a tic's command and runs it in the same
  breath, advancing `maketic` and `gametic` together. But `netUpdate` is also called
  from `displayFrame` and `renderPlayerView` — vanilla called it there to keep the
  netcode fed while a slow frame rendered — and each of those advanced `maketic` with
  no `gametic` to match, so `maketic` climbed until it jammed against the
  `BACKUPTICS/2-1` cap and **every command was executed five tics (143ms) after it was
  built**. `netUpdate` now builds no command when `singletics` is set (it still drains
  events). This took the aim's input-to-screen lag from 163ms to 17ms.
- The engine is single-threaded: `Doom::initGame`, `Doom::updateGame`,
  `Doom::framebuffer` and all input calls happen on the main thread. **Audio is not
  an exception, and deliberately so.** `Doom::soundBuffer()` mixes on call, out of
  the same engine state `Doom::updateGame()` writes, so calling it from the device's
  callback would mean holding a lock across the mix — on the audio thread. This port
  pulls it from the main thread instead and hands finished frames across a wait-free
  queue, so there is no lock anywhere. See `docs/AUDIO.md`.

## How input reaches the engine

Through eacp's `GameInput`, not the `View`'s key and mouse callbacks. `App` owns it,
declared after the window it listens to so it is destroyed first, and hands the view
a pointer. `View::update` takes **one `snapshot()` per refresh**, right after
`audio.pump()` and before the tic-due early return (`View::pollInput`), and walks its
`events()` in order: keys and buttons are posted to the engine as they come, and the
frame's summed raw `mouseDelta()` is gathered into `mouseMovement` while the mouse is
locked, for `flushMouse` to post once the tic is due. Four things are the port's own
rather than DOOM's: a click while unlocked locks the mouse and is not a shot,
**Command** releases the lock and is not forwarded, and **Shift+F8** / **Shift+F7**
toggle the GPU world and the aim prediction. Repeats are already filtered, and losing
focus releases every key, so neither needs handling here. The view keeps
`setHandlesMouseEvents` and `focus()`: the window path delivers its events to the
focused view, and that is what `GameInput` taps wherever GameController does not
cover. Which feed is live is printed once per change (`PureDoom: input backend: …`);
on macOS it reads `Window events` at launch and moves to GameController once that
backend delivers its first key or mouse movement.

## What the engine expects of its host

Two of these are not obvious, and getting either wrong makes the game feel broken
rather than fail outright.

- **Audio is two different shapes, on two different clocks.** Sound is a **pull**:
  `Doom::soundBuffer()` mixes the next 512 stereo frames at `Doom::DOOM_SAMPLERATE`
  (11025 Hz, 16-bit — 2,048 bytes) *on the call*, out of whatever the playsim has
  started. Music is a **push**: `Doom::tickMidi()` wants draining
  `Doom::DOOM_MIDI_RATE` (140) times a second and hands back MIDI messages, not
  samples, so it needs a synth on the other end. Resample if your device wants
  another rate; the engine produces the one. See `docs/AUDIO.md` for how this port
  drives both.

- **The keys the app asks for do not stick by themselves.** DOOM cannot rebind a key
  from inside the game, yet it still writes every binding to `~/.doomrc` and, at
  startup, reads them back *over* whatever `Doom::setDefaultInt` asked for. A config
  left by an older build therefore pins that build's keys for good, and changing the
  binding in `Main.cpp` silently does nothing. `Main.cpp` calls `Engine::bindKeys()`
  after `Doom::initGame` to apply them again once the config has been read. What the
  player *can* change from the menu (mouse sensitivity, screen size, volumes) is left
  alone and still persists.

  Not every key can be bound. `HU_Responder` **eats** the key `HU_MSGREFRESH` sits on
  (Enter): `G_Responder` asks the HUD before it touches `gamekeydown` and returns the
  moment the HUD says it took the event, so Enter never reaches `gamekeydown`. `use`
  is therefore bound to vanilla's own Space.

- **Hand it the mouse once per tic, with the whole movement.** `G_Responder`
  *assigns* the mouse delta rather than adding to it, and `G_BuildTiccmd` consumes and
  zeroes it once a tic. Posting one `doom_mouse_move` per platform mouse event — which
  arrive several times per tic — throws away all but the last, and the aim crawls.
  Gather the movement every refresh (each `GameInput` snapshot's summed
  `mouseDelta()`, `View::pollInput`) and post it once per tic (`View::flushMouse`),
  *after* the tic's buttons: `buttonDown`/`buttonUp` post a mouse event carrying no
  movement, and the last mouse event wins. It also stops mouse motion from filling
  `D_PostEvent`'s 64-slot ring buffer, which silently overwrites rather than
  blocking, and so can swallow keystrokes.
- **The game only moves on a tic, 35 times a second.** The display refreshes two to
  four times as often. Step the engine when its own clock (`Engine::ticTime`) says a
  tic is due, and rebuild what derives from its state only then. Rendering still runs
  every refresh.
- **Do not draw the camera straight from the engine.** It would sit still for two or
  three frames and jump, which reads as lag however fast the frames arrive.
  `View::viewCamera` interpolates the position across the tic it is part-way through,
  and runs the *aim* ahead: the mouse movement gathered since the last tic is the turn
  the engine is about to make, so applying it now makes the view follow the mouse
  every frame with no lag.
- **Place everything between tics with the engine's clock, not the display's**
  (`Engine::ticTime`). A tic lasts 28.6ms and a frame 8.3ms, so a ramp paced by the
  display saturates early on some tics and is cut short on others.
- **Read that clock exactly once a frame**, and take both answers from the one
  reading: whether a tic is due, and how far into the tic the frame sits. Ask twice
  and a tic boundary can fall between the two asks, so the fraction wraps back to
  nothing while the state it is placed between is still the *previous* tic's. The
  frame is then drawn a whole tic in the past.
- **Everything that moves on the tic has to be placed between tics too**, or it
  jitters against a world that glides — and the engine keeps no previous state, so
  each is reconstructed differently:
  - the **heading** is split by where the turn came from (`View::viewAngle`;
    Shift+F7 drops back to plain interpolation to compare). What the *keyboard*
    turned is interpolated — a held key turns at a steady rate. What the *mouse*
    turned is applied at once, and the view then runs *ahead* by the movement the
    engine has not been handed yet. Interpolating the heading instead would cost a
    whole tic of lag on the one thing the hand is holding; GZDoom does exactly this.
    The mouse is *not* filtered, and must not be: what looked like noise in it was the
    system's pointer acceleration, and eacp now hands a locked window the raw device
    movement. Running ahead is safe because what it runs ahead on is the *accumulated*
    mouse, not the last delta. Measured against a deliberately ragged sweep, running
    ahead was far steadier than interpolating (frame-to-frame wobble 0.3ms against
    10.2ms).
  - **things** are wound back from where the tic left them by their own momentum,
    which the engine already stores.
  - **floors and ceilings** a door or lift is driving come from
    `Engine::snapshotTic`, taken before each tic runs. The walls that meet them read
    the same numbers, so nothing tears.
  - the **weapon** is interpolated from the previous tic's HUD sprites.
- **Billboards and the sky must be built around the camera being drawn from**, not
  the engine's. Built for the engine's heading, a sprite sits progressively edge-on as
  the view turns within a tic and visibly pulses; hence `Engine::buildGeometry` takes
  the view camera and the geometry is rebuilt per frame rather than per tic.
