// SPDX-License-Identifier: AGPL-3.0-only
#include <CoreFoundation/CoreFoundation.h>
#include "ArrangerProcessor.h"
#include <thread>
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FAILED %d: %s\n",__LINE__,#x);std::exit(1);} }while(false)
struct Head:juce::AudioPlayHead {
    double beat=0;bool playing=true;
    juce::Optional<PositionInfo> getPosition() const override {PositionInfo p;p.setIsPlaying(playing);p.setBpm(120);p.setPpqPosition(beat);return p;}
};
int main(){
    juce::ScopedJuceInitialiser_GUI init;
    auto processor=std::make_unique<ArrangerProcessor>();
    const auto initial=processor->song();
    CHECK(initial.count==3 && processor->enabledSections.load()==7 && !initial.passNotes);
    for(int i=0;i<initial.count;++i) {
        const auto& section=initial.sections[(size_t)i];
        CHECK(juce::String(section.name.data())=="Verse "+juce::String(i+1));
        CHECK(section.count==0 && section.laneCount==0 && section.trigger==-1);
    }
    Head head;processor->setPlayHead(&head);processor->prepareToPlay(48000,128);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
    std::vector<juce::Component*> components;std::function<void(juce::Component*)> collect=[&](auto* c){components.push_back(c);for(auto* child:c->getChildren())collect(child);};collect(editor.get());
    juce::Component *piano=nullptr,*curve=nullptr;juce::Viewport* curveView=nullptr;juce::Slider* velocity=nullptr;
    for(auto* child:components){if(auto* view=dynamic_cast<juce::Viewport*>(child)){if(view->getWidth()>100 && view->getViewedComponent()->getHeight()==128*14)piano=view->getViewedComponent();if(view->getViewedComponent()->getHeight()==164){curve=view->getViewedComponent();curveView=view;}}if(auto* slider=dynamic_cast<juce::Slider*>(child))if(slider->getMinimum()==1 && slider->getMaximum()==127)velocity=slider;}
    CHECK(piano && curve && velocity);
    auto* pianoView=piano->findParentComponentOfClass<juce::Viewport>();
    CHECK(pianoView && pianoView->getViewPositionY()==(127-71)*14);
    juce::Viewport* keyboardView=nullptr;
    for(auto* child:components)if(child->getName()=="Piano keyboard")
        keyboardView=child->findParentComponentOfClass<juce::Viewport>();
    CHECK(keyboardView && keyboardView->getViewPositionY()==pianoView->getViewPositionY());
    const int barWidth=piano->getWidth()/initial.sections[0].bars;
    const int spareWidth=pianoView->getMaximumVisibleWidth()-barWidth;
    CHECK(spareWidth>=0 && spareWidth<=16);
    juce::Component* divider=nullptr;
    juce::ComboBox *selector=nullptr,*bars=nullptr;
    juce::Button *draw=nullptr,*select=nullptr;
    juce::TextButton *addLane=nullptr,*removeLane=nullptr;
    for(auto* child:components) {
        if(child->getName()=="Controller height")divider=child;
        if(child->getTitle()=="Draw mode")draw=dynamic_cast<juce::Button*>(child);
        if(child->getTitle()=="Select mode")select=dynamic_cast<juce::Button*>(child);
        if(auto* combo=dynamic_cast<juce::ComboBox*>(child);combo && combo->getNumItems()==64) bars=combo;
        if(child->getTitle()=="Select CC automation lane")selector=dynamic_cast<juce::ComboBox*>(child);
        if(child->getTitle()=="Add CC automation lane")addLane=dynamic_cast<juce::TextButton*>(child);
        if(child->getTitle()=="Remove selected CC automation lane")removeLane=dynamic_cast<juce::TextButton*>(child);
    }
    CHECK(curveView && divider && selector && addLane && removeLane && draw && select && bars);
    CHECK(processor->song().sections[0].laneCount==0 && !curveView->isVisible() && !divider->isVisible());
    CHECK(!selector->isVisible() && addLane->getButtonText()=="+ Add CC Automation" && addLane->getX()==divider->getX());
    auto addFirstLane=[&]{
        addLane->onClick();
        auto* popup=juce::Component::getCurrentlyModalComponent();
        auto* menu=popup ? dynamic_cast<juce::ListBox*>(popup->getChildComponent(0)) : nullptr;
        CHECK(menu && processor->song().sections[0].laneCount==0);
        CHECK(menu->keyPressed(juce::KeyPress(juce::KeyPress::downKey)));
        CHECK(menu->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,.05,false);
    };
    addFirstLane();
    CHECK(curveView->isVisible() && divider->isVisible() && selector->isVisible() && addLane->getButtonText()=="+ Add CC");
    removeLane->onClick();
    CHECK(processor->song().sections[0].laneCount==0 && !curveView->isVisible() && !divider->isVisible());
    addFirstLane();
    auto mouse=[](juce::Component* target,float x,float y,int modifiers=juce::ModifierKeys::leftButtonModifier){auto time=juce::Time::getCurrentTime();return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),{x,y},juce::ModifierKeys(modifiers),1,0,0,0,0,target,target,time,{x,y},time,1,false);};
    auto gesture=[&](float x,float y,float toX,float toY,int modifiers=juce::ModifierKeys::leftButtonModifier) {
        piano->mouseDown(mouse(piano,x,y,modifiers));
        piano->mouseDrag(mouse(piano,toX,toY,modifiers));
        piano->mouseUp(mouse(piano,toX,toY,modifiers));
    };
    auto section=[&] { return processor->song().sections[0]; };
    auto rowY=[](int pitch) { return (127-pitch)*14.f+6; };
    const float cell=barWidth/16.f;
    CHECK(draw->getToggleState() && !select->getToggleState());
    CHECK(draw->getX()>velocity->getRight() && select->getX()>draw->getRight());
    CHECK(draw->getY()==velocity->getY() && select->getY()==velocity->getY());
    gesture(2.3f*cell,rowY(60),4.9f*cell,rowY(60));
    CHECK(section().notes[0].start==480 && section().notes[0].duration==720);
    gesture(2.f*cell+2,rowY(60),3.f*cell+2,rowY(60));
    CHECK(section().notes[0].start==720 && section().notes[0].duration==480);
    gesture(3.4f*cell,rowY(62),3.4f*cell,rowY(62));
    select->setToggleState(true,juce::sendNotificationSync);
    CHECK(!draw->getToggleState());
    gesture(6.f*cell,rowY(63),2.f*cell,rowY(59));
    CHECK(section().count==2);
    const juce::KeyPress copy('C',juce::ModifierKeys::commandModifier,0);
    const juce::KeyPress paste('V',juce::ModifierKeys::commandModifier,0);
    const juce::KeyPress erase(juce::KeyPress::deleteKey);
    CHECK(piano->keyPressed(copy) && piano->keyPressed(paste));
    CHECK(section().count==2);
    gesture(4.f*cell,rowY(60),6.f*cell,rowY(61));
    CHECK(section().notes[0].start==1200 && section().notes[0].pitch==61);
    CHECK(section().notes[1].start==1200 && section().notes[1].pitch==63);
    CHECK(piano->keyPressed(paste) && section().count==4);
    CHECK(section().notes[2].start==720 && section().notes[2].pitch==60);
    CHECK(piano->keyPressed(erase) && section().count==2);
    draw->setToggleState(true,juce::sendNotificationSync);
    const int commandDrag=juce::ModifierKeys::leftButtonModifier|juce::ModifierKeys::commandModifier;
    gesture(6.f*cell,rowY(61),7.f*cell,rowY(61),commandDrag);
    CHECK(section().count==2); // A one-cell copy would overlap the source.
    gesture(6.f*cell,rowY(61),9.f*cell,rowY(61),commandDrag);
    CHECK(section().count==3 && section().notes[2].start==1920);
    gesture(9.f*cell,rowY(61),19.f*cell,rowY(61));
    CHECK(section().notes[2].start==4320 && !piano->keyPressed(erase));
    bars->setSelectedId(2,juce::sendNotificationSync);
    gesture(19.f*cell,rowY(61),19.f*cell,rowY(61));
    CHECK(piano->keyPressed(erase) && section().count==2);
    select->setToggleState(true,juce::sendNotificationSync);
    gesture(4.f*cell,rowY(64),8.f*cell,rowY(60));
    CHECK(piano->keyPressed(erase) && section().count==0);
    draw->setToggleState(true,juce::sendNotificationSync);
    bars->setSelectedId(1,juce::sendNotificationSync);

    std::atomic<bool> done{false};std::atomic<int> blocks{0};
    std::thread audio([&]{juce::AudioBuffer<float> buffer(0,128);juce::MidiBuffer midi;midi.ensureSize(65536);while(!done.load()){midi.clear();processor->processBlock(buffer,midi);head.beat+=128*2.0/48000;++blocks;}head.playing=false;midi.clear();processor->processBlock(buffer,midi);});
    for(int i=0;i<3000;++i){
        float x=(float)(20+(i%12)*42),y=(float)((127-(48+i%24))*14+5);
        piano->mouseDown(mouse(piano,x,y));
        piano->mouseDrag(mouse(piano,x+60,y));
        if(i%10==0)juce::Timer::callPendingTimersSynchronously();
        velocity->setValue(1+i%127,juce::sendNotificationSync);
        CHECK(processor->song().sections[0].notes[0].velocity==1+i%127);
        piano->mouseUp(mouse(piano,x+60,y));
        if(i%2==0)piano->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        else {auto time=juce::Time::getCurrentTime();auto right=juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),{x,y},juce::ModifierKeys::rightButtonModifier,1,0,0,0,0,piano,piano,time,{x,y},time,1,false);piano->mouseDown(right);}
        // A moved note may no longer sit at the original click: clear via Delete if still selected.
        piano->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        curve->mouseDown(mouse(curve,(float)(20+i%600),80));
        curve->mouseDrag(mouse(curve,(float)(20+i%600),40));
        curve->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        if(i%100==0){auto image=editor->createComponentSnapshot(editor->getLocalBounds());CHECK(image.isValid());}
    }
    done.store(true);audio.join();CHECK(blocks.load()>0);

    // Reopening after a section selection or with a disabled first slot must bind the pencil immediately.
    editor.reset();
    processor->request(2);
    juce::AudioBuffer<float> buffer(0,128);
    juce::MidiBuffer midi;
    processor->processBlock(buffer,midi);
    auto checkInitialRename=[&](int slot,const juce::String& newName){
        const auto before=processor->song();
        editor.reset(processor->createEditor());components.clear();collect(editor.get());
        juce::Label* name=nullptr;
        juce::Button* pencil=nullptr;
        for(auto* child:components){
            if(auto* label=dynamic_cast<juce::Label*>(child);label && label->getTooltip()=="Rename arrangement")name=label;
            if(child->getTitle()=="Rename arrangement")pencil=dynamic_cast<juce::Button*>(child);
        }
        CHECK(name && pencil && name->getText()==juce::String(before.sections[(size_t)slot].name.data()));
        pencil->onClick();
        auto* field=name->getCurrentTextEditor();CHECK(field);
        field->setText(newName,false);
        name->hideEditor(false);
        const auto after=processor->song();
        CHECK(juce::String(after.sections[(size_t)slot].name.data())==newName);
        CHECK(after.sections[0].name==before.sections[0].name);
        editor.reset();
    };
    checkInitialRename(2,"Bridge");
    auto sparse=processor->song();
    sparse.sections[0].enabled=false;
    sparse.sections[2].enabled=false;
    processor->update(sparse);
    checkInitialRename(1,"Chorus");
    std::printf("Arranger editing stress passed: 3000 note/CC edits during %d audio blocks\n",blocks.load());
}
