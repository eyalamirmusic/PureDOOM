#include "TouchOverlay.h"

#include <algorithm>

namespace PureDoom
{
namespace
{
GPU::Texture makeCoverageTexture(int width, int height, const std::uint8_t* pixels)
{
    auto descriptor = GPU::TextureDescriptor {};
    descriptor.width = width;
    descriptor.height = height;
    descriptor.format = GPU::TextureFormat::R8Unorm;

    return GPU::Device::shared().makeTexture(descriptor, pixels);
}

GPU::Texture makeBlankTexture()
{
    auto pixels = Vector<std::uint8_t> {};
    pixels.resize(16);

    return makeCoverageTexture(4, 4, pixels.data());
}

constexpr auto idleTint = std::array {1.0f, 1.0f, 1.0f, 0.75f};
constexpr auto runTint = std::array {1.0f, 0.72f, 0.2f, 0.9f};
} // namespace

TouchOverlay::TouchOverlay()
    : blank(makeBlankTexture())
{
    for (auto button: allTouchButtons)
    {
        auto bitmap = rasterizeTouchLabel(touchButtonLabel(button));

        labels.add(Label {
            makeCoverageTexture(bitmap.width, bitmap.height, bitmap.pixels.data()),
            bitmap.width,
            bitmap.height,
            bitmap.textWidth});
    }
}

void TouchOverlay::prepare(int sampleCount)
{
    shader.setVertices(unitQuad);
    shader.prepare(sampleCount,
                   true,
                   GPU::PrimitiveTopology::Triangles,
                   GPU::BlendMode::AlphaBlend);
}

void TouchOverlay::draw(GPU::RenderPass& pass,
                        const Graphics::Rect& bounds,
                        const TouchControls& controls)
{
    const auto& layout = controls.layout();
    auto mode = controls.mode();

    for (auto i = 0; i < touchButtonCount; ++i)
    {
        auto button = allTouchButtons[i];

        if (!isTouchButtonShown(button, mode))
            continue;

        const auto& rect = layout.rectFor(button);
        auto pressed = controls.isPressed(button);
        auto lit = button == TouchButton::Run && controls.runEnabled();

        auto look = Look {};
        look.cornerRadius = isRoundButton(button) ? rect.w * 0.5f : rect.h * 0.35f;
        look.fill = pressed ? 0.45f : 0.15f;
        look.ring = 0.6f;
        look.tint = lit ? runTint : idleTint;

        drawShape(pass, bounds, rect, look, &labels[i], layout.unit);
    }

    if (mode != TouchMode::Game && mode != TouchMode::Menu)
        return;

    auto stick = controls.stickView();
    auto radius = layout.stickRadius;

    auto base = Look {radius, stick.held ? 0.12f : 0.06f, 0.45f, idleTint};
    drawShape(pass,
              bounds,
              touchCircleRect(stick.centre, radius),
              base,
              nullptr,
              layout.unit);

    auto knobRadius = radius * 0.45f;
    auto knob = Look {knobRadius, stick.held ? 0.5f : 0.25f, 0.6f, idleTint};
    drawShape(pass,
              bounds,
              touchCircleRect(stick.knob, knobRadius),
              knob,
              nullptr,
              layout.unit);
}

void TouchOverlay::drawShape(GPU::RenderPass& pass,
                             const Graphics::Rect& bounds,
                             const Graphics::Rect& rect,
                             const Look& look,
                             const Label* label,
                             float unit)
{
    if (rect.w <= 0.0f || rect.h <= 0.0f)
        return;

    shader.setDestination(bounds, rect);
    shader.cornerRadius = look.cornerRadius;
    shader.ringWidth = std::max(1.5f, unit * 0.04f);
    shader.fill = look.fill;
    shader.ring = look.ring;
    shader.tint = look.tint;

    if (label == nullptr)
    {
        shader.label = blank;
        shader.labelOrigin = std::array {0.0f, 0.0f};
        shader.labelSize = std::array {1.0f, 1.0f};
    }
    else
    {
        // Sized off the layout's unit, so every label is the same size, unless
        // that would run it past most of its button's width.
        auto scale =
            std::min(unit * 0.05f, rect.w * 0.7f / (float) label->textWidth);
        auto width = (float) label->width * scale;
        auto height = (float) label->height * scale;
        auto textWidth = (float) label->textWidth * scale;

        shader.label = label->texture;
        shader.labelOrigin = std::array {0.5f - textWidth * 0.5f / rect.w,
                                         0.5f - height * 0.5f / rect.h};
        shader.labelSize = std::array {width / rect.w, height / rect.h};
    }

    pass.draw(shader);
}
} // namespace PureDoom
