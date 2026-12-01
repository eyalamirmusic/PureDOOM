#pragma once

#include <eacp/GPU/GPU.h>

#include <array>
#include <cmath>
#include <cstdint>

#include <DOOM/DOOM.h>

#include "EngineAccess.h"

namespace PureDoom
{
using namespace eacp;

// The software frame splits into the 3D view and the status bar below it -
// unless the player sizes the bar away, when the view is the whole frame
// (Engine::viewRows).
constexpr auto viewRowsWithStatusBar = 168.0f;

// DOOM's 320x200 frame was drawn for 4:3 CRTs, whose non-square pixels stretched
// it 1.2x vertically; 320x240 is the shape it was meant to be seen at.
constexpr auto crtStretch = 1.2f;
constexpr auto displayWidth = (float) Engine::screenWidth;
constexpr auto displayHeight = (float) Engine::screenHeight * crtStretch;

// The rows a view of that height occupies out of the 240 the frame is displayed
// as: 84% of it with the status bar up.
inline float worldViewportShare(float rows)
{
    return rows * crtStretch / displayHeight;
}

// DOOM's horizontal field of view is 90 degrees, and its vertical one follows
// from how tall the view stands on the display. The camera's projection is built
// for the view with the status bar up; a taller view wants a wider vertical
// field, which is one more scale on the projected y rather than another
// projection (View::drawWorld).
constexpr auto worldAspect = displayWidth / (viewRowsWithStatusBar * crtStretch);

// The world is rendered into a texture rather than onto the screen, so its
// pipelines have to name that texture's format instead of the drawable's.
//
// Single-sampled, and it is the *port* that requires that rather than eacp:
// GPU::TextureDescriptor::sampleCount would multisample a texture target and
// resolve it, but a resolve averages, and what this target holds is palette
// indices. The mean of index 100 and index 200 is index 150, which is an
// unrelated colour. Supersampling below is the same idea done where averaging
// is meaningful - after the palette lookup rather than before it.
constexpr auto worldTargetFormat = GPU::TextureFormat::RGBA8Unorm;
constexpr auto worldTargetSamples = 1;

// How many world-target texels one screen pixel spans on each axis, so the
// target is drawn at this many times the window's resolution and ResolveShader
// averages the square of it back down.
//
// The averaging happens on *colours*: each of the four samples goes through its
// own COLORMAP row and the palette first, and only then are they blended. That
// is the one point in the frame where a mean means anything, which is why this
// is the only form of antialiasing the index-space design admits - and why it
// costs a whole extra pass's worth of fill rather than a resolve.
//
// Two rather than more because the cost is quadratic and four samples already
// carries the edges; it is a compile-time constant because the tap pattern is
// unrolled into the shader.
constexpr auto supersampleFactor = 2;

// The largest texture either backend will make, so a window big enough that the
// supersampled target would not exist falls back to drawing at its own
// resolution rather than losing the world entirely.
constexpr auto maxTargetDimension = 16384;

// The finished frame is composited into a texture of its own before it reaches
// the screen, so that when a melt starts the frame it is sliding away is still
// somewhere at the window's resolution rather than only in the engine's 320x200
// copy of it (View::render).
//
// Unlike the world target this one is drawn into by the *same* shaders that draw
// onto the drawable - the resolve, the weapon, the status bar strip, the overlay
// - which are prepared once, for the drawable. So its format is not a choice:
// it has to be the one those pipelines already name. makeScreenCapture checks
// that (Textures.h) - at run time, since eacp's pixelFormatFor is no longer
// constexpr.
constexpr auto captureTargetFormat = GPU::TextureFormat::BGRA8Unorm;

// Ceilings for one frame of geometry; a shareware level fills a small fraction.
constexpr auto maxVertices = 262144;
constexpr auto maxDraws = 2048;
constexpr auto maxAutomapVertices = 131072;

// In the automap's own frame units: 1.0 is the single pixel vanilla rasterizes.
constexpr auto automapLineWidth = 1.0f;

// The captured overlay: a palette index and its coverage, per pixel.
constexpr auto overlayBytes = Engine::screenPixels * 4;

constexpr auto pi = 3.14159265358979f;

// The largest whole multiple of DOOM's 320x240 the display will take, which is
// the size the window opens at. Whole, because a fractional one puts a texel
// grid on a pixel grid it does not divide into and the shimmer that follows is
// the first thing a player sees; and capped at 4 because past that the window
// is bigger than the screen it was measured on is comfortable with.
constexpr auto maxWindowScale = 4;
} // namespace PureDoom
