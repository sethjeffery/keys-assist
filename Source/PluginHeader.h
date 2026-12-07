#pragma once
#include <JuceHeader.h>

inline void drawPluginTitle(juce::Graphics& g, const juce::String& title)
{
    g.setColour(juce::Colour(0xff59d1bf));
    g.setFont(juce::FontOptions("Helvetica Neue", "Light", 13.0f).withKerningFactor(0.15f));
    g.drawText("KEYS ASSIST", 24, 10, 300, 18, juce::Justification::centredLeft);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions("Avenir Next", "Demi Bold", 26.0f));
    g.drawText(title, 24, 27, 400, 33, juce::Justification::centredLeft);
}

class PlaybackButton final : public juce::TextButton
{
public:
    PlaybackButton() : TextButton("Start playback")
    {
        setComponentID("playStop");
        setClickingTogglesState(true);
    }

    void update(bool manual, bool running)
    {
        setEnabled(manual);
        setToggleState(running, juce::dontSendNotification);
        setButtonText(running ? "Stop playback" : "Start playback");
    }

    void layout(int editorWidth)
    {
        setBounds(editorWidth - 64, 17, 40, 40);
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto circle = getLocalBounds().toFloat().reduced(2);
        const auto centre = circle.getCentre();
        const bool running = getToggleState();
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
};
