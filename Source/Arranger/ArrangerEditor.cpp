// SPDX-License-Identifier: AGPL-3.0-only
#include "ArrangerEditor.h"
#include "../Shared/HostControls.h"
namespace {
const juce::Colour bg(0xff141d22),panel(0xff202c33),buttonSurface(0xff2b3b43),line(0xff34434b),accent(0xff43c6b1),ink(0xffe0e5e8);
constexpr int row=14,barWidth=656,firstSectionY=101,sectionIconWidth=28;
constexpr int sectionLeft=12,sectionWidth=190,editorLeft=sectionLeft+sectionWidth+12,pianoLeft=editorLeft+64;
juce::String noteName(int pitch) { return pitch<0 ? juce::String("-") : juce::MidiMessage::getMidiNoteName(pitch,true,true,4); }
}
void ArrangerEditor::FlatLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour& c,bool over,bool pressed) {
    const auto* icon=dynamic_cast<IconButton*>(&b);
    if(icon==nullptr || (icon->icon!=IconButton::Icon::pencil || b.getRadioGroupId()!=0) || over || pressed)
        PluginTabLook::drawButtonBackground(g,b,c,over,pressed);
    if(icon!=nullptr && b.getToggleState() && (icon->icon==IconButton::Icon::follow || b.getRadioGroupId()!=0)) {
        g.setColour(accent.withAlpha(.3f));g.fillRect(b.getLocalBounds());
    }
    if(auto* section=dynamic_cast<SectionButton*>(&b))if(section->dropTarget){g.setColour(accent);g.fillRect(0,section->dropAfter ? b.getHeight()-3:0,b.getWidth(),3);}
}
void ArrangerEditor::FlatLook::drawButtonText(juce::Graphics& g,juce::TextButton& b,bool over,bool pressed) {
    if(auto* section=dynamic_cast<SectionButton*>(&b)) {
        using State=SectionButton::State;
        const float y=b.getHeight()*.5f;
        const bool playHover=section->playback==State::ready && section->playIconHovered;
        g.setColour(playHover ? juce::Colour(0xffffcf74) : section->playback==State::active ? accent : ink.withAlpha(.7f));
        if(section->playback==State::inactive) {
            g.drawEllipse(9,y+1,5,5,1.25f);
            g.drawLine(14,y+3,14,y-7,1.25f);
            g.drawLine(14,y-7,19,y-4,1.25f);
        } else {
            if(section->playback==State::ready) {
                g.fillEllipse(8,y-7,14,14);
                g.setColour(panel);
            } else {
                g.drawEllipse(8,y-7,14,14,1.25f);
            }
            if(section->playback==State::queued) {
                g.drawLine(15,y-4,15,y,1.25f);
                g.drawLine(15,y,19,y,1.25f);
            } else {
                juce::Path triangle;
                triangle.addTriangle(13,y-3.5f,13,y+3.5f,19,y);
                g.fillPath(triangle);
            }
        }
        g.setColour(ink);g.setFont(juce::FontOptions(13.f));
        g.drawText(b.getButtonText(),b.getLocalBounds().withTrimmedLeft(sectionIconWidth+1).withTrimmedRight(45),juce::Justification::centredLeft,true);
        g.setColour(ink.withAlpha(.65f));g.drawText(section->barLength,b.getWidth()-45,0,35,b.getHeight(),juce::Justification::centredRight);
    } else if(auto* button=dynamic_cast<IconButton*>(&b)) {
        using Icon=IconButton::Icon;
        const auto icon=button->icon;
        const float x=icon==Icon::midi ? 16.f : b.getWidth()*.5f;
        const float y=b.getHeight()*.5f;
        g.setColour(ink.withAlpha(!b.isEnabled() ? .4f : icon==Icon::pencil ? .65f : 1.f));
        switch(icon) {
            case Icon::duplicate:
                g.drawRect(x-3,y-2,9.f,9.f,1.25f);
                g.drawLine(x-6,y+3,x-6,y-6,1.25f);
                g.drawLine(x-6,y-6,x+3,y-6,1.25f);
                break;
            case Icon::overflow:
                for(int dot:{-5,0,5})g.fillEllipse(x+dot-1.25f,y-1.25f,2.5f,2.5f);
                break;
            case Icon::pencil: {
                juce::Path path;
                path.startNewSubPath(x-6,y+6);path.lineTo(x-5,y+2);path.lineTo(x+3,y-6);
                path.lineTo(x+6,y-3);path.lineTo(x-2,y+5);path.closeSubPath();
                g.strokePath(path,juce::PathStrokeType(1.2f));
                break;
            }
            case Icon::selection: {
                for (float edge:{-6.f,6.f}) {
                    for (float dash:{-6.f,-1.f,4.f}) {
                        g.drawLine(x+dash,y+edge,x+dash+2.f,y+edge,1.2f);
                        g.drawLine(x+edge,y+dash,x+edge,y+dash+2.f,1.2f);
                    }
                }
                break;
            }
            case Icon::follow: {
                if(b.getToggleState())g.setColour(accent);
                juce::Path marker;
                marker.startNewSubPath(x-3,y-7);marker.lineTo(x+3,y-7);
                marker.lineTo(x+3,y-4);marker.lineTo(x,y-1);
                marker.lineTo(x-3,y-4);marker.closeSubPath();
                g.fillPath(marker);
                g.drawLine(x,y-1,x,y+7,1.3f);
                g.drawArrow({x-8,y+2,x+8,y+2},1.3f,4.f,4.5f);
                break;
            }
            case Icon::midi:
                g.drawRoundedRectangle(x-7,y-5,14.f,10.f,1.f,1.2f);
                for(int key:{-3,0,3})g.drawLine(x+key,y-5,x+key,y,1.2f);
                g.setFont(juce::FontOptions(13.f));
                g.drawText(b.getButtonText(),b.getLocalBounds().withTrimmedLeft(30).withTrimmedRight(7),juce::Justification::centredLeft);
                break;
        }
    } else juce::LookAndFeel_V4::drawButtonText(g,b,over,pressed);
}
ArrangerEditor::IconButton::IconButton(Icon glyph,const char* title):juce::TextButton(title),icon(glyph){
    setTitle(title);
    setTooltip(title);
}
int ArrangerEditor::beatsPerBar() const {
    return arrangerProcessor.hostMeter.load() && !data.manual ? arrangerProcessor.numerator.load() : 4;
}
double ArrangerEditor::barTicks() const {
    const int denominator=arrangerProcessor.hostMeter.load() && !data.manual ? arrangerProcessor.denominator.load() : 4;
    return beatsPerBar()*4.0/denominator*arranger::ppq;
}
double ArrangerEditor::playheadTick() const {
    return arrangerProcessor.running.load() && arrangerProcessor.playing.load()==selected
        ? arrangerProcessor.position.load()*arranger::ppq : -1;
}
ArrangerEditor::ArrangerEditor(ArrangerProcessor& p)
    : AudioProcessorEditor(p), arrangerProcessor(p), roll(*this,false), curve(*this,true), divider(*this), keys(*this),
      arrangementsPage(performancePanel,{
          {"Arrangements", "Click a row to edit it. While playing, click its play icon to request a switch. Drag rows to reorder."},
          {"Add and Duplicate", "Add a blank arrangement with + or duplicate the current one."},
          {"Rename and Actions", "Click the name or pencil to rename. Press Return to save or Escape to cancel. Use the menu to clear or delete the arrangement."},
          {"Length", "Sets the number of bars in the arrangement."},
          {"Next", "Loops this arrangement or switches to another at the end."},
          {"Quantize", "Sets the grid for placing and moving notes."},
          {"Velocity", "Sets the velocity of the selected note and new notes."},
          {"MIDI Learn", "Click, then play a MIDI note to assign it as a trigger. Press Escape to clear the trigger while learning."},
          {"Follow Playback", "Keeps the playhead and playing arrangement in view."},
          {"Piano roll", "Draw notes or resize either edge. In Select mode, drag a box to select notes for moving, copying or deletion. Command-drag copies notes."},
          {"Keyboard and timeline", "Click a key to audition it. Scroll to see more pitches or bars. Pinch to zoom in time."},
          {"CC Automation", "Add or select a CC lane. Click to add points, drag to edit, or press Delete to remove. Drag the divider to resize the editor."}
      }),
      globalPage(globalPanel,{
          {"Playback Mode", "Follow the host transport or start and stop manually."},
          {"Run / Play", "Starts or stops the arrangement in Manual mode."},
          {"Fade In", "Sets the MIDI expression (CC11) fade-in time at startup."},
          {"Manual BPM", "Sets the tempo in Manual mode."},
          {"Section Transition", "Sets when a requested arrangement starts. Live mode switches early in the bar or waits for the next bar."},
          {"Timing Offset", "Negative values advance playback. Positive values delay it."},
          {"Output MIDI Channel", "Sets the channel for generated notes and CC messages."},
          {"Pass MIDI Notes", "Forwards incoming performance notes to the instrument."},
          {"Pass MIDI CC", "Forwards incoming MIDI controller messages."},
          {"Transpose", "Shifts generated notes up or down in semitones."}
      }),
      help([this](bool showing) {
          arrangementsPage.showHelp(showing);
          globalPage.showHelp(showing);
      }) {
    p.copySong(data,&displayedRevision);
    selected=p.currentSectionIndex();
    setLookAndFeel(&look);
    look.setColour(juce::ComboBox::backgroundColourId,bg);look.setColour(juce::ComboBox::outlineColourId,line);
    look.setColour(juce::TextButton::buttonColourId,buttonSurface);look.setColour(juce::TextButton::textColourOffId,ink);
    look.setColour(juce::ToggleButton::tickColourId,accent);
    look.setColour(juce::Slider::thumbColourId,accent);look.setColour(juce::Slider::textBoxOutlineColourId,line);
    addAndMakeVisible(play);addAndMakeVisible(help);addAndMakeVisible(tabs);
    tabs.addTab("Arrangements",tabContentColour,&arrangementsPage,false);tabs.addTab("Global",tabContentColour,&globalPage,false);
    setWantsKeyboardFocus(true);
    for(auto* c:std::initializer_list<juce::Component*>{&name,&pencil,&listHeading,&add,&duplicate,&overflow,&length,&next,&velocity,&grid,&learn,&follow,&drawMode,&selectMode,&ccSelector,&addCC,&removeCC,&viewport,&keyboardView,&ccView,&divider,&ruler,&ccAxis,&actionSeparator,&velocitySeparator})performancePanel.addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&channel,&transition,&mode,&offset,&tempo,&transpose,&notesPass,&ccPass,&run})globalPanel.addAndMakeVisible(c);
    for(auto* separator:{&actionSeparator,&velocitySeparator}) {
        separator->setInterceptsMouseClicks(false,false);
        separator->setColour(juce::Label::backgroundColourId,line);
    }
    for (auto* button:{&drawMode,&selectMode}) {
        button->setRadioGroupId(1);
        button->setClickingTogglesState(true);
        button->onClick=[this] { roll.clearSelection(); roll.grabKeyboardFocus(); };
    }
    drawMode.setToggleState(true,juce::dontSendNotification);
    follow.setClickingTogglesState(true);
    follow.setTooltip("Follow Playback: keep the playhead and playing section in view.");
    styleControlLabel(listHeading);
    add.setTitle("Add arrangement");
    add.setTooltip("Add arrangement");
    name.setBorderSize({1,5,1,28});
    name.setEditable(true,false,true);
    name.setTooltip("Rename arrangement");
    pencil.onClick=[this]{name.showEditor();};
    name.onEditorShow=[this]{pencil.setVisible(false);};
    name.onEditorHide=[this]{pencil.setVisible(true);};
    name.onTextChange=[this]{
        auto& sectionName=data.sections[(size_t)selected].name;
        std::snprintf(sectionName.data(),sectionName.size(),"%s",name.getText().toRawUTF8());
        commit();refreshNames();layoutName();
    };
    for(int i=0;i<8;++i) {
        auto& button=sections[(size_t)i];button.owner=this;button.slot=i;performancePanel.addAndMakeVisible(button);
        button.setTooltip("While playing, click the play icon or Option-activate the row to open the section and request playback. Click the name to edit. Shift-click to edit while stopped. Drag to reorder.");
        button.onClick=[this,i]{
            const bool playingNow=arrangerProcessor.running.load();
            const auto modifiers=juce::ModifierKeys::getCurrentModifiersRealtime();
            const bool playTarget=sections[(size_t)i].playIconClick || modifiers.isAltDown();
            if(i!=selected)follow.setToggleState(false,juce::dontSendNotification);
            editSection(i);
            if(!modifiers.isShiftDown() &&
               (!playingNow || (playTarget && arrangerProcessor.playing.load()!=i)))
                arrangerProcessor.request(i);
        };
    }
    auto createSection=[this](bool copy){
        const int free=freeSlot();
        if(free<0)return;
        auto& section=data.sections[(size_t)free];
        section=copy ? data.sections[(size_t)selected] : arranger::Section{};
        section.trigger=-1;
        arranger::nameVerse(section,free+1);
        follow.setToggleState(false,juce::dontSendNotification);
        selected=free;data.count=std::max(data.count,free+1);
        roll.clearSelection();note=node=-1;lane=0;commit();refresh();
    };
    add.onClick=[createSection]{createSection(false);};
    duplicate.onClick=[createSection]{createSection(true);};
    overflow.onClick=[this]{showSectionMenu();};
    learn.onClick=[this]{if(arrangerProcessor.learnSlot.load()==selected)clearLearn();else{arrangerProcessor.learnSlot.store(selected);refreshLearn();}};
    learn.setTooltip("Click to learn or replace a MIDI trigger. While waiting, click again to cancel. Escape clears the trigger.");
    for(int i=1;i<=64;++i)length.addItem(juce::String(i)+(i==1 ? " bar" : " bars"),i);
    grid.addItemList({"1/1","1/2","1/4","1/8","1/16","1/8 triplet","1/16 triplet","1/8 dotted"},1);
    transition.addItemList({"Live: early / next bar","Immediate","Next beat","Next bar"},1);mode.addItemList({"Host Transport","Manual"},1);
    auto setupNumber=[](juce::Slider& s,double lo,double hi){s.setRange(lo,hi,1);s.setSliderStyle(juce::Slider::IncDecButtons);s.setTextBoxStyle(juce::Slider::TextBoxLeft,false,52,24);};
    setupNumber(velocity,1,127);setupNumber(channel,1,16);setupNumber(tempo,20,300);setupNumber(transpose,-12,12);
    offset.setRange(-300,300,1);offset.setSliderStyle(juce::Slider::LinearHorizontal);offset.setTextBoxStyle(juce::Slider::TextBoxRight,false,82,24);offset.setTextValueSuffix(" ms");offset.setDoubleClickReturnValue(true,0);
    length.onChange=[this]{data.sections[(size_t)selected].bars=length.getSelectedId();commit();refresh();};
    grid.onChange=[this]{const int values[]={3840,1920,960,480,240,320,160,720};data.grid=values[std::max(0,grid.getSelectedId()-1)];commit();};
    next.onChange=[this]{data.sections[(size_t)selected].next=next.getSelectedId()-2;commit();};
    transition.onChange=[this]{setGlobal("transition",(float)(transition.getSelectedId()-1));};
    mode.onChange=[this]{setGlobal("run",0);setGlobal("clock",mode.getSelectedId()==2?1.f:0.f);refresh();};
    velocity.onValueChange=[this]{noteVelocity=(int)velocity.getValue();auto& s=data.sections[(size_t)selected];if(note>=0 && note<s.count){s.notes[(size_t)note].velocity=(int)velocity.getValue();commit();}};
    channel.onValueChange=[this]{setGlobal("channel",(float)channel.getValue());};
    ccSelector.setTitle("Select CC automation lane");
    addCC.setTooltip("Add CC automation lane");
    removeCC.setTooltip("Remove selected CC automation lane");
    addCC.setTitle("Add CC automation lane");
    removeCC.setTitle("Remove selected CC automation lane");
    ccSelector.onChange=[this]{
        if(ccSelector.getSelectedId()==0)return;
        lane=ccSelector.getSelectedId()-1;node=-1;refreshControllers();curve.repaint();
    };
    addCC.onClick=[this]{showCCMenu();};
    removeCC.onClick=[this]{
        auto& section=data.sections[(size_t)selected];
        if(section.laneCount==0)return;
        auto current=section.lanes.begin()+lane;
        std::move(current+1,section.lanes.begin()+section.laneCount,current);
        --section.laneCount;node=-1;commit();refreshControllers();
    };
    offset.onValueChange=[this]{setGlobal("offset",(float)offset.getValue());};tempo.onValueChange=[this]{setGlobal("tempo",(float)tempo.getValue());};transpose.onValueChange=[this]{setGlobal("transpose",(float)transpose.getValue());};
    notesPass.onClick=[this]{setGlobal("passNotes",notesPass.getToggleState()?1.f:0.f);};ccPass.onClick=[this]{setGlobal("passCC",ccPass.getToggleState()?1.f:0.f);};run.onClick=[this]{setGlobal("run",run.getToggleState()?1.f:0.f);};
    play.onClick=[this]{
        setGlobal("run",play.getToggleState()?1.f:0.f);
        run.setToggleState(data.run,juce::dontSendNotification);
    };
    const char* names[]={"Length","Next","Velocity","Output MIDI Channel","CC","Quantize","Section Transition","Playback Mode","Manual BPM","Timing Offset","Transpose (semitones)"};
    for(int i=0;i<11;++i){if(i==4)continue;((i<3) || i==5?performancePanel:globalPanel).addAndMakeVisible(labels[(size_t)i]);labels[(size_t)i].setText(names[i],juce::dontSendNotification);styleControlLabel(labels[(size_t)i]);}
    viewport.setViewedComponent(&roll,false);keyboardView.setViewedComponent(&keys,false);ccView.setViewedComponent(&curve,false);
    viewport.setScrollBarsShown(true,true);keyboardView.setScrollBarsShown(false,false);ccView.setScrollBarsShown(false,false);
    setResizable(true,true);
    setResizeLimits(880,650,2400,1600);
    setSize(980,782);refresh();
    viewport.onScroll=[this]{
        if(!movingViewport)follow.setToggleState(false,juce::dontSendNotification);
        keyboardView.setViewPosition(0,viewport.getViewPositionY());
        ccView.setViewPosition(viewport.getViewPositionX(),0);
        ruler.repaint();
    };
    {
        const juce::ScopedValueSetter<bool> positioning(movingViewport,true);
        viewport.setViewPosition(0,(127-71)*row);
    }
    startTimerHz(30);timerCallback();
}
ArrangerEditor::~ArrangerEditor(){stopTimer();viewport.onScroll={};arrangerProcessor.stopAudition();arrangerProcessor.learnSlot.store(-1);setLookAndFeel(nullptr);}
void ArrangerEditor::clearLearn(){arrangerProcessor.cancelMidiLearn();data.sections[(size_t)selected].trigger=-1;commit();refreshNames();}
bool ArrangerEditor::keyPressed(const juce::KeyPress& key) {
    if (key==juce::KeyPress::escapeKey) {
        clearLearn();
        return true;
    }
    if (tabs.getCurrentTabIndex()==0 && key.getModifiers().isCommandDown())
        return roll.keyPressed(key);
    return false;
}
void ArrangerEditor::setGlobal(const char* id,float value){
    auto* parameter=arrangerProcessor.parameters.getParameter(id);
    keys_assist::sendParameterGesture(*parameter, parameter->convertTo0to1(value));
    arrangerProcessor.copySong(data,&displayedRevision);
}
void ArrangerEditor::commit(){arrangerProcessor.update(data,false);arrangerProcessor.copySong(data,&displayedRevision);refreshVelocity();roll.repaint();curve.repaint();}
void ArrangerEditor::showSectionMenu(){
    int enabled=0;
    for(int i=0;i<data.count;++i)enabled+=data.sections[(size_t)i].enabled;
    juce::PopupMenu menu;
    menu.addItem(1,"Clear");
    menu.addItem(2,"Delete",enabled>1);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&overflow),
        [editor=juce::Component::SafePointer<ArrangerEditor>(this),slot=selected,revision=displayedRevision](int result){
            if(!editor || result==0 || editor->selected!=slot || editor->arrangerProcessor.revision()!=revision)return;
            auto& section=editor->data.sections[(size_t)slot];
            if(result==1) {
                section.count=0;
                for(auto& controller:section.lanes)controller.nodeCount=0;
            } else {
                editor->arrangerProcessor.cancelMidiLearn();
                for(auto& other:editor->data.sections)if(other.next==slot)other.next=-1;
                section={};section.enabled=false;
                editor->follow.setToggleState(false,juce::dontSendNotification);
                editor->selected=0;
                while(!editor->data.sections[(size_t)editor->selected].enabled)++editor->selected;
                editor->lane=0;
            }
            editor->roll.clearSelection();
            editor->note=editor->node=-1;
            editor->commit();editor->refresh();
        });
}
void ArrangerEditor::layoutName(){
    const int textWidth=juce::GlyphArrangement::getStringWidthInt(name.getFont(),name.getText());
    pencil.setBounds(std::min(name.getRight()-26,name.getX()+8+textWidth),13,26,26);
}
void ArrangerEditor::refreshNames(){
    for(int i=0;i<8;++i){auto& b=sections[(size_t)i];b.setVisible(i<data.count && data.sections[(size_t)i].enabled);b.setButtonText(data.sections[(size_t)i].name.data());const int bars=data.sections[(size_t)i].bars;b.barLength=juce::String(bars)+(bars==1 ? " bar" : " bars");b.repaint();}
    next.clear(juce::dontSendNotification);next.addItem("Loop",1);
    for(int i:data.order)if(i<data.count && data.sections[(size_t)i].enabled)next.addItem(juce::String(data.sections[(size_t)i].name.data()),i+2);
    next.setSelectedId(data.sections[(size_t)selected].next+2,juce::dontSendNotification);
    refreshLearn();
}
void ArrangerEditor::refreshLearn(){
    bool learning=arrangerProcessor.learnSlot.load()==selected;
    const int trigger=data.sections[(size_t)selected].trigger;
    learn.setButtonText(learning ? "Play a MIDI note..." : trigger<0 ? "MIDI Learn" : "Trigger: "+noteName(trigger));
}
void ArrangerEditor::refreshVelocity(){
    const auto& section=data.sections[(size_t)selected];
    labels[2].setText(note>=0 && note<section.count ? noteName(section.notes[(size_t)note].pitch)+" VELOCITY" : "NEW NOTE VELOCITY",juce::dontSendNotification);
}
void ArrangerEditor::showCCMenu(){
    const auto& section=data.sections[(size_t)selected];
    if(section.laneCount>=arranger::maxLanes)return;
    keys_assist::UsedControllers used{};
    for(int i=0;i<section.laneCount;++i)used[(size_t)section.lanes[(size_t)i].cc]=true;
    keys_assist::showControllerPicker(addCC,used,-1,
        [editor=juce::Component::SafePointer<ArrangerEditor>(this),slot=selected,revision=displayedRevision](int cc){
            if(!editor || editor->selected!=slot || editor->arrangerProcessor.revision()!=revision)return;
            auto& current=editor->data.sections[(size_t)slot];
            editor->lane=current.laneCount++;
            auto& added=current.lanes[(size_t)editor->lane];
            added={};
            added.cc=cc;
            editor->node=-1;
            editor->commit();editor->refreshControllers();
        });
}
void ArrangerEditor::refreshControllers(){
    const auto& section=data.sections[(size_t)selected];
    lane=juce::jlimit(0,std::max(0,section.laneCount-1),lane);
    ccSelector.clear(juce::dontSendNotification);
    for(int i=0;i<section.laneCount;++i) {
        const int number=section.lanes[(size_t)i].cc;
        ccSelector.addItem(keys_assist::controllerLabel(number),i+1);
    }
    ccSelector.setSelectedId(section.laneCount>0 ? lane+1 : 0,juce::dontSendNotification);
    ccSelector.setEnabled(section.laneCount>0);
    const bool hasCC=section.laneCount>0;
    for(auto* component:std::initializer_list<juce::Component*>{&ccView,&ccAxis,&divider,&ccSelector,&removeCC})
        component->setVisible(hasCC);
    addCC.setButtonText(hasCC ? "+ Add CC" : "+ Add CC Automation");
    addCC.setEnabled(section.laneCount<arranger::maxLanes);
    removeCC.setEnabled(hasCC);
    resized();
}
void ArrangerEditor::editSection(int slot){
    selected=slot;roll.clearSelection();note=node=-1;lane=0;
    arrangerProcessor.learnSlot.store(-1);
    refresh();
}
void ArrangerEditor::refresh(){
    if(arrangerProcessor.learnSlot.load()!=selected)arrangerProcessor.learnSlot.store(-1);
    const auto& s=data.sections[(size_t)selected];name.setText(s.name.data(),juce::dontSendNotification);refreshNames();
    length.setSelectedId(s.bars,juce::dontSendNotification);transition.setSelectedId(data.transition+1,juce::dontSendNotification);
    const int grids[]={3840,1920,960,480,240,320,160,720};for(int i=0;i<8;++i)if(data.grid==grids[i])grid.setSelectedId(i+1,juce::dontSendNotification);
    if(note>=0 && note<s.count)noteVelocity=s.notes[(size_t)note].velocity;
    velocity.setValue(noteVelocity,juce::dontSendNotification);channel.setValue(data.channel,juce::dontSendNotification);refreshVelocity();refreshControllers();
    offset.setValue(data.offsetMs,juce::dontSendNotification);tempo.setValue(data.tempo,juce::dontSendNotification);transpose.setValue(data.transpose,juce::dontSendNotification);mode.setSelectedId(data.manual ? 2:1,juce::dontSendNotification);
    notesPass.setToggleState(data.passNotes,juce::dontSendNotification);ccPass.setToggleState(data.passCC,juce::dontSendNotification);run.setToggleState(data.run,juce::dontSendNotification);
    add.setEnabled(freeSlot()>=0);duplicate.setEnabled(add.isEnabled());
}
void ArrangerEditor::paint(juce::Graphics& g){g.fillAll(pluginBackground);drawPluginTitle(g,arrangerProcessor.getName(),getWidth());}
void ArrangerEditor::resized(){
    const juce::ScopedValueSetter<bool> resizing(movingViewport,true);
    play.layout(getWidth()-44);help.layout(getWidth());tabs.setBounds(12,72,getWidth()-24,getHeight()-84);
    const int widthChange=getWidth()-980;
    const int controlReduction=std::max(0,-widthChange)/3;
    listHeading.setBounds(sectionLeft,62,sectionWidth-34,26);add.setBounds(sectionLeft+sectionWidth-26,62,26,26);
    name.setBounds(12,12,604+widthChange,28);layoutName();
    follow.setBounds(650+widthChange,12,36,28);
    learn.setBounds(694+widthChange,12,162,28);
    duplicate.setBounds(864+widthChange,12,36,28);
    overflow.setBounds(908+widthChange,12,36,28);
    actionSeparator.setBounds(12,53,940+widthChange,1);
    int visible=0;for(int index:data.order)if(index<data.count && data.sections[(size_t)index].enabled)sections[(size_t)index].setBounds(sectionLeft,firstSectionY+visible++*43,sectionWidth,36);
    labels[0].setBounds(editorLeft,62,112,18);length.setBounds(editorLeft,84,112,30);
    labels[1].setBounds(editorLeft+124,62,156-controlReduction,18);next.setBounds(editorLeft+124,84,156-controlReduction,30);
    labels[5].setBounds(editorLeft+292-controlReduction,62,112,18);grid.setBounds(editorLeft+292-controlReduction,84,112,30);
    velocitySeparator.setBounds(editorLeft+416-controlReduction,66,1,48);
    labels[2].setBounds(editorLeft+428-controlReduction,62,140,18);velocity.setBounds(editorLeft+428-controlReduction,84,140,30);
    drawMode.setBounds(velocity.getRight()+12,velocity.getY(),28,velocity.getHeight());
    selectMode.setBounds(drawMode.getRight()+1,drawMode.getY(),28,drawMode.getHeight());
    const int noteY=156;
    const bool hasCC=data.sections[(size_t)selected].laneCount>0;
    const int bottomHeight=hasCC ? 66+controllerHeight : 54;
    const int noteHeight=performancePanel.getHeight()-noteY-bottomHeight;
    const int rightEdge=952+widthChange;
    viewport.setBounds(pianoLeft,noteY,rightEdge-pianoLeft,noteHeight);
    const int splitY=noteY+noteHeight+6,headerY=splitY+(hasCC ? 12 : 6),ccY=headerY+32;
    divider.setBounds(editorLeft,splitY,rightEdge-editorLeft,12);
    ccSelector.setBounds(editorLeft,headerY,252,26);
    addCC.setBounds(hasCC ? rightEdge-128 : editorLeft,headerY,hasCC ? 94 : 152,26);
    removeCC.setBounds(rightEdge-28,headerY,28,26);
    roll.setSize((int)(data.sections[(size_t)selected].bars*barWidth*zoom),128*row);
    curve.setSize(roll.getWidth(),controllerHeight);keys.setSize(60,128*row);
    ruler.setBounds(pianoLeft,noteY-26,viewport.getMaximumVisibleWidth(),26);
    keyboardView.setBounds(editorLeft,noteY,60,viewport.getMaximumVisibleHeight());
    ccAxis.setBounds(editorLeft,ccY,60,controllerHeight);
    ccView.setBounds(pianoLeft,ccY,viewport.getMaximumVisibleWidth(),controllerHeight);
    keyboardView.setViewPosition(0,viewport.getViewPositionY());ccView.setViewPosition(viewport.getViewPositionX(),0);
    ruler.repaint();ccAxis.repaint();
    const auto left=GlobalPanel::playbackX, right=GlobalPanel::midiX;
    constexpr int top=GlobalPanel::topPadding;
    GlobalPanel::field(labels[7],mode,left,top+50,210);
    run.setBounds(left+226,top+72,94,32);
    run.setVisible(data.manual);
    labels[8].setVisible(data.manual);
    tempo.setVisible(data.manual);
    GlobalPanel::stepper(labels[8],tempo,left,top+126);
    const int transitionY=top+(data.manual ? 202 : 126);
    GlobalPanel::field(labels[6],transition,left,transitionY);
    GlobalPanel::field(labels[9],offset,left,transitionY+76);
    GlobalPanel::stepper(labels[3],channel,right,top+50);
    notesPass.setBounds(right,top+124,320,30);
    ccPass.setBounds(right,top+158,320,30);
    GlobalPanel::stepper(labels[10],transpose,right,top+212);
    fadeIn.layout(left,transitionY+152);
}
void ArrangerEditor::timerCallback(){
    arrangerProcessor.applyMidiLearn();
    if(arrangerProcessor.revision()!=displayedRevision){arrangerProcessor.copySong(data,&displayedRevision);selected=std::min(selected,data.count-1);if(!data.sections[(size_t)selected].enabled){selected=0;while(!data.sections[(size_t)selected].enabled)++selected;}roll.clearSelection();note=node=-1;lane=0;refresh();}
    const bool playing=arrangerProcessor.running.load();
    const int active=arrangerProcessor.playing.load(),queued=arrangerProcessor.queued.load();
    if(playing && follow.getToggleState() && active>=0 && active<data.count && data.sections[(size_t)active].enabled) {
        const juce::ScopedValueSetter<bool> tracking(movingViewport,true);
        if(active!=selected)editSection(active);
        const int head=juce::roundToInt(roll.tickX(arrangerProcessor.position.load()*arranger::ppq));
        const auto visible=viewport.getViewArea();
        if(head<visible.getX() || head>=visible.getRight()-16)
            viewport.setViewPosition(std::max(0,head-visible.getWidth()/4),visible.getY());
    }
    using State=SectionButton::State;
    for(int i=0;i<data.count;++i) {
        auto& button=sections[(size_t)i];
        const auto state=playing ? (i==queued ? State::queued : i==active ? State::active : State::ready)
                                 : i==selected ? State::ready : State::inactive;
        const auto title=button.getButtonText()+", "+button.barLength+(state==State::queued ? ", queued" : state==State::active ? ", active" : state==State::ready ? ", available to play" : ", inactive");
        if(button.getTitle()!=title)button.setTitle(title);
        if(button.playback!=state) {
            button.playback=state;
            button.repaint();
        }
        button.setColour(juce::TextButton::buttonColourId,state==State::queued ? juce::Colour(0xff635638) : state==State::active ? juce::Colour(0xff256d65) : i==selected ? juce::Colour(0xff456080):buttonSurface);
    }
    play.update(data.manual, data.manual ? data.run : playing, playing);
    refreshLearn();roll.repaint();curve.repaint();ruler.repaint();
}
void ArrangerEditor::Divider::paint(juce::Graphics& g){g.setColour(line);g.fillRect(0,5,getWidth(),2);g.setColour(ink.withAlpha(.55f));g.fillRect(getWidth()/2-18,4,36,4);}
void ArrangerEditor::Divider::mouseDown(const juce::MouseEvent&){initial=owner.controllerHeight;}
void ArrangerEditor::Divider::mouseDrag(const juce::MouseEvent& e){if(!isVisible())return;owner.controllerHeight=juce::jlimit(64,264,initial-e.getDistanceFromDragStartY());owner.resized();}
void ArrangerEditor::Keys::paint(juce::Graphics& g){for(int pitch=0;pitch<128;++pitch){int y=(127-pitch)*row;g.setColour(pitch==pressed ? accent : juce::MidiMessage::isMidiNoteBlack(pitch)?panel:ink);g.fillRect(0,y,60,row-1);g.setColour(juce::MidiMessage::isMidiNoteBlack(pitch)?ink:bg);g.setFont(juce::FontOptions(10.f));g.drawText(juce::MidiMessage::getMidiNoteName(pitch,true,true,4),3,y,54,row,juce::Justification::centredLeft);}}
float ArrangerEditor::Roll::tickX(double tick)const{return(float)(tick*barWidth*owner.zoom/owner.barTicks());}
double ArrangerEditor::Roll::xTick(float x)const{return x*owner.barTicks()/(barWidth*owner.zoom);}
void ArrangerEditor::EditorScale::paint(juce::Graphics& g){
    g.fillAll(bg);
    g.setFont(juce::FontOptions(11.f));
    if(!timeline) {
        for(int value:{127,64,0}) {
            const int y=juce::roundToInt(owner.curve.valueY(value));
            g.setColour(ink.withAlpha(.75f));
            g.drawText(juce::String(value),0,y-8,getWidth()-12,16,juce::Justification::centredRight);
            g.setColour(line);
            g.drawHorizontalLine(y,(float)getWidth()-8,(float)getWidth());
        }
        return;
    }

    const double bar=owner.barTicks();
    const int beats=owner.beatsPerBar();
    const double barPixels=owner.roll.tickX(bar);
    const double beatPixels=barPixels/beats;
    const int scroll=owner.viewport.getViewPositionX();
    const int firstBar=(int)(scroll/barPixels);
    const int bars=owner.data.sections[(size_t)owner.selected].bars;
    g.setColour(line);
    g.drawHorizontalLine(getHeight()-1,0,(float)getWidth());
    for(int measure=firstBar;measure<bars;++measure) {
        const double start=measure*barPixels-scroll;
        if(start>=getWidth())break;
        const int beatMarks=beatPixels>=8 ? beats : 1;
        for(int beat=0;beat<beatMarks;++beat) {
            const int x=juce::roundToInt(start+beat*beatPixels);
            if(x<0 || x>=getWidth())continue;
            g.setColour(ink.withAlpha(beat==0 ? .8f : .45f));
            g.drawVerticalLine(x,beat==0 ? 15.f : 19.f,(float)getHeight());
            if(beat==0 || beatPixels>=42) {
                auto label=juce::String(measure+1);
                if(beat>0)label+="."+juce::String(beat+1);
                g.drawText(label,x+3,1,40,15,juce::Justification::centredLeft);
            }
        }
    }
    const double head=owner.playheadTick();
    if(head>=0) {
        const float x=owner.roll.tickX(head)-scroll;
        g.setColour(juce::Colour(0xffffcf74));
        juce::Path marker;
        marker.addTriangle(x-4,16,x+4,16,x,25);
        g.fillPath(marker);
    }
}
int ArrangerEditor::Roll::hit(juce::Point<int> p)const{
    const auto& s=owner.data.sections[(size_t)owner.selected];
    if(controller && s.laneCount>0) {
        const auto& automation=s.lanes[(size_t)owner.lane];
        for(int i=automation.nodeCount-1;i>=0;--i)
            if(std::abs(p.x-tickX(automation.nodes[(size_t)i].tick))<9 && std::abs(p.y-valueY(automation.nodes[(size_t)i].value))<9)return i;
    }
    else if (!controller && getLocalBounds().contains(p)) {
        for (int i=s.count-1;i>=0;--i)
            if (noteBounds(s.notes[(size_t)i]).contains(p.toFloat())) return i;
    }
    return -1;
}
void ArrangerEditor::Roll::paint(juce::Graphics& g){
    g.fillAll(panel);auto clip=g.getClipBounds();const auto& s=owner.data.sections[(size_t)owner.selected];
    if(!controller)for(int y=clip.getY()/row*row;y<clip.getBottom();y+=row){g.setColour(juce::MidiMessage::isMidiNoteBlack(127-y/row)?bg:panel);g.fillRect(clip.getX(),y,clip.getWidth(),row-1);}
    const double bar=owner.barTicks();
    const double head=owner.playheadTick();
    g.setColour(line);
    for(int64_t t=(int64_t)(xTick((float)clip.getX())/owner.data.grid)*owner.data.grid;t<=xTick((float)clip.getRight());t+=owner.data.grid)
        g.drawVerticalLine((int)tickX(t),0,(float)getHeight());
    for(int measure=(int)(xTick((float)clip.getX())/bar);measure<=s.bars;++measure) {
        const int x=(int)tickX(measure*bar);
        if(x>clip.getRight())break;
        g.setColour(ink.withAlpha(.35f));g.drawVerticalLine(x,0,(float)getHeight());
    }
    if(controller) {
        g.setColour(ink.withAlpha(.18f));
        for(int value:{127,64,0})g.drawHorizontalLine(juce::roundToInt(valueY(value)),0,(float)getWidth());
        auto drawLane=[&](const arranger::CCLane& automation,bool foreground){
            if(automation.nodeCount==0)return;
            juce::Path path;
            const double loopTicks=s.bars*bar;
            int count=0;
            for(;count<automation.nodeCount && automation.nodes[(size_t)count].tick<loopTicks;++count) {
                const auto& n=automation.nodes[(size_t)count];
                if(count==0)path.startNewSubPath(tickX(n.tick),valueY(n.value));
                else path.lineTo(tickX(n.tick),valueY(n.value));
            }
            g.setColour(accent.withAlpha(foreground ? 1.f : .22f));
            g.strokePath(path,juce::PathStrokeType(2));
            for(int i=0;i<count;++i) {
                const auto& n=automation.nodes[(size_t)i];
                if(foreground)g.setColour(i==owner.node?ink:accent);
                g.fillEllipse(tickX(n.tick)-4,valueY(n.value)-4,8,8);
            }
        };
        for(int i=0;i<s.laneCount;++i)
            if(i!=owner.lane)drawLane(s.lanes[(size_t)i],false);
        if(s.laneCount>0)drawLane(s.lanes[(size_t)owner.lane],true);
    } else {
        for(int i=0;i<s.count;++i) {
            const auto& n=s.notes[(size_t)i];
            const bool sounding=head>=n.start && head<n.start+n.duration;
            const auto colour=sounding ? juce::Colour(0xffffcf74) : selection.test((size_t)i) ? ink : accent;
            const float opacity=sounding ? 1.f : .5f+.5f*(n.velocity-1)/126.f;
            g.setColour(colour.withAlpha(opacity));
            g.fillRect(noteBounds(n).reduced(0.f,1.f));
        }
        g.setColour(ink.withAlpha(.58f));
        for (const auto& n:preview) g.fillRect(noteBounds(n).reduced(0.f,1.f));
        if (drag==Drag::box) {
            g.setColour(accent.withAlpha(.17f));
            g.fillRect(marquee);
            g.setColour(accent);
            g.drawRect(marquee);
        }
    }
    g.setColour(accent);g.drawVerticalLine(getWidth()-1,0,(float)getHeight());
    if(head>=0) {
        g.setColour(juce::Colour(0xffffcf74));
        g.drawVerticalLine((int)tickX(head),0,(float)getHeight());
    }
}
juce::Rectangle<float> ArrangerEditor::Roll::noteBounds(const arranger::Note& n) const {
    return {tickX(n.start),(float)((127-n.pitch)*row),std::max(4.f,tickX(n.duration)),(float)row};
}

void ArrangerEditor::Roll::syncSelection() {
    const auto& section=owner.data.sections[(size_t)owner.selected];
    owner.note=-1;
    if (selection.count()==1) {
        for (int i=0;i<section.count;++i)
            if (selection.test((size_t)i)) { owner.note=i; break; }
        if (owner.note>=0) {
            owner.noteVelocity=section.notes[(size_t)owner.note].velocity;
            owner.velocity.setValue(owner.noteVelocity,juce::dontSendNotification);
        }
    }
    owner.refreshVelocity();
    repaint();
}

void ArrangerEditor::Roll::clearSelection() {
    drag=Drag::none;
    selection.reset();
    preview.clear();
    originals.clear();
    syncSelection();
}

void ArrangerEditor::Roll::selectNotes(juce::Rectangle<int> area) {
    selection.reset();
    const auto& section=owner.data.sections[(size_t)owner.selected];
    const auto visibleArea=area.getIntersection(getLocalBounds()).toFloat();
    for (int i=0;i<section.count;++i)
        if (noteBounds(section.notes[(size_t)i]).intersects(visibleArea)) selection.set((size_t)i);
    syncSelection();
}

ArrangerEditor::Roll::Drag ArrangerEditor::Roll::edge(const arranger::Note& n,float x) const {
    const auto bounds=noteBounds(n);
    const auto grip=std::min(8.f,bounds.getWidth()/3);
    if (x<bounds.getX()+grip) return Drag::left;
    if (x>bounds.getRight()-grip) return Drag::right;
    return Drag::move;
}

void ArrangerEditor::Roll::mouseMove(const juce::MouseEvent& e) {
    bool resize=false;
    if (!controller && !owner.selectMode.getToggleState() && !e.mods.isCommandDown())
        if (const int i=hit(e.getPosition());i>=0)
            resize=edge(owner.data.sections[(size_t)owner.selected].notes[(size_t)i],e.position.x)!=Drag::move;
    setMouseCursor(resize ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}
void ArrangerEditor::Roll::mouseDown(const juce::MouseEvent& e){
    grabKeyboardFocus();auto& s=owner.data.sections[(size_t)owner.selected];int i=hit(e.getPosition());
    if(controller) {
        if(s.laneCount==0)return;
        auto& automation=s.lanes[(size_t)owner.lane];
        owner.node=i;
        if(e.mods.isPopupMenu()){
            keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        } else if(i<0 && automation.nodeCount<arranger::maxNodes) {
            const int64_t tick=(int64_t)(xTick((float)e.x)/owner.data.grid)*owner.data.grid;
            automation.nodes[(size_t)automation.nodeCount++]={tick,yValue(e.y)};
            owner.commit();
            owner.node=hit({(int)tickX(tick),juce::roundToInt(valueY(yValue(e.y)))});
        }
        repaint();
        return;
    }
    drag=Drag::none;
    preview.clear();
    originals.clear();
    anchor=e.getPosition();
    if (i<0 || !selection.test((size_t)i) || !owner.selectMode.getToggleState()) {
        selection.reset();
        if (i>=0) selection.set((size_t)i);
    }
    if (e.mods.isPopupMenu()) {
        keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        return;
    }
    if (!e.mods.isLeftButtonDown()) return;
    if (i>=0) {
        drag=e.mods.isCommandDown() ? Drag::copy
             : owner.selectMode.getToggleState() ? Drag::move : edge(s.notes[(size_t)i],e.position.x);
    } else if (owner.selectMode.getToggleState()) {
        drag=Drag::box;
        marquee={};
    } else if (!e.mods.isCommandDown() && s.count<arranger::maxNotes) {
        drag=Drag::create;
        i=s.count++;
        const auto start=(int64_t)(xTick(e.position.x)/owner.data.grid)*owner.data.grid;
        s.notes[(size_t)i]={juce::jlimit(0,127,127-e.y/row),owner.noteVelocity,start,owner.data.grid};
        selection.set((size_t)i);
        owner.commit();
    }
    for (int index=0;index<s.count;++index)
        if (selection.test((size_t)index)) originals.push_back({index,s.notes[(size_t)index]});
    syncSelection();
}

void ArrangerEditor::Roll::mouseDrag(const juce::MouseEvent& e){auto& s=owner.data.sections[(size_t)owner.selected];
    if(controller){
        if(s.laneCount==0)return;
        auto& automation=s.lanes[(size_t)owner.lane];
        if(owner.node<0 || owner.node>=automation.nodeCount)return;
        auto& n=automation.nodes[(size_t)owner.node];
        n.tick=juce::jlimit<int64_t>(0,(int64_t)(s.bars*owner.barTicks())-1,(int64_t)std::llround(xTick((float)e.x)/owner.data.grid)*owner.data.grid);
        n.value=yValue(e.y);
        const int64_t tick=n.tick;
        owner.commit();
        for(int i=0;i<automation.nodeCount;++i)if(automation.nodes[(size_t)i].tick==tick){owner.node=i;break;}
        return;
    }
    if (drag==Drag::box) {
        marquee=juce::Rectangle<int>(anchor,e.getPosition());
        selectNotes(marquee);
        return;
    }
    if (originals.empty()) return;
    const auto gridTicks=owner.data.grid;
    const int64_t delta=(int64_t)std::llround(xTick(e.position.x-anchor.x)/gridTicks)*gridTicks;
    if (drag==Drag::move || drag==Drag::copy) {
        moveNotes(delta,-(e.y-anchor.y)/row);
        return;
    }

    const auto& [index,original]=originals.front();
    auto& n=s.notes[(size_t)index];
    const auto minDuration=std::min<int64_t>(gridTicks,original.duration);
    if (drag==Drag::left) {
        const auto end=original.start+original.duration;
        n.start=std::clamp<int64_t>(original.start+delta,0,std::min(end-minDuration,arranger::maxPatternTicks));
        n.duration=end-n.start;
    } else if (drag==Drag::right) {
        n.duration=std::max(minDuration,original.duration+delta);
    } else if (drag==Drag::create) {
        n.duration=std::max<int64_t>(gridTicks,((int64_t)std::floor(xTick(e.position.x)/gridTicks)+1)*gridTicks-original.start);
    } else return;
    owner.commit();
}

void ArrangerEditor::Roll::moveNotes(int64_t ticks,int pitches) {
    // Clamp the shared offset so a group keeps its spacing at MIDI and timeline limits.
    for (const auto& item:originals) {
        ticks=std::clamp(ticks,-item.original.start,arranger::maxPatternTicks-item.original.start);
        pitches=std::clamp(pitches,-item.original.pitch,127-item.original.pitch);
    }
    auto& section=owner.data.sections[(size_t)owner.selected];
    preview.clear();
    for (const auto& [index,original]:originals) {
        auto n=original;
        n.start+=ticks;
        n.pitch+=pitches;
        if (drag==Drag::copy) preview.push_back(n);
        else section.notes[(size_t)index]=n;
    }
    if (drag==Drag::copy) {
        if (!canInsert(preview)) preview.clear();
        repaint();
    } else owner.commit();
}

bool ArrangerEditor::Roll::canInsert(const std::vector<arranger::Note>& notes) const {
    const auto& section=owner.data.sections[(size_t)owner.selected];
    if (notes.empty() || notes.size()>(size_t)(arranger::maxNotes-section.count)) return false;
    for (const auto& n:notes)
        for (int i=0;i<section.count;++i) {
            const auto& existing=section.notes[(size_t)i];
            if (n.pitch==existing.pitch && n.start<existing.start+existing.duration &&
                existing.start<n.start+n.duration) return false;
        }
    return true;
}

bool ArrangerEditor::Roll::insert(const std::vector<arranger::Note>& notes) {
    if (!canInsert(notes)) return false;
    auto& section=owner.data.sections[(size_t)owner.selected];
    selection.reset();
    for (const auto& n:notes) {
        selection.set((size_t)section.count);
        section.notes[(size_t)section.count++]=n;
    }
    syncSelection();
    owner.commit();
    return true;
}

void ArrangerEditor::Roll::mouseUp(const juce::MouseEvent&) {
    if (controller) return;
    if (drag==Drag::copy) insert(preview);
    drag=Drag::none;
    preview.clear();
    originals.clear();
    const auto& section=owner.data.sections[(size_t)owner.selected];
    for (int i=0;i<section.count;++i)
        if (tickX(section.notes[(size_t)i].start)>=getWidth()) selection.reset((size_t)i);
    syncSelection();
}

bool ArrangerEditor::Roll::keyPressed(const juce::KeyPress& k) {
    auto& s=owner.data.sections[(size_t)owner.selected];
    const int code=k.getKeyCode();
    if (!controller && k.getModifiers().isCommandDown()) {
        if (code=='c' || code=='C') {
            if (selection.none()) return false;
            clipboard.clear();
            for (int i=0;i<s.count;++i)
                if (selection.test((size_t)i)) clipboard.push_back(s.notes[(size_t)i]);
            return true;
        }
        if (code=='v' || code=='V') {
            if (clipboard.empty()) return false;
            insert(clipboard);
            return true;
        }
    }
    if (code!=juce::KeyPress::deleteKey && code!=juce::KeyPress::backspaceKey) return false;
    if (controller) {
        if (s.laneCount==0 || owner.node<0) return false;
        auto& automation=s.lanes[(size_t)owner.lane];
        if (owner.node>=automation.nodeCount) return false;
        auto at=automation.nodes.begin()+owner.node;
        std::move(at+1,automation.nodes.begin()+automation.nodeCount,at);
        --automation.nodeCount;
        owner.node=-1;
    } else {
        if (selection.none()) return false;
        int kept=0;
        for (int i=0;i<s.count;++i)
            if (!selection.test((size_t)i)) s.notes[(size_t)kept++]=s.notes[(size_t)i];
        s.count=kept;
        clearSelection();
    }
    owner.commit();
    return true;
}
void ArrangerEditor::Roll::mouseMagnify(const juce::MouseEvent& e,float factor){
    if(!std::isfinite(factor) || factor<=0)return;
    owner.follow.setToggleState(false,juce::dontSendNotification);
    juce::Viewport& view=controller ? owner.ccView : static_cast<juce::Viewport&>(owner.viewport);
    double anchorTick=xTick(e.position.x);int screenX=e.x-view.getViewPositionX();
    owner.zoom=juce::jlimit(.25,8.0,owner.zoom*factor);owner.resized();
    owner.viewport.setViewPosition(std::max(0,(int)tickX(anchorTick)-screenX),owner.viewport.getViewPositionY());
    owner.ccView.setViewPosition(owner.viewport.getViewPositionX(),0);owner.roll.repaint();owner.curve.repaint();owner.ruler.repaint();
}
int ArrangerEditor::freeSlot() const {for(int i=0;i<8;++i)if(i>=data.count || !data.sections[(size_t)i].enabled)return i;return -1;}

int ArrangerEditor::dropSlot(juce::Point<int> point) const {
    if(point.x<sectionLeft || point.x>=sectionLeft+sectionWidth || point.y<firstSectionY)return -1;
    int target=-1;
    for(int index:data.order)if(index<data.count && data.sections[(size_t)index].enabled){target=index;if(point.y<sections[(size_t)index].getBottom())break;}
    return target;
}
void ArrangerEditor::reorderSection(int source,int target){
    if(source==target || source<0 || target<0)return;
    auto from=std::find(data.order.begin(),data.order.end(),source),to=std::find(data.order.begin(),data.order.end(),target);
    if(from==data.order.end() || to==data.order.end())return;
    if(from<to)std::rotate(from,from+1,to+1);else std::rotate(to,from,from+1);
    commit();refresh();
}
void ArrangerEditor::SectionButton::updateIconHover(bool hovered){
    if(playIconHovered==hovered)return;
    playIconHovered=hovered;
    repaint(0,0,sectionIconWidth,getHeight());
}
void ArrangerEditor::SectionButton::mouseEnter(const juce::MouseEvent& e){
    juce::TextButton::mouseEnter(e);
    updateIconHover(e.x<sectionIconWidth);
}
void ArrangerEditor::SectionButton::mouseMove(const juce::MouseEvent& e){
    updateIconHover(e.x<sectionIconWidth);
}
void ArrangerEditor::SectionButton::mouseExit(const juce::MouseEvent& e){
    juce::TextButton::mouseExit(e);
    updateIconHover(false);
}
void ArrangerEditor::SectionButton::mouseDown(const juce::MouseEvent& e){dragging=false;juce::TextButton::mouseDown(e);}
void ArrangerEditor::SectionButton::mouseDrag(const juce::MouseEvent& e){
    if(e.getDistanceFromDragStart()<5 && !dragging)return;
    dragging=true;updateIconHover(false);setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    int target=owner->dropSlot(e.getEventRelativeTo(&owner->performancePanel).getPosition());
    for(auto& button:owner->sections){button.dropTarget=button.slot==target && target!=slot;button.dropAfter=button.getY()>getY();button.repaint();}
}
void ArrangerEditor::SectionButton::mouseUp(const juce::MouseEvent& e){
    if(!dragging){
        const juce::ScopedValueSetter<bool> iconClick(playIconClick,e.x<sectionIconWidth && e.getMouseDownX()<sectionIconWidth);
        juce::TextButton::mouseUp(e);
        return;
    }
    dragging=false;setState(juce::Button::buttonNormal);setMouseCursor(juce::MouseCursor::NormalCursor);
    int target=owner->dropSlot(e.getEventRelativeTo(&owner->performancePanel).getPosition());
    for(auto& button:owner->sections){button.dropTarget=false;button.repaint();}
    owner->reorderSection(slot,target);
}

void ArrangerEditor::Keys::mouseDown(const juce::MouseEvent& e){if(!e.mods.isLeftButtonDown())return;held=true;mouseDrag(e);}
void ArrangerEditor::Keys::mouseDrag(const juce::MouseEvent& e){
    if(!held)return;int pitch=e.x>=0 && e.x<getWidth() && e.y>=0 && e.y<getHeight() ? 127-e.y/row:-1;
    if(pitch==pressed)return;pressed=pitch;if(pitch<0)owner.arrangerProcessor.stopAudition();else owner.arrangerProcessor.auditionNote(pitch,owner.noteVelocity);repaint();
}
void ArrangerEditor::Keys::mouseUp(const juce::MouseEvent&){if(!held)return;held=false;pressed=-1;owner.arrangerProcessor.releaseAuditionNote();repaint();}
void ArrangerEditor::Keys::visibilityChanged(){if(!isShowing()){held=false;pressed=-1;owner.arrangerProcessor.stopAudition();}}
