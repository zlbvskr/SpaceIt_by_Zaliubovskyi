// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "dsp/SpaceItEngine.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string_view>
#include <type_traits>

namespace
{
using namespace spaceit::dsp;

template <typename Sample> bool sameBits(Sample actual, Sample expected)
{
    using Bits = std::conditional_t<sizeof(Sample) == 4, std::uint32_t, std::uint64_t>;
    return std::bit_cast<Bits>(actual) == std::bit_cast<Bits>(expected);
}

template <typename Sample> bool passThroughBits()
{
    // The next value after 1 in double is lost by an intermediate float conversion.
    const auto next = std::nextafter(Sample{1}, Sample{2});
    const auto denormal = std::numeric_limits<Sample>::denorm_min();
    std::array left{Sample{-0.0}, next, denormal, Sample{-1e6}};
    std::array right{Sample{0.125}, Sample{0}, -next, Sample{1e6}};
    const auto leftBefore = left;
    const auto rightBefore = right;
    const std::array key{Sample{123}, Sample{-1}, Sample{99}, Sample{12}};
    const std::array<const Sample *, 2> inputs{left.data(), right.data()};
    const std::array<Sample *, 2> outputs{right.data(), left.data()};
    const std::array<const Sample *, 2> keys{right.data(), key.data()};
    SpaceItEngine engine;
    if (!engine.prepare({48000.0, 64, 2, 2}))
        return false;

    // Swap the output lanes in place. Writing either lane before reading both corrupts the swap.
    engine.process(ProcessContext<Sample>{inputs, outputs, keys, left.size()}, {});
    for (std::size_t i = 0; i < left.size(); ++i)
        if (!sameBits(right[i], leftBefore[i]) || !sameBits(left[i], rightBefore[i]))
            return false;

    return key == std::array{Sample{123}, Sample{-1}, Sample{99}, Sample{12}} && engine.latencySamples() == 0;
}

} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        const std::string_view test = argc == 2 ? argv[1] : "";
        const bool passed =
            test == "pass_through_bits" && passThroughBits<float>() && passThroughBits<double>();
        if (!passed)
            std::cerr << test << " failed\n";
        return passed ? 0 : 1;
    });
}
