// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <juce_graphics/juce_graphics.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace spaceit::ui::skin
{
enum class EngravingFont : std::uint8_t
{
    cormorant,
    pinyonScript
};

enum class EngravingStyle : std::uint8_t
{
    standard,
    signature,
    enamelChampagne,
    enamelPressed
};

struct EngravingTypeface
{
    EngravingFont font;
    float height;
    float tracking = 0.35f;
    bool tabularFigures = true;
};

struct EngravedTextFormat
{
    float size;
    float tracking = 0.35f;
    float opacity = 1.0f;
    EngravingFont font = EngravingFont::cormorant;
    EngravingStyle style = EngravingStyle::standard;
    juce::Justification justification = juce::Justification::centred;
};

struct EngravedSprite
{
    juce::Image image;
    juce::Point<float> originOffset; // Logical offset from path origin to image top-left
    juce::Rectangle<float> logicalBounds;
    int scaleBucket{1};
};

class EngravingRenderer
{
  public:
    static constexpr std::size_t maxCacheBytes = 1'500'000;

    EngravingRenderer();
    ~EngravingRenderer();

    [[nodiscard]] juce::Font makeFont(EngravingTypeface) const;
    [[nodiscard]] juce::Path letteringPath(const juce::String &text, float size, float tracking = 0.35f,
                                           EngravingFont font = EngravingFont::cormorant,
                                           bool tabularFigures = true) const;

    void drawText(juce::Graphics &g, std::string_view text, juce::Point<float> anchor,
                  const EngravedTextFormat &) const;

    void drawCachedPath(juce::Graphics &g, std::uint64_t stableId, const juce::Path &path,
                        juce::Point<float> translation = {}, float opacity = 1.0f,
                        EngravingStyle style = EngravingStyle::standard) const;

    [[nodiscard]] bool drawCachedPathIfPresent(juce::Graphics &g, std::uint64_t stableId,
                                               juce::Point<float> translation = {}, float opacity = 1.0f,
                                               EngravingStyle style = EngravingStyle::standard) const;

    void clearCache() noexcept;

  private:
    struct Cache;
    std::unique_ptr<Cache> cache;
    [[nodiscard]] EngravedSprite acquireText(std::string_view text, EngravingFont font, float size,
                                             float tracking, float scale, EngravingStyle style) const;
    [[nodiscard]] EngravedSprite acquirePath(std::uint64_t stableId, const juce::Path &path, float scale,
                                             EngravingStyle style) const;
    [[nodiscard]] static EngravedSprite rasterizeSprite(const juce::Path &, int scaleBucket, EngravingStyle);
    [[nodiscard]] static juce::Image rasterizePath(const juce::Path &path, int scaleBucket,
                                                   EngravingStyle style, juce::Rectangle<int> &pixelBoundsOut);

    [[nodiscard]] static float physicalScale(const juce::Graphics &g) noexcept;
};
} // namespace spaceit::ui::skin
