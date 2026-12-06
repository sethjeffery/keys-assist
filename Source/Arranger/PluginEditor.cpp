// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginEditor.h"
namespace { const juce::Colour bg(0xff141d22),panel(0xff202c33),line(0xff34434b),accent(0xff43c6b1),ink(0xffe0e5e8); constexpr int row=14,barWidth=676; }
void ArrangerEditor::FlatLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour& c,bool over,bool pressed) {
    g.setColour(pressed ? accent : over ? c.brighter(.15f) : c); g.fillRect(b.getLocalBounds());
}
double ArrangerEditor::barTicks() const { return (arrangerProcessor.hostMeter.load() && !data.manual ? arrangerProcessor.numerator.load()*4.0/arrangerProcessor.denominator.load() : data.numerator*4.0/data.denominator)*arranger::ppq; }
ArrangerEditor::ArrangerEditor(ArrangerProcessor& p):AudioProcessorEditor(p),arrangerProcessor(p),data(p.song()),roll(*this,false),curve(*this,true) {
    setLookAndFeel(&look);
    look.setColour(juce::ComboBox::backgroundColourId,panel); look.setColour(juce::ComboBox::outlineColourId,line);
    look.setColour(juce::TextButton::buttonColourId,panel); look.setColour(juce::TextButton::textColourOffId,ink);
    look.setColour(juce::Slider::thumbColourId,accent); look.setColour(juce::Slider::textBoxOutlineColourId,line);
    for(auto* c:std::initializer_list<juce::Component*>{&title,&status,&name,&help,&songName,&zoomChoice,&remove,&up,&down,&add,&duplicate,&clear,&cancel,&restart,&length,&grid,&next,&meter,&transition,&preset,&mode,&velocity,&channel,&trigger,&cc,&offset,&tempo,&notesPass,&ccPass,&run,&viewport,&keyboardView,&ccView}) addAndMakeVisible(c);
    title.setText("ARRANGER",juce::dontSendNotification); title.setFont(juce::Font(juce::FontOptions(26.f,juce::Font::bold)));status.setFont(juce::FontOptions(12.f));
    songName.setEditable(true);songName.onTextChange=[this]{std::snprintf(data.name.data(),64,"%s",songName.getText().toRawUTF8());commit();};
    zoomChoice.addItemList({"Zoom 50%","Zoom 100%","Zoom 200%","Zoom 400%"},1);zoomChoice.setSelectedId(2);zoomChoice.onChange=[this]{zoom=std::pow(2.0,zoomChoice.getSelectedId()-2);refresh();};
    name.setEditable(true); name.onTextChange=[this]{std::snprintf(data.sections[(size_t)selected].name.data(),48,"%s",name.getText().toRawUTF8());commit();};
    for(int i=0;i<8;++i) { addAndMakeVisible(sections[(size_t)i]);sections[(size_t)i].setTooltip("Select to play/queue. Shift-click to edit without switching playback."); sections[(size_t)i].onClick=[this,i]{selected=i;note=node=-1;if(!juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown())arrangerProcessor.request(i);refresh();}; }
    add.onClick=[this]{ int free=freeSlot();if(free<0)return;selected=free;data.count=std::max(data.count,selected+1); auto& s=data.sections[(size_t)selected];s={};std::snprintf(s.name.data(),48,"Arrangement %d",selected+1);note=node=-1;commit();refresh();};
    duplicate.onClick=[this]{int free=freeSlot();if(free<0)return;data.sections[(size_t)free]=data.sections[(size_t)selected];selected=free;data.count=std::max(data.count,selected+1);data.sections[(size_t)selected].trigger=-1;note=node=-1;commit();refresh();};
    remove.onClick=[this]{int enabled=0;for(int i=0;i<data.count;++i)enabled+=data.sections[(size_t)i].enabled;if(enabled<=1)return;for(auto& s:data.sections)if(s.next==selected)s.next=-1;data.sections[(size_t)selected]={};data.sections[(size_t)selected].enabled=false;selected=0;while(!data.sections[(size_t)selected].enabled)++selected;note=node=-1;commit();refresh();};
    auto move=[this](int delta){auto it=std::find(data.order.begin(),data.order.end(),selected);int at=(int)(it-data.order.begin()),to=at+delta;while(to>=0 && to<8 && (data.order[(size_t)to]>=data.count || !data.sections[(size_t)data.order[(size_t)to]].enabled))to+=delta;if(to>=0 && to<8)std::swap(data.order[(size_t)at],data.order[(size_t)to]);commit();refresh();};
    up.onClick=[move]{move(-1);};down.onClick=[move]{move(1);};
    clear.onClick=[this]{auto& s=data.sections[(size_t)selected];s.count=s.nodeCount=0;note=node=-1;commit();};
    cancel.onClick=[this]{arrangerProcessor.request(-2);}; restart.onClick=[this]{arrangerProcessor.request(selected);};
    for(int i=1;i<=64;++i)length.addItem(juce::String(i)+" bars",i);
    grid.addItemList({"1/1","1/2","1/4","1/8","1/16","1/8 triplet","1/16 triplet","1/8 dotted"},1);
    meter.addItemList({"4/4","3/4","6/8","2/4","5/4","7/8"},1);
    transition.addItemList({"Live: early / next bar","Immediate","Next beat","Next bar"},1);
    mode.addItemList({"Host transport","Manual"},1);
    preset.addItemList({"Drums: basic","Drums: driving","Drums: half-time","Drums: build","Bass: root","Bass: root + fifth","Bass: eighths","Bass: melodic","Keys: motif","Keys: arpeggio","Synth: pulse","Keys: sparse"},1);
    preset.setTextWhenNothingSelected("Add starter to empty slot"); preset.onChange=[this]{loadPreset(preset.getSelectedId());preset.setSelectedId(0,juce::dontSendNotification);};
    auto slider=[](juce::Slider& s,double lo,double hi,double step){s.setRange(lo,hi,step);s.setSliderStyle(juce::Slider::IncDecButtons);s.setTextBoxStyle(juce::Slider::TextBoxLeft,false,55,24);};
    slider(velocity,1,127,1);slider(channel,1,16,1);slider(trigger,-1,127,1);slider(cc,0,119,1);slider(tempo,20,300,1);
    offset.setRange(-300,300,1);offset.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);offset.setTextBoxStyle(juce::Slider::TextBoxBelow,false,82,22);offset.setTextValueSuffix(" ms");
    length.onChange=[this]{data.sections[(size_t)selected].bars=length.getSelectedId();commit();refresh();};
    grid.onChange=[this]{const int values[]={3840,1920,960,480,240,320,160,720};data.grid=values[std::max(0,grid.getSelectedId()-1)];commit();};
    next.onChange=[this]{data.sections[(size_t)selected].next=next.getSelectedId()-2;commit();};
    meter.onChange=[this]{const int ns[]={4,3,6,2,5,7},ds[]={4,4,8,4,4,8};int i=std::max(0,meter.getSelectedId()-1);data.numerator=ns[i];data.denominator=ds[i];commit();refresh();};
    transition.onChange=[this]{data.transition=transition.getSelectedId()-1;commit();};
    mode.onChange=[this]{data.manual=mode.getSelectedId()==2;data.run=false;commit();refresh();};
    velocity.onValueChange=[this]{auto& s=data.sections[(size_t)selected];if(note>=0 && note<s.count){s.notes[(size_t)note].velocity=(int)velocity.getValue();commit();}};
    channel.onValueChange=[this]{data.sections[(size_t)selected].channel=(int)channel.getValue();if(note>=0)data.sections[(size_t)selected].notes[(size_t)note].channel=(int)channel.getValue();commit();};
    trigger.onValueChange=[this]{data.sections[(size_t)selected].trigger=(int)trigger.getValue();commit();};
    cc.onValueChange=[this]{data.sections[(size_t)selected].cc=(int)cc.getValue();commit();};
    offset.onValueChange=[this]{data.offsetMs=offset.getValue();commit();};tempo.onValueChange=[this]{data.tempo=tempo.getValue();commit();};
    notesPass.onClick=[this]{data.passNotes=notesPass.getToggleState();commit();};ccPass.onClick=[this]{data.passCC=ccPass.getToggleState();commit();};run.onClick=[this]{data.run=run.getToggleState();commit();};
    const char* names[]={"Length","Quantize","Next","Meter fallback","Transition","Velocity","Channel","Trigger note (-1 off)","Controller CC","Offset","Clock","Manual BPM"};
    for(int i=0;i<12;++i){addAndMakeVisible(labels[(size_t)i]);labels[(size_t)i].setText(names[i],juce::dontSendNotification);labels[(size_t)i].setFont(juce::Font(juce::FontOptions(12.f)));}
    help.setText("Click to add | drag to move | right edge to resize | Delete / right-click to remove | scroll for more",juce::dontSendNotification);help.setFont(juce::Font(juce::FontOptions(12.f)));
    viewport.setViewedComponent(&roll,false);keyboardView.setViewedComponent(&keys,false);ccView.setViewedComponent(&curve,false);
    viewport.setScrollBarsShown(true,true);keyboardView.setScrollBarsShown(false,false);ccView.setScrollBarsShown(false,false);
    setSize(980,750);refresh();viewport.setViewPosition(0,(127-71)*row);startTimerHz(30);timerCallback();
}
ArrangerEditor::~ArrangerEditor(){stopTimer();setLookAndFeel(nullptr);}
void ArrangerEditor::commit(){arrangerProcessor.update(data);data=arrangerProcessor.song();roll.repaint();curve.repaint();}
void ArrangerEditor::refresh(){
    songName.setText(data.name.data(),juce::dontSendNotification);
    const auto& s=data.sections[(size_t)selected];name.setText(s.name.data(),juce::dontSendNotification);
    for(int i=0;i<8;++i){sections[(size_t)i].setVisible(i<data.count && data.sections[(size_t)i].enabled);sections[(size_t)i].setButtonText(juce::String(i+1)+"  "+juce::String(data.sections[(size_t)i].name.data()));}
    length.setSelectedId(s.bars,juce::dontSendNotification);next.clear(juce::dontSendNotification);next.addItem("Loop",1);
    for(int i=0;i<data.count;++i)if(data.sections[(size_t)i].enabled)next.addItem(juce::String(i+1)+"  "+juce::String(data.sections[(size_t)i].name.data()),i+2);
    next.setSelectedId(s.next+2,juce::dontSendNotification);transition.setSelectedId(data.transition+1,juce::dontSendNotification);
    const int grids[]={3840,1920,960,480,240,320,160,720};for(int i=0;i<8;++i)if(data.grid==grids[i])grid.setSelectedId(i+1,juce::dontSendNotification);
    const int ns[]={4,3,6,2,5,7},ds[]={4,4,8,4,4,8};for(int i=0;i<6;++i)if(data.numerator==ns[i] && data.denominator==ds[i])meter.setSelectedId(i+1,juce::dontSendNotification);
    velocity.setValue(note>=0 && note<s.count ? s.notes[(size_t)note].velocity : 100,juce::dontSendNotification);
    channel.setValue(s.channel,juce::dontSendNotification);trigger.setValue(s.trigger,juce::dontSendNotification);cc.setValue(s.cc,juce::dontSendNotification);
    offset.setValue(data.offsetMs,juce::dontSendNotification);tempo.setValue(data.tempo,juce::dontSendNotification);mode.setSelectedId(data.manual ? 2:1,juce::dontSendNotification);
    notesPass.setToggleState(data.passNotes,juce::dontSendNotification);ccPass.setToggleState(data.passCC,juce::dontSendNotification);run.setToggleState(data.run,juce::dontSendNotification);run.setEnabled(data.manual);tempo.setEnabled(data.manual);
    roll.setSize((int)(s.bars*barWidth*zoom),128*row);curve.setSize((int)(s.bars*barWidth*zoom),112);keys.setSize(60,128*row);
    add.setEnabled(freeSlot()>=0);duplicate.setEnabled(freeSlot()>=0);int enabled=0;for(int i=0;i<data.count;++i)enabled+=data.sections[(size_t)i].enabled;remove.setEnabled(enabled>1);roll.repaint();curve.repaint();resized();
}
void ArrangerEditor::paint(juce::Graphics& g){g.fillAll(bg);g.setColour(panel);g.fillRect(16,91,174,528);}
void ArrangerEditor::resized(){
    title.setBounds(20,14,220,38);songName.setBounds(210,18,215,30);status.setBounds(430,18,534,30);zoomChoice.setBounds(515,58,135,28);name.setBounds(210,58,300,28);preset.setBounds(660,58,304,28);
    int visible=0;for(int index:data.order)if(index<data.count && data.sections[(size_t)index].enabled)sections[(size_t)index].setBounds(24,104+visible++*43,158,36);
    add.setBounds(24,459,75,30);duplicate.setBounds(104,459,78,30);clear.setBounds(24,500,75,30);remove.setBounds(104,500,78,30);up.setBounds(24,540,75,30);down.setBounds(104,540,78,30);restart.setBounds(24,580,75,30);cancel.setBounds(104,580,78,30);cancel.setButtonText("Cancel");
    keyboardView.setBounds(210,98,60,336);viewport.setBounds(274,98,690,350);ccView.setBounds(274,466,676,112);help.setBounds(210,586,754,25);
    std::array<juce::Component*,9> controls{{&length,&grid,&next,&meter,&transition,&velocity,&channel,&trigger,&cc}};
    for(int i=0;i<9;++i){int x=210+(i%5)*151,y=618+(i/5)*58;labels[(size_t)i].setBounds(x,y,147,18);controls[(size_t)i]->setBounds(x,y+20,143,28);}
    labels[9].setBounds(24,632,150,20);offset.setBounds(36,654,120,90);
    labels[10].setBounds(0,0,0,0);mode.setBounds(20,58,170,28);
    notesPass.setBounds(210,730,120,20);ccPass.setBounds(337,730,155,20);run.setBounds(500,730,65,20);
    labels[11].setBounds(815,678,145,18);tempo.setBounds(815,698,143,28);
}
void ArrangerEditor::timerCallback(){
    keyboardView.setViewPosition(0,viewport.getViewPositionY());ccView.setViewPosition(viewport.getViewPositionX(),0);
    meter.setEnabled(!arrangerProcessor.hostMeter.load());
    auto s=arrangerProcessor.song();if(s.count!=data.count || std::memcmp(&s,&data,sizeof(s))!=0){data=s;selected=std::min(selected,data.count-1);if(!data.sections[(size_t)selected].enabled){selected=0;while(!data.sections[(size_t)selected].enabled)++selected;}note=node=-1;refresh();}
    int active=arrangerProcessor.playing.load(),q=arrangerProcessor.queued.load();
    for(int i=0;i<data.count;++i){auto& b=sections[(size_t)i];b.setColour(juce::TextButton::buttonColourId,i==q ? juce::Colour(0xff8e733e) : arrangerProcessor.running.load() && i==active ? juce::Colour(0xff256d65) : i==selected ? juce::Colour(0xff456080):panel);}
    status.setText((arrangerProcessor.running.load() ? "PLAYING" : "STOPPED")+juce::String("   |   ")+juce::String(arrangerProcessor.bpm.load(),1)+" BPM   "+juce::String(arrangerProcessor.numerator.load())+"/"+juce::String(arrangerProcessor.denominator.load())+"   Playing "+juce::String(active+1)+"   Queued "+(q<0 ? juce::String("-"):juce::String(q+1)),juce::dontSendNotification);
    roll.repaint();curve.repaint();
}
void ArrangerEditor::Keys::paint(juce::Graphics& g){for(int pitch=0;pitch<128;++pitch){int y=(127-pitch)*row;g.setColour(juce::MidiMessage::isMidiNoteBlack(pitch)?panel:ink);g.fillRect(0,y,60,row-1);g.setColour(juce::MidiMessage::isMidiNoteBlack(pitch)?ink:bg);g.setFont(juce::FontOptions(10.f));g.drawText(juce::MidiMessage::getMidiNoteName(pitch,true,true,4),3,y,54,row,juce::Justification::centredLeft);}}
float ArrangerEditor::Roll::tickX(double tick)const{return(float)(tick*barWidth*owner.zoom/owner.barTicks());}
double ArrangerEditor::Roll::xTick(float x)const{return x*owner.barTicks()/(barWidth*owner.zoom);}
int ArrangerEditor::Roll::hit(juce::Point<int> p)const{
    const auto& s=owner.data.sections[(size_t)owner.selected];
    if(controller){for(int i=s.nodeCount-1;i>=0;--i)if(std::abs(p.x-tickX(s.nodes[(size_t)i].tick))<9 && std::abs(p.y-(104-s.nodes[(size_t)i].value*96.f/127))<9)return i;}
    else for(int i=s.count-1;i>=0;--i){auto& n=s.notes[(size_t)i];if(juce::Rectangle<float>(tickX(n.start),(float)((127-n.pitch)*row),std::max(4.f,tickX(n.duration)),(float)row).contains(p.toFloat()))return i;}
    return -1;
}
void ArrangerEditor::Roll::paint(juce::Graphics& g){
    g.fillAll(panel);auto clip=g.getClipBounds();const auto& s=owner.data.sections[(size_t)owner.selected];
    if(!controller)for(int y=clip.getY()/row*row;y<clip.getBottom();y+=row){g.setColour(juce::MidiMessage::isMidiNoteBlack(127-y/row)?bg:panel);g.fillRect(clip.getX(),y,clip.getWidth(),row-1);}
    for(int64_t t=(int64_t)(xTick((float)clip.getX())/owner.data.grid)*owner.data.grid;t<=xTick((float)clip.getRight());t+=owner.data.grid){g.setColour(t%(int64_t)owner.barTicks()==0 ? ink.withAlpha(.5f):line);g.drawVerticalLine((int)tickX(t),0,(float)getHeight());}
    if(controller){juce::Path path;for(int i=0;i<s.nodeCount;++i){auto& n=s.nodes[(size_t)i];float x=tickX(n.tick),y=104-n.value*96.f/127;if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}g.setColour(accent);g.strokePath(path,juce::PathStrokeType(2));for(int i=0;i<s.nodeCount;++i){auto& n=s.nodes[(size_t)i];g.setColour(i==owner.node?ink:accent);g.fillEllipse(tickX(n.tick)-4,100-n.value*96.f/127,8,8);}}
    else for(int i=0;i<s.count;++i){auto& n=s.notes[(size_t)i];g.setColour(i==owner.note?ink:accent);g.fillRect(tickX(n.start),(float)((127-n.pitch)*row+1),std::max(4.f,tickX(n.duration)-1),(float)(row-2));}
    g.setColour(accent);g.drawVerticalLine(getWidth()-1,0,(float)getHeight());
    if(owner.arrangerProcessor.running.load() && owner.arrangerProcessor.playing.load()==owner.selected){g.setColour(juce::Colour(0xffffcf74));g.drawVerticalLine((int)tickX(owner.arrangerProcessor.position.load()*arranger::ppq),0,(float)getHeight());}
}
void ArrangerEditor::Roll::mouseMove(const juce::MouseEvent& e){int i=hit(e.getPosition());bool edge=false;if(!controller && i>=0){auto& n=owner.data.sections[(size_t)owner.selected].notes[(size_t)i];edge=e.x>tickX(n.start+n.duration)-8;}setMouseCursor(edge?juce::MouseCursor::LeftRightResizeCursor:juce::MouseCursor::NormalCursor);}
void ArrangerEditor::Roll::mouseDown(const juce::MouseEvent& e){
    grabKeyboardFocus();auto& s=owner.data.sections[(size_t)owner.selected];int i=hit(e.getPosition());
    if(controller){owner.node=i;if(e.mods.isPopupMenu()){if(i>=0){for(int j=i;j<s.nodeCount-1;++j)s.nodes[(size_t)j]=s.nodes[(size_t)j+1];--s.nodeCount;}owner.node=-1;owner.commit();return;}if(i<0 && s.nodeCount<arranger::maxNodes){int64_t tick=(int64_t)(xTick((float)e.x)/owner.data.grid)*owner.data.grid;s.nodes[(size_t)s.nodeCount++]={tick,juce::jlimit(0,127,(104-e.y)*127/96)};owner.commit();owner.node=hit({(int)tickX(tick),e.y});}return;}
    owner.note=i;if(e.mods.isPopupMenu()){keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));return;}
    if(i<0 && s.count<arranger::maxNotes){owner.note=s.count++;s.notes[(size_t)owner.note]={juce::jlimit(0,127,127-e.y/row),100,s.channel,(int64_t)(xTick((float)e.x)/owner.data.grid)*owner.data.grid,owner.data.grid};}
    if(owner.note>=0){original=s.notes[(size_t)owner.note];resize=i>=0 && e.x>tickX(original.start+original.duration)-8;dragX=e.x;dragY=e.y;owner.commit();owner.refresh();}
}
void ArrangerEditor::Roll::mouseDrag(const juce::MouseEvent& e){auto& s=owner.data.sections[(size_t)owner.selected];
    if(controller){if(owner.node<0 || owner.node>=s.nodeCount)return;auto& n=s.nodes[(size_t)owner.node];n.tick=juce::jlimit<int64_t>(0,(int64_t)(s.bars*owner.barTicks())-1,(int64_t)std::llround(xTick((float)e.x)/owner.data.grid)*owner.data.grid);n.value=juce::jlimit(0,127,(104-e.y)*127/96);int64_t tick=n.tick;owner.commit();for(int i=0;i<s.nodeCount;++i)if(s.nodes[(size_t)i].tick==tick){owner.node=i;break;}return;}
    if(owner.note<0 || owner.note>=s.count)return;auto& n=s.notes[(size_t)owner.note];int64_t delta=(int64_t)std::llround(xTick((float)(e.x-dragX))/owner.data.grid)*owner.data.grid;
    if(resize)n.duration=std::max<int64_t>(owner.data.grid,original.duration+delta);else{n.start=juce::jlimit<int64_t>(0,std::max<int64_t>(0,(int64_t)(s.bars*owner.barTicks())-owner.data.grid),original.start+delta);n.pitch=juce::jlimit(0,127,original.pitch-(e.y-dragY)/row);}owner.commit();
}
bool ArrangerEditor::Roll::keyPressed(const juce::KeyPress& k){if(k!=juce::KeyPress::deleteKey && k!=juce::KeyPress::backspaceKey)return false;auto& s=owner.data.sections[(size_t)owner.selected];int& i=controller?owner.node:owner.note;int& count=controller?s.nodeCount:s.count;if(i<0 || i>=count)return false;for(int j=i;j<count-1;++j){if(controller)s.nodes[(size_t)j]=s.nodes[(size_t)j+1];else s.notes[(size_t)j]=s.notes[(size_t)j+1];}--count;i=-1;owner.commit();return true;}
int ArrangerEditor::freeSlot() const {for(int i=0;i<8;++i)if(i>=data.count || !data.sections[(size_t)i].enabled)return i;return -1;}
void ArrangerEditor::loadPreset(int presetId){
    if(presetId<1)return;
    // Starter content always occupies a fresh slot; existing arrangements are never overwritten.
    if(data.sections[(size_t)selected].count || data.sections[(size_t)selected].nodeCount){if(freeSlot()<0){help.setText("All slots occupied. Clear an arrangement before adding a starter.",juce::dontSendNotification);return;}selected=freeSlot();data.count=std::max(data.count,selected+1);}
    auto& s=data.sections[(size_t)selected];s={};std::snprintf(s.name.data(),48,"%s",preset.getText().toRawUTF8());s.bars=1;
    int64_t ticks=(int64_t)barTicks();auto addNote=[&](int pitch,int64_t start,int64_t duration,int vel){if(s.count<arranger::maxNotes)s.notes[(size_t)s.count++]={pitch,vel,1,start,duration};};
    if(presetId<=4){for(int64_t t=0;t<ticks;t+=480)addNote(42,t,120,presetId==4?55+(int)(60*t/ticks):75);addNote(36,0,120,110);if(ticks>1920)addNote(36,1920,120,100);addNote(38,presetId==3?1920:960,120,110);if(presetId!=3 && ticks>2880)addNote(38,2880,120,110);if(presetId==2)for(int64_t t=240;t<ticks;t+=960)addNote(36,t,120,90);}
    else{int64_t spacing=presetId==5?ticks:presetId==6?960:presetId==12?1920:480;int pitches[]={36,43,40,47,60,64,67,72};for(int64_t t=0;t<ticks;t+=spacing){int index=(int)(t/spacing);int pitch=presetId<=8?pitches[presetId==5 || presetId==7?0:index%4]:pitches[4+(presetId==11?0:index%4)];addNote(pitch,t,std::max<int64_t>(120,spacing-60),95);}}
    note=node=-1;commit();refresh();viewport.setViewPosition(0,(127-(presetId<=8?48:72))*row);
}
