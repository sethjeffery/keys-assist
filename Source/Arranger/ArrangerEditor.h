// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "../Shared/MidiControls.h"
#include "ArrangerProcessor.h"
#include <bitset>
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
    int selected=0,note=-1,node=-1,lane=0,controllerHeight=164,noteVelocity=100;
    double zoom=1;
    int beatsPerBar() const;
    double barTicks() const;
    double playheadTick() const;
    void refreshVelocity();
    void layoutName();
    void editSection(int slot);
    void showSectionMenu();
    void refreshControllers();
    void showCCMenu();
    void clearLearn();
    void setGlobal(const char* id,float value);
    void commit(); void refresh(); void refreshNames(); void refreshLearn(); void timerCallback() override;
    struct SectionButton:juce::TextButton {
        ArrangerEditor* owner=nullptr;int slot=-1;bool dragging=false,dropTarget=false,dropAfter=false;
        juce::String barLength;
        bool playIconClick=false,playIconHovered=false;
        void updateIconHover(bool hovered);
        void mouseEnter(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent&) override;
        void mouseExit(const juce::MouseEvent&) override;
        enum class State { inactive, ready, active, queued };
        State playback=State::inactive;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
    };
    int dropSlot(juce::Point<int>) const;
    void reorderSection(int source,int target);
    struct FlatLook:PluginTabLook {
        void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
        void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool) override;
    } look;
    struct Roll:juce::Component {
        ArrangerEditor& owner;
        bool controller=false;
        enum class Drag { none, create, left, right, move, copy, box };
        Drag drag=Drag::none;
        juce::Point<int> anchor;
        juce::Rectangle<int> marquee;
        std::bitset<arranger::maxNotes> selection;
        std::vector<arranger::Note> clipboard, preview;
        struct DragNote { int index; arranger::Note original; };
        std::vector<DragNote> originals;
        void clearSelection();
        void selectNotes(juce::Rectangle<int>);
        void syncSelection();
        Drag edge(const arranger::Note&,float x) const;
        void moveNotes(int64_t ticks,int pitches);
        bool canInsert(const std::vector<arranger::Note>&) const;
        bool insert(const std::vector<arranger::Note>&);
        juce::Rectangle<float> noteBounds(const arranger::Note&) const;
        Roll(ArrangerEditor& o,bool c):owner(o),controller(c) { setWantsKeyboardFocus(true); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseMagnify(const juce::MouseEvent&,float) override;
        bool keyPressed(const juce::KeyPress&) override;
        float valueY(int value) const { return 8+(127-value)*(getHeight()-16.f)/127; }
        int yValue(int y) const { return juce::jlimit(0,127,juce::roundToInt((getHeight()-8-y)*127.f/(getHeight()-16))); }
        double xTick(float) const; float tickX(double) const;
        int hit(juce::Point<int>) const;
    } roll,curve;
    struct EditorScale:juce::Component {
        ArrangerEditor& owner;
        bool timeline;
        EditorScale(ArrangerEditor& o,bool time):owner(o),timeline(time){setInterceptsMouseClicks(false,false);}
        void paint(juce::Graphics&) override;
    } ruler{*this,true},ccAxis{*this,false};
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
    struct PianoViewport:juce::Viewport {
        std::function<void()> onScroll;
        juce::Point<int> previousPosition;
        void visibleAreaChanged(const juce::Rectangle<int>& area) override {
            if(area.getPosition()==previousPosition)return;
            previousPosition=area.getPosition();
            if(onScroll)onScroll();
        }
    } viewport;
    juce::Viewport keyboardView,ccView;
    bool movingViewport=false;
    juce::Component performancePanel;
    GlobalPanel globalPanel;
    keys_assist::FadeInControl fadeIn{globalPanel,arrangerProcessor.parameters};
    HelpPage arrangementsPage, globalPage;
    PluginTabs tabs;
    PlaybackButton play;
    HelpButton help;
    juce::Label listHeading{"","ARRANGEMENTS"},name;
    juce::Label actionSeparator,velocitySeparator;
    std::array<SectionButton,8> sections;
    struct IconButton:juce::TextButton {
        enum class Icon { duplicate, overflow, pencil, selection, midi, follow };
        IconButton(Icon glyph,const char* title);
        Icon icon;
    };
    juce::TextButton add{"+"};
    IconButton duplicate{IconButton::Icon::duplicate,"Duplicate arrangement"},
               overflow{IconButton::Icon::overflow,"Arrangement actions"},
               pencil{IconButton::Icon::pencil,"Rename arrangement"},
               learn{IconButton::Icon::midi,"MIDI Learn"},
               follow{IconButton::Icon::follow,"Follow Playback"},
               drawMode{IconButton::Icon::pencil,"Draw mode"},
               selectMode{IconButton::Icon::selection,"Select mode"};
    juce::TextButton addCC{"+"},removeCC{juce::String::fromUTF8("\xe2\x88\x92")};
    juce::ComboBox length,grid,next,transition,mode,ccSelector;
    juce::Slider velocity,channel,offset,tempo,transpose;
    juce::ToggleButton notesPass{"Pass MIDI Notes"},ccPass{"Pass MIDI CC"},run{"Run"};
    std::array<juce::Label,11> labels;
    juce::TooltipWindow tooltips{this};
    int freeSlot() const;
};
