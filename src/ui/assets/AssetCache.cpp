// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AssetCache.h"
#include "../EngravingRenderer.h"

#include <SpaceItSkinData.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace spaceit::ui::skin
{
namespace
{
constexpr auto assetCount = static_cast<std::size_t>(Asset::count);
constexpr auto shadowCount = static_cast<std::size_t>(ShadowKind::count);
constexpr std::size_t cabinetBudget = 9'000'000, spriteBudget = 3'000'000;

struct Resource
{
    const char *identifier;
    int width, height;
};

constexpr std::array<Resource, assetCount> resources{{
    {"cabinet_webp", 1920, 1080},
    {"knob_hero_webp", 288, 288},
    {"knob_standard_webp", 128, 128},
    {"knob_mini_webp", 96, 96},
    {"toggle_up_webp", 108, 153},
    {"toggle_down_webp", 108, 153},
    {"push_webp", 60, 60},
    {"screw_top_left_webp", 48, 48},
    {"screw_top_right_webp", 48, 48},
    {"screw_bottom_left_webp", 48, 48},
    {"screw_bottom_right_webp", 48, 48},
}};

const juce::Image emptyImage;
const ShadowSprite emptyShadow;

float sampleSpriteAlpha(const juce::Image::BitmapData &data, juce::Point<float> position) noexcept
{
    const auto [x, y] = position;
    const int sw = data.width;
    const int sh = data.height;
    if (x < -0.5f || y < -0.5f || x > static_cast<float>(sw) - 0.5f || y > static_cast<float>(sh) - 0.5f)
        return 0.0f;
    const float clampedX = std::clamp(x, 0.0f, static_cast<float>(sw - 1));
    const float clampedY = std::clamp(y, 0.0f, static_cast<float>(sh - 1));
    const int x0 = static_cast<int>(std::floor(clampedX));
    const int y0 = static_cast<int>(std::floor(clampedY));
    const int x1 = std::min(x0 + 1, sw - 1);
    const int y1 = std::min(y0 + 1, sh - 1);
    const float tx = clampedX - static_cast<float>(x0);
    const float ty = clampedY - static_cast<float>(y0);

    const auto at = [&](int px, int py) noexcept {
        return static_cast<float>(
                   reinterpret_cast<const juce::PixelARGB *>(data.getPixelPointer(px, py))->getAlpha()) /
               255.0f;
    };
    const float top = at(x0, y0) * (1.0f - tx) + at(x1, y0) * tx;
    const float bottom = at(x0, y1) * (1.0f - tx) + at(x1, y1) * tx;
    return top * (1.0f - ty) + bottom * ty;
}

struct GaussianKernel
{
    int radius;
    std::vector<float> weights;
};

GaussianKernel makeGaussianKernel(float sigma)
{
    const int radius = std::max(1, static_cast<int>(std::ceil(3.5f * sigma)));
    std::vector<float> weights(2 * static_cast<std::size_t>(radius) + 1);
    float sum = 0.0f;
    const float invTwoVar = 1.0f / (2.0f * sigma * sigma);
    int distance = -radius;
    for (auto &weight : weights)
    {
        weight = std::exp(-static_cast<float>(distance * distance) * invTwoVar);
        sum += weight;
        ++distance;
    }
    for (float &w : weights)
        w /= sum;
    return {radius, std::move(weights)};
}

std::size_t pixelIndex(juce::Point<int> position, int width) noexcept
{
    return static_cast<std::size_t>(position.y) * static_cast<std::size_t>(width) +
           static_cast<std::size_t>(position.x);
}

enum class BlurAxis : std::uint8_t
{
    horizontal,
    vertical
};

template <BlurAxis axis>
void convolveAxis(const std::vector<float> &input, std::vector<float> &output, juce::Point<int> size,
                  const GaussianKernel &kernel)
{
    output.resize(static_cast<std::size_t>(size.x) * static_cast<std::size_t>(size.y));
    for (int y = 0; y < size.y; ++y)
    {
        for (int x = 0; x < size.x; ++x)
        {
            float sum = 0.0f;
            int distance = -kernel.radius;
            for (const auto weight : kernel.weights)
            {
                const juce::Point<int> sample{x + (axis == BlurAxis::horizontal ? distance : 0),
                                              y + (axis == BlurAxis::vertical ? distance : 0)};
                if (sample.x >= 0 && sample.x < size.x && sample.y >= 0 && sample.y < size.y)
                    sum += input[pixelIndex(sample, size.x)] * weight;
                ++distance;
            }
            output[pixelIndex({x, y}, size.x)] = sum;
        }
    }
}

struct ShadowGrid
{
    juce::Point<int> size;
    juce::Point<float> scale;
    float pad;
};

struct ShadowLayers
{
    std::vector<float> contact;
    std::vector<float> key;
    std::vector<float> ambient;
};

std::vector<float> sampleShiftedAlpha(const juce::Image::BitmapData &src, const ShadowGrid &grid,
                                      juce::Point<float> offset)
{
    const auto [w, h] = grid.size;
    std::vector<float> alpha(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y)
    {
        const float sy = (static_cast<float>(y) + 0.5f - grid.pad - offset.y) * grid.scale.y - 0.5f;
        for (int x = 0; x < w; ++x)
        {
            const float sx = (static_cast<float>(x) + 0.5f - grid.pad - offset.x) * grid.scale.x - 0.5f;
            alpha[pixelIndex({x, y}, w)] = sampleSpriteAlpha(src, {sx, sy});
        }
    }
    return alpha;
}

std::vector<float> filteredShadowLayer(const juce::Image::BitmapData &src, const ShadowGrid &grid,
                                       juce::Point<float> offset, float sigma)
{
    auto alpha = sampleShiftedAlpha(src, grid, offset);
    if (sigma <= 0.1f)
        return alpha;
    const auto kernel = makeGaussianKernel(sigma);
    std::vector<float> horizontal;
    convolveAxis<BlurAxis::horizontal>(alpha, horizontal, grid.size, kernel);
    convolveAxis<BlurAxis::vertical>(horizontal, alpha, grid.size, kernel);
    return alpha;
}

juce::Image compositeShadowLayers(const ShadowLayers &layers, juce::Point<int> size)
{
    const auto [w, h] = size;
    juce::Image result(juce::Image::ARGB, w, h, true, juce::SoftwareImageType{});
    juce::Image::BitmapData dst(result, juce::Image::BitmapData::writeOnly);

    constexpr float tintR = 35.0f, tintG = 38.0f, tintB = 42.0f;
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const auto idx = pixelIndex({x, y}, w);
            const float ac = 0.55f * layers.contact[idx];
            const float ak = 0.35f * layers.key[idx];
            const float aa = 0.15f * layers.ambient[idx];
            const float alpha = std::clamp(1.0f - (1.0f - ac) * (1.0f - ak) * (1.0f - aa), 0.0f, 1.0f);
            const auto aByte = static_cast<std::uint8_t>(std::clamp(std::lround(alpha * 255.0f), 0L, 255L));
            auto *pixel = reinterpret_cast<juce::PixelARGB *>(dst.getPixelPointer(x, y));
            if (aByte == 0)
            {
                *pixel = {};
                continue;
            }
            const float scale = static_cast<float>(aByte) / 255.0f;
            const auto pr =
                static_cast<std::uint8_t>(std::clamp(std::lround(tintR * scale), 0L, static_cast<long>(aByte)));
            const auto pg =
                static_cast<std::uint8_t>(std::clamp(std::lround(tintG * scale), 0L, static_cast<long>(aByte)));
            const auto pb =
                static_cast<std::uint8_t>(std::clamp(std::lround(tintB * scale), 0L, static_cast<long>(aByte)));
            pixel->setARGB(aByte, pr, pg, pb);
        }
    }
    return result;
}

ShadowSprite makeThreeLayerShadow(const juce::Image &sprite, juce::Point<float> logicalSize,
                                  float featureDiameter)
{
    if (!sprite.isValid() || featureDiameter <= 0.0f)
        return {};

    // Pad past three ambient sigmas and the directional offset.
    const float pad = std::ceil(0.56f * featureDiameter);
    const ShadowGrid grid{
        .size = {std::max(1, static_cast<int>(std::ceil(logicalSize.x + 2.0f * pad))),
                 std::max(1, static_cast<int>(std::ceil(logicalSize.y + 2.0f * pad)))},
        .scale = {static_cast<float>(sprite.getWidth()) / logicalSize.x,
                  static_cast<float>(sprite.getHeight()) / logicalSize.y},
        .pad = pad,
    };

    const float keyX = 0.035f * featureDiameter;
    const float keyY = 0.060f * featureDiameter;
    const float lightLen = std::hypot(keyX, keyY);
    const float contactX = (0.010f * featureDiameter) * (keyX / lightLen);
    const float contactY = (0.010f * featureDiameter) * (keyY / lightLen);
    const juce::Image::BitmapData src(sprite, juce::Image::BitmapData::readOnly);
    const ShadowLayers layers{
        .contact = filteredShadowLayer(src, grid, {contactX, contactY}, 0.015f * featureDiameter),
        .key = filteredShadowLayer(src, grid, {keyX, keyY}, 0.060f * featureDiameter),
        .ambient = filteredShadowLayer(src, grid, {0.0f, 0.0f}, 0.160f * featureDiameter),
    };
    return {compositeShadowLayers(layers, grid.size), static_cast<float>(grid.size.x),
            static_cast<float>(grid.size.y), pad, pad};
}

std::size_t backingBytes(const juce::Image &image)
{
    if (!image.isValid())
        return 0;
    const juce::Image::BitmapData data(image, juce::Image::BitmapData::readOnly);
    return data.size;
}
} // namespace

struct DecodedAssets
{
    std::array<juce::Image, assetCount> images;
    std::array<ShadowSprite, shadowCount> shadows;
    std::size_t cabinetBytes{}, spriteBytes{};
};

namespace
{
std::unique_ptr<const DecodedAssets> decode()
{
    auto result = std::make_unique<DecodedAssets>();
    juce::WebPImageFormat decoder;
    for (std::size_t i = 0; i < resources.size(); ++i)
    {
        const auto &resource = resources[i];
        int bytes{};
        const auto *encoded = SpaceItSkin::getNamedResource(resource.identifier, bytes);
        if (encoded == nullptr || bytes <= 0)
            return {};
        juce::MemoryInputStream input(encoded, static_cast<std::size_t>(bytes), false);
        auto &image = result->images[i];
        image = decoder.decodeImage(input);
        const bool cabinet = i == static_cast<std::size_t>(Asset::cabinet);
        if (!image.isValid() || image.getWidth() != resource.width || image.getHeight() != resource.height ||
            image.hasAlphaChannel() == cabinet)
            return {};
        if (cabinet)
            result->cabinetBytes = backingBytes(image);
        else
            result->spriteBytes += backingBytes(image);
    }

    constexpr float knobRatio = 1000.0f / 932.0f;
    constexpr float pushCanvas = 67.0f * (60.0f / 58.0f);
    constexpr float toggleH = 79.0f * (153.0f / 127.0f);
    constexpr float toggleW = toggleH * (108.0f / 153.0f);
    constexpr float screwCanvas = 34.0f;

    const auto setShadow = [&](ShadowKind kind, Asset source, float w, float h, float d) {
        auto s = makeThreeLayerShadow(result->images[static_cast<std::size_t>(source)], {w, h}, d);
        result->spriteBytes += backingBytes(s.image);
        result->shadows[static_cast<std::size_t>(kind)] = std::move(s);
    };

    setShadow(ShadowKind::knobHero, Asset::knobHero, 180.0f * knobRatio, 180.0f * knobRatio, 180.0f);
    setShadow(ShadowKind::knobStandard, Asset::knobStandard, 84.0f * knobRatio, 84.0f * knobRatio, 84.0f);
    setShadow(ShadowKind::knobAdvanced, Asset::knobStandard, 70.0f * knobRatio, 70.0f * knobRatio, 70.0f);
    setShadow(ShadowKind::knobMini, Asset::knobMini, 44.0f * knobRatio, 44.0f * knobRatio, 44.0f);
    setShadow(ShadowKind::push, Asset::push, pushCanvas, pushCanvas, 67.0f);
    setShadow(ShadowKind::toggleUp, Asset::toggleUp, toggleW, toggleH, 43.0f);
    setShadow(ShadowKind::toggleDown, Asset::toggleDown, toggleW, toggleH, 43.0f);
    setShadow(ShadowKind::screw, Asset::screwTopLeft, screwCanvas, screwCanvas, 28.0f);

    if (result->cabinetBytes > cabinetBudget || result->spriteBytes > spriteBudget)
        return {};
    return result;
}
} // namespace

AssetCache::AssetCache() = default;
AssetCache::~AssetCache() = default;

void AssetCache::setActive(bool active)
{
    if (active == isActive())
        return;

    if (active)
        assets = decode();
    else
    {
        assets.reset();
        renderer.clearCache();
    }
}

const juce::Image &AssetCache::image(Asset asset) const noexcept
{
    const auto index = static_cast<std::size_t>(asset);
    return assets != nullptr && index < assetCount ? assets->images[index] : emptyImage;
}

const ShadowSprite &AssetCache::shadow(ShadowKind kind) const noexcept
{
    const auto index = static_cast<std::size_t>(kind);
    return assets != nullptr && index < shadowCount ? assets->shadows[index] : emptyShadow;
}

} // namespace spaceit::ui::skin
