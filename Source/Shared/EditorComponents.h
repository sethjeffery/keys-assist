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

class HelpButton final : public juce::TextButton
{
public:
    explicit HelpButton(std::function<void(bool)> showHelp);
    void layout(int editorWidth);
    void paintButton(juce::Graphics&, bool, bool) override;
};

class HelpPanel final : public juce::Component
{
public:
    using Entries = std::initializer_list<std::pair<const char*, const char*>>;
    explicit HelpPanel(Entries);
    void resized() override;

private:
    struct HelpLabel : juce::Label {
        using juce::Label::Label;
        int layoutForWidth(int width);
        void paint(juce::Graphics&) override;
        juce::TextLayout layout;
    };
    juce::OwnedArray<HelpLabel> headings, descriptions;
};

class HelpPage final : public juce::Component
{
public:
    HelpPage(juce::Component&, HelpPanel::Entries);
    void showHelp(bool);
    void resized() override;

private:
    juce::Component& controls;
    HelpPanel documentation;
};

class PluginTabs final : public juce::TabbedComponent
{
public:
    PluginTabs();
    void paint(juce::Graphics&) override;
};

class PluginTabLook : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawTabButton(juce::TabBarButton&, juce::Graphics&, bool hover, bool down) override;
    void drawTabAreaBehindFrontButton(juce::TabbedButtonBar&, juce::Graphics&, int, int) override {}
};

inline void styleControlLabel(juce::Label& label)
{
    label.setText(label.getText().toUpperCase(), juce::dontSendNotification);
    label.setFont(juce::FontOptions("Helvetica Neue", "Light", 11.f).withKerningFactor(.06f));
    label.setColour(juce::Label::textColourId, juce::Colour(0xffb6c0c6));
}

class GlobalPanel final : public juce::Component
{
public:
    static constexpr int topPadding = 16;
    static constexpr int playbackX = 24;
    static constexpr int midiX = 400;
    static constexpr int columnWidth = 320;

    GlobalPanel();
    ~GlobalPanel() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        heading(g, "Playback", playbackX, 12 + topPadding);
        heading(g, "MIDI Routing", midiX, 12 + topPadding);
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
        styleControlLabel(label);
        label.setBorderSize({});
        label.setBounds(x, y, width, 20);
        control.setBounds(x, y + 22, width, 32);
    }

    static void stepper(juce::Label& label, juce::Slider& slider, int x, int y)
    {
        field(label, slider, x, y, 210);
        slider.setSize(128, 32);
    }

private:
    PluginTabLook look;
};
