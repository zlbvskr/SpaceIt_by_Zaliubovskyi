// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItPanel.h"

namespace spaceit::ui
{
using namespace panel_detail;

void SpaceItEditor::Panel::syncStreams(double elapsed)
{
    if (activity == 0)
        return;

    dsp::EditorAnalysisFrame frame;
    const bool gotAnalysis = owner.readAnalysis(activity, frame);
    if (gotAnalysis)
    {
        lastAnalysis = frame;
        haveAnalysis = true;
    }

    const bool gotSamples = readMonitorBatches();
    if (gotAnalysis || (gotSamples && haveAnalysis))
    {
        key.setFrame(lastAnalysis, elapsed, reduced);
        main.setFrame(lastAnalysis, elapsed, reduced);
        return;
    }
    key.updateTime(elapsed);
    main.updateTime(elapsed);
}

bool SpaceItEditor::Panel::readMonitorBatches()
{
    if (monitorTap == 0 || monitorScratch == nullptr)
        return false;
    bool gotSamples = false;
    for (int batch = 0; batch < 4; ++batch)
    {
        MonitorStreamInfo info;
        auto &frames = monitorScratch->frames;
        const auto count = owner.readMonitorStreams(monitorTap, frames, info);
        if (count == 0)
            break;
        unpackMonitorFrames(count);
        pushMonitorRuns(std::span(frames).first(count), info.format);
        gotSamples = true;
    }
    return gotSamples;
}

void SpaceItEditor::Panel::unpackMonitorFrames(std::size_t count)
{
    auto &scratch = *monitorScratch;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto &frame = scratch.frames[i];
        scratch.keyL[i] = frame.keyLeft;
        scratch.keyR[i] = frame.keyRight;
        scratch.dryL[i] = frame.dryLeft;
        scratch.dryR[i] = frame.dryRight;
        scratch.wetL[i] = frame.wetLeft;
        scratch.wetR[i] = frame.wetRight;
    }
}

void SpaceItEditor::Panel::pushMonitorRuns(std::span<const MonitorSampleFrame> frames,
                                           MonitorStreamFormat format)
{
    const auto &scratch = *monitorScratch;
    constexpr auto bypassMask = MonitorSampleFrame::flagHostBypassed | MonitorSampleFrame::flagInternalBypass;
    constexpr auto runMask =
        bypassMask | MonitorSampleFrame::flagAuditionHold | MonitorSampleFrame::flagKeyStereo;
    std::size_t start = 0;
    while (start < frames.size())
    {
        const auto flags = frames[start].flags & runMask;
        auto end = start + 1;
        while (end < frames.size() && (frames[end].flags & runMask) == flags)
            ++end;
        if ((flags & bypassMask) == 0)
        {
            key.pushAudioSamples({.primary = {scratch.keyL.data() + start, scratch.keyR.data() + start},
                                  .sampleCount = end - start,
                                  .sampleRateHz = format.sampleRate,
                                  .stereo = (flags & MonitorSampleFrame::flagKeyStereo) != 0});
            if ((flags & MonitorSampleFrame::flagAuditionHold) == 0)
                main.pushAudioSamples({.primary = {scratch.wetL.data() + start, scratch.wetR.data() + start},
                                       .dry = {scratch.dryL.data() + start, scratch.dryR.data() + start},
                                       .sampleCount = end - start,
                                       .sampleRateHz = format.sampleRate,
                                       .stereo = format.mainChannels >= 2});
        }
        start = end;
    }
}
} // namespace spaceit::ui
