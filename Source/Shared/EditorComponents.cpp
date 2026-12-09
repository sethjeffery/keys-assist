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

HelpButton::HelpButton(std::function<void(bool)> onHelpChanged) : TextButton("?")
{
    setComponentID("help");
    setTitle("Show control help");
    setTooltip("Show control help");
    setClickingTogglesState(true);
    onClick = [this, showHelp = std::move(onHelpChanged)] {
        const bool showing = getToggleState();
        const auto action = showing ? "Return to controls" : "Show control help";
        setTitle(action);
        setTooltip(action);
        showHelp(showing);
    };
}

void HelpButton::layout(int editorWidth)
{
    setBounds(editorWidth - 64, 17, 40, 40);
}

void HelpButton::paintButton(juce::Graphics& g, bool, bool)
{
    const auto circle = getLocalBounds().toFloat().reduced(2);
    const bool focused = hasKeyboardFocus(true);
    g.setColour(getToggleState() ? juce::Colour(0xff59d1bf) : juce::Colours::white);
    g.drawEllipse(circle, focused ? 2.f : 1.f);
    g.setFont(juce::FontOptions(18.f, juce::Font::bold));
    g.drawText(getButtonText(), circle, juce::Justification::centred);
}

int HelpPanel::HelpLabel::layoutForWidth(int width)
{
    juce::AttributedString text;
    text.setLineSpacing(2.f);
    text.append(getText(), getFont(), findColour(juce::Label::textColourId));
    layout.createLayout(text, (float) width);
    return (int)std::ceil(layout.getHeight());
}
void HelpPanel::HelpLabel::paint(juce::Graphics& g)
{
    layout.draw(g, getLocalBounds().toFloat());
}

HelpPanel::HelpPanel(Entries entries)
{
    for (const auto& [heading, description] : entries)
    {
        auto addLabel = [&](auto& destination, const char* text, juce::FontOptions font, juce::Colour colour) {
            auto* label = destination.add(new HelpLabel({}, juce::String::fromUTF8(text)));
            label->setFont(font);
            label->setColour(juce::Label::textColourId, colour);
            addAndMakeVisible(label);
        };
        addLabel(headings, heading, juce::FontOptions(14.f, juce::Font::bold), juce::Colour(0xffedf5f6));
        addLabel(descriptions, description, juce::FontOptions(13.f), juce::Colour(0xffbacbd3));
    }
}

void HelpPanel::resized()
{
    const int columnWidth = getWidth() / 2;
    const int textWidth = columnWidth - 48;
    if (textWidth <= 0)
        return;

    const int rows = (headings.size() + 1) / 2;
    int y = 18;
    for (int i = 0; i < headings.size(); ++i)
    {
        if (i == rows)
            y = 18;
        const int x = 24 + (i / rows) * columnWidth;
        const int headingHeight = headings[i]->layoutForWidth(textWidth);
        headings[i]->setBounds(x, y, textWidth, headingHeight);
        y += headingHeight + 2;
        const int descriptionHeight = descriptions[i]->layoutForWidth(textWidth);
        descriptions[i]->setBounds(x, y, textWidth, descriptionHeight);
        y += descriptionHeight + 24;
    }
}

HelpPage::HelpPage(juce::Component& panel, HelpPanel::Entries entries)
    : controls(panel), documentation(entries)
{
    addAndMakeVisible(controls);
    addChildComponent(documentation);
}

void HelpPage::showHelp(bool showing)
{
    controls.setVisible(!showing);
    documentation.setVisible(showing);
}

void HelpPage::resized()
{
    controls.setBounds(getLocalBounds());
    documentation.setBounds(getLocalBounds());
}
