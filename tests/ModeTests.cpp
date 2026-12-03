// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "dsp/SpaceItEngine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <numbers>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace
{
using namespace spaceit::dsp;
constexpr double rate = 48000.0;
using Plane = std::vector<double>;
using Pair = std::array<Plane, 2>;

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

double tone(std::size_t i, double hz, double amplitude)
{
    return amplitude * std::sin(2.0 * std::numbers::pi_v<double> * hz * static_cast<double>(i) / rate);
}

ParameterSnapshot deepCut()
{
    ParameterSnapshot p;
    p.spacePercent = 100;
    p.maxCutDb = 18;
    p.sensitivityDb = -40;
    p.releaseMs = 20;
    return p;
}

void process(SpaceItEngine &engine, const Pair &dry, Pair &out, const Pair *key, std::size_t first,
             std::size_t count, const ParameterSnapshot &p, std::size_t ch = 2, bool bypass = false)
{
    const std::array in{dry[0].data() + first, dry[1].data() + first};
    const std::array output{out[0].data() + first, out[1].data() + first};
    const std::array aux{key ? key->at(0).data() + first : nullptr, key ? key->at(1).data() + first : nullptr};
    const std::array events{ParameterEvent{0, p}};
    engine.process<double>({std::span(in).first(ch), std::span(output).first(ch),
                            std::span(aux).first(key ? 2 : 0), count, bypass},
                           events);
}

bool sameBits(const Plane &a, const Plane &b)
{
    return std::ranges::equal(a, b, [](double x, double y) {
        return std::bit_cast<std::uint64_t>(x) == std::bit_cast<std::uint64_t>(y);
    });
}

struct StereoSignals
{
    Pair dry;
    Pair key;
};

StereoSignals makeStereoSignals(double center)
{
    constexpr std::size_t size = 24000;
    StereoSignals signals{.dry = {Plane(size), Plane(size)}, .key = {Plane(size), Plane(size)}};
    auto &[dry, key] = signals;
    for (std::size_t i = 0; i < size; ++i)
    {
        const auto mid = tone(i, center, .3);
        const auto side = tone(i, center, .19) * (i % 401 < 200 ? 1 : -1);
        dry[0][i] = mid + side;
        dry[1][i] = mid - side;
        key[0][i] = tone(i, center, .5);
        key[1][i] = -key[0][i];
    }
    dry[0][0] = -0.0;
    return signals;
}

struct StereoCase
{
    bool midSide{};
    double focus{};
    std::size_t mainChannels{2};
    double space{100.0};
};

void verifyStereoFocus(const StereoSignals &signals, auto render)
{
    const auto &[dry, key] = signals;
    for (const double focus : {-100.0, 100.0})
    {
        const auto lrEnd = render({.focus = focus}, key);
        const std::size_t untouched = focus < 0 ? 1 : 0;
        require(std::ranges::equal(lrEnd[untouched] | std::views::drop(6000),
                                   dry[untouched] | std::views::drop(6000)),
                "L/R endpoint touches dry lane");
        require(lrEnd[1 - untouched] != dry[1 - untouched], "L/R endpoint failed to cut");
        const auto msEnd = render({.midSide = true, .focus = focus}, key);
        double error = 0, affected = 0;
        const auto sign = focus > 0 ? 1.0 : -1.0;
        for (std::size_t i = 6000; i < dry[0].size(); ++i)
        {
            const auto l = msEnd[0][i] - dry[0][i];
            const auto r = msEnd[1][i] - dry[1][i];
            error = std::max(error, std::abs(l + sign * r));
            affected = std::max(affected, std::abs(l - sign * r));
        }
        require(error < 1e-12 && affected > .05, "wrong M/S endpoint projection");
        std::cout << "focus=" << focus << " untouched_ms_peak_error=" << error << " affected_peak=" << affected
                  << '\n';
    }
}

void stereo()
{
    SpaceItEngine probe;
    require(probe.prepare({rate, 257, 2, 2}), "prepare");
    const auto signals = makeStereoSignals(probe.bandCentersHz()[17]);
    const auto &[dry, key] = signals;
    const auto render = [&](StereoCase setup, const Pair &aux) {
        SpaceItEngine engine;
        require(engine.prepare({rate, 257, setup.mainChannels, 2}), "prepare");
        auto p = deepCut();
        p.spacePercent = setup.space;
        p.focus = setup.focus;
        p.midSide = setup.midSide;
        const auto size = dry[0].size();
        Pair out{Plane(size), Plane(size)};
        process(engine, dry, out, &aux, 0, size, p, setup.mainChannels);
        require(engine.latencySamples() == 0, "latency");
        return out;
    };

    const auto lr = render({}, key);
    const auto ms = render({.midSide = true}, key);
    require(sameBits(lr[0], ms[0]) && sameBits(lr[1], ms[1]), "center differs between bases");
    auto dual = key;
    dual[1] = dual[0];
    const auto dualOutput = render({.midSide = true}, dual);
    require(sameBits(lr[0], dualOutput[0]) && sameBits(lr[1], dualOutput[1]), "anti-phase key cancels");
    const auto monoLr = render({.mainChannels = 1}, key);
    const auto monoMs = render({.midSide = true, .focus = -100.0, .mainChannels = 1}, key);
    require(sameBits(monoLr[0], monoMs[0]), "mono follows focus");
    const auto neutral = render({.midSide = true, .focus = 100.0, .space = 0.0}, key);
    require(sameBits(dry[0], neutral[0]) && sameBits(dry[1], neutral[1]), "neutral lost bits");
    verifyStereoFocus(signals, render);
}

constexpr std::size_t freezeSampleCount = 24577;

StereoSignals makeFreezeSignals(double center)
{
    constexpr auto size = freezeSampleCount;
    StereoSignals signals{.dry = {Plane(size), Plane(size)}, .key = {Plane(size), Plane(size)}};
    auto &[dry, key] = signals;
    for (std::size_t i = 0; i < size; ++i)
    {
        dry[0][i] = dry[1][i] = tone(i, center, .5);
        key[0][i] = key[1][i] = i > 64 ? tone(i, center, .8) : 0.0;
    }
    return signals;
}

std::size_t verifyCaptureAndDisconnect()
{
    constexpr auto size = freezeSampleCount;
    SpaceItEngine engine;
    require(engine.prepare({rate, 257, 2, 2}), "prepare");
    const auto signals = makeFreezeSignals(engine.bandCentersHz()[17]);
    const auto &[dry, key] = signals;
    Pair out{Plane(size), Plane(size)};

    auto p = deepCut();
    p.spacePercent = 0.0;
    engine.requestFreeze(true);
    process(engine, dry, out, &key, 0, 0, p);
    require(engine.freezeStatus() == FreezeStatus::pending && engine.samplePosition() == 0,
            "zero block consumed pending");
    process(engine, dry, out, &key, 0, 65, p);
    require(engine.freezeStatus() == FreezeStatus::pending, "silence captured");
    std::size_t position = 65;
    while (engine.freezeStatus() != FreezeStatus::captured && position < 4000)
    {
        process(engine, dry, out, &key, position, 1, p);
        ++position;
    }
    const auto captured = engine.frozenShape();
    const auto captureSample = position - 1;
    require(validFrozenShape(captured) && captured.activity == engine.analysisFrame().activity,
            "capture is not the normalized live frame");
    require(sameBits(Plane(dry[0].begin(), dry[0].begin() + static_cast<Plane::difference_type>(position)),
                     Plane(out[0].begin(), out[0].begin() + static_cast<Plane::difference_type>(position))),
            "SPACE zero was not neutral");
    p.spacePercent = 100.0;
    p.rangeLowHz = 10000;
    p.sensitivityDb = -12;
    process(engine, dry, out, nullptr, position, 10000, p);
    require(engine.freezeStatus() == FreezeStatus::captured && engine.frozenShape() == captured &&
                engine.analysisFrame().keyStatus == KeyStatus::disabled,
            "disconnect or live controls changed capture");
    require(!std::ranges::equal(std::span(out[0]).subspan(position + 6000, 3000),
                                std::span(dry[0]).subspan(position + 6000, 3000)),
            "captured shape did not cut");
    position += 10000;
    engine.requestFreeze(false);
    process(engine, dry, out, nullptr, position, size - position, p);
    require(engine.freezeStatus() == FreezeStatus::live && engine.frozenShape() == FrozenShape{},
            "unfreeze did not clear persistence");
    require(std::ranges::equal(std::span(out[0]).last(1000), std::span(dry[0]).last(1000)),
            "live disconnect did not settle neutral");
    return captureSample;
}

void verifyFreezeRestore()
{
    FrozenShape upper{};
    upper.geometryVersion = freezeGeometryVersion;
    upper.activity[0] = .4;
    upper.activity.back() = .9;
    SpaceItEngine before;
    before.restoreFrozenShape(upper);
    require(before.prepare({8000, 7, 1, 0}), "low rate prepare");
    require(before.frozenShape().activity.front() == .4 && before.frozenShape().activity.back() == 0,
            "rate restriction failed");
    require(before.prepare({rate, 7, 1, 0}) && before.frozenShape().activity.back() == 0,
            "unavailable band resurrected");
    before.restoreFrozenShape(upper);
    require(before.frozenShape() == upper && before.freezeStatus() == FreezeStatus::captured,
            "restore after prepare failed");
    upper.activity[0] = 0;
    before.restoreFrozenShape(upper);
    require(before.prepare({8000, 7, 1, 0}) && before.freezeStatus() == FreezeStatus::live,
            "all unavailable shape stayed captured");
}

void verifyFreezeFade()
{
    FreezeControl fade;
    fade.prepare({.sampleRate = rate, .availableBands = bandCount});
    fade.request(true, 0);
    fade.reset();
    require(fade.status() == FreezeStatus::pending, "ordinary reset dropped pending");
    std::array<double, bandCount> live{};
    live[0] = .5;
    require(fade.atTick(live, 16)[0] == .5 && fade.status() == FreezeStatus::captured, "capture boundary");
    live[0] = 1.0;
    require(fade.atTick(live, 16 + 480)[0] == .75 && fade.atTick(live, 16 + 960)[0] == .5, "freeze shape fade");
    fade.request(false, 1008);
    require(fade.atTick(live, 1008 + 480)[0] == .75 && fade.atTick(live, 1008 + 960)[0] == 1.0,
            "unfreeze shape fade");
}

void freeze()
{
    const auto captureSample = verifyCaptureAndDisconnect();
    verifyFreezeRestore();
    verifyFreezeFade();
    std::cout << "capture_sample=" << captureSample << " freeze_fade_samples=960 disconnect_and_restore=pass\n";
}

} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        require(argc == 2, "expected case name");
        const std::string_view test{argv[1]};
        if (test == "stereo")
            stereo();
        else if (test == "freeze")
            freeze();
        else
            require(false, "unknown case");
        return 0;
    });
}
