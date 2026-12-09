# eacp Gap Log

Found while porting, newest last. Remove entries once fixed in eacp. eacp is never
modified from this repository: when the port hits something eacp cannot do,
implement a workaround here and record it below. `EACP_PLAN.md` holds the longer
write-ups and the plan against them.

Already merged to eacp `main` (the first batch this port surfaced):
`TextureFormat::R8Unorm`, so indexed data uploads as one byte per pixel;
`Buffer::update`, so the world's geometry buffer is re-uploaded rather than
reallocated; `ShaderProgram::setDiscardBelow`, an alpha test in the shader EDSL; and
three **input fixes** — `MouseEvent::rawDelta` (the *device's* movement alongside the
pointer's accelerated `delta`; the curve makes the same flick of the hand turn a
camera a different amount depending how fast it was made), the mouse lock's **cursor
warp** being reported as user motion (measured at −222 px in a single event), and
`GPUView::setFramesInFlight`.

Note on that last one: the two backends mean different things by it and **only DXGI's
is a latency knob**. On DXGI it is the depth of the present queue. On Metal it is
`maximumDrawableCount`: the size of the pool of buffers the layer hands out, *not* a
queue of finished frames. A display-link-driven view presents one frame per refresh
either way, so shrinking the pool dequeues nothing — it just means `nextDrawable` may
find no free buffer and block the calling thread, and that wait lands between sampling
the input and drawing with it. Lowering it to two therefore *raises* latency on Metal
(measured: sample-to-screen 23ms at three, 32ms at two). **This port should not lower
it.**

Merged since: **`WindowOptions::aspectRatio`**, the declarative window shape
constraint — honoured by macOS's native `setContentAspectRatio` and by a `WM_SIZING`
snap on Windows, so it anchors resize better than the callback did and also governs
zoom; and **the shader EDSL's full intrinsic set** — `floor fract abs min max clamp
step smoothstep mix sign fmod pow sqrt rsqrt exp log ceil round atan2 dot cross
normalize length distance reflect`, each taking a float literal in any argument
position, plus the `Int`/`Bool` vector families, statements (`var`, `select`,
`ifThen`, `loop`), `Array<T, N>`, and texel `fetch`.

**And merged since that**, the five this port built on the `puredoom` branch and
carried for a while as *answered but not shipped*: `TextureDescriptor::depth`
(entry 7), `RenderPass::setUniforms` (11), `RenderPipelineDescriptor::cullMode`
(8), `Graphics::primaryDisplay()` (4) and `View::getWindow()` (9). All five are in
eacp `main`, so **`-DCPM_eacp_SOURCE` is no longer needed to build the app** — see
`docs/BUILD.md`, where that is measured rather than assumed.

Their entries below are marked **Closed** but kept rather than deleted, because
each carries a lesson that outlived the gap — the depth attachment's *"a passing
render test is not evidence the attachment happened"*, and cull mode's *"a
cross-backend convention cannot be established on one backend and inferred onto the
other"*, which Windows demonstrated by failing two `CullModeTests` cases on its
first run. `EACP_PLAN.md` Part 2 holds the full write-ups.

**Numbers are never reused**, so a hole in the sequence below is an entry that closed.

1. **No audio subsystem** — and eacp is not where this was answered. The output
   device comes from [MakeASound](https://github.com/eyalamirmusic/MakeASound), a CPM
   dependency of `examples/EACP`; the music is voiced by an emulated OPL3
   (Nuked-OPL3) out of the IWAD's own GENMIDI bank. Both sound and music play. See
   `docs/AUDIO.md`.
2. **Modifier keys produced no key events**, on any platform — DOOM binds them as
   ordinary keys (Ctrl = fire, Shift = run, Alt = strafe). **Closed** by eacp's
   `GameInput`: `KeyCode::Shift`/`Control`/`Option`/`Command` and their right-hand
   twins arrive as ordinary keys, and `Input.h` maps them like any other. The
   workaround — diffing polled `Window::getModifiers()` into synthetic down/up events
   once a frame — is gone. On macOS they come only through the GameController
   backend (AppKit reports them through `flagsChanged:`, which the window path never
   turns into key events), so they depend on it having taken the keys over.
   (The punctuation half of this entry was **fixed upstream** earlier.)
2b. **`charactersIgnoringModifiers` is macOS-only**, and `characters` is filled on key
   *down* alone. This is the bug that made the first Windows build look like it had
   *partial* keyboard support: `Input.h` read the character first, so Space, Escape,
   Enter, Tab and the arrows worked while **every letter, digit and punctuation key
   returned `Key::Unknown`**.

   The workaround was to map from the positional `KeyCode` first and keep the
   character as a last resort — positional had to win even where both were
   available, because a character reported on key down alone resolves a key one way
   when pressed and another when released. **Moot now**: `GameInput` carries no
   characters at all, so the positional mapping is the only path rather than a
   workaround, and the character fallback is deleted. What remains true is the
   trade: on a non-US layout the letters are the US-positional ones.
3. **CPM consumers don't get app-bundle setup.** `eacp_default_setup()` only runs when
   eacp is the top-level project, so `set_default_target_setting()` on a consumer app
   target would stamp an empty Info.plist template. Workaround:
   `examples/EACP/CMakeLists.txt` sets the `EACP_MACOS_PLIST` cache variable itself.

   **Not a gap: the deployment target.** `eacp_setup_apple()` also sets
   `CMAKE_OSX_DEPLOYMENT_TARGET`, and a consumer inherits none of it — which cost
   this port a silently target-less build (see `docs/BUILD.md`). That was filed here
   as a second half of this entry and it does not belong: the platform floor is the
   *consumer's* policy, not the library's, and a library reaching into its
   consumer's cache to set global toolchain state is the wrong shape however
   convenient it is. eacp's maintainer said so, and the entry is the weaker for
   having assumed otherwise. What the port owes is stated where the port sets it.

4. **There was no display-metrics API.** **Closed** — merged into eacp `main`.

   Nothing public reported the screen's visible size, so an app could not pick an
   initial window size that fits the display, nor clamp or centre itself.
   `Graphics::primaryDisplay()` returns a frame, a **work area** (the frame less the
   menu bar and the Dock, or the taskbar) and a backing scale, all in **points** —
   the unit `WindowOptions::width` is already in, so a size read from it goes
   straight to a window.

   `Layout.h`'s `windowScale()` is what replaced the 3x guess: the largest whole
   multiple of 320x240 that fits 90% of the work area, capped at 4 and floored at 1.
   Whole multiples because a fractional one puts a texel grid on a pixel grid it does
   not divide into. On the machine this was built on it picks 3 — the same number the
   guess had, now derived rather than assumed, and 4 on a larger display.
7. **An offscreen pass had no depth attachment.** **Closed** — merged into eacp
   `main`.

   `TextureDescriptor::renderTarget` and `Frame::beginPass(target, …)` were real, so a
   pass could render into a texture a later pass sampled — but `Frame.h` said the limit
   outright: *"Multisampling and depth are deliberately absent."* The GPU world path
   sets `setDepth(true)` and depends on it, so **the world could not be rendered into a
   texture**, which is the one thing this port wants an offscreen target for. It blocked
   two things at once: **spectre fuzz** (B4), whose faithful implementation is
   world→texture then a fuzz pass sampling that texture at a jittered offset through
   COLORMAP row 6, and the **screen melt**, which composites an outgoing frame that
   stays a 320x200 software capture for the same reason.

   The fix is `TextureDescriptor::depth`, beside `renderTarget` and `computeWrite`: the
   buffer is created with the colour texture and dies with it, so a target stays one
   object with no second lifetime to keep in step, and every pass clears it to the far
   plane and stores nothing. `Texture::hasDepth()` is what a pipeline is built from.
   MSAA there stays absent and should — a texture target has nothing to resolve *into*.

   **That last sentence has since been overtaken twice, and the correction is worth
   more than the claim was.** eacp grew `TextureDescriptor::sampleCount`, which
   *does* multisample a texture target: it keeps a multisampled colour texture
   beside the target and resolves into the target at the end of every pass, so a
   sampler never has to know. So there is something to resolve into, and the entry
   was wrong about the API. It is still right about this port, for a different
   reason it did not name: a resolve **averages**, and the world target holds
   palette indices, where a mean is meaningless. Multisampling here would produce
   an unrelated colour at every polygon edge. The port supersamples instead and
   averages after the palette lookup (see **Renderer status** in
   `docs/RENDERER.md`). The general lesson is that "this feature is absent and
   should be" bundles two claims — what the library offers and what the app can
   use — and the second does not follow from the first.

   **What that work taught, and it generalises past eacp: on Apple silicon a depth test
   appears to work with no depth attachment at all.** The tile memory is there either
   way, so nulling the attachment left the new test green while Metal's validation layer
   reported `MTLDepthStencilDescriptor sets depth test but MTLRenderPassDescriptor has a
   nil depthAttachment texture` for every draw. A rendering test that passes is therefore
   *not* evidence the attachment happened — **run the GPU suite under `MTL_DEBUG_LAYER=1`
   and treat a silent validation layer as the other half of the measurement.** D3D12 has
   no such luck (`OMSetRenderTargets` with a null DSV genuinely disables the test), which
   is the second reason the Windows leg of CI is worth its cost.

   **Spectre fuzz is built on it and works** (see `docs/RENDERER.md`), which is what
   turns the feature from plausible into measured. Two of its consequences were
   predicted here and one was not. The sample count *was* a consequence and cost
   nothing: this view has always been `setSampleCount(1)`, so the world's pipeline
   was already the single-sampled one a texture pass needs — it only had to name the
   target's pixel format as well. The unpredicted one is that the world moving into
   a texture makes the **melt's** remaining 320x200 capture a choice rather than a
   constraint.

   **That is done now, and the shape it took is not the one predicted here.** The
   outgoing frame could *not* be the world target: the target holds the 3D viewport
   in index space with no weapon, no status bar and no overlay, and — the part that
   settles it — a melt out of a level never reaches the GPU melt path at all,
   `gamestate` having already moved on to the intermission. What it wanted was the
   whole composited frame kept for a frame longer, which is a target of its own and
   one more pass. See `docs/RENDERER.md`.
8. **There was no cull-mode state** in `RenderPipelineDescriptor`. **Closed** —
   merged into eacp `main`.

   `RenderPipelineDescriptor::cullMode` reaches Metal's encoder (culling being encoder
   state there, so it is set on *every* `setPipeline`, or a culled draw leaves its mode
   behind for the next one) and D3D12's rasterizer desc.

   **The winding turned out to be the whole of it, and it is worth knowing here
   because the same trap is one this port could have walked into.** Both backends
   default to "clockwise is front-facing" and mean different things by it: Metal
   decides facing in *clip* space — measured, not assumed — and D3D12 in *screen*
   space, one viewport y-flip apart, so left alone the two cull opposite faces of the
   same mesh. eacp now states the convention in the space a shader is written in
   (counter-clockwise in clip space, as glTF has it) and sets each backend to whatever
   produces it. That measurement corrected a first attempt that had reasoned it out
   and got it backwards.

   **Then Windows corrected the correction.** The Metal half was measured; the D3D12
   half was left as what its rasterizer rule *implies*, with `CullModeTests` there to
   say so if the implication was wrong. On its first Windows run it failed exactly
   two cases — `CullMode/backKeepsTheFrontFace` and `CullMode/frontKeepsTheBackFace`,
   on all four Windows rows — and the fix is upstream. **A cross-backend convention
   cannot be established on one backend and inferred onto the other**; that is the
   same lesson as the y-flip, one level up, and the only reason it cost a test run
   rather than an app finding its world inside out is that the gate was written
   before the answer was known.

   **This port does not enable it yet**, which is the honest position rather than a
   free win: `Engine::buildGeometry` emits walls from both sides of a linedef and
   floors from clipped subsector polygons, and nothing has ever measured whether their
   winding is consistent. A wrongly-wound triangle under culling does not draw wrongly,
   it does not draw at all — which is the Windows-missing-floors failure again, and
   `Tests/Port/GeometryTests` is where that measurement would belong.
9. **A `View` could not reach the `Window` it is in.** **Closed** — merged into
   eacp `main`.

   `View::getWindow()` returns the window or null. A pointer rather than the reference
   this port used to be handed, because a view can precede its window, outlive it or
   never have one; only the view a window adopts carries it, and everything under that
   walks up. `Window` owns the back-pointer as a member, so a view outliving its window
   reports none rather than a dangling one.

   `View` here no longer takes a `Graphics::Window&`, and `App`'s member order is now
   only an order rather than a constraint. The four call sites became `isAiming()` and
   `setAiming()` — the mouse lock, which `GameInput` has no API for and leaves on the
   window. The polled modifier keys that used to share the block went with entry 2.
10. **`-fno-gnu-unique` is added for every language.** eacp's top-level CMake adds it
    when the CXX compiler is GCC, but the option lands on all languages — including
    the OBJCXX its Apple platform files compile, and OBJCXX on macOS is always Apple
    Clang, which rejects the GCC-only flag as an unknown-argument *error*. A macOS GCC
    build then dies inside `eacp-core` before any engine code compiles. Workaround:
    the root `CMakeLists.txt` rewrites the flag to
    `$<$<COMPILE_LANGUAGE:CXX>:-fno-gnu-unique>` on every target under eacp's directory
    tree after `CPMAddPackage` — on the targets, not the directories, because a target
    snapshots its directory's `COMPILE_OPTIONS` at creation.
11. **eacp bound the uniform buffer to both stages.** **Closed** — merged into
    eacp `main`.

    `RenderPass::draw(program)` bound the block to both stages unconditionally, so
    every pass whose vertex or fragment function declares no uniform parameter drew
    an "unused binding" from Metal's validation layer — benign, but it is what
    Xcode's runtime-issues panel fills up with, and the validation layer's *silence*
    is this port's own measurement for a shader change.

    The answer was already computed and thrown away: the emitter decides per stage
    whether to declare the block at all. `vertexReadsUniforms`/`fragmentReadsUniforms`
    are public now, `GeneratedShader` carries both and `ShaderProgram` hands them on,
    so the bind and the signature it is aimed at come from one walk and cannot drift.
    `RenderPass::setUniforms(program)` is what `draw` calls — **and what app code
    hand-rolling a draw should call**, which is why this port's two hand-rolled draws
    (`View::drawGeometry`, the automap) did. Both have since stopped hand-rolling
    anything: `RenderPass::bind` calls `setUniforms` for them (**I1**), which is the
    same fix one level up — the list of what a draw binds now exists once.

    Two shaders here are the case it was written for: `FuzzShader` and
    `HudFuzzShader` write a constant colour, so their fragment stage declares no
    block and was being bound anyway, once per run, every frame.
12. **No texture arrays, and no atlas primitive.** There is no `Texture2DArray` and no
    array-slice binding anywhere in the GPU module. That is why the world is drawn as
    one draw per texture (`View::drawGeometry`), which is the largest draw count in the
    renderer, and why instancing the billboards would win CPU work rather than draws.
    With an array texture — or a sampler-visible atlas with a slice index per vertex —
    the whole level collapses into a single draw, and the group-by-texture bookkeeping
    in `Engine::buildGeometry` goes with it.

    **Measured** (see **Measuring the renderer** in `docs/RENDERER.md`): 119 to 131
    draws a frame across the three attract demos, costing 26-31% of `render()`'s
    CPU — the largest single item left, and still around 1% of a refresh. So the
    entry stands **for its shape rather than its speed**: the group-by-texture
    bookkeeping in `buildGeometry` goes with it. It used to lean on a second
    argument, that one draw is a far smaller ask of **I1** than 125 are — **I1** is
    answered now and `RenderPass::bind` serves 125 as readily as one, so that half
    has expired.
13. **`R8Unorm` is not a `PixelFormat`**, so a single-channel *render target* is not
    expressible: `PixelFormat` has BGRA8, RGBA8, RGBA16F and RGBA32F, while
    `TextureFormat` has had R8Unorm since this port asked for it.

    **The entry is worth less than it looked, and building spectre fuzz is what
    measured that.** It was written as the thing standing between this port and
    vanilla's own algorithm — render the post-COLORMAP *index* into an R8 target,
    remap it through row 6 as `R_DrawFuzzColumn` does, resolve the palette at the
    end — with RGBA8 as a fallback at four times the bandwidth. The port took the
    fallback and the algorithm is exact, because the format was never what made it
    faithful; keeping the frame in index space was, and RGBA8 round-trips an 8-bit
    unorm index exactly. What the extra channels then turned out to be *for* is the
    fuzz mask: a spectre has to raise a mark without disturbing the index beneath it,
    which is one more channel and an additive blend. So R8 would not have served this
    at all, and what it would save is two channels rather than three. It remains
    worth having for a single-channel target that genuinely wants one; it is not
    blocking anything here.

    Independently, and worth fixing either way:
    `pixelFormatFor(TextureFormat::R8Unorm)` falls through its `default:` and returns
    `PixelFormat::RGBA8Unorm` — a silent disagreement between a pipeline and its
    attachment, of exactly the kind that function's own comment says neither backend
    will accept. Unreachable today only because R8 cannot be a render target; it stops
    being unreachable the moment this entry lands.
14. **`OnlineResource` refuses a copy it holds when revalidating it fails.** With
    `Freshness::check` and a sidecar carrying validators, `performFetch` sends the
    conditional GET and treats *any* outcome other than 200 or 304 as failure — a
    transport error included — so a machine that is offline, holding a complete and
    valid copy, gets `!ok` and `fetch()` throws. The copy is exactly the thing the
    validators exist to keep, and a revalidation that could not be asked should keep
    it (HTTP's own `stale-if-error`), with `downloaded = false` and the error
    reported alongside. Workaround: `Iwad.h` uses `Freshness::trust`, which is right
    for a file that never changes but means the general case — a resource that
    *does* change, wanted offline — has no correct setting yet.
15. **On the web, `-fwasm-exceptions` reaches eacp's own subtree only.**
    `CMake/Web.cmake` sets it with `add_compile_options`/`add_link_options`, which
    are directory-scoped, so as a CPM dependency it covers eacp's targets and not
    the consumer's — yet its own comment says every object in a web link must be
    compiled with it. A consumer has to know to repeat it before its first target
    (MakeASound does the same for itself). An exported `eacp_web_setup()` to call
    at the top, or an `INTERFACE` compile and link option on `eacp-core`, would
    carry it. Workaround: the root `CMakeLists.txt` sets both under `EMSCRIPTEN`.
    Related and smaller: there is no helper for an app's data files on the web,
    so `examples/EACP/Web/Web.cmake` passes `--embed-file` itself
    (`docs/BUILD.md`, "The web build").

## Interface findings

The same rule and the same log, but these are not missing features. eacp can do the
thing; the *shape* of the API made this port write something it should not have had
to. They are worth as much as any feature, and were recorded nowhere before.

I1. **A `ShaderProgram` owned its vertex buffer, so app-owned geometry fell off the
    supported path** — **answered**, on the `puredoom` branch, as
    `GPU::RenderPass::bind`.

    `draw(program)` assumed both halves of a draw belong to the program: its buffer
    and its whole vertex count. The world's geometry is a `Buffer` this port owns
    and updates in place, drawn as sub-ranges with a different texture per range, so
    it could supply neither — and `View::drawGeometry` inlined `draw(program)`'s body
    instead. **The copy had already fallen behind**, which is the part worth keeping:
    eacp grew `bindBuffers` and an indexed path, and the hand-rolled version had
    neither. A workaround that duplicates a body does not stay a workaround; it
    becomes a second implementation nobody is maintaining.

    `bind(program, vertices)` binds everything `draw(program)` binds and issues no
    draw; `draw(program, vertices, count, firstVertex)` is the one-shot form. Both
    halves of `draw(program)` now go through the same lines, so a seventh thing added
    there reaches app code too. `Tests/GPU/ExternalGeometryTests.cpp` pins it, and
    the `firstVertex` case had to be rewritten to be sharp — drawn from range 0, a
    `firstVertex` that never reached the draw call paints the same picture.

I2. **`bindTextures` is public only because `draw(program)` calls it** — **resolved,
    but not the way this entry expected, and the difference is the finding.**

    The prediction was that fixing I1 would hand it back to eacp. It does not: the
    port binds one texture *per run* over one buffer, so after a single `bind` the
    per-draw state is genuinely the caller's to restate. `bindTextures` is therefore
    app-facing on purpose now and says so at its declaration, rather than reading as
    an internal that leaked. **Splitting a convenience into state + draw does not
    make the state private again — it makes which half is whose explicit.**

I3. **A texture's sampling is fixed when the shader compiles.** Deliberate, documented,
    and with a Windows driver bug behind it (eacp's `SAMPLERS.md`), so this is a note
    rather than a request — but the consequence should be written where a reader meets
    it before hitting it: `WorldShader` has to set `texture.sampling` *before*
    `compile()`, and a program wanting one texture slot sampled two ways needs two
    programs.

I4. **`setFramesInFlight` means two different things** — the note above the list, which
    belongs at eacp's own declaration rather than here. One name, two meanings, and the
    wrong intuition is the natural one.

I5. **`prepare(int sampleCount, bool depth)` is a positional bool**, at the front door
    of every shader: this port writes `shader.prepare(sampleCount(), true)` and nothing
    at the call site says what the `true` is. A small descriptor, or a named enum,
    reads better — and would have somewhere obvious to put a depth *format* if entry
    7's offscreen depth ever needs one.

    **Rendering into a texture makes this sharper, because the tail of the parameter
    list is where a target's own answers live.** A shader drawing into the world
    target has to say sample count 1, depth, topology and pixel format, so the call
    becomes `prepare(1, true, GPU::PrimitiveTopology::Triangles, blend,
    GPU::pixelFormatFor(worldTargetFormat))` — five positional arguments of which
    three exist only to reach the fifth. The port hides it behind
    `View::prepareTargetShader`, which is the workaround and also the shape of the
    fix: the four that describe *where the draw lands* travel together and come from
    one place, so a `prepare(const Texture&, …)` overload — or a descriptor carrying
    them — would read as what it is.

    **Half-answered on the branch, by entry 8's work rather than on its own.**
    `ShaderProgram::prepare` takes a `RenderPipelineDescriptor` too now, so every
    field has a name at the call site — which is what let cull mode land at all,
    there being no sixth positional slot worth adding. The better half is still
    open: the descriptor is filled in by hand from a target the caller is holding,
    so `prepareTargetShader` still exists to do it.
