// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "DrawerDrawing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace spaceit::ui::drawer_detail
{
namespace
{
// Native 1:1 patch sampled below the cabinet knobs.
constexpr int sourceX = 760, sourceY = 629, sourceWidth = 384, sourceHeight = 180;
constexpr float inverseWidth = 1.0f / static_cast<float>(sourceWidth);
constexpr float inverseHeight = 1.0f / static_cast<float>(sourceHeight);

using ColourLevels = std::array<float, 3>;

struct GrainProfile
{
    std::array<ColourLevels, sourceWidth> columns{};
    std::array<ColourLevels, sourceHeight> rows{};
    ColourLevels mean{};
};

ColourLevels readColour(const juce::Image::BitmapData &source, juce::Point<int> position)
{
    const auto colour = source.getPixelColour(sourceX + position.x, sourceY + position.y);
    return {static_cast<float>(colour.getRed()), static_cast<float>(colour.getGreen()),
            static_cast<float>(colour.getBlue())};
}

GrainProfile measureGrain(const juce::Image::BitmapData &source)
{
    GrainProfile profile;
    std::array<double, 3> sum{};
    for (int y = 0; y < sourceHeight; ++y)
    {
        auto &row = profile.rows[static_cast<std::size_t>(y)];
        for (int x = 0; x < sourceWidth; ++x)
        {
            const auto levels = readColour(source, {x, y});
            auto &column = profile.columns[static_cast<std::size_t>(x)];
            for (std::size_t channel = 0; channel < levels.size(); ++channel)
            {
                column[channel] += levels[channel];
                row[channel] += levels[channel];
                sum[channel] += levels[channel];
            }
        }
        for (auto &level : row)
            level *= inverseWidth;
    }

    for (auto &column : profile.columns)
        for (auto &level : column)
            level *= inverseHeight;
    for (std::size_t channel = 0; channel < sum.size(); ++channel)
        profile.mean[channel] = static_cast<float>(sum[channel] * inverseWidth * inverseHeight);
    return profile;
}

ColourLevels smoothRow(const GrainProfile &profile, int row)
{
    // Retain the 1–4 px brushed streaks while averaging out slower illumination changes.
    constexpr int radius = 24;
    const int first = std::max(0, row - radius);
    const int last = std::min(sourceHeight - 1, row + radius);
    const float inverseCount = 1.0f / static_cast<float>(last - first + 1);
    ColourLevels smooth{};
    for (int y = first; y <= last; ++y)
    {
        const auto &levels = profile.rows[static_cast<std::size_t>(y)];
        for (std::size_t channel = 0; channel < smooth.size(); ++channel)
            smooth[channel] += levels[channel];
    }
    for (auto &level : smooth)
        level *= inverseCount;
    return smooth;
}

std::vector<juce::PixelARGB> flattenGrain(const juce::Image::BitmapData &source, const GrainProfile &profile)
{
    constexpr ColourLevels brushedSteel{192.0f, 195.0f, 199.0f};
    std::vector<juce::PixelARGB> pixels(static_cast<std::size_t>(sourceWidth) * sourceHeight);
    for (int y = 0; y < sourceHeight; ++y)
    {
        const auto smooth = smoothRow(profile, y);
        ColourLevels offset{};
        for (std::size_t channel = 0; channel < offset.size(); ++channel)
            offset[channel] = brushedSteel[channel] - (smooth[channel] - profile.mean[channel]);

        const auto row = static_cast<std::size_t>(y) * sourceWidth;
        for (int x = 0; x < sourceWidth; ++x)
        {
            const auto levels = readColour(source, {x, y});
            const auto &column = profile.columns[static_cast<std::size_t>(x)];
            std::array<juce::uint8, 3> colour{};
            for (std::size_t channel = 0; channel < colour.size(); ++channel)
            {
                const auto level = levels[channel] - column[channel] + offset[channel];
                colour[channel] = static_cast<juce::uint8>(std::clamp(std::lround(level), 0L, 255L));
            }
            pixels[row + static_cast<std::size_t>(x)] = juce::PixelARGB(255, colour[0], colour[1], colour[2]);
        }
    }
    return pixels;
}

int mirroredCoordinate(int coordinate, int length)
{
    const auto offset = coordinate % length;
    return ((coordinate / length) & 1) != 0 ? length - 1 - offset : offset;
}

void tilePlate(juce::Image &plate, const std::vector<juce::PixelARGB> &pixels)
{
    // Alternating mirrored tiles meet at the same edge pixels.
    const juce::Image::BitmapData target(plate, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < plate.getHeight(); ++y)
    {
        const auto offset = static_cast<std::size_t>(mirroredCoordinate(y, sourceHeight)) * sourceWidth;
        for (int x = 0; x < plate.getWidth(); ++x)
        {
            const auto &pixel = pixels[offset + static_cast<std::size_t>(mirroredCoordinate(x, sourceWidth))];
            target.setPixelColour(x, y, juce::Colour(pixel.getRed(), pixel.getGreen(), pixel.getBlue()));
        }
    }
}
} // namespace

juce::Image buildSeamlessBrushedPlate(const skin::AssetCache &cache, juce::Point<int> logicalSize)
{
    constexpr int scale = 2;
    juce::Image plate(juce::Image::RGB, logicalSize.x * scale, logicalSize.y * scale, false,
                      juce::SoftwareImageType{});
    const auto &cabinet = cache.image(skin::Asset::cabinet);
    if (!cabinet.isValid() || sourceX + sourceWidth > cabinet.getWidth() ||
        sourceY + sourceHeight > cabinet.getHeight())
    {
        juce::Graphics graphics(plate);
        graphics.fillAll(juce::Colour{0xffbfc3c7});
        return plate;
    }
    const juce::Image::BitmapData source(cabinet, juce::Image::BitmapData::readOnly);
    tilePlate(plate, flattenGrain(source, measureGrain(source)));
    return plate;
}
} // namespace spaceit::ui::drawer_detail
