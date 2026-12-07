// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../PluginHeader.h"
#include "PluginProcessor.h"
class ArrangerEditor : public juce::AudioProcessorEditor,private juce::Timer {
public:
    explicit ArrangerEditor(ArrangerProcessor&);
    ~ArrangerEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    ArrangerProcessor& arrangerProcessor;
    uint64_t displayedRevision=0;
    arranger::Song data;
    int selected=0,note=-1,node=-1,controllerHeight=164,noteVelocity=100;
    double zoom=1;
    double barTicks() const;
    void clearLearn();
    void setGlobal(const char* id,float value);
    void commit(); void refresh(); void refreshNames(); void refreshLearn(); void timerCallback() override;
    struct SectionButton:juce::TextButton {
        ArrangerEditor* owner=nullptr;int slot=-1;bool dragging=false,dropTarget=false,dropAfter=false;
        juce::String triggerName;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
    };
    int dropSlot(juce::Point<int>) const;
    void reorderSection(int source,int target);
    struct FlatLook:juce::LookAndFeel_V4 {
        void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
        void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool) override;
        void drawTabButton(juce::TabBarButton&,juce::Graphics&,bool,bool) override;
    } look;
    struct Roll:juce::Component {
        ArrangerEditor& owner; bool controller=false,resize=false,creating=false; int dragX=0,dragY=0;
        arranger::Note original;
        Roll(ArrangerEditor& o,bool c):owner(o),controller(c) { setWantsKeyboardFocus(true); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent&) override;
        void mouseMagnify(const juce::MouseEvent&,float) override;
        bool keyPressed(const juce::KeyPress&) override;
        float valueY(int value) const { return 8+(127-value)*(getHeight()-16.f)/127; }
        int yValue(int y) const { return juce::jlimit(0,127,juce::roundToInt((getHeight()-8-y)*127.f/(getHeight()-16))); }
        double xTick(float) const; float tickX(double) const;
        int hit(juce::Point<int>) const;
    } roll,curve;
    struct Divider:juce::Component {
        ArrangerEditor& owner;int initial=164;
        explicit Divider(ArrangerEditor& o):owner(o){setMouseCursor(juce::MouseCursor::UpDownResizeCursor);setName("Controller height");}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
    } divider;
    struct Keys:juce::Component {
        ArrangerEditor& owner;int pressed=-1;bool held=false;
        explicit Keys(ArrangerEditor& o):owner(o){setName("Piano keyboard");}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void visibilityChanged() override;
    } keys;
    juce::Viewport viewport,keyboardView,ccView;
    juce::Component performancePanel;
    GlobalPanel globalPanel;
    juce::TabbedComponent tabs{juce::TabbedButtonBar::TabsAtTop};
    PlaybackButton play;
    juce::Label name;
    std::array<SectionButton,8> sections;
    juce::TextButton remove{"Delete"};
    juce::TextButton add{"Add+"},duplicate{"Duplicate"},clear{"Clear"},learn{"Learn trigger"};
    juce::ComboBox length,grid,next,transition,mode;
    juce::Slider velocity,channel,cc,offset,tempo,transpose;
    juce::ToggleButton notesPass{"Pass MIDI Notes"},ccPass{"Pass MIDI CC"},run{"Run"};
    std::array<juce::Label,11> labels;
    int freeSlot() const;
};
