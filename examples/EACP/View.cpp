#include "View.h"
#include "Layout.h"

#include <eacp/Core/Utils/Environment.h>

#include <eacp/Graphics/Window/Display.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace PureDoom
{
#ifdef __EMSCRIPTEN__
// ?touch=1 or ?touch=0 on the page's address: 1, 0, or -1 for neither.
// clang-format off
EM_JS(int, pureDoomTouchQuery, (), {
    if (typeof location === 'undefined')
        return -1;

    const value = new URLSearchParams(location.search).get('touch');
    return value === '1' ? 1 : value === '0' ? 0 : -1;
});
// clang-format on
#endif

static std::optional<bool> readTouchOverride()
{
#ifdef __EMSCRIPTEN__
    if (auto query = pureDoomTouchQuery(); query >= 0)
        return query == 1;
#endif

    if (auto value = eacp::getEnv("PUREDOOM_TOUCH_CONTROLS"))
        return parseTouchOverride(*value);

    return std::nullopt;
}

// A fresh level or a teleport moves the camera somewhere else entirely, and
// there is nothing to interpolate across that.
static bool jumped(const Engine::Camera& from, const Engine::Camera& to)
{
    constexpr auto limit = 128.0f;

    return std::abs(to.pos.x - from.pos.x) > limit
           || std::abs(to.pos.y - from.pos.y) > limit
           || std::abs(to.pos.z - from.pos.z) > limit;
}

static float shortestTurn(float from, float to)
{
    auto turn = to - from;

    while (turn > pi)
        turn -= 2.0f * pi;

    while (turn < -pi)
        turn += 2.0f * pi;

    return turn;
}

// The heading change the engine makes from a given amount of mouse movement: it
// scales by its sensitivity, then subtracts eight times that from its heading, in
// units where a full circle is 2^32.
static float turnFor(float movement)
{
    auto sensitivity = (float) (Engine::mouseSensitivity() + 5) / 10.0f;

    return -movement * sensitivity * pi / 4096.0f;
}

static bool isShiftHeld(const Graphics::GameInputFrame& frame)
{
    return frame.isDown(Graphics::KeyCode::Shift)
           || frame.isDown(Graphics::KeyCode::RightShift);
}

static bool isCommandKey(std::uint16_t keyCode)
{
    return keyCode == Graphics::KeyCode::Command
           || keyCode == Graphics::KeyCode::RightCommand;
}

View::View()
{
    setSampleCount(1);
    setDepth(true);
    setHandlesMouseEvents(true);
    setGrabsFocusOnMouseDown(true);
    setContinuous(true);

    prepareQuadShader(screenShader);
    prepareQuadShader(resolveShader);
    prepareQuadShader(superResolveShader);
    prepareQuadShader(hudShader);
    prepareQuadShader(overlayShader);
    prepareQuadShader(wipeShader);
    prepareQuadShader(captureShader);
    prepareShader(automapShader);

    prepareTargetShader(worldShader, GPU::BlendMode::None);
    prepareTargetShader(fuzzShader, GPU::BlendMode::Additive);

    hudFuzzShader.setVertices(unitQuad);
    prepareTargetShader(hudFuzzShader, GPU::BlendMode::Additive);

    // The world resolves its own COLORMAP row on the way into the target; the
    // palette waits for the resolve, and the fuzz shaders write no colour at
    // all, so neither lookup is theirs.
    worldShader.colormap = colormapTexture;

    overlayShader.overlay = overlayTexture;
    wipeShader.start = wipeTexture;
    wipeShader.offsets = wipeOffsetTexture;
    captureShader.offsets = wipeOffsetTexture;

    geometry.resize(maxVertices);
    draws.resize(maxDraws);
    automap.resize(maxAutomapVertices);
    overlayPixels.resize(overlayBytes);
    wipePixels.resize(Engine::screenPixels);
    wipeIncomingPixels.resize(Engine::screenPixels);
    paletteData.resize(256 * 4);

    // The offsets are read on every blit, melt or not, so they start at the
    // nothing-has-slid the blit multiplies away rather than at whatever the
    // texture was created over.
    wipeOffsetTexture.update(wipeOffsets.data());

    touchOverlay.prepare(sampleCount());
    touchOverride = readTouchOverride();
    touchControls.nextWeapon = []
    {
        auto slots = Engine::weaponSlots();
        return nextWeaponKey(slots.owned, slots.current);
    };
}

void View::prepareShader(DoomShader& shader) const
{
    shader.prepare(sampleCount(), true);
    shader.colormap = colormapTexture;
    shader.palette = paletteTexture;
}
void View::prepareQuadShader(ScreenQuadShader& shader)
{
    shader.setVertices(unitQuad);
    prepareShader(shader);
}
void View::prepareTargetShader(GPU::ShaderProgram& shader,
                               GPU::BlendMode blend) const
{
    shader.prepare(worldTargetSamples,
                   true,
                   GPU::PrimitiveTopology::Triangles,
                   blend,
                   GPU::pixelFormatFor(worldTargetFormat));
}
void View::update(Threads::FrameTime time)
{
    // Ahead of the early return below: the device wants feeding on every
    // refresh, not only on the ones a tic falls on.
    audio.pump();

    // Ahead of it too: the buttons are posted as they arrive, and the movement
    // gathered here is what the aim runs ahead on between tics.
    pollInput();
    updateTouchControls(time.delta);
    postTouchInput();

    // One reading of the engine's clock answers both of the questions the
    // frame has for it: whether a tic is due, and how far into the tic the
    // frame sits. Reading it twice lets a tic boundary fall between the two,
    // and the frame is then drawn a whole tic in the past.
    auto now = Engine::ticTime();
    auto tic = (std::int64_t) now;

    ticFraction = std::clamp((float) (now - (double) tic), 0.0f, 1.0f);

    // The engine's state only moves on a tic, 35 times a second, so it is
    // left alone on the refreshes in between. A melt animates per frame.
    if (tic == lastTic && !Engine::isWiping())
        return;

    lastTic = tic;
    flushMouse();

    previousCamera = currentCamera;
    previousHud = hud;

    Engine::snapshotTic();
    Doom::updateGame();

    // The engine reveals a wall on the map by drawing it, and draws nothing
    // while the map is up - so vanilla's map stops filling in the moment it
    // is looked at. This keeps it filling in.
    Engine::revealAutomap();

    currentCamera = Engine::camera();
    hud = Engine::hudSprites();

    if (!hasCamera || jumped(previousCamera, currentCamera))
    {
        previousCamera = currentCamera;
        previousHud = hud;
    }

    hasCamera = true;
    frameChanged = true;
}
Engine::Camera View::viewCamera() const
{
    auto camera = currentCamera;

    camera.pos = Engine::lerp(previousCamera.pos, currentCamera.pos, ticFraction);
    camera.angle = viewAngle();

    return camera;
}
float View::viewAngle() const
{
    auto turn = shortestTurn(previousCamera.angle, currentCamera.angle);

    if (!predictAim)
        return previousCamera.angle + turn * ticFraction;

    auto keyboardTurn = turn - appliedTurn;

    return previousCamera.angle + keyboardTurn * ticFraction + appliedTurn
           + pendingTurn();
}
float View::pendingTurn() const
{
    return turnFor(mouseMovement.x);
}
void View::flushMouse()
{
    auto x = (int) mouseMovement.x;
    auto y = (int) mouseMovement.y;

    appliedTurn = turnFor((float) x);

    if (x == 0 && y == 0)
        return;

    Doom::mouseMove(x, y);

    // Keep the fraction, so slow movement accumulates instead of rounding
    // away to nothing.
    mouseMovement.x -= (float) x;
    mouseMovement.y -= (float) y;
}
void View::render(GPU::Frame& frame)
{
    // Everything derived from the engine's state is rebuilt only when a tic
    // has actually run.
    if (frameChanged)
    {
        framebuffer.update(Doom::framebuffer(1));
        updatePalette();
        updateOverlay();
        updateWipe();
    }

    ensureWorldTextures();

    auto bounds = getLocalBounds();
    auto dst = letterboxedDisplayRect(bounds);

    // The engine raises its wiping flag at the end of the frame that renders
    // the incoming screen and only sets the melt up on the next, so for that
    // one frame there is nothing to draw over the view with and the software
    // frame has to stand in.
    auto gpuView = gpuWorld && Engine::viewActive() && !worldTextures.empty()
                   && (!Engine::isWiping() || wipeVisible);

    setDarkenRow((float) Engine::darkenRow());

    if (!gpuView)
    {
        auto screenPass = frame.beginPass({Graphics::Color::black()});

        // The engine composites its own melt into the frame it hands over, so
        // the software path normally has nothing to add. The one thing it
        // cannot do is slide a frame it never drew: a melt out of a level is
        // this path, because gamestate has already moved on to the
        // intermission - which is why the level used to drop to 320x200 at the
        // instant it started sliding. Drawing the incoming screen alone and
        // putting the capture over it is what keeps it sharp.
        if (meltingFromCapture())
        {
            drawScreen(screenPass, wipeIncomingTexture, bounds, dst, 0.0f, 1.0f);
            drawCapture(screenPass, bounds, dst, true);
        }
        else
        {
            drawScreen(screenPass, framebuffer, bounds, dst, 0.0f, 1.0f);

            // Nothing this renderer composited is on the screen any more, so
            // there is nothing worth melting away next time.
            captureValid = false;
        }

        drawTouchControls(screenPass, bounds);
        frameChanged = false;
        return;
    }

    // The last notch of the menu's screen size takes the status bar away, and
    // the view is then the whole frame rather than the rows above the bar.
    auto rows = Engine::viewRows();
    auto viewport = dst.withHeight(dst.h * worldViewportShare(rows));

    // The engine skips the 3D view entirely while the automap is up, so the
    // two never share the frame.
    auto onMap = Engine::automapActive();

    ensureTargets();

    // Into a texture, and before the screen's pass opens: what a spectre shows
    // is the frame behind it, and no pass can read the one it is writing.
    auto worldDrawn = !onMap && renderWorld(frame, bounds, viewport, rows);

    // While a melt is running the capture holds the frame it is sliding away,
    // so this frame goes straight to the screen and leaves it alone.
    auto capturing = !wipeVisible && captureTarget.has_value();

    auto compose = [&](GPU::RenderPass& pass)
    {
        if (onMap)
            drawAutomap(pass, bounds, viewport);
        else
        {
            if (worldDrawn)
                resolveWorld(pass, bounds, viewport, rows);

            drawWeapon(pass, bounds, viewport, rows);
        }

        // With no status bar there is no strip to composite: the rows it sat in
        // hold the software renderer's own view of the world, which is the one
        // thing that must not reach the screen.
        if (Engine::statusBarVisible())
            drawScreen(pass,
                       framebuffer,
                       bounds,
                       statusBarRect(dst, rows),
                       rows / Engine::screenHeight,
                       1.0f);

        // Over the whole frame, status bar included: the melt slides the
        // outgoing screen down across all 200 rows.
        if (wipeVisible)
        {
            if (meltingFromCapture())
                drawCapture(pass, bounds, dst, true);
            else
                drawWipe(pass, bounds, dst);
        }

        // The menu, the messages and the PAUSE graphic are already in the
        // software frame whenever that is what is on the screen; over the GPU
        // view they have to be put back. Inside the capture when there is one,
        // because vanilla's outgoing screen carries whatever the menu had drawn
        // over it too.
        if (overlayVisible)
            drawOverlay(pass, bounds, dst);
    };

    if (capturing)
    {
        // The inner scope is the encoder's: a command buffer has one open at a
        // time, and the pass below samples what this one writes.
        {
            auto pass = frame.beginPass(*captureTarget, {Graphics::Color::black()});
            compose(pass);
        }

        auto screenPass = frame.beginPass({Graphics::Color::black()});
        drawCapture(screenPass, bounds, dst, false);
        captureValid = true;

        // After the capture rather than inside it: a melt slides away the
        // frame, not the hands holding the controls.
        drawTouchControls(screenPass, bounds);
    }
    else
    {
        auto pass = frame.beginPass({Graphics::Color::black()});
        compose(pass);
        drawTouchControls(pass, bounds);
    }

    frameChanged = false;
}
bool View::meltingFromCapture() const
{
    return wipeVisible && captureValid && captureTarget.has_value();
}
void View::setDarkenRow(float row)
{
    worldShader.darkenRow = row;
    hudShader.darkenRow = row;
    automapShader.darkenRow = row;
    overlayShader.darkenRow = row;
}
Graphics::Rect View::statusBarRect(const Graphics::Rect& dst, float rows)
{
    auto share = worldViewportShare(rows);

    return {dst.x, dst.y + dst.h * share, dst.w, dst.h * (1.0f - share)};
}
void View::drawScreen(GPU::RenderPass& pass,
                      const GPU::Texture& indices,
                      const Graphics::Rect& bounds,
                      const Graphics::Rect& dst,
                      float uvTop,
                      float uvBottom)
{
    screenShader.screenIndices = indices;
    screenShader.setDestination(bounds, dst);
    screenShader.uvY = std::array {uvTop, uvBottom};
    pass.draw(screenShader);
}
bool View::renderWorld(GPU::Frame& frame,
                       const Graphics::Rect& bounds,
                       const Graphics::Rect& viewport,
                       float rows)
{
    if (!worldTarget)
        return false;

    // Rebuilt every frame rather than every tic, because the billboards and
    // the sky are built around the camera being drawn from, and that moves
    // with the view between tics rather than with the engine.
    auto camera = viewCamera();
    auto world = Engine::buildGeometry(camera, ticFraction, {geometry, draws});

    if (world.draws.empty())
        return false;

    worldBuffer.update(world.vertices.data(), world.vertices.size_bytes());

    worldShader.setView(camera, bounds, viewport, rows);
    fuzzShader.setView(camera, bounds, viewport, rows);

    auto pass = frame.beginPass(*worldTarget, {Graphics::Color::black()});

    drawGeometry(pass, worldShader, world.draws);

    // Last, and only now: a mark stands for the pixels beneath it, so they all
    // have to be there. Depth keeps a spectre behind a wall from being marked
    // at all - the weapon needs no such test, being in front of everything.
    drawGeometry(pass, fuzzShader, world.fuzzDraws);
    markWeaponFuzz(pass, bounds, viewport, rows);

    return true;
}
void View::drawGeometry(GPU::RenderPass& pass,
                        WorldViewShader& shader,
                        std::span<const Engine::TextureDraw> runs)
{
    if (runs.empty())
        return;

    // Bound once; only the texture changes between runs, and restating that is
    // the caller's job by design (GPU::RenderPass::bind).
    pass.bind(shader, worldBuffer);

    for (const auto& run: runs)
    {
        shader.texture = textureFor(run.textureId);
        shader.bindTextures(pass);
        pass.draw(run.vertexCount, run.firstVertex);
    }
}
void View::resolveWorld(GPU::RenderPass& pass,
                        const Graphics::Rect& bounds,
                        const Graphics::Rect& viewport,
                        float rows)
{
    auto& shader = activeResolve();
    auto world = worldTargetPixels();

    // The target's own pixels per view point, rather than the window's: with
    // supersampling on they are not the same number, and everything below is in
    // the space the fetches are.
    auto scale = backingScale() * (float) worldSamplesPerAxis;

    shader.setDestination(bounds, viewport);
    shader.targetSize = std::array {world.x, world.y};

    // One column and one row of DOOM's own frame, in this target's pixels: the
    // fuzz keeps 1993's grain however large the window is.
    shader.fuzzGrain = std::array {viewport.w * scale / (float) Engine::screenWidth,
                                   viewport.h * scale / rows};

    shader.fuzzPhase = (float) Engine::fuzzPhase();

    pass.draw(shader);
}
int View::supersampleFor(const Graphics::Point& pixels) const
{
    if (!supersample)
        return 1;

    // A target neither backend would make is not a quality setting, it is a
    // missing world - so an outsized window draws at its own resolution instead.
    auto largest = std::max(pixels.x, pixels.y) * (float) supersampleFactor;

    return largest > (float) maxTargetDimension ? 1 : supersampleFactor;
}
Graphics::Point View::worldTargetPixels() const
{
    return {targetPixels.x * (float) worldSamplesPerAxis,
            targetPixels.y * (float) worldSamplesPerAxis};
}
ResolveShader& View::activeResolve()
{
    return worldSamplesPerAxis > 1 ? superResolveShader : resolveShader;
}
void View::ensureTargets()
{
    auto scale = backingScale();
    auto bounds = getLocalBounds();
    auto pixels =
        Graphics::Point {std::round(bounds.w * scale), std::round(bounds.h * scale)};

    if (pixels.x < 1.0f || pixels.y < 1.0f)
        return;

    auto samples = supersampleFor(pixels);

    if (worldTarget && pixels.x == targetPixels.x && pixels.y == targetPixels.y
        && samples == worldSamplesPerAxis)
        return;

    targetPixels = pixels;
    worldSamplesPerAxis = samples;

    // The world alone is oversized. The capture is the frame that reaches the
    // screen, and the resolve has already averaged the world down into it, so
    // drawing it larger would cost the memory and buy a second scaling of a
    // picture that is already at the window's resolution.
    auto world = worldTargetPixels();
    worldTarget.emplace(makeWorldTarget((int) world.x, (int) world.y));

    resolveShader.world = *worldTarget;
    superResolveShader.world = *worldTarget;

    captureTarget.emplace(makeScreenCapture((int) pixels.x, (int) pixels.y));
    captureShader.capture = *captureTarget;

    // The resized capture holds nothing, so a melt starting on the very next
    // frame has to fall back to the engine's copy rather than slide a blank.
    captureValid = false;
}
View::HudPlacement
    View::placeHudSprite(int slot, const Graphics::Rect& viewport, float rows) const
{
    const auto& sprite = hud[slot];
    const auto& was = previousHud[slot];

    if (sprite.textureId < 0)
        return {};

    auto scaleX = viewport.w / (float) Engine::screenWidth;
    auto scaleY = viewport.h / rows;
    auto at = sprite.at;

    if (was.textureId >= 0)
        at = Engine::lerp(was.at, sprite.at, ticFraction);

    return {{viewport.x + at.x * scaleX,
             viewport.y + at.y * scaleY,
             sprite.size.x * scaleX,
             sprite.size.y * scaleY},
            sprite.flip ? std::array {1.0f, 0.0f} : std::array {0.0f, 1.0f},
            true};
}
void View::drawWeapon(GPU::RenderPass& pass,
                      const Graphics::Rect& bounds,
                      const Graphics::Rect& viewport,
                      float rows)
{
    for (auto i = 0; i < hud.size(); ++i)
    {
        const auto& sprite = hud[i];
        auto placed = placeHudSprite(i, viewport, rows);

        if (!placed.visible || sprite.fuzz)
            continue;

        hudShader.setDestination(bounds, placed.dst);
        hudShader.uRange = placed.uRange;
        hudShader.light = sprite.light;
        hudShader.texture = textureFor(sprite.textureId);

        pass.draw(hudShader);
    }
}
void View::markWeaponFuzz(GPU::RenderPass& pass,
                          const Graphics::Rect& bounds,
                          const Graphics::Rect& viewport,
                          float rows)
{
    for (auto i = 0; i < hud.size(); ++i)
    {
        const auto& sprite = hud[i];
        auto placed = placeHudSprite(i, viewport, rows);

        if (!placed.visible || !sprite.fuzz)
            continue;

        hudFuzzShader.setDestination(bounds, placed.dst);
        hudFuzzShader.uRange = placed.uRange;
        hudFuzzShader.texture = textureFor(sprite.textureId);

        pass.draw(hudFuzzShader);
    }
}
void View::drawAutomap(GPU::RenderPass& pass,
                       const Graphics::Rect& bounds,
                       const Graphics::Rect& viewport)
{
    auto camera = viewCamera();

    // Not `lines`: that is the engine's own linedef array, at :: scope and
    // visible here.
    auto map = Engine::buildAutomap(camera, automap);

    if (map.empty())
        return;

    automapBuffer.update(map.data(), map.size_bytes());

    automapShader.setDestination(bounds, viewport);
    automapShader.frameSize =
        std::array {(float) Engine::automapWidth, (float) Engine::automapHeight};
    automapShader.lineWidth = automapLineWidth;

    // The map window is routinely smaller than the level, so lines run past
    // the edges of it. Vanilla clips each one by hand before rasterizing
    // (clipMline's Cohen-Sutherland outcodes); here the rasterizer does it,
    // and without the bound they would spill over the status bar and the
    // letterbox bars. Scissor state persists for the rest of the pass, hence
    // the clear.
    pass.setScissorRect(inPixels(viewport));
    pass.draw(automapShader, automapBuffer, (int) map.size());
    pass.clearScissorRect();
}

Graphics::Rect View::inPixels(const Graphics::Rect& rect) const
{
    auto scale = backingScale();

    return {rect.x * scale, rect.y * scale, rect.w * scale, rect.h * scale};
}

void View::drawOverlay(GPU::RenderPass& pass,
                       const Graphics::Rect& bounds,
                       const Graphics::Rect& dst)
{
    overlayShader.setDestination(bounds, dst);
    pass.draw(overlayShader);
}

void View::drawWipe(GPU::RenderPass& pass,
                    const Graphics::Rect& bounds,
                    const Graphics::Rect& dst)
{
    wipeShader.setDestination(bounds, dst);
    pass.draw(wipeShader);
}

void View::drawCapture(GPU::RenderPass& pass,
                       const Graphics::Rect& bounds,
                       const Graphics::Rect& dst,
                       bool sliding)
{
    captureShader.setDestination(bounds, dst);
    captureShader.slide = sliding ? 1.0f : 0.0f;
    pass.draw(captureShader);
}

void View::updateOverlay()
{
    overlayVisible = Engine::buildOverlay(overlayPixels);

    if (overlayVisible)
        overlayTexture.update(overlayPixels.data());
}

void View::updateWipe()
{
    wipeVisible = Engine::buildWipe(wipePixels, wipeOffsets);

    if (!wipeVisible)
        return;

    wipeOffsetTexture.update(wipeOffsets.data());

    // The engine's 320x200 outgoing frame is kept current even while the
    // capture is the one being drawn, because which of the two is in use can
    // change part-way through a melt: a window resize rebuilds the capture and
    // takes the frame in it with it.
    wipeTexture.update(wipePixels.data());

    // The incoming half is wanted only alongside the capture. Otherwise the
    // engine's own composite is what the software path draws, and it already
    // carries both halves at 320x200 - drawing the capture over that would
    // leave the copy it replaces showing wherever the two disagreed by a pixel.
    if (meltingFromCapture() && Engine::wipeIncoming(wipeIncomingPixels))
        wipeIncomingTexture.update(wipeIncomingPixels.data());
}

void View::updatePalette()
{
    Engine::readPalette(paletteData);
    paletteTexture.update(paletteData.data());
}

void View::ensureWorldTextures()
{
    auto count = Engine::textureCount();

    if (count <= 0 || worldTextures.size() == count)
        return;

    worldTextures.clear();
    worldTextures.resize(count);

    auto rows = Vector<std::uint8_t> {};
    rows.resize(256 * Engine::colormapRows);
    Engine::readColormaps(rows);
    colormapTexture.update(rows.data());
}

GPU::Texture& View::textureFor(int id)
{
    auto& slot = worldTextures[id];

    if (!slot.has_value())
    {
        auto info = Engine::textureInfo(id);
        auto width = info.width > 0 ? info.width : 1;
        auto height = info.height > 0 ? info.height : 1;

        auto pixels = Vector<std::uint8_t> {};
        pixels.resize(width * height * (info.masked ? 4 : 1));
        Engine::readTexturePixels(id, pixels);

        slot.emplace(makeWorldTexture(width, height, info.masked, pixels.data()));
    }

    return *slot;
}

void View::pollInput()
{
    if (input == nullptr)
        return;

    const auto& frame = input->snapshot();
    reportInputBackend();

    for (const auto& event: frame.events())
        handleInputEvent(frame, event);

    // The device's own movement, not the pointer's: the system's acceleration
    // curve is there to help a cursor reach a target, and through it the same
    // flick of the hand turns the player a different amount depending how fast
    // it was made. It is only gathered here; flushMouse posts it after the
    // buttons, because the engine takes the tic's movement from the last mouse
    // event it saw and a button event carries none.
    if (isAiming())
    {
        auto delta = frame.mouseDelta();
        mouseMovement.x += delta.x * mouseSpeed;
        mouseMovement.y += delta.y * mouseSpeed;
    }
}

void View::handleInputEvent(const Graphics::GameInputFrame& frame,
                            const Graphics::InputEvent& event)
{
    using Graphics::InputEventType;
    namespace KeyCode = Graphics::KeyCode;

    auto button = static_cast<Graphics::MouseButton>(event.code);

    switch (event.type)
    {
        case InputEventType::KeyDown:
            // Command is the way out of a locked window, and is not DOOM's.
            if (isCommandKey(event.code))
            {
                setAiming(false);
                return;
            }

            if (event.code == KeyCode::F8 && isShiftHeld(frame))
            {
                gpuWorld = !gpuWorld;
                return;
            }

            if (event.code == KeyCode::F7 && isShiftHeld(frame))
            {
                predictAim = !predictAim;
                return;
            }

            if (event.code == KeyCode::F6 && isShiftHeld(frame))
            {
                supersample = !supersample;
                return;
            }

            if (auto key = toDoomKey(event.code); key != Doom::Key::Unknown)
                Doom::keyDown(key);

            return;

        case InputEventType::KeyUp:
            if (auto key = toDoomKey(event.code); key != Doom::Key::Unknown)
                Doom::keyUp(key);

            return;

        case InputEventType::MouseDown:
            // With the touch controls up the mouse is a finger (mouseDown).
            if (touchEnabled)
                return;

            // The click that locks the mouse is not a shot.
            if (!isAiming())
                setAiming(true);
            else
                Doom::buttonDown(toDoomButton(button));

            return;

        case InputEventType::MouseUp:
            if (isAiming())
                Doom::buttonUp(toDoomButton(button));

            return;

        case InputEventType::MouseMove:
            // Taken whole from the frame's summed delta instead.
            return;

        case InputEventType::GamepadConnected:
        case InputEventType::GamepadDisconnected:
        case InputEventType::GamepadDown:
        case InputEventType::GamepadUp:
            // The port has no gamepad mapping yet.
            return;
    }
}

// One line whenever the feed changes, so a run says which one is live: on macOS
// GameController takes the keys over from the window on the first key it sees.
void View::reportInputBackend()
{
    auto name = input->backendName();

    if (name == inputBackend)
        return;

    inputBackend = name;
    Doom::host().print("PureDoom: input backend: " + inputBackend + "\n");
}

// Whether the mouse is currently the player's aim rather than a pointer: the
// window has it locked, so every movement is a turn and every click is a shot.
// A view that is in no window is in neither state and answers no.
bool View::isAiming() const
{
    auto* host = getWindow();

    return host != nullptr && host->isMouseLocked();
}

void View::setAiming(bool aiming)
{
    if (auto* host = getWindow())
        host->setMouseLocked(aiming);
}

void View::updateTouchControls(double seconds)
{
    auto enabled = touchOverride.value_or(Graphics::primaryPointerIsTouch());

    if (enabled != touchEnabled)
    {
        touchEnabled = enabled;
        setHandlesTouchEvents(enabled);

        if (enabled)
            setAiming(false);
        else
            touchControls.cancelAll();
    }

    if (!touchEnabled)
        return;

    touchControls.setLayout(getLocalBounds(), getSafeAreaInsets());
    touchControls.setMode(touchMode());
    touchControls.advance(seconds);
}

// Posted as the keyboard's are, as they arrive; the turn joins the mouse's
// movement, which flushMouse hands over once a tic.
void View::postTouchInput()
{
    for (const auto& action: touchControls.takeKeys())
    {
        if (action.down)
            Doom::keyDown(action.key);
        else
            Doom::keyUp(action.key);
    }

    mouseMovement.x += touchControls.takeTurn();
}

TouchMode View::touchMode() const
{
    if (Engine::menuAwaitsYesNo())
        return TouchMode::Prompt;

    if (Engine::menuActive())
        return TouchMode::Menu;

    return Engine::playingLevel() ? TouchMode::Game : TouchMode::Other;
}

void View::drawTouchControls(GPU::RenderPass& pass, const Graphics::Rect& bounds)
{
    if (touchEnabled)
        touchOverlay.draw(pass, bounds, touchControls);
}

void View::touchBegan(const Graphics::TouchEvent& event)
{
    touchControls.touchBegan(event.id, event.pos);
}

void View::touchMoved(const Graphics::TouchEvent& event)
{
    touchControls.touchMoved(event.id, event.pos);
}

void View::touchEnded(const Graphics::TouchEvent& event)
{
    touchControls.touchEnded(event.id, event.pos);
}

void View::mouseDown(const Graphics::MouseEvent& event)
{
    if (touchEnabled)
        touchControls.touchBegan(mouseFingerId, event.pos);
}

void View::mouseDragged(const Graphics::MouseEvent& event)
{
    if (touchEnabled)
        touchControls.touchMoved(mouseFingerId, event.pos);
}

void View::mouseUp(const Graphics::MouseEvent& event)
{
    if (touchEnabled)
        touchControls.touchEnded(mouseFingerId, event.pos);
}
} // namespace PureDoom