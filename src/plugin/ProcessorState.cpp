// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItProcessor.h"
#include "ProcessorCommands.h"
#include "dsp/SessionState.h"

namespace spaceit::plugin
{
using namespace processor_detail;

void SpaceItProcessor::getStateInformation(juce::MemoryBlock &data)
{
    const std::lock_guard lock(sessionMutex);
    FrozenRevision captured;
    if (capturedToHost.tryRead(captured) && captured.revision == restoreRevision.load())
        savedFrozen = captured.shape;
    const auto shape = getFreezeStatus() == dsp::FreezeStatus::live ? dsp::FrozenShape{} : savedFrozen;
    const auto encoded = dsp::encodeSessionState({loadParameters(), shape});
    data.replaceAll(encoded.data(), encoded.size());
}

void SpaceItProcessor::setStateInformation(const void *data, int size)
{
    if (size < 0 || (data == nullptr && size != 0))
        return;
    const auto bytes = size == 0
                           ? std::span<const std::byte>{}
                           : std::span{static_cast<const std::byte *>(data), static_cast<std::size_t>(size)};
    const auto decoded = dsp::decodeSessionState(bytes);
    if (!decoded)
        return;

    const std::lock_guard lock(sessionMutex);
    const auto revision = restoreRevision.load() + 2;
    restoreRevision.store(revision - 1);
    applyRestoredParameters(decoded->parameters);
    savedFrozen = decoded->frozen;
    issueCommand(freezeRequest,
                 dsp::validFrozenShape(savedFrozen) ? dsp::FreezeStatus::captured : dsp::FreezeStatus::live);
    issueCommand(monitorRequest, dsp::MonitorMode::normal);
    restoredToAudio.publish({revision, savedFrozen});
    restoreRevision.store(revision);
}

void SpaceItProcessor::requestFreeze(bool enabled)
{
    const std::lock_guard lock(sessionMutex);
    if (enabled != (getFreezeStatus() != dsp::FreezeStatus::live))
        issueCommand(freezeRequest, enabled ? dsp::FreezeStatus::pending : dsp::FreezeStatus::live);
}

void SpaceItProcessor::requestMonitor(dsp::MonitorMode mode)
{
    const std::lock_guard lock(sessionMutex);
    issueCommand(monitorRequest, mode);
}

dsp::FreezeStatus SpaceItProcessor::getFreezeStatus() const noexcept
{
    return commandValue<dsp::FreezeStatus>(freezeRequest.load());
}

dsp::MonitorMode SpaceItProcessor::getMonitorMode() const noexcept
{
    return commandValue<dsp::MonitorMode>(monitorRequest.load());
}

void SpaceItProcessor::updateAudioControls() noexcept
{
    const auto revision = restoreRevision.load();
    if ((revision & 1) != 0)
        return;

    const auto latestParameters = loadParameters();
    const auto latestFreeze = freezeRequest.load();
    const auto latestMonitor = monitorRequest.load();
    if (restoreRevision.load() != revision)
        return;

    if (revision != audioRevision)
    {
        (void)restoredToAudio.tryRead(pendingRestore);
        // A newer restore may have overtaken the controls we just read. Retain
        // the payload for the block that sees its matching APVTS revision.
        if (pendingRestore.revision != revision)
            return;
        engine.restoreFrozenShape(pendingRestore.shape);
        audioRevision = revision;
    }

    audioParameters = latestParameters;
    if (latestFreeze != audioFreezeRequest)
    {
        const auto freeze = commandValue<dsp::FreezeStatus>(latestFreeze);
        // Captured denotes a persisted or acknowledged shape. Only an explicit
        // Pending command arms capture if a lower sample rate drops that shape.
        if (freeze != dsp::FreezeStatus::captured)
            engine.requestFreeze(freeze == dsp::FreezeStatus::pending);
        audioFreezeRequest = latestFreeze;
    }
    if (latestMonitor != audioMonitorRequest)
    {
        engine.requestMonitor(commandValue<dsp::MonitorMode>(latestMonitor));
        audioMonitorRequest = latestMonitor;
    }
}

void SpaceItProcessor::publishAudioState() noexcept
{
    const auto &shape = engine.frozenShape();
    if (audioRevision != lastPublished.revision || shape != lastPublished.shape)
    {
        lastPublished = {audioRevision, shape};
        capturedToHost.publish(lastPublished);
    }
    acknowledgeCommand(freezeRequest, audioFreezeRequest, engine.freezeStatus());
    acknowledgeCommand(monitorRequest, audioMonitorRequest, engine.requestedMonitor());
}
} // namespace spaceit::plugin
