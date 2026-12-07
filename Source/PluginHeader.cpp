// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginHeader.h"
#include <BinaryData.h>

void drawPluginTitle(juce::Graphics& g, const juce::String& title)
{
    const auto overlay = juce::ImageCache::getFromMemory(BinaryData::overlay_png, BinaryData::overlay_pngSize);
    g.drawImage(overlay, juce::Rectangle<float>(0, 0, overlay.getWidth() * 0.5f, overlay.getHeight() * 0.5f));
    g.setColour(juce::Colour(0xff59d1bf));
    g.setFont(juce::FontOptions("Helvetica Neue", "Light", 12.0f).withKerningFactor(0.15f));
    g.drawText("KEYS ASSIST", 24, 10, 300, 18, juce::Justification::centredLeft);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions("Avenir Next", "Demi Bold", 26.0f));
    g.drawText(title, 24, 27, 400, 33, juce::Justification::centredLeft);
}

GlobalPanel::GlobalPanel()
{
    const juce::Colour outline(0xff445761), accent(0xff43c6b1);
    look.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff192329));
    look.setColour(juce::ComboBox::outlineColourId, outline);
    look.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff33454e));
    look.setColour(juce::Slider::textBoxOutlineColourId, outline);
    look.setColour(juce::Slider::thumbColourId, accent);
    look.setColour(juce::ToggleButton::tickColourId, accent);
    setLookAndFeel(&look);
}
