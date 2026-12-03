// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

AnalysisGraph::Handle AnalysisGraph::hitTestHandle(juce::Point<float> pos) const noexcept
{
    if (isOutput || window.isEmpty())
        return Handle::none;

    const auto plot = plotBounds();
    const float lx = xForFrequency(lowCutHz);
    const float hx = xForFrequency(highCutHz);
    const float dl = std::abs(pos.x - lx);
    const float dh = std::abs(pos.x - hx);
    const bool inTabY = pos.y >= plot.getBottom() - 10.0f && pos.y <= window.getBottom() + 2.0f;
    const bool inLineY = pos.y >= plot.getY() && pos.y <= window.getBottom();
    const float thresh = inTabY ? 11.0f : (inLineY ? 6.0f : 0.0f);
    if (thresh <= 0.0f)
        return Handle::none;

    if (dl <= thresh && dh <= thresh)
        return dl <= dh ? Handle::low : Handle::high;
    if (dl <= thresh)
        return Handle::low;
    if (dh <= thresh)
        return Handle::high;
    return Handle::none;
}

void AnalysisGraph::mouseMove(const juce::MouseEvent &e)
{
    if (isOutput || !isEnabled())
        return;
    const auto next = hitTestHandle(e.position);
    setMouseCursor(next != Handle::none ? juce::MouseCursor::LeftRightResizeCursor
                                        : juce::MouseCursor::NormalCursor);
    if (next != hoveredHandle)
    {
        hoveredHandle = next;
        updateChip();
        repaint();
    }
}

void AnalysisGraph::mouseExit(const juce::MouseEvent &)
{
    if (activeHandle == Handle::none && hoveredHandle != Handle::none)
    {
        hoveredHandle = Handle::none;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        updateChip();
        repaint();
    }
}

void AnalysisGraph::mouseDown(const juce::MouseEvent &e)
{
    if (isOutput || !isEnabled() || !e.mods.isLeftButtonDown() || e.getNumberOfClicks() > 1)
        return;

    const auto target = hitTestHandle(e.position);
    if (target == Handle::none)
        return;

    activeHandle = target;
    hoveredHandle = target;
    lastDragX = e.position.x;
    dragFreqHz = target == Handle::high ? highCutHz : lowCutHz;
    if (auto *param = (target == Handle::high ? highCutParam : lowCutParam))
        param->beginChangeGesture();
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    updateChip();
    repaint();
}

void AnalysisGraph::mouseDrag(const juce::MouseEvent &e)
{
    if (activeHandle == Handle::none || !isEnabled())
        return;

    const auto plot = plotBounds();
    if (plot.getWidth() <= 1.0f)
        return;

    const float rawDx = e.position.x - lastDragX;
    lastDragX = e.position.x;
    const float scale = e.mods.isShiftDown() ? 0.20f : 1.0f;
    const double deltaNormX = static_cast<double>(rawDx * scale) / static_cast<double>(plot.getWidth());
    const double ratio = std::pow(SpectrumAnalyzer::maxHz / SpectrumAnalyzer::minHz, deltaNormX);
    dragFreqHz = std::clamp(dragFreqHz * ratio, 20.0, 20000.0);

    const bool isLow = (activeHandle == Handle::low);
    const double opposite = isLow ? highCutHz : lowCutHz;
    const double clampedHz = readEdgeClampHz(dragFreqHz, opposite, isLow);
    dragFreqHz = clampedHz;
    if (auto *param = (isLow ? lowCutParam : highCutParam))
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(clampedHz)));
    syncFilterParameters();
}

void AnalysisGraph::mouseUp(const juce::MouseEvent &)
{
    if (activeHandle == Handle::none)
        return;
    if (auto *param = (activeHandle == Handle::high ? highCutParam : lowCutParam))
        param->endChangeGesture();
    activeHandle = Handle::none;
    updateChip();
    repaint();
}

void AnalysisGraph::mouseDoubleClick(const juce::MouseEvent &e)
{
    if (isOutput || !isEnabled())
        return;
    const auto target = hitTestHandle(e.position);
    if (target == Handle::none)
        return;
    if (auto *param = (target == Handle::high ? highCutParam : lowCutParam))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->getDefaultValue());
        param->endChangeGesture();
    }
    syncFilterParameters();
}
} // namespace spaceit::ui
