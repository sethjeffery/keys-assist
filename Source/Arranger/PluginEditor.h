// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "PluginProcessor.h"
class ArrangerEditor : public juce::AudioProcessorEditor,private juce::Timer {
public:
    explicit ArrangerEditor(ArrangerProcessor&);
    ~ArrangerEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    ArrangerProcessor& arrangerProcessor;
    arranger::Song data;
    int selected=0,note=-1,node=-1;
    double zoom=1;
    double barTicks() const;
    void commit(); void refresh(); void timerCallback() override;
    struct FlatLook:juce::LookAndFeel_V4 {
        void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
    } look;
    struct Roll:juce::Component {
        ArrangerEditor& owner; bool controller=false,resize=false; int dragX=0,dragY=0;
        arranger::Note original;
        Roll(ArrangerEditor& o,bool c):owner(o),controller(c) { setWantsKeyboardFocus(true); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;
        double xTick(float) const; float tickX(double) const;
        int hit(juce::Point<int>) const;
    } roll,curve;
    struct Keys:juce::Component { void paint(juce::Graphics&) override; } keys;
    juce::Viewport viewport,keyboardView,ccView;
    juce::Label title,status,name,help,songName;
    std::array<juce::TextButton,8> sections;
    juce::TextButton remove{"Delete"},up{"Up"},down{"Down"};
    juce::TextButton add{"+ Add"},duplicate{"Duplicate"},clear{"Clear"},cancel{"Cancel queue"},restart{"Restart"};
    juce::ComboBox length,grid,next,meter,transition,preset,mode,zoomChoice;
    juce::Slider velocity,channel,trigger,cc,offset,tempo;
    juce::ToggleButton notesPass{"Pass notes"},ccPass{"Pass controllers"},run{"Run"};
    std::array<juce::Label,12> labels;
    int freeSlot() const;
    void loadPreset(int);
};
