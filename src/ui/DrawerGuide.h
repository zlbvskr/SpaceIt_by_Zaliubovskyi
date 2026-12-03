// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ControlLabel.h"
#include "DrawerDrawing.h"

namespace spaceit::ui
{
class SettingsDrawer::GuideScrollView final : public juce::Component
{
  public:
    GuideScrollView(const skin::EngravingRenderer &engraving, const juce::Image &plateRef, ControlLabel label,
                    juce::String fullBodyText, std::function<void()> onEscapeCb)
        : plate(plateRef), titleText(label.title), bodyText(std::move(fullBodyText)),
          escapeCb(std::move(onEscapeCb)), bodyFont(engraving.makeFont({.font = skin::EngravingFont::cormorant,
                                                                        .height = 12.5f,
                                                                        .tracking = 0.01f,
                                                                        .tabularFigures = false}))
    {
        setComponentID(label.id);
        setName(titleText);
        setTitle(titleText);
        setDescription(bodyText);
        setWantsKeyboardFocus(true);
        setAccessible(true);
    }

    [[nodiscard]] const juce::String &text() const noexcept { return bodyText; }
    [[nodiscard]] float scrollOffset() const noexcept { return scrollPx; }
    [[nodiscard]] float maxScrollOffset() const noexcept
    {
        return std::max(0.0f, totalContentHeight - viewportHeight());
    }
    [[nodiscard]] bool canScroll() const noexcept { return maxScrollOffset() > 0.5f; }

    void setText(juce::String nextText)
    {
        if (nextText == bodyText)
            return;
        bodyText = std::move(nextText);
        setDescription(bodyText);
        scrollPx = 0.0f;
        wrappedValid = false;
        if (isShowing())
        {
            ensureWrapped();
            repaint();
        }
    }

    void scrollTo(float nextPx)
    {
        const float clamped = std::clamp(nextPx, 0.0f, maxScrollOffset());
        if (std::abs(clamped - scrollPx) > 0.1f)
        {
            scrollPx = clamped;
            repaint();
        }
    }

    void ensureWrapped()
    {
        const float maxW = std::max(40.0f, textViewport().getWidth());
        if (wrappedValid && std::abs(lastWrapWidth - maxW) <= 0.5f)
            return;
        rewrap();
        lastWrapWidth = maxW;
        wrappedValid = true;
        scrollPx = std::clamp(scrollPx, 0.0f, maxScrollOffset());
    }

    void visibilityChanged() override
    {
        if (isShowing())
            ensureWrapped();
    }

    void parentHierarchyChanged() override
    {
        if (isShowing())
            ensureWrapped();
    }

    void resized() override
    {
        wellClip.clear();
        const auto outer = getLocalBounds().toFloat().reduced(1.0f);
        if (!outer.isEmpty())
        {
            wellClip.addRoundedRectangle(outer, 4.0f);
            recessShadowFill = juce::FillType(juce::ColourGradient{
                juce::Colour{0xff141619}.withAlpha(0.18f), outer.getX(), outer.getY(),
                juce::Colour{0xff141619}.withAlpha(0.0f), outer.getX(), outer.getY() + 10.0f, false});
        }
        const float maxW = std::max(40.0f, textViewport().getWidth());
        if (std::abs(lastWrapWidth - maxW) > 0.5f)
            wrappedValid = false;
        if (isShowing())
            ensureWrapped();
    }

    void paint(juce::Graphics &g) override
    {
        const auto outer = getLocalBounds().toFloat().reduced(1.0f);
        if (outer.isEmpty())
            return;

        // Recessed brushed-metal well with upper-left inner recess shadow and lower-right lip.
        {
            juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(wellClip);
            drawer_detail::paintBrushedPatch(g, plate, getPosition(), outer, 1.0f, 0.10f);
            g.setFillType(recessShadowFill);
            g.fillRect(outer.withHeight(10.0f));
        }

        g.setColour(juce::Colour{0xff383b40}.withAlpha(0.88f));
        g.drawRoundedRectangle(outer, 4.0f, 1.0f);
        g.setColour(juce::Colour{0xfff1f3f4}.withAlpha(0.40f));
        g.drawRoundedRectangle(outer.reduced(1.0f), 3.0f, 0.75f);

        paintGuideText(g);
        paintScrollbar(g);

        if (hasKeyboardFocus(false))
            skin::drawFocusRect(g, outer.expanded(1.0f), 5.0f);
    }

    void mouseMove(const juce::MouseEvent &e) override
    {
        const bool over = canScroll() && scrollbarTrackBounds().expanded(4.0f, 2.0f).contains(e.position);
        if (over != thumbHovered)
        {
            thumbHovered = over;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent &) override
    {
        if (thumbHovered)
        {
            thumbHovered = false;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent &e) override
    {
        grabKeyboardFocus();
        if (!canScroll() || !e.mods.isLeftButtonDown())
            return;
        const auto track = scrollbarTrackBounds();
        if (track.expanded(6.0f, 4.0f).contains(e.position))
        {
            const auto thumb = scrollbarThumbBounds(track);
            thumbDragging = true;
            if (thumb.expanded(4.0f).contains(e.position))
                dragOffsetInThumb = e.position.y - thumb.getY();
            else
            {
                dragOffsetInThumb = thumb.getHeight() * 0.5f;
                dragThumbToY(e.position.y - dragOffsetInThumb, track, thumb.getHeight());
            }
            repaint();
        }
    }

    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!thumbDragging || !canScroll())
            return;
        const auto track = scrollbarTrackBounds();
        const auto thumb = scrollbarThumbBounds(track);
        dragThumbToY(e.position.y - dragOffsetInThumb, track, thumb.getHeight());
    }

    void mouseUp(const juce::MouseEvent &) override
    {
        if (thumbDragging)
        {
            thumbDragging = false;
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel) override
    {
        if (canScroll() && wheel.deltaY != 0.0f)
            scrollTo(scrollPx - wheel.deltaY * lineHeightPx() * 2.4f);
    }

    bool keyPressed(const juce::KeyPress &key) override
    {
        const int code = key.getKeyCode();
        if (code == juce::KeyPress::escapeKey && escapeCb)
        {
            escapeCb();
            return true;
        }
        if (code == juce::KeyPress::downKey)
        {
            scrollTo(scrollPx + lineHeightPx());
            return true;
        }
        if (code == juce::KeyPress::upKey)
        {
            scrollTo(scrollPx - lineHeightPx());
            return true;
        }
        if (code == juce::KeyPress::pageDownKey)
        {
            scrollTo(scrollPx + viewportHeight() * 0.85f);
            return true;
        }
        if (code == juce::KeyPress::pageUpKey)
        {
            scrollTo(scrollPx - viewportHeight() * 0.85f);
            return true;
        }
        if (code == juce::KeyPress::homeKey)
        {
            scrollTo(0.0f);
            return true;
        }
        if (code == juce::KeyPress::endKey)
        {
            scrollTo(maxScrollOffset());
            return true;
        }
        return false;
    }

    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        class Handler final : public juce::AccessibilityHandler
        {
          public:
            explicit Handler(GuideScrollView &g)
                : juce::AccessibilityHandler(g, juce::AccessibilityRole::staticText), owner(g)
            {
            }
            juce::String getTitle() const override { return owner.titleText; }
            juce::String getDescription() const override { return owner.bodyText; }
            juce::String getHelp() const override
            {
                return "Scroll with Up/Down, PageUp/PageDown, or mouse wheel.";
            }

          private:
            GuideScrollView &owner;
        };
        return std::make_unique<Handler>(*this);
    }

  private:
    void paintGuideText(juce::Graphics &g) const
    {
        const auto viewport = textViewport();
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(viewport.getSmallestIntegerContainer());

        const float lineAdvance = lineHeightPx();
        const int firstLine = std::max(0, static_cast<int>(std::floor(scrollPx / lineAdvance)));
        const int lastLine =
            std::min(static_cast<int>(linePaths.size()) - 1,
                     static_cast<int>(std::ceil((scrollPx + viewport.getHeight()) / lineAdvance)));
        const float baseX = static_cast<float>(juce::roundToInt(viewport.getX()));
        for (int idx = firstLine; idx <= lastLine; ++idx)
        {
            const auto &linePath = linePaths[static_cast<std::size_t>(idx)];
            if (linePath.isEmpty())
                continue;
            const float baseY = static_cast<float>(
                juce::roundToInt(viewport.getY() + static_cast<float>(idx) * lineAdvance - scrollPx + 12.0f));
            g.setColour(juce::Colour{0xffeef1f3}.withAlpha(0.30f));
            g.fillPath(linePath, juce::AffineTransform::translation(baseX + 0.6f, baseY + 0.6f));
            g.setColour(juce::Colour{0xff1c1e21}.withAlpha(0.95f));
            g.fillPath(linePath, juce::AffineTransform::translation(baseX, baseY));
        }
    }

    void paintScrollbar(juce::Graphics &g) const
    {
        if (!canScroll())
            return;

        const auto track = scrollbarTrackBounds();
        g.setColour(juce::Colour{0xff33363b}.withAlpha(0.36f));
        g.fillRoundedRectangle(track, track.getWidth() * 0.5f);

        const auto thumb = scrollbarThumbBounds(track);
        g.setColour(juce::Colour{0xff555a60}.withAlpha(thumbHovered || thumbDragging ? 0.96f : 0.84f));
        g.fillRoundedRectangle(thumb, thumb.getWidth() * 0.5f);
        g.setColour(juce::Colour{0xffedf0f2}.withAlpha(0.58f));
        g.drawRoundedRectangle(thumb.reduced(0.5f), thumb.getWidth() * 0.5f, 0.7f);
    }

    static constexpr float lineHeightPx() noexcept { return 18.75f; } // 12.5 px * 1.5 line-height

    [[nodiscard]] juce::Rectangle<float> textViewport() const noexcept
    {
        return getLocalBounds().toFloat().reduced(12.0f, 9.0f).withTrimmedRight(14.0f);
    }

    [[nodiscard]] float viewportHeight() const noexcept { return std::max(1.0f, textViewport().getHeight()); }

    [[nodiscard]] juce::Rectangle<float> scrollbarTrackBounds() const noexcept
    {
        const auto b = getLocalBounds().toFloat();
        return {b.getRight() - 12.0f, 8.0f, 5.0f, std::max(12.0f, b.getHeight() - 16.0f)};
    }

    [[nodiscard]] juce::Rectangle<float> scrollbarThumbBounds(juce::Rectangle<float> track) const noexcept
    {
        const float maxScroll = maxScrollOffset();
        const float vh = viewportHeight();
        const float frac = std::clamp(vh / std::max(vh, totalContentHeight), 0.14f, 1.0f);
        const float thumbH = std::max(16.0f, track.getHeight() * frac);
        const float travel = std::max(1.0f, track.getHeight() - thumbH);
        const float t = maxScroll > 0.0f ? scrollPx / maxScroll : 0.0f;
        return {track.getX(), track.getY() + travel * t, track.getWidth(), thumbH};
    }

    void dragThumbToY(float topY, juce::Rectangle<float> track, float thumbH)
    {
        const float travel = std::max(1.0f, track.getHeight() - thumbH);
        const float frac = std::clamp((topY - track.getY()) / travel, 0.0f, 1.0f);
        scrollTo(frac * maxScrollOffset());
    }

    void rewrap()
    {
        wrappedLines.clear();
        const float maxW = std::max(40.0f, textViewport().getWidth());
        juce::StringArray paragraphs;
        paragraphs.addLines(bodyText);

        for (int p = 0; p < paragraphs.size(); ++p)
        {
            const auto &para = paragraphs[p];
            if (para.isEmpty())
            {
                wrappedLines.emplace_back();
                continue;
            }
            juce::StringArray words;
            words.addTokens(para, " ", "");
            juce::String currentLine;
            for (const auto &word : words)
            {
                const juce::String candidate = currentLine.isEmpty() ? word : (currentLine + " " + word);
                if (!currentLine.isEmpty() && juce::TextLayout::getStringWidth(bodyFont, candidate) > maxW)
                {
                    wrappedLines.push_back(currentLine);
                    currentLine = word;
                }
                else
                {
                    currentLine = candidate;
                }
            }
            if (currentLine.isNotEmpty())
                wrappedLines.push_back(currentLine);
        }
        totalContentHeight = static_cast<float>(wrappedLines.size()) * lineHeightPx() + 4.0f;
        linePaths.clear();
        linePaths.reserve(wrappedLines.size());
        for (const auto &line : wrappedLines)
        {
            juce::Path path;
            if (line.isNotEmpty())
            {
                juce::GlyphArrangement arrangement;
                arrangement.addLineOfText(bodyFont, line, 0.0f, 0.0f);
                arrangement.createPath(path);
            }
            linePaths.push_back(std::move(path));
        }
    }

    const juce::Image &plate;
    juce::String titleText;
    juce::String bodyText;
    std::function<void()> escapeCb;
    juce::Font bodyFont;
    juce::Path wellClip;
    juce::FillType recessShadowFill;
    std::vector<juce::String> wrappedLines;
    std::vector<juce::Path> linePaths;
    float scrollPx{};
    float totalContentHeight{};
    float dragOffsetInThumb{};
    float lastWrapWidth{-1.0f};
    bool thumbHovered{};
    bool thumbDragging{};
    bool wrappedValid{};
};
} // namespace spaceit::ui
