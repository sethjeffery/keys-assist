// SPDX-License-Identifier: AGPL-3.0-only
#include "EditorComponents.h"
#include <BinaryData.h>

void drawPluginTitle(juce::Graphics& g, const juce::String& title, int editorWidth)
{
    const auto overlay = juce::ImageCache::getFromMemory(BinaryData::overlay_png, BinaryData::overlay_pngSize);
    {
        const juce::Graphics::ScopedSaveState state(g);
        g.setOpacity(0.5f);
        g.drawImageTransformed(overlay, juce::AffineTransform::scale(-0.5f, 0.5f).translated((float) editorWidth, 0.0f));
    }
    g.setColour(juce::Colour(0xff59d1bf));
    g.setFont(juce::FontOptions("Helvetica Neue", "Light", 12.0f).withKerningFactor(0.15f));
    g.drawText("KEYS ASSIST", 24, 10, 300, 18, juce::Justification::centredLeft);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions("Avenir Next", "Demi Bold", 26.0f));
    g.drawText(title, 24, 27, 400, 33, juce::Justification::centredLeft);
}

namespace {
constexpr float tabRadius = 5.0f;
}

PluginTabs::PluginTabs() : TabbedComponent(juce::TabbedButtonBar::TabsAtTop)
{
    setTabBarDepth(36);
    setOutline(0);
}

void PluginTabs::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().withTrimmedTop(getTabBarDepth()).toFloat();
    juce::Path content;
    content.addRoundedRectangle(area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                                tabRadius, tabRadius, false, true, true, true);
    g.setColour(tabContentColour);
    g.fillPath(content);
}

void PluginTabLook::drawTabButton(juce::TabBarButton& button, juce::Graphics& g, bool hover, bool)
{
    const auto area = button.getLocalBounds();
    const bool selected = button.isFrontTab();
    if (selected)
    {
        juce::Path tab;
        tab.addRoundedRectangle(0.0f, 0.0f, (float) area.getWidth(), (float) area.getHeight(),
                                tabRadius, tabRadius, true, true, false, false);
        g.setColour(tabContentColour);
        g.fillPath(tab);
    }

    g.setColour(juce::Colour(selected || hover ? 0xffedf5f6 : 0xffa5b7c1));
    g.setFont(juce::FontOptions(14.f, juce::Font::bold));
    g.drawText(button.getButtonText(), area, juce::Justification::centred);
    if (selected || button.hasKeyboardFocus(false))
    {
        g.setColour(juce::Colour(0xff43c6b1));
        g.fillRect(area.withTop(area.getBottom() - 2));
    }
}

void PluginTabLook::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                         const juce::Colour& colour, bool hover, bool down)
{
    const auto fill = down ? juce::Colour(0xff43c6b1) : hover ? colour.brighter(.15f) : colour;
    g.setColour(fill.withMultipliedAlpha(button.isEnabled() ? 1.f : .55f));
    g.fillRect(button.getLocalBounds());
}

GlobalPanel::GlobalPanel()
{
    const juce::Colour outline(0xff445761), accent(0xff43c6b1);
    look.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff192329));
    look.setColour(juce::ComboBox::outlineColourId, outline);
    look.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2b3b43));
    look.setColour(juce::Slider::textBoxOutlineColourId, outline);
    look.setColour(juce::Slider::thumbColourId, accent);
    look.setColour(juce::ToggleButton::tickColourId, accent);
    setLookAndFeel(&look);
}
