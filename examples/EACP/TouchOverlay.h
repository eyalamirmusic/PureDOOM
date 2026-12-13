#pragma once

#include "TouchControls.h"
#include "TouchShader.h"

namespace PureDoom
{
// Draws TouchControls as they stand: the buttons the mode shows and the stick,
// one TouchShader quad each, over the finished frame. Everything it needs to
// know is read off the controls, so it holds no state of its own beyond the
// label textures, which are made once.
class TouchOverlay
{
public:
    TouchOverlay();

    // The view's own sample count and depth, alpha-blended.
    void prepare(int sampleCount);

    void draw(GPU::RenderPass& pass,
              const Graphics::Rect& bounds,
              const TouchControls& controls);

private:
    struct Label
    {
        GPU::Texture texture;
        int width = 0;
        int height = 0;
        int textWidth = 0;
    };

    struct Look
    {
        float cornerRadius = 0.0f;
        float fill = 0.0f;
        float ring = 0.0f;
        std::array<float, 4> tint {};
    };

    void drawShape(GPU::RenderPass& pass,
                   const Graphics::Rect& bounds,
                   const Graphics::Rect& rect,
                   const Look& look,
                   const Label* label,
                   float unit);

    TouchShader shader;
    GPU::Texture blank;
    Vector<Label> labels;
};
} // namespace PureDoom
