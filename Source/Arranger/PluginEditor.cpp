// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginEditor.h"
namespace {
const juce::Colour bg(0xff141d22),panel(0xff202c33),line(0xff34434b),accent(0xff43c6b1),ink(0xffe0e5e8);
constexpr int row=14,barWidth=676;
juce::String noteName(int pitch) { return pitch<0 ? juce::String("-") : juce::MidiMessage::getMidiNoteName(pitch,true,true,4); }
}
void ArrangerEditor::FlatLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour& c,bool over,bool pressed) {
    g.setColour(pressed ? accent : over ? c.brighter(.15f) : c);g.fillRect(b.getLocalBounds());
    if(auto* section=dynamic_cast<SectionButton*>(&b))if(section->dropTarget){g.setColour(accent);g.fillRect(0,section->dropAfter ? b.getHeight()-3:0,b.getWidth(),3);}
}
void ArrangerEditor::FlatLook::drawButtonText(juce::Graphics& g,juce::TextButton& b,bool over,bool pressed) {
    if(auto* section=dynamic_cast<SectionButton*>(&b)) {
        g.setColour(ink);g.setFont(juce::FontOptions(13.f));
        g.drawText(b.getButtonText(),b.getLocalBounds().reduced(10,0).withTrimmedRight(39),juce::Justification::centredLeft,true);
        g.setColour(ink.withAlpha(.65f));g.drawText(section->triggerName,b.getWidth()-45,0,35,b.getHeight(),juce::Justification::centredRight);
    } else juce::LookAndFeel_V4::drawButtonText(g,b,over,pressed);
}
void ArrangerEditor::FlatLook::drawTabButton(juce::TabBarButton& button,juce::Graphics& g,bool hover,bool) {
    const auto area=button.getLocalBounds();
    const bool activeTab=button.isFrontTab();
    g.fillAll(juce::Colour(activeTab ? 0xff26353d : hover ? 0xff202d34 : 0xff141d22));
    g.setColour(juce::Colour(activeTab ? 0xffedf5f6 : 0xffa5b7c1));
    g.setFont(juce::FontOptions(14.f,juce::Font::bold));
    g.drawText(button.getButtonText(),area,juce::Justification::centred);
    if (activeTab || button.hasKeyboardFocus(false)) {
        g.setColour(juce::Colour(0xff43c6b1));
        g.fillRect(area.withTop(area.getBottom()-2));
    }
}
double ArrangerEditor::barTicks() const {
    return (arrangerProcessor.hostMeter.load() && !data.manual ? arrangerProcessor.numerator.load()*4.0/arrangerProcessor.denominator.load() : 4)*arranger::ppq;
}
ArrangerEditor::ArrangerEditor(ArrangerProcessor& p):AudioProcessorEditor(p),arrangerProcessor(p),roll(*this,false),curve(*this,true),divider(*this),keys(*this) {
    p.copySong(data,&displayedRevision);
    setLookAndFeel(&look);
    look.setColour(juce::ComboBox::backgroundColourId,panel);look.setColour(juce::ComboBox::outlineColourId,line);
    look.setColour(juce::TextButton::buttonColourId,panel);look.setColour(juce::TextButton::textColourOffId,ink);
    look.setColour(juce::Slider::thumbColourId,accent);look.setColour(juce::Slider::textBoxOutlineColourId,line);
    addAndMakeVisible(title);addAndMakeVisible(status);addAndMakeVisible(tabs);
    tabs.addTab("Performance",bg,&performancePanel,false);tabs.addTab("Global",bg,&globalPanel,false);
    tabs.setTabBarDepth(36);tabs.setOutline(0);setWantsKeyboardFocus(true);
    for(auto* c:std::initializer_list<juce::Component*>{&name,&sectionsLabel,&remove,&add,&duplicate,&clear,&length,&next,&velocity,&grid,&learn,&cc,&viewport,&keyboardView,&ccView,&divider})performancePanel.addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&channel,&transition,&mode,&offset,&tempo,&transpose,&notesPass,&ccPass,&run})globalPanel.addAndMakeVisible(c);
    title.setText("ARRANGER",juce::dontSendNotification);title.setFont(juce::FontOptions(26.f,juce::Font::bold));status.setFont(juce::FontOptions(12.f));
    sectionsLabel.setText("Sections",juce::dontSendNotification);sectionsLabel.setFont(juce::FontOptions(14.f,juce::Font::bold));
    name.setEditable(true);
    auto rename=[this](const juce::String& text){std::snprintf(data.sections[(size_t)selected].name.data(),48,"%s",text.toRawUTF8());commit();refreshNames();};
    name.onTextChange=[this,rename]{rename(name.getText());};
    name.onEditorShow=[this,rename]{if(auto* editor=name.getCurrentTextEditor())editor->onTextChange=[this,rename]{if(auto* current=name.getCurrentTextEditor())rename(current->getText());};};
    for(int i=0;i<8;++i) {
        auto& button=sections[(size_t)i];button.owner=this;button.slot=i;performancePanel.addAndMakeVisible(button);
        button.setTooltip("Select to play/queue. Shift-click to edit without switching playback. Drag to reorder.");
        button.onClick=[this,i]{selected=i;note=node=-1;arrangerProcessor.learnSlot.store(-1);if(!juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown())arrangerProcessor.request(i);refresh();};
    }
    add.onClick=[this]{int free=freeSlot();if(free<0)return;selected=free;data.count=std::max(data.count,selected+1);auto& s=data.sections[(size_t)selected];s={};std::snprintf(s.name.data(),48,"Arrangement %d",selected+1);note=node=-1;commit();refresh();};
    duplicate.onClick=[this]{int free=freeSlot();if(free<0)return;data.sections[(size_t)free]=data.sections[(size_t)selected];selected=free;data.count=std::max(data.count,selected+1);data.sections[(size_t)selected].trigger=-1;note=node=-1;commit();refresh();};
    remove.onClick=[this]{int enabled=0;for(int i=0;i<data.count;++i)enabled+=data.sections[(size_t)i].enabled;if(enabled<=1)return;arrangerProcessor.learnSlot.store(-1);for(auto& s:data.sections)if(s.next==selected)s.next=-1;data.sections[(size_t)selected]={};data.sections[(size_t)selected].enabled=false;selected=0;while(!data.sections[(size_t)selected].enabled)++selected;note=node=-1;commit();refresh();};
    clear.onClick=[this]{auto& s=data.sections[(size_t)selected];s.count=s.nodeCount=0;note=node=-1;commit();};
    learn.onClick=[this]{if(arrangerProcessor.learnSlot.load()==selected)clearLearn();else{arrangerProcessor.learnSlot.store(selected);refreshLearn();}};
    learn.setTooltip("Click to learn or replace a MIDI trigger. While waiting, click again to cancel. Escape clears the trigger.");
    for(int i=1;i<=64;++i)length.addItem(juce::String(i)+" bars",i);
    grid.addItemList({"1/1","1/2","1/4","1/8","1/16","1/8 triplet","1/16 triplet","1/8 dotted"},1);
    transition.addItemList({"Live: early / next bar","Immediate","Next beat","Next bar"},1);mode.addItemList({"Host transport","Manual"},1);
    auto number=[](juce::Slider& s,double lo,double hi){s.setRange(lo,hi,1);s.setSliderStyle(juce::Slider::IncDecButtons);s.setTextBoxStyle(juce::Slider::TextBoxLeft,false,52,24);};
    number(velocity,1,127);number(channel,1,16);number(cc,0,119);number(tempo,20,300);number(transpose,-12,12);
    offset.setRange(-300,300,1);offset.setSliderStyle(juce::Slider::LinearHorizontal);offset.setTextBoxStyle(juce::Slider::TextBoxRight,false,82,24);offset.setTextValueSuffix(" ms");offset.setDoubleClickReturnValue(true,0);
    length.onChange=[this]{data.sections[(size_t)selected].bars=length.getSelectedId();commit();refresh();};
    grid.onChange=[this]{const int values[]={3840,1920,960,480,240,320,160,720};data.grid=values[std::max(0,grid.getSelectedId()-1)];commit();};
    next.onChange=[this]{data.sections[(size_t)selected].next=next.getSelectedId()-2;commit();};
    transition.onChange=[this]{setGlobal("transition",(float)(transition.getSelectedId()-1));};
    mode.onChange=[this]{setGlobal("run",0);setGlobal("clock",mode.getSelectedId()==2?1.f:0.f);refresh();};
    velocity.onValueChange=[this]{noteVelocity=(int)velocity.getValue();auto& s=data.sections[(size_t)selected];if(note>=0 && note<s.count){s.notes[(size_t)note].velocity=(int)velocity.getValue();commit();}};
    channel.onValueChange=[this]{setGlobal("channel",(float)channel.getValue());};
    cc.onValueChange=[this]{data.sections[(size_t)selected].cc=(int)cc.getValue();commit();};
    offset.onValueChange=[this]{setGlobal("offset",(float)offset.getValue());};tempo.onValueChange=[this]{setGlobal("tempo",(float)tempo.getValue());};transpose.onValueChange=[this]{setGlobal("transpose",(float)transpose.getValue());};
    notesPass.onClick=[this]{setGlobal("passNotes",notesPass.getToggleState()?1.f:0.f);};ccPass.onClick=[this]{setGlobal("passCC",ccPass.getToggleState()?1.f:0.f);};run.onClick=[this]{setGlobal("run",run.getToggleState()?1.f:0.f);};
    const char* names[]={"Length","Next","Velocity","Channel","CC","Quantize","Transition","Clock","Manual BPM","Offset","Transpose (semitones)"};
    for(int i=0;i<11;++i){((i<5 && i!=3) || i==5?performancePanel:globalPanel).addAndMakeVisible(labels[(size_t)i]);labels[(size_t)i].setText(names[i],juce::dontSendNotification);labels[(size_t)i].setFont(juce::FontOptions(12.f));}
    viewport.setViewedComponent(&roll,false);keyboardView.setViewedComponent(&keys,false);ccView.setViewedComponent(&curve,false);
    viewport.setScrollBarsShown(true,true);keyboardView.setScrollBarsShown(false,false);ccView.setScrollBarsShown(false,false);
    setSize(980,764);refresh();viewport.setViewPosition(0,(127-71)*row);startTimerHz(30);timerCallback();
}
ArrangerEditor::~ArrangerEditor(){stopTimer();arrangerProcessor.stopAudition();arrangerProcessor.learnSlot.store(-1);setLookAndFeel(nullptr);}
void ArrangerEditor::clearLearn(){arrangerProcessor.cancelMidiLearn();data.sections[(size_t)selected].trigger=-1;commit();refreshNames();}
bool ArrangerEditor::keyPressed(const juce::KeyPress& key){if(key!=juce::KeyPress::escapeKey)return false;clearLearn();return true;}
void ArrangerEditor::setGlobal(const char* id,float value){
    auto* parameter=arrangerProcessor.parameters.getParameter(id);
    parameter->beginChangeGesture();parameter->setValueNotifyingHost(parameter->convertTo0to1(value));parameter->endChangeGesture();
    arrangerProcessor.copySong(data,&displayedRevision);
}
void ArrangerEditor::commit(){arrangerProcessor.update(data,false);arrangerProcessor.copySong(data,&displayedRevision);roll.repaint();curve.repaint();}
void ArrangerEditor::refreshNames(){
    for(int i=0;i<8;++i){auto& b=sections[(size_t)i];b.setVisible(i<data.count && data.sections[(size_t)i].enabled);b.setButtonText(data.sections[(size_t)i].name.data());b.triggerName=noteName(data.sections[(size_t)i].trigger);b.repaint();}
    next.clear(juce::dontSendNotification);next.addItem("Loop",1);
    for(int i:data.order)if(i<data.count && data.sections[(size_t)i].enabled)next.addItem(juce::String(data.sections[(size_t)i].name.data()),i+2);
    next.setSelectedId(data.sections[(size_t)selected].next+2,juce::dontSendNotification);
    refreshLearn();
}
void ArrangerEditor::refreshLearn(){
    bool learning=arrangerProcessor.learnSlot.load()==selected;
    learn.setButtonText(learning ? "Play a MIDI note..." : "Learn: "+noteName(data.sections[(size_t)selected].trigger));
    learn.setColour(juce::TextButton::buttonColourId,learning?juce::Colour(0xff8e733e):panel);
}
void ArrangerEditor::refresh(){
    if(arrangerProcessor.learnSlot.load()!=selected)arrangerProcessor.learnSlot.store(-1);
    const auto& s=data.sections[(size_t)selected];name.setText(s.name.data(),juce::dontSendNotification);refreshNames();
    length.setSelectedId(s.bars,juce::dontSendNotification);transition.setSelectedId(data.transition+1,juce::dontSendNotification);
    const int grids[]={3840,1920,960,480,240,320,160,720};for(int i=0;i<8;++i)if(data.grid==grids[i])grid.setSelectedId(i+1,juce::dontSendNotification);
    if(note>=0 && note<s.count)noteVelocity=s.notes[(size_t)note].velocity;
    velocity.setValue(noteVelocity,juce::dontSendNotification);channel.setValue(data.channel,juce::dontSendNotification);cc.setValue(s.cc,juce::dontSendNotification);
    offset.setValue(data.offsetMs,juce::dontSendNotification);tempo.setValue(data.tempo,juce::dontSendNotification);transpose.setValue(data.transpose,juce::dontSendNotification);mode.setSelectedId(data.manual ? 2:1,juce::dontSendNotification);
    notesPass.setToggleState(data.passNotes,juce::dontSendNotification);ccPass.setToggleState(data.passCC,juce::dontSendNotification);run.setToggleState(data.run,juce::dontSendNotification);run.setEnabled(data.manual);tempo.setEnabled(data.manual);
    add.setEnabled(freeSlot()>=0);duplicate.setEnabled(freeSlot()>=0);int enabled=0;for(int i=0;i<data.count;++i)enabled+=data.sections[(size_t)i].enabled;remove.setEnabled(enabled>1);resized();
}
void ArrangerEditor::paint(juce::Graphics& g){g.fillAll(bg);}
void ArrangerEditor::resized(){
    title.setBounds(24,14,220,38);status.setBounds(250,18,710,30);tabs.setBounds(12,58,956,getHeight()-70);
    sectionsLabel.setBounds(12,8,94,28);add.setBounds(112,8,74,28);
    name.setBounds(198,8,500,28);clear.setBounds(718,8,106,28);remove.setBounds(836,8,106,28);
    int visible=0;for(int index:data.order)if(index<data.count && data.sections[(size_t)index].enabled)sections[(size_t)index].setBounds(12,52+visible++*43,174,36);
    duplicate.setBounds(12,410,174,30);
    labels[0].setBounds(198,42,112,18);length.setBounds(198,64,112,30);
    labels[1].setBounds(322,42,156,18);next.setBounds(322,64,156,30);
    labels[5].setBounds(490,42,112,18);grid.setBounds(490,64,112,30);
    labels[2].setBounds(614,42,140,18);velocity.setBounds(614,64,140,30);learn.setBounds(766,64,176,30);
    // The split redistributes a fixed total height; note rows retain their pitch scale.
    int noteHeight=performancePanel.getHeight()-144-controllerHeight;
    keyboardView.setBounds(198,110,60,noteHeight-14);viewport.setBounds(262,110,690,noteHeight);
    int splitY=110+noteHeight+6,ccY=splitY+12;
    divider.setBounds(198,splitY,754,12);ccView.setBounds(262,ccY,676,controllerHeight);
    labels[4].setBounds(198,ccY,62,24);cc.setBounds(198,ccY+30,60,28);cc.setSliderStyle(juce::Slider::LinearBar);cc.setTextBoxStyle(juce::Slider::TextBoxAbove,false,60,28);
    roll.setSize((int)(data.sections[(size_t)selected].bars*barWidth*zoom),128*row);curve.setSize((int)(data.sections[(size_t)selected].bars*barWidth*zoom),controllerHeight);keys.setSize(60,128*row);
    labels[6].setBounds(24,26,280,20);transition.setBounds(24,52,280,32);labels[3].setBounds(350,26,280,20);channel.setBounds(350,52,280,32);
    labels[7].setBounds(24,114,280,20);mode.setBounds(24,140,280,32);labels[8].setBounds(350,114,180,20);tempo.setBounds(350,140,180,32);run.setBounds(550,140,80,32);
    notesPass.setBounds(24,220,280,30);ccPass.setBounds(350,220,280,30);
    labels[9].setBounds(24,290,606,20);offset.setBounds(24,320,606,36);labels[10].setBounds(24,400,280,20);transpose.setBounds(24,430,280,32);
}
void ArrangerEditor::timerCallback(){
    arrangerProcessor.applyMidiLearn();
    keyboardView.setViewPosition(0,viewport.getViewPositionY());ccView.setViewPosition(viewport.getViewPositionX(),0);
    if(arrangerProcessor.revision()!=displayedRevision){arrangerProcessor.copySong(data,&displayedRevision);selected=std::min(selected,data.count-1);if(!data.sections[(size_t)selected].enabled){selected=0;while(!data.sections[(size_t)selected].enabled)++selected;}note=node=-1;refresh();}
    int active=arrangerProcessor.playing.load(),q=arrangerProcessor.queued.load();
    for(int i=0;i<data.count;++i){auto& b=sections[(size_t)i];b.setColour(juce::TextButton::buttonColourId,i==q ? juce::Colour(0xff8e733e) : arrangerProcessor.running.load() && i==active ? juce::Colour(0xff256d65) : i==selected ? juce::Colour(0xff456080):panel);}
    auto sectionName=[this](int i){return i<0 || i>=data.count?juce::String("-"):juce::String(data.sections[(size_t)i].name.data());};
    status.setText((arrangerProcessor.running.load()?"PLAYING":"STOPPED")+juce::String("   |   ")+juce::String(arrangerProcessor.bpm.load(),1)+" BPM   "+juce::String(arrangerProcessor.numerator.load())+"/"+juce::String(arrangerProcessor.denominator.load())+"   Playing: "+sectionName(active)+"   Queued: "+sectionName(q),juce::dontSendNotification);
    refreshLearn();roll.repaint();curve.repaint();
}
void ArrangerEditor::Divider::paint(juce::Graphics& g){g.setColour(line);g.fillRect(0,5,getWidth(),2);g.setColour(ink.withAlpha(.55f));g.fillRect(getWidth()/2-18,4,36,4);}
void ArrangerEditor::Divider::mouseDown(const juce::MouseEvent&){initial=owner.controllerHeight;}
void ArrangerEditor::Divider::mouseDrag(const juce::MouseEvent& e){owner.controllerHeight=juce::jlimit(64,264,initial-e.getDistanceFromDragStartY());owner.resized();}
void ArrangerEditor::Keys::paint(juce::Graphics& g){for(int pitch=0;pitch<128;++pitch){int y=(127-pitch)*row;g.setColour(pitch==pressed ? accent : juce::MidiMessage::isMidiNoteBlack(pitch)?panel:ink);g.fillRect(0,y,60,row-1);g.setColour(juce::MidiMessage::isMidiNoteBlack(pitch)?ink:bg);g.setFont(juce::FontOptions(10.f));g.drawText(juce::MidiMessage::getMidiNoteName(pitch,true,true,4),3,y,54,row,juce::Justification::centredLeft);}}
float ArrangerEditor::Roll::tickX(double tick)const{return(float)(tick*barWidth*owner.zoom/owner.barTicks());}
double ArrangerEditor::Roll::xTick(float x)const{return x*owner.barTicks()/(barWidth*owner.zoom);}
int ArrangerEditor::Roll::hit(juce::Point<int> p)const{
    const auto& s=owner.data.sections[(size_t)owner.selected];
    if(controller){for(int i=s.nodeCount-1;i>=0;--i)if(std::abs(p.x-tickX(s.nodes[(size_t)i].tick))<9 && std::abs(p.y-(valueY(s.nodes[(size_t)i].value)))<9)return i;}
    else for(int i=s.count-1;i>=0;--i){auto& n=s.notes[(size_t)i];if(juce::Rectangle<float>(tickX(n.start),(float)((127-n.pitch)*row),std::max(4.f,tickX(n.duration)),(float)row).contains(p.toFloat()))return i;}
    return -1;
}
void ArrangerEditor::Roll::paint(juce::Graphics& g){
    g.fillAll(panel);auto clip=g.getClipBounds();const auto& s=owner.data.sections[(size_t)owner.selected];
    if(!controller)for(int y=clip.getY()/row*row;y<clip.getBottom();y+=row){g.setColour(juce::MidiMessage::isMidiNoteBlack(127-y/row)?bg:panel);g.fillRect(clip.getX(),y,clip.getWidth(),row-1);}
    for(int64_t t=(int64_t)(xTick((float)clip.getX())/owner.data.grid)*owner.data.grid;t<=xTick((float)clip.getRight());t+=owner.data.grid){g.setColour(t%(int64_t)owner.barTicks()==0 ? ink.withAlpha(.5f):line);g.drawVerticalLine((int)tickX(t),0,(float)getHeight());}
    if(controller){juce::Path path;for(int i=0;i<s.nodeCount;++i){auto& n=s.nodes[(size_t)i];float x=tickX(n.tick),y=valueY(n.value);if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}g.setColour(accent);g.strokePath(path,juce::PathStrokeType(2));for(int i=0;i<s.nodeCount;++i){auto& n=s.nodes[(size_t)i];g.setColour(i==owner.node?ink:accent);g.fillEllipse(tickX(n.tick)-4,valueY(n.value)-4,8,8);}}
    else for(int i=0;i<s.count;++i){auto& n=s.notes[(size_t)i];g.setColour((i==owner.note?ink:accent).withAlpha(.5f+.5f*(n.velocity-1)/126.f));g.fillRect(tickX(n.start),(float)((127-n.pitch)*row+1),std::max(4.f,tickX(n.duration)-1),(float)(row-2));}
    g.setColour(accent);g.drawVerticalLine(getWidth()-1,0,(float)getHeight());
    if(owner.arrangerProcessor.running.load() && owner.arrangerProcessor.playing.load()==owner.selected){g.setColour(juce::Colour(0xffffcf74));g.drawVerticalLine((int)tickX(owner.arrangerProcessor.position.load()*arranger::ppq),0,(float)getHeight());}
}
void ArrangerEditor::Roll::mouseMove(const juce::MouseEvent& e){int i=hit(e.getPosition());bool edge=false;if(!controller && i>=0){auto& n=owner.data.sections[(size_t)owner.selected].notes[(size_t)i];edge=e.x>tickX(n.start+n.duration)-8;}setMouseCursor(edge?juce::MouseCursor::LeftRightResizeCursor:juce::MouseCursor::NormalCursor);}
void ArrangerEditor::Roll::mouseDown(const juce::MouseEvent& e){
    grabKeyboardFocus();auto& s=owner.data.sections[(size_t)owner.selected];int i=hit(e.getPosition());
    if(controller){owner.node=i;if(e.mods.isPopupMenu()){if(i>=0){for(int j=i;j<s.nodeCount-1;++j)s.nodes[(size_t)j]=s.nodes[(size_t)j+1];--s.nodeCount;}owner.node=-1;owner.commit();return;}if(i<0 && s.nodeCount<arranger::maxNodes){int64_t tick=(int64_t)(xTick((float)e.x)/owner.data.grid)*owner.data.grid;s.nodes[(size_t)s.nodeCount++]={tick,yValue(e.y)};owner.commit();owner.node=hit({(int)tickX(tick),e.y});}return;}
    creating=false;owner.note=i;if(e.mods.isPopupMenu()){keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));return;}
    if(i<0 && s.count<arranger::maxNotes){creating=true;owner.note=s.count++;s.notes[(size_t)owner.note]={juce::jlimit(0,127,127-e.y/row),owner.noteVelocity,owner.data.channel,(int64_t)(xTick((float)e.x)/owner.data.grid)*owner.data.grid,owner.data.grid};}
    if(owner.note>=0){original=s.notes[(size_t)owner.note];resize=creating || (i>=0 && e.x>tickX(original.start+original.duration)-8);dragX=e.x;dragY=e.y;if(creating)owner.commit();owner.noteVelocity=original.velocity;owner.velocity.setValue(original.velocity,juce::dontSendNotification);repaint();}
}
void ArrangerEditor::Roll::mouseDrag(const juce::MouseEvent& e){auto& s=owner.data.sections[(size_t)owner.selected];
    if(controller){if(owner.node<0 || owner.node>=s.nodeCount)return;auto& n=s.nodes[(size_t)owner.node];n.tick=juce::jlimit<int64_t>(0,(int64_t)(s.bars*owner.barTicks())-1,(int64_t)std::llround(xTick((float)e.x)/owner.data.grid)*owner.data.grid);n.value=yValue(e.y);int64_t tick=n.tick;owner.commit();for(int i=0;i<s.nodeCount;++i)if(s.nodes[(size_t)i].tick==tick){owner.node=i;break;}return;}
    if(owner.note<0 || owner.note>=s.count)return;auto& n=s.notes[(size_t)owner.note];int64_t delta=(int64_t)std::llround(xTick((float)(e.x-dragX))/owner.data.grid)*owner.data.grid;
    if(creating)n.duration=std::max<int64_t>(owner.data.grid,((int64_t)std::floor(xTick((float)e.x)/owner.data.grid)+1)*owner.data.grid-original.start);else if(resize)n.duration=std::max<int64_t>(owner.data.grid,original.duration+delta);else{n.start=juce::jlimit<int64_t>(0,std::max<int64_t>(0,(int64_t)(s.bars*owner.barTicks())-owner.data.grid),original.start+delta);n.pitch=juce::jlimit(0,127,original.pitch-(e.y-dragY)/row);}owner.commit();
}
bool ArrangerEditor::Roll::keyPressed(const juce::KeyPress& k){if(k!=juce::KeyPress::deleteKey && k!=juce::KeyPress::backspaceKey)return false;auto& s=owner.data.sections[(size_t)owner.selected];int& i=controller?owner.node:owner.note;int& count=controller?s.nodeCount:s.count;if(i<0 || i>=count)return false;for(int j=i;j<count-1;++j){if(controller)s.nodes[(size_t)j]=s.nodes[(size_t)j+1];else s.notes[(size_t)j]=s.notes[(size_t)j+1];}--count;i=-1;owner.commit();return true;}
void ArrangerEditor::Roll::mouseMagnify(const juce::MouseEvent& e,float factor){
    if(!std::isfinite(factor) || factor<=0)return;
    auto& view=controller?owner.ccView:owner.viewport;
    double anchor=xTick(e.position.x);int screenX=e.x-view.getViewPositionX();
    owner.zoom=juce::jlimit(.25,8.0,owner.zoom*factor);owner.resized();
    owner.viewport.setViewPosition(std::max(0,(int)tickX(anchor)-screenX),owner.viewport.getViewPositionY());
    owner.ccView.setViewPosition(owner.viewport.getViewPositionX(),0);owner.roll.repaint();owner.curve.repaint();
}
int ArrangerEditor::freeSlot() const {for(int i=0;i<8;++i)if(i>=data.count || !data.sections[(size_t)i].enabled)return i;return -1;}

int ArrangerEditor::dropSlot(juce::Point<int> point) const {
    if(point.x<12 || point.x>=186 || point.y<52)return -1;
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
void ArrangerEditor::SectionButton::mouseDown(const juce::MouseEvent& e){dragging=false;juce::TextButton::mouseDown(e);}
void ArrangerEditor::SectionButton::mouseDrag(const juce::MouseEvent& e){
    if(e.getDistanceFromDragStart()<5 && !dragging)return;
    dragging=true;setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    int target=owner->dropSlot(e.getEventRelativeTo(&owner->performancePanel).getPosition());
    for(auto& button:owner->sections){button.dropTarget=button.slot==target && target!=slot;button.dropAfter=button.getY()>getY();button.repaint();}
}
void ArrangerEditor::SectionButton::mouseUp(const juce::MouseEvent& e){
    if(!dragging){juce::TextButton::mouseUp(e);return;}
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
