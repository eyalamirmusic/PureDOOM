#pragma once

#include "Audio.h"
#include "AutomapShader.h"
#include "CaptureShader.h"
#include "FuzzShader.h"
#include "HudFuzzShader.h"
#include "HudShader.h"
#include "Input.h"
#include "OverlayShader.h"
#include "ResolveShader.h"
#include "ScreenShader.h"
#include "Textures.h"
#include "TouchControls.h"
#include "TouchOverlay.h"
#include "WipeShader.h"
#include "WorldShader.h"

#include <algorithm>
#include <optional>
#include <string>

#include <DOOM/Game/DoomMain.h>
#include <DOOM/UI/Automap.h>
namespace PureDoom
{

// The game's window contents: it steps the engine when the engine's own clock
// says a tic is due, draws the frame either as DOOM's own software image or as
// GPU world geometry with the software status bar beneath it, and feeds the
// keyboard and the mouse back in.
struct View final : GPU::GPUView
{
    View();

    void prepareShader(DoomShader& shader) const;
    void prepareQuadShader(ScreenQuadShader& shader);

    // The three that draw into the world target rather than onto the screen: it
    // is single-sampled whatever the view is (see worldTargetSamples), and a
    // pipeline has to name the format of the attachment it writes.
    void prepareTargetShader(GPU::ShaderProgram& shader, GPU::BlendMode blend) const;

    void update(Threads::FrameTime) override;

    // Where the camera is now, rather than where it was when the last tic ran:
    // the engine moves the player 35 times a second while the display refreshes
    // two to four times as often, so a view taken straight from the engine sits
    // still for two or three frames and then jumps.
    Engine::Camera viewCamera() const;

    // The position is interpolated across the tic it is part-way through; the
    // heading is not. Interpolating the heading would cost a whole tic of lag on
    // the one thing the hand is holding, so the tic's turn is split by where it
    // came from: what the keyboard turned is interpolated, because a held key
    // turns at a steady rate, while what the mouse turned is applied at once and
    // the view then runs on past it by the movement the engine has not been
    // handed yet - which is the turn it is about to make anyway. The aim
    // therefore follows the hand every refresh, and when the tic lands the
    // engine's angle arrives exactly where the view already was.
    //
    // Shift+F7 drops back to plain interpolation to compare.
    float viewAngle() const;

    float pendingTurn() const;

    // DOOM reads the mouse once a tic and the last event it saw wins:
    // Doom::gameResponder assigns the movement rather than adding to it. Handing it one
    // event per platform mouse move - which arrive several times per tic - would
    // throw all but the last of them away, so the whole of the movement goes over
    // at once, as vanilla's Doom::startTic does.
    void flushMouse();

    void render(GPU::Frame& frame) override;

    // What the menu darkens behind itself. The status bar needs none of it: the
    // engine darkens its own frame, which is where the strip comes from.
    void setDarkenRow(float row);

    static Graphics::Rect statusBarRect(const Graphics::Rect& dst, float rows);

    // One of the engine's 320x200 index frames, drawn as it stands: the software
    // frame it hands over, or - while the capture is what a melt is sliding away
    // - the incoming screen the engine would have composited under it.
    void drawScreen(GPU::RenderPass& pass,
                    const GPU::Texture& indices,
                    const Graphics::Rect& bounds,
                    const Graphics::Rect& dst,
                    float uvTop,
                    float uvBottom);

    // Renders the level into the world target - the surfaces, then the spectres'
    // marks over them - and says whether anything came out. A pass of its own,
    // ended before the screen's begins: a command buffer has one encoder open at
    // a time, and a texture cannot be sampled by the pass that writes it.
    bool renderWorld(GPU::Frame& frame,
                     const Graphics::Rect& bounds,
                     const Graphics::Rect& viewport,
                     float rows);

    // One run of the world's vertex buffer per texture. The geometry is the
    // app's rather than the program's - a buffer updated in place every frame
    // and issued as sub-ranges - which is what GPU::RenderPass::bind exists for;
    // this used to be draw(program)'s body copied out line for line.
    void drawGeometry(GPU::RenderPass& pass,
                      WorldViewShader& shader,
                      std::span<const Engine::TextureDraw> runs);

    // The world target onto the screen: indices to colours, and the spectres.
    void resolveWorld(GPU::RenderPass& pass,
                      const Graphics::Rect& bounds,
                      const Graphics::Rect& viewport,
                      float rows);

    // Both targets are rebuilt when the window's pixel size changes, or when the
    // supersampling setting does - those being the only two things that
    // invalidate either. The capture is always the window's own size; the world
    // is that times worldSamplesPerAxis.
    void ensureTargets();

    // supersampleFactor, or 1 where the setting is off or the target it asks for
    // is larger than a texture can be.
    int supersampleFor(const Graphics::Point& pixels) const;

    // The world target's size, which is the window's times the samples per axis.
    Graphics::Point worldTargetPixels() const;

    // Whichever resolve program matches the target that was actually allocated.
    // Reading it off worldSamplesPerAxis rather than off the setting is what
    // keeps the tap pattern and the target from disagreeing on the frame the
    // fallback above takes effect.
    ResolveShader& activeResolve();

    // Whether the frame a running melt is sliding away is the capture rather
    // than the engine's 320x200 copy of it. False for a melt out of the title,
    // an intermission or the finale, which are 320x200 artwork and lose nothing
    // by it; true for one out of a level, which is every transition a player
    // spends a second watching.
    bool meltingFromCapture() const;

    // Where a HUD sprite lands in the window this frame - the weapon bobs on the
    // tic like everything else, so it is placed between tics like everything
    // else. An empty slot comes back invisible.
    struct HudPlacement
    {
        Graphics::Rect dst;
        std::array<float, 2> uRange {};
        bool visible = false;
    };

    HudPlacement
        placeHudSprite(int slot, const Graphics::Rect& viewport, float rows) const;

    void drawWeapon(GPU::RenderPass& pass,
                    const Graphics::Rect& bounds,
                    const Graphics::Rect& viewport,
                    float rows);

    // The weapon's other half, and only while the invisibility sphere is up: a
    // fuzzed weapon is marked into the world target with the spectres rather
    // than drawn over the screen with the rest of the HUD.
    void markWeaponFuzz(GPU::RenderPass& pass,
                        const Graphics::Rect& bounds,
                        const Graphics::Rect& viewport,
                        float rows);

    // Rebuilt every frame rather than every tic, because it is centred on the
    // view, and between tics the view is somewhere the engine has not been yet.
    void drawAutomap(GPU::RenderPass& pass,
                     const Graphics::Rect& bounds,
                     const Graphics::Rect& viewport);

    // The public geometry is in logical points; a scissor rect is in device
    // pixels.
    Graphics::Rect inPixels(const Graphics::Rect& rect) const;

    void drawOverlay(GPU::RenderPass& pass,
                     const Graphics::Rect& bounds,
                     const Graphics::Rect& dst);

    void drawWipe(GPU::RenderPass& pass,
                  const Graphics::Rect& bounds,
                  const Graphics::Rect& dst);

    // The captured frame back onto the screen: as it stands when this is the
    // blit that presents it, sliding down its melt columns when it is the frame
    // being melted away.
    void drawCapture(GPU::RenderPass& pass,
                     const Graphics::Rect& bounds,
                     const Graphics::Rect& dst,
                     bool sliding);

    void updateOverlay();

    void updateWipe();

    void updatePalette();

    // The WAD's graphics are loaded once, so the slots are sized once; the
    // colormap comes along with them.
    void ensureWorldTextures();

    // Uploaded the first time something is drawn with it: a WAD holds well over a
    // thousand sprite lumps, and a level shows a small fraction of them.
    GPU::Texture& textureFor(int id);

    // Takes the one GameInput snapshot a refresh gets and hands it to the engine:
    // keys and buttons are posted in the order they arrived, and the mouse's
    // movement is gathered for flushMouse to post once the tic is due. Every
    // refresh rather than every tic, because the aim runs ahead on the movement
    // gathered so far (pendingTurn).
    void pollInput();
    void handleInputEvent(const Graphics::GameInputFrame& frame,
                          const Graphics::InputEvent& event);
    void reportInputBackend();

    bool isAiming() const;
    void setAiming(bool aiming);

    // The on-screen controls (docs/RENDERER.md, "Touch controls"): on where the
    // device's primary pointer is a finger, or where PUREDOOM_TOUCH_CONTROLS or
    // the web page's ?touch= says so. Asked once a refresh, because a browser's
    // answer can change under it (a desktop browser emulating a phone).
    void updateTouchControls(double seconds);
    void postTouchInput();
    TouchMode touchMode() const;

    // Last in the pass that presents, over everything (TouchShader).
    void drawTouchControls(GPU::RenderPass& pass, const Graphics::Rect& bounds);

    void touchBegan(const Graphics::TouchEvent& event) override;
    void touchMoved(const Graphics::TouchEvent& event) override;
    void touchEnded(const Graphics::TouchEvent& event) override;

    // With the controls on, the mouse is one more finger - which is how they
    // are tried on a desktop, and how a browser that hands a finger over as the
    // mouse still plays - rather than the aim.
    void mouseDown(const Graphics::MouseEvent& event) override;
    void mouseDragged(const Graphics::MouseEvent& event) override;
    void mouseUp(const Graphics::MouseEvent& event) override;

    static constexpr int mouseFingerId = -1000;
    static constexpr float mouseSpeed = 4.0f;

    ScreenShader screenShader;
    WorldShader worldShader;
    FuzzShader fuzzShader;

    // One per setting rather than one with a uniform: the tap pattern is
    // unrolled when the shader compiles, so the number of samples is part of the
    // program. Both are built at startup and the toggle picks between them,
    // which also means switching costs no compile mid-game.
    ResolveShader resolveShader {1};
    ResolveShader superResolveShader {supersampleFactor};

    HudShader hudShader;
    HudFuzzShader hudFuzzShader;
    AutomapShader automapShader;
    OverlayShader overlayShader;
    WipeShader wipeShader;
    CaptureShader captureShader;

    // DOOM's frame at the window's resolution: what the world is drawn into, and
    // what the fuzz reads. Optional only because it is sized from the window,
    // which the constructor has no size for yet.
    std::optional<GPU::Texture> worldTarget;

    // The whole composited frame, in colour, at the same size - so that when a
    // melt starts, the frame it is sliding away is still here at the window's
    // resolution instead of only in the engine's 320x200 copy of it. Nothing is
    // composited into it while a melt is running, which is what leaves it
    // holding the frame the melt began over.
    std::optional<GPU::Texture> captureTarget;
    bool captureValid = false;

    Graphics::Point targetPixels;

    GPU::Texture framebuffer = makeIndexTexture();
    GPU::Texture paletteTexture = makePaletteTexture();
    GPU::Texture colormapTexture = makeColormapTexture();
    GPU::Texture overlayTexture = makeOverlayTexture();
    GPU::Texture wipeTexture = makeIndexTexture();
    GPU::Texture wipeIncomingTexture = makeIndexTexture();
    GPU::Texture wipeOffsetTexture = makeWipeOffsetTexture();

    GPU::Buffer worldBuffer {GPU::Device::shared(),
                             nullptr,
                             maxVertices * sizeof(Engine::WorldVertex),
                             GPU::BufferUsage::Vertex};
    GPU::Buffer automapBuffer {GPU::Device::shared(),
                               nullptr,
                               maxAutomapVertices * sizeof(Engine::AutomapVertex),
                               GPU::BufferUsage::Vertex};

    Vector<std::optional<GPU::Texture>> worldTextures;
    Vector<Engine::WorldVertex> geometry;
    Vector<Engine::TextureDraw> draws;
    Vector<Engine::AutomapVertex> automap;
    Vector<std::uint8_t> overlayPixels;
    Vector<std::uint8_t> wipePixels;
    Vector<std::uint8_t> wipeIncomingPixels;
    Vector<std::uint8_t> paletteData;
    Array<std::uint8_t, Engine::wipeColumns> wipeOffsets;

    // Always hudSpriteCount entries, so this tic's slot can be matched against
    // last tic's and interpolated between.
    Array<Engine::HudSprite, Engine::hudSpriteCount> hud;
    Array<Engine::HudSprite, Engine::hudSpriteCount> previousHud;

    bool overlayVisible = false;
    bool wipeVisible = false;

    // Shift+F8 flips between the GPU world renderer and the software frame.
    bool gpuWorld = true;

    // Shift+F6 turns supersampling off, so the two can be held against each
    // other on the same scene - which is the only way anything here is verified,
    // there being no golden over a shader.
    bool supersample = true;

    // What the world target was actually built at, which is what the resolve has
    // to agree with. Not the same question as `supersample`: a window large
    // enough that the oversized target would exceed maxTargetDimension gets 1
    // whatever the setting says.
    int worldSamplesPerAxis = 1;

    // Whether a tic has run since the last frame was drawn, and so whether
    // anything the frame is built from has moved.
    bool frameChanged = true;
    std::int64_t lastTic = -1;

    // How far the engine's clock has moved into the tic being drawn.
    float ticFraction = 0.0f;

    // Mouse movement gathered since the last tic, in DOOM's units, and the turn
    // the engine made from the movement handed to it at that tic.
    Graphics::Point mouseMovement;
    float appliedTurn = 0.0f;
    bool predictAim = true;

    Engine::Camera previousCamera {};
    Engine::Camera currentCamera {};
    bool hasCamera = false;

    // The output device and the MIDI port. It is the view that owns them
    // because it is the view that is called once a display refresh, and the
    // engine's mixer has to be pulled from the same thread that steps it.
    Audio audio;

    TouchControls touchControls;
    TouchOverlay touchOverlay;
    std::optional<bool> touchOverride;
    bool touchEnabled = false;

    // The App's, which outlives the view's use of it; null until it is handed
    // over.
    Graphics::GameInput* input = nullptr;
    std::string inputBackend;
};
} // namespace PureDoom
