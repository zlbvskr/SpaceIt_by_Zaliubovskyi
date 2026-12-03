// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "../EngravingRenderer.h"

#include <juce_graphics/juce_graphics.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace spaceit::ui::skin
{
enum class Asset : std::uint8_t
{
    cabinet,
    knobHero,
    knobStandard,
    knobMini,
    toggleUp,
    toggleDown,
    push,
    screwTopLeft,
    screwTopRight,
    screwBottomLeft,
    screwBottomRight,
    count
};

enum class ShadowKind : std::uint8_t
{
    knobHero,
    knobStandard,
    knobAdvanced,
    knobMini,
    push,
    toggleUp,
    toggleDown,
    screw,
    count
};

struct ShadowSprite
{
    juce::Image image;
    float logicalWidth{};
    float logicalHeight{};
    float spriteOriginX{};
    float spriteOriginY{};
};

struct DecodedAssets;

// The editor owns the decoded artwork and engraving cache on its GUI thread.
class AssetCache final
{
  public:
    AssetCache();
    ~AssetCache();
    AssetCache(const AssetCache &) = delete;
    AssetCache &operator=(const AssetCache &) = delete;

    void setActive(bool active);
    [[nodiscard]] bool isActive() const noexcept { return assets != nullptr; }
    [[nodiscard]] const juce::Image &image(Asset asset) const noexcept;
    [[nodiscard]] const ShadowSprite &shadow(ShadowKind kind) const noexcept;
    [[nodiscard]] const EngravingRenderer &engraving() const noexcept { return renderer; }

  private:
    EngravingRenderer renderer;
    std::unique_ptr<const DecodedAssets> assets;
};
} // namespace spaceit::ui::skin
