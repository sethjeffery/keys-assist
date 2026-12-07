// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <JuceHeader.h>

void drawPluginTitle(juce::Graphics&, const juce::String& title, int editorWidth);

class PlaybackButton final : public juce::TextButton
{
public:
    PlaybackButton() : TextButton("Start playback")
    {
        setComponentID("playStop");
        setClickingTogglesState(true);
    }

    void update(bool manual, bool requested, bool playing)
    {
        setEnabled(manual);
        setToggleState(requested, juce::dontSendNotification);
        setButtonText((manual ? requested : playing) ? "Stop playback" : "Start playback");
        if (running != playing)
        {
            running = playing;
            repaint();
        }
    }

    void layout(int editorWidth)
    {
        setBounds(editorWidth - 64, 17, 40, 40);
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto circle = getLocalBounds().toFloat().reduced(2);
        const auto centre = circle.getCentre();
        if (isEnabled() && (highlighted || down))
        {
            g.setColour(juce::Colours::white.withAlpha(down ? 0.18f : 0.10f));
            g.fillEllipse(circle);
        }

        const auto colour = running ? juce::Colour(0xff59d1bf) : juce::Colours::white;
        g.setColour(colour.withAlpha(isEnabled() || running ? 1.0f : 0.5f));
        g.drawEllipse(circle, hasKeyboardFocus(true) ? 2.0f : 1.0f);
        if (running)
        {
            g.fillRoundedRectangle(centre.x - 6, centre.y - 6, 12, 12, 1);
        }
        else
        {
            juce::Path triangle;
            triangle.addTriangle(centre.x - 4, centre.y - 7,
                                 centre.x - 4, centre.y + 7,
                                 centre.x + 8, centre.y);
            g.fillPath(triangle);
        }
    }

private:
    bool running = false;
};

inline const juce::Colour pluginBackground{0xff10181d};
inline const juce::Colour tabContentColour{0xff1b272e};

class PluginTabs final : public juce::TabbedComponent
{
public:
    PluginTabs();
    void paint(juce::Graphics&) override;
};

class PluginTabLook : public juce::LookAndFeel_V4
{
public:
    void drawTabButton(juce::TabBarButton&, juce::Graphics&, bool hover, bool down) override;
    void drawTabAreaBehindFrontButton(juce::TabbedButtonBar&, juce::Graphics&, int, int) override {}
};

class GlobalPanel final : public juce::Component
{
public:
    static constexpr int playbackX = 24;
    static constexpr int midiX = 400;
    static constexpr int columnWidth = 320;

    GlobalPanel();
    ~GlobalPanel() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        heading(g, "Playback", playbackX, 12);
        heading(g, "MIDI Routing", midiX, 12);
    }

    static void heading(juce::Graphics& g, const juce::String& text, int x, int y)
    {
        g.setColour(juce::Colour(0xffedf5f6));
        g.setFont(juce::FontOptions(15.f, juce::Font::bold));
        g.drawText(text, x, y, columnWidth, 24, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff445761));
        g.fillRect(x, y + 26, columnWidth, 1);
    }

    static void field(juce::Label& label, juce::Component& control, int x, int y, int width = columnWidth)
    {
        label.setFont(juce::FontOptions(13.f));
        label.setBorderSize({});
        label.setBounds(x, y, width, 20);
        control.setBounds(x, y + 22, width, 32);
    }

private:
    juce::LookAndFeel_V4 look;
};
