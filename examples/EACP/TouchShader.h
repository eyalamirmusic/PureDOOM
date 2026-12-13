#pragma once

#include "DoomShader.h"

namespace PureDoom
{
// One on-screen touch control: a rounded rect - a circle when the corner radius
// is half the side - filled faintly, ringed more strongly, with its label
// stamped in the middle. It is the one shader here that draws in colour from
// the start rather than out of a palette index, which is why it is drawn last,
// over the finished frame in the pass that presents it (View::render), and
// alpha-blended: nothing beneath it is an index any more.
//
// The shape's edge is measured in points, so it stays a one-point
// antialiased line at any size. The label is a bitmap font sampled nearest, so
// it keeps DOOM's own blocky look; its texture has a blank border, so the
// clamped sampler reads nothing outside the label's rect.
struct TouchShader final : ScreenQuadShader
{
    TouchShader() { compile(); }

    void define() override
    {
        auto corner = quadCorner();
        setQuadPosition(corner);

        auto uv = varying(float2(corner.x(), corner.y()));
        auto p = (uv - 0.5f) * dstSize;
        auto q = abs(p) - (dstSize * 0.5f - float2(cornerRadius, cornerRadius));
        auto outside =
            length(max(q, 0.0f)) + min(max(q.x(), q.y()), 0.0f) - cornerRadius;

        auto coverage = clamp(0.5f - outside, 0.0f, 1.0f);
        auto ringDistance = abs(outside + ringWidth * 0.5f) - ringWidth * 0.5f;
        auto ringCoverage = clamp(0.5f - ringDistance, 0.0f, 1.0f);
        auto glyph = sample(label, (uv - labelOrigin) / labelSize).x();

        auto alpha =
            max(max(fill * coverage, ring * ringCoverage), glyph * coverage);
        setFragment(float4(tint.xyz(), alpha * tint.w()));
    }

    GPU::Uniform<GPU::Float> cornerRadius;
    GPU::Uniform<GPU::Float> ringWidth;
    GPU::Uniform<GPU::Float> fill;
    GPU::Uniform<GPU::Float> ring;
    GPU::Uniform<GPU::Float4> tint;
    GPU::Uniform<GPU::Float2> labelOrigin;
    GPU::Uniform<GPU::Float2> labelSize;
    GPU::Uniform<GPU::Texture2D> label;

    EACP_SHADER(viewSize,
                dstOrigin,
                dstSize,
                cornerRadius,
                ringWidth,
                fill,
                ring,
                tint,
                labelOrigin,
                labelSize,
                label)
};
} // namespace PureDoom
