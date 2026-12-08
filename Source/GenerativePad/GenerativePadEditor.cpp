// SPDX-License-Identifier: AGPL-3.0-only
#include "GenerativePadEditor.h"
namespace {
constexpr float dialStart=juce::MathConstants<float>::pi*1.25f;
constexpr float dialEnd=juce::MathConstants<float>::pi*2.75f;
}
juce::Label* GenerativePadEditor::FlatLook::createSliderTextBox(juce::Slider& slider) {
    auto* label=juce::LookAndFeel_V4::createSliderTextBox(slider);
    if (slider.getProperties().contains("ccReadout")) label->setFont(juce::FontOptions(12.f));
    return label;
}
void GenerativePadEditor::FlatLook::drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,
        float position,float minimum,float maximum,juce::Slider::SliderStyle style,juce::Slider& slider) {
    if (!slider.getProperties().contains("ccReadout")) {
        juce::LookAndFeel_V4::drawLinearSlider(g,x,y,width,height,position,minimum,maximum,style,slider);
        return;
    }
    const float centre=(float)x+(float)width*.5f;
    g.setColour(juce::Colour(0xff43525c));
    g.fillRoundedRectangle(centre-2,(float)y,4,(float)height,2);
    const auto colour=slider.findColour(juce::Slider::thumbColourId);
    g.setColour(colour);
    g.fillRoundedRectangle(centre-2,position,4,std::max(4.f,(float)(y+height)-position),2);
    g.fillEllipse(centre-3,position-3,6,6);
}
void GenerativePadEditor::FlatLook::drawButtonText(juce::Graphics& g,juce::TextButton& button,bool hover,bool down) {
    if (button.getProperties().contains("copyRootMap")) {
        const auto centre=button.getLocalBounds().toFloat().getCentre();
        const float x=centre.x, y=centre.y;
        g.setColour(button.findColour(juce::TextButton::textColourOffId));
        g.drawRect(x-3,y-2,9.f,9.f,1.25f);
        g.drawLine(x-6,y+3,x-6,y-6,1.25f);
        g.drawLine(x-6,y-6,x+3,y-6,1.25f);
        return;
    }
    if (!button.getProperties().contains("octaveLabel")) {
        juce::LookAndFeel_V4::drawButtonText(g,button,hover,down);
        return;
    }
    g.setColour(button.findColour(juce::TextButton::textColourOffId));
    g.setFont(juce::FontOptions(11.f));
    g.drawText(button.getButtonText(),button.getLocalBounds().removeFromBottom(20),juce::Justification::centred);
}
void GenerativePadEditor::FlatLook::drawButtonBackground(juce::Graphics& g,juce::Button& button,
        const juce::Colour& colour,bool hover,bool down) {
    if (!button.getProperties().contains("rootKey")) {
        juce::LookAndFeel_V4::drawButtonBackground(g,button,colour,hover,down);
        return;
    }
    const auto bounds=button.getLocalBounds().toFloat().reduced(1);
    g.setColour(colour.brighter(down ? .16f : hover ? .08f : 0.f));
    g.fillRoundedRectangle(bounds,4);
    if (button.getToggleState() || button.hasKeyboardFocus(false)) {
        g.setColour(juce::Colour(0xff8aead9));
        g.drawRoundedRectangle(bounds,4,1.5f);
    }
}
GenerativePadEditor::RangeDial::RangeDial() {
    for (auto* endpoint:{&minimum,&maximum}) {
        endpoint->onValueChange=[this] { repaint(); };
    }
}
void GenerativePadEditor::RangeDial::paint(juce::Graphics& g) {
    auto arc=[&](float start,float end,juce::Colour colour) {
        if (end<=start) return;
        juce::Path path;
        path.addCentredArc((float)getWidth()*.5f,28,23,23,0,start,end,true);
        g.setColour(colour);
        g.strokePath(path,juce::PathStrokeType(4,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    };
    const auto position=[&](juce::Slider& slider) {
        const auto proportion=(float)slider.valueToProportionOfLength(slider.getValue());
        return dialStart+(dialEnd-dialStart)*(expandLowValues ? std::cbrt(proportion) : proportion);
    };
    const auto [low,high]=std::minmax({position(minimum),position(maximum)});
    arc(dialStart,dialEnd,juce::Colour(0xff43525c));
    const juce::Colour yellow(0xfff3cc57);
    arc(singleValue ? dialStart : low,singleValue ? position(minimum) : high,yellow);
    g.setColour(yellow);
    g.setFont(juce::FontOptions(12.f));
    auto text=[&](double value) { return format ? format(value) : juce::String((int)value); };
    g.drawText(singleValue ? text(minimum.getValue())+unit :
               text(std::min(minimum.getValue(),maximum.getValue()))+" - "+
               text(std::max(minimum.getValue(),maximum.getValue()))+unit,
               getLocalBounds().withTop(56).withHeight(21),juce::Justification::centred);
    for (float angle: singleValue ? std::initializer_list<float>{position(minimum)} : std::initializer_list<float>{low,high})
        g.fillEllipse((float)getWidth()*.5f+23*std::sin(angle)-3,28-23*std::cos(angle)-3,6,6);
}
double GenerativePadEditor::RangeDial::valueAt(juce::Point<float> point) {
    float angle=std::atan2(point.x-(float)getWidth()*.5f,28-point.y);
    const float cycle=juce::MathConstants<float>::twoPi;
    if (angle<juce::MathConstants<float>::pi) angle+=cycle;
    const auto proportion=juce::jlimit(0.f,1.f,(angle-dialStart)/(dialEnd-dialStart));
    return minimum.proportionOfLengthToValue(expandLowValues ? proportion*proportion*proportion : proportion);
}
void GenerativePadEditor::RangeDial::mouseDown(const juce::MouseEvent& e) {
    const auto value=valueAt(e.position);
    const double low=minimum.getValue(), high=maximum.getValue();
    dragged=singleValue ? &minimum : (std::abs(low-high)<.5 ? value<low : std::abs(value-low)<std::abs(value-high)) ? &minimum : &maximum;
    mouseDrag(e);
}
void GenerativePadEditor::RangeDial::mouseDrag(const juce::MouseEvent& e) {
    if (dragged==nullptr) return;
    const double value=valueAt(e.position);
    dragged->setValue(singleValue ? value : dragged==&minimum ? std::min(value,maximum.getValue())
                                        : std::max(value,minimum.getValue()),juce::sendNotificationSync);
}
void GenerativePadEditor::LockButton::paintButton(juce::Graphics& g,bool hover,bool down) {
    const bool locked=getToggleState();
    const auto centre=getLocalBounds().toFloat().getCentre();
    g.setColour(juce::Colour(locked ? 0xfff3cc57 : 0xffa5b7c1).withAlpha(down ? .7f : 1.f));
    if (hover || hasKeyboardFocus(false)) g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1),3,1);
    const float x=centre.x-4, y=centre.y-1;
    g.drawRoundedRectangle(x,y,8,6,1,1.2f);
    const float shackle=x+(locked ? 1.f : 4.f);
    juce::Path path;
    path.startNewSubPath(shackle,y);
    path.lineTo(shackle,y-2);
    path.cubicTo(shackle,y-6,shackle+6,y-6,shackle+6,y-2);
    if (locked) path.lineTo(shackle+6,y);
    g.strokePath(path,juce::PathStrokeType(1.2f));
}
GenerativePadEditor::GenerativePadEditor(GenerativePadProcessor& p):AudioProcessorEditor(p),padProcessor(p) {
    look.setColour(juce::ResizableWindow::backgroundColourId,pluginBackground);
    look.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(0xff43c6b1));
    look.setColour(juce::Slider::thumbColourId,juce::Colour(0xff43c6b1));
    look.setColour(juce::ToggleButton::tickColourId,juce::Colour(0xff43c6b1));
    setLookAndFeel(&look);
    addAndMakeVisible(play);
    tabs.addTab("Performance",tabContentColour,&playbackPanel,false);
    tabs.addTab("Modulation",tabContentColour,&lfoPanel,false);
    tabs.addTab("Global",tabContentColour,&globalPanel,false);
    addAndMakeVisible(tabs);
    const char* headings[]={"MIDI CC","Value","Wait","Glide","Current"};
    for (size_t i=0;i<lfoLabels.size();++i) {
        lfoLabels[i].setText(headings[i],juce::dontSendNotification);
        lfoPanel.addAndMakeVisible(lfoLabels[i]);
    }
    for (size_t slot=0;slot<lfoRanges.size();++slot) {
        auto& enabled=lfoEnabled[slot];
        enabled.setButtonText("Modulator "+juce::String((int)slot+1));
        lfoPanel.addAndMakeVisible(enabled);
        auto& readout=lfoReadout[slot];
        readout.getProperties().set("ccReadout",true);
        readout.setTitle("Modulator "+juce::String((int)slot+1)+" current CC value (read only)");
        readout.setSliderStyle(juce::Slider::LinearVertical);
        readout.setRange(0,127,1);
        readout.setTextBoxStyle(juce::Slider::TextBoxBelow,true,48,20);
        readout.setColour(juce::Slider::thumbColourId,juce::Colours::white);
        readout.setColour(juce::Slider::trackColourId,juce::Colours::white);
        readout.setColour(juce::Slider::textBoxTextColourId,juce::Colours::white);
        readout.setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
        readout.setInterceptsMouseClicks(false,false);
        readout.setWantsKeyboardFocus(false);
        readout.setScrollWheelEnabled(false);
        readout.textFromValueFunction=[this,slot](double value) {
            return padProcessor.lfoValues[slot].load()<0 ? juce::String() : juce::String((int)value);
        };
        lfoPanel.addAndMakeVisible(readout);
        buttonAttachments.push_back(std::make_unique<State::ButtonAttachment>(p.parameters,p.lfoId((int)slot,0),enabled));
        auto attach=[&](juce::Slider& control,int index) {
            const auto id=p.lfoId((int)slot,index);
            const auto name=p.parameters.getParameter(id)->getName(40);
            control.setTitle(name);
            control.setTooltip(name);
            sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,id,control));
        };
        auto& cc=lfoCC[slot];
        auto& parameter=*p.parameters.getParameter(p.lfoId((int)slot,1));
        cc.setTitle(parameter.getName(40));
        cc.setEditable(true,true,false);
        cc.setJustificationType(juce::Justification::centred);
        cc.setFont(juce::FontOptions(18.f,juce::Font::bold));
        cc.setColour(juce::Label::backgroundColourId,juce::Colour(0xff141d22));
        cc.setColour(juce::Label::outlineColourId,juce::Colour(0xff536872));
        cc.onEditorShow=[&cc] {
            if (auto* editor=cc.getCurrentTextEditor()) editor->setInputRestrictions(3,"0123456789");
        };
        lfoPanel.addAndMakeVisible(cc);
        auto showCC=[&cc](float value) {
            cc.setText(juce::String(juce::roundToInt(value)),juce::dontSendNotification);
        };
        auto& attachment=ccAttachments[slot];
        attachment=std::make_unique<juce::ParameterAttachment>(parameter,showCC);
        cc.onTextChange=[&cc,&parameter,&attachment,showCC] {
            if (cc.getText().isNotEmpty())
                attachment->setValueAsCompleteGesture((float)juce::jlimit(0,119,cc.getText().getIntValue()));
            showCC(parameter.convertFrom0to1(parameter.getValue()));
        };
        attachment->sendInitialUpdate();
        for (size_t i=0;i<lfoRanges[slot].size();++i) {
            auto& dial=lfoRanges[slot][i];
            lfoPanel.addAndMakeVisible(dial);
            attach(dial.minimum,(int)i*2+2);
            attach(dial.maximum,(int)i*2+3);
        }
    }
    auto& rootParameter=*dynamic_cast<juce::AudioParameterChoice*>(p.parameters.getParameter(p.ids[p.root]));
    rootLabel.setText(rootParameter.getName(40),juce::dontSendNotification);
    playbackPanel.addAndMakeVisible(rootLabel);
    for (size_t i=0;i<rootKeys.size();++i) {
        auto& key=rootKeys[i];
        key.getProperties().set("rootKey",true);
        key.setButtonText(rootParameter.choices[(int)i]);
        key.setTitle("Root key "+key.getButtonText());
        key.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff34444d));
        key.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff43c6b1));
        key.setColour(juce::TextButton::textColourOnId,juce::Colour(0xff141d22));
        key.onClick=[this,i] { padProcessor.requestRoot((int)i); timerCallback(); };
        playbackPanel.addAndMakeVisible(key);
    }
    copyRootMap.getProperties().set("rootKey",true);
    copyRootMap.getProperties().set("copyRootMap",true);
    copyRootMap.setTitle("Copy to all");
    copyRootMap.setTooltip("Copy to all");
    copyRootMap.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff34444d));
    copyRootMap.onClick=[this] { padProcessor.copyRootMapToAll(); timerCallback(); };
    playbackPanel.addAndMakeVisible(copyRootMap);
    presets.setTextWhenNothingSelected("Load preset");
    presets.setTitle("Load playback preset");
    for (int i=0;i<p.getNumPrograms();++i)
        presets.addItem(p.getProgramName(i),i+1);
    presets.onChange=[this] {
        if (const int id=presets.getSelectedId(); id>0) {
            padProcessor.setCurrentProgram(id-1);
            padProcessor.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withProgramChanged(true));
            presets.setSelectedId(0,juce::dontSendNotification);
            timerCallback();
        }
    };
    playbackPanel.addAndMakeVisible(presets);
    tempoSync.setTooltip("Use host tempo for note and modulator timings. Falls back to 120 BPM.");
    playbackPanel.addAndMakeVisible(tempoSync);
    buttonAttachments.push_back(std::make_unique<State::ButtonAttachment>(p.parameters,p.ids[p.sync],tempoSync));
    tempoSync.onClick=[this] { timerCallback(); };
    chordMovement.setTooltip("Move notes together as a chord. Turn off for independent note durations and rests.");
    playbackPanel.addAndMakeVisible(chordMovement);
    buttonAttachments.push_back(std::make_unique<State::ButtonAttachment>(p.parameters,p.ids[p.chordMovement],chordMovement));
    const char* choiceLabels[]={"Playback Mode","Root Input Channel","Root Input Octave"};
    const int choiceIds[]={p.mode,p.tonicChannel,p.tonicOctave};
    for (size_t i=0;i<choices.size();++i) {
        auto* parameter=dynamic_cast<juce::AudioParameterChoice*>(p.parameters.getParameter(p.ids[choiceIds[i]]));
        choices[i].addItemList(i==0 ? juce::StringArray{"Host Transport","Manual"} : parameter->choices,1);
        choices[i].setTitle(choiceLabels[i]);
        globalPanel.addAndMakeVisible(choices[i]);
        auto& label=i==0 ? labels[0] : tonicLabels[i-1];
        label.setText(choiceLabels[i],juce::dontSendNotification);
        globalPanel.addAndMakeVisible(label);
        choiceAttachments.push_back(std::make_unique<State::ComboBoxAttachment>(p.parameters,p.ids[choiceIds[i]],choices[i]));
    }
    const int endpoints[][2]={{p.movementMin,p.movementMax},{p.densityMin,p.densityMax},{p.spaceMin,p.spaceMax}};
    const char* names[]={"Movement","Density","Space"};
    for (size_t i=0;i<playbackRanges.size();++i) {
        auto& dial=playbackRanges[i];
        dial.unit=i==1 ? " notes" : "";
        dial.expandLowValues=i!=1;
        playbackPanel.addAndMakeVisible(dial);
        labels[i+1].setText(names[i],juce::dontSendNotification);
        labels[i+1].setJustificationType(juce::Justification::centred);
        playbackPanel.addAndMakeVisible(labels[i+1]);
        sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[endpoints[i][0]],dial.minimum));
        sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[endpoints[i][1]],dial.maximum));
    }
    playbackPanel.addAndMakeVisible(velocity);
    velocityLabel.setText("Velocity",juce::dontSendNotification);
    velocityLabel.setJustificationType(juce::Justification::centred);
    playbackPanel.addAndMakeVisible(velocityLabel);
    velocity.minimum.setTitle("Velocity Min");
    velocity.maximum.setTitle("Velocity Max");
    sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[p.velocityMin],velocity.minimum));
    sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[p.velocityMax],velocity.maximum));
    jumpBias.singleValue=true;
    jumpBias.unit="%";
    jumpBias.minimum.setTitle("Jump Bias");
    jumpBias.minimum.setTooltip("Allowed pitch jump: low for close melody lines, middle for texture chords, high for sparkle. Sparse selections use the nearest available note.");
    playbackPanel.addAndMakeVisible(jumpBias);
    jumpBiasLabel.setText("Jump Bias",juce::dontSendNotification);
    jumpBiasLabel.setJustificationType(juce::Justification::centred);
    playbackPanel.addAndMakeVisible(jumpBiasLabel);
    sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[p.jumpBias],jumpBias.minimum));
    midiChannel.setTitle("Output MIDI Channel");
    midiChannel.setSliderStyle(juce::Slider::IncDecButtons);
    midiChannel.setTextBoxStyle(juce::Slider::TextBoxLeft,false,52,24);
    labels[4].setText("Output MIDI Channel",juce::dontSendNotification);
    globalPanel.addAndMakeVisible(labels[4]);
    globalPanel.addAndMakeVisible(midiChannel);
    sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[p.channel],midiChannel));
    fadeIn.setTitle("Fade In");
    fadeIn.setSliderStyle(juce::Slider::LinearHorizontal);
    fadeIn.setTextBoxStyle(juce::Slider::TextBoxRight,false,82,24);
    fadeIn.setTooltip("Fade in via MIDI expression (CC11) when playback starts. Set to Off to disable.");
    fadeInLabel.setText("Fade In",juce::dontSendNotification);
    globalPanel.addAndMakeVisible(fadeInLabel);
    globalPanel.addAndMakeVisible(fadeIn);
    sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(p.parameters,p.ids[p.fadeIn],fadeIn));
    fadeIn.textFromValueFunction=[](double value) {
        return value<=0 ? juce::String("Off") : juce::String(value,1)+" s";
    };
    fadeIn.updateText();
    const int buttonIds[]={p.run,p.passThrough,p.ccPassThrough,p.tonicFromMidi,p.consumeTonic};
    const char* toggleNames[]={"Run","Pass MIDI Notes","Pass MIDI CC","Set Root Key from MIDI","Consume Root Key Notes"};
    for (size_t i=0;i<toggles.size();++i) {
        toggles[i].setButtonText(toggleNames[i]);
        globalPanel.addAndMakeVisible(toggles[i]);
        buttonAttachments.push_back(std::make_unique<State::ButtonAttachment>(p.parameters,p.ids[buttonIds[i]],toggles[i]));
    }
    buttonAttachments.push_back(std::make_unique<State::ButtonAttachment>(p.parameters,p.ids[p.run],play));
    toggles[1].setTooltip("Pass notes and non-CC messages such as pitch bend.");
    toggles[2].setTooltip("Pass incoming MIDI CC messages. Generated modulators are unaffected.");
    toggles[3].setTooltip("Set the root from MIDI note-ons routed to this instance.");
    toggles[4].setTooltip("Use matching notes as triggers without sending them to the instrument.");
    for (int note=generative::firstPitch;note<generative::endPitch;++note) {
        auto& key=keys[(size_t)(note-generative::firstPitch)];
        const auto name=juce::MidiMessage::getMidiNoteName(note,true,true,4);
        key.setTitle(name);
        key.setTooltip(name);
        if (note%12==0) {
            key.setButtonText(name);
            key.getProperties().set("octaveLabel",true);
        }
        key.onClick=[this,note] { padProcessor.togglePitch(note); timerCallback(); };
        keyboard.addAndMakeVisible(key);
        auto& lock=locks[(size_t)(note-generative::firstPitch)];
        lock.setTitle("Lock "+name);
        lock.setTooltip("Hold "+name+" as a drone");
        lock.onClick=[this,note] { padProcessor.toggleLock(note); timerCallback(); };
        keyboard.addChildComponent(lock);
    }
    for (int note=generative::firstPitch;note<generative::endPitch;++note)
        if (juce::MidiMessage::isMidiNoteBlack(note)) keys[(size_t)(note-generative::firstPitch)].toFront(false);
    auto formatTime=[this](double value,double proportion,bool allowZero) {
        if (!syncDisplayed) return juce::String(value,1)+" s";
        const auto index=generative::divisionIndex(proportion,allowZero);
        return index<0 ? juce::String("Off") : juce::String(generative::divisions[index].name);
    };
    playbackRanges[0].format=[formatTime](double value) { return formatTime(value,(value-.1)/59.9,false); };
    playbackRanges[2].format=[formatTime](double value) { return formatTime(value,value/60,true); };
    for (auto& row:lfoRanges) {
        row[1].format=[formatTime](double value) { const auto unit=value/100; return formatTime(.25+59.75*unit*unit,unit,false); };
        row[2].format=[formatTime](double value) { const auto unit=value/100; return formatTime(.15+7.85*unit*unit,unit,false); };
    }
    keyboardViewport.setViewedComponent(&keyboard,false);
    keyboardViewport.setScrollBarsShown(false,true);
    keyboardViewport.setScrollBarThickness(11);
    playbackPanel.addAndMakeVisible(keyboardViewport);
    setSize(800,524);
    keyboardViewport.setViewPosition(7*36,0);
    startTimerHz(30); timerCallback();
}
GenerativePadEditor::~GenerativePadEditor() { stopTimer(); setLookAndFeel(nullptr); }
void GenerativePadEditor::paint(juce::Graphics& g) {
    g.fillAll(pluginBackground);
    drawPluginTitle(g, padProcessor.getName(), getWidth());
}
bool GenerativePadEditor::Keyboard::Emitter::update(double now,int noteVelocity) {
    const double density=juce::jmax(1.0,(double)particles.size()*noteVelocity/127.0);
    if (noteVelocity>0 && (lastBirth<=0 || now-lastBirth>=particleLifetime/density)) {
        const float offset=(juce::Random::getSystemRandom().nextFloat()-.5f)*16.f;
        particles[next]={now,offset};
        lastBirth=now;
        next=(next+1)%particles.size();
    }
    return lastBirth>0 && now-lastBirth<particleLifetime;
}
void GenerativePadEditor::Keyboard::paintOverChildren(juce::Graphics& g) {
    const auto now=juce::Time::getMillisecondCounterHiRes();
    for (size_t i=0;i<emitters.size();++i) {
        const auto& emitter=emitters[i];
        if (emitter.lastBirth<=0 || now-emitter.lastBirth>=particleLifetime) continue;
        const auto bounds=editor.keys[i].getBounds();
        for (size_t particle=0;particle<emitter.particles.size();++particle) {
            const auto [birth,offset]=emitter.particles[particle];
            if (birth<=0 || now-birth>=particleLifetime) continue;
            const auto rise=(float)((now-birth)/particleLifetime);
            const float x=(float)bounds.getCentreX()+offset*(1.f+.3f*rise);
            const float radius=particle%3==1 ? 1.25f : .9f;
            const float glowRadius=radius+.65f;
            const float y=(float)bounds.getY()-glowRadius-rise*(particleHeight-2.f*glowRadius);
            const float opacity=juce::jmin(1.f,8.f*rise)*(1.f-rise);
            g.setColour(juce::Colour(0xff43c6b1).withAlpha(.25f*opacity));
            g.fillEllipse(x-glowRadius,y-glowRadius,2.f*glowRadius,2.f*glowRadius);
            g.setColour(juce::Colour(0xff91f5e2).withAlpha(opacity));
            g.fillEllipse(x-radius,y-radius,2.f*radius,2.f*radius);
        }
    }
}
void GenerativePadEditor::resized() {
    play.layout(getWidth());
    tabs.setBounds(12,72,776,getHeight()-85);
    const auto left=GlobalPanel::playbackX, right=GlobalPanel::midiX;
    constexpr int top=GlobalPanel::topPadding;
    GlobalPanel::field(labels[0],choices[0],left,top+50,210);
    toggles[0].setBounds(left+226,top+72,94,32);
    GlobalPanel::field(fadeInLabel,fadeIn,left,top+126);
    GlobalPanel::stepper(labels[4],midiChannel,right,top+50);
    toggles[1].setBounds(right,top+124,320,30);
    toggles[2].setBounds(right,top+158,320,30);
    toggles[3].setBounds(right,top+212,320,30);
    GlobalPanel::field(tonicLabels[0],choices[1],right,top+248,150);
    GlobalPanel::field(tonicLabels[1],choices[2],right+170,top+248,150);
    toggles[4].setBounds(right,top+322,320,30);
    constexpr int rootPadding=16, rootGap=3, copyGap=9, copyWidth=36;
    rootLabel.setBorderSize({});
    rootLabel.setBounds(rootPadding,16,200,24);
    presets.setBounds(338,12,166,28);
    tempoSync.setBounds(680,12,75,28);
    chordMovement.setBounds(518,12,153,28);
    const int rootCount=(int)rootKeys.size();
    const int copyX=playbackPanel.getWidth()-rootPadding-copyWidth;
    copyRootMap.setBounds(copyX,48,copyWidth,34);
    const int rootWidth=copyX-copyGap-rootPadding+rootGap;
    for (int i=0;i<rootCount;++i) {
        const int keyX=rootPadding+i*rootWidth/rootCount;
        const int keyRight=rootPadding+(i+1)*rootWidth/rootCount-rootGap;
        rootKeys[(size_t)i].setBounds(keyX,48,keyRight-keyX,34);
    }
    for (size_t i=0;i<playbackRanges.size();++i) {
        const int x=24+(int)i*150;
        labels[i+1].setBounds(x,106,112,24);
        playbackRanges[i].setBounds(x,132,112,80);
    }
    jumpBiasLabel.setBounds(474,106,112,24);
    jumpBias.setBounds(474,132,112,80);
    velocityLabel.setBounds(624,106,112,24);
    velocity.setBounds(624,132,112,80);
    for (size_t i=0;i<lfoLabels.size();++i) {
        lfoLabels[i].setJustificationType(juce::Justification::centred);
        lfoLabels[i].setBounds(126+(int)i*132,6,112,26);
    }
    for (size_t slot=0;slot<lfoRanges.size();++slot) {
        const int y=39+(int)slot*88;
        lfoEnabled[slot].setBounds(8,y+25,122,30);
        lfoReadout[slot].setBounds(676,y-4,64,80);
        lfoCC[slot].setBounds(153,y+20,58,36);
        for (size_t i=0;i<lfoRanges[slot].size();++i)
            lfoRanges[slot][i].setBounds(258+(int)i*132,y,112,80);
    }
    constexpr int whiteKeyWidth=36;
    constexpr int whiteKeyHeight=102;
    constexpr int keyboardHeight=Keyboard::keyY+whiteKeyHeight+8;
    keyboardViewport.setBounds(10,216,21*whiteKeyWidth,keyboardHeight+keyboardViewport.getScrollBarThickness());
    keyboard.setSize((generative::pitchCount/12)*7*whiteKeyWidth,keyboardHeight);
    int white=0;
    for (int note=generative::firstPitch;note<generative::endPitch;++note) {
        const bool black=juce::MidiMessage::isMidiNoteBlack(note);
        auto& key=keys[(size_t)(note-generative::firstPitch)];
        key.setBounds(white*whiteKeyWidth-(black ? 10:0),Keyboard::keyY,black ? 20:whiteKeyWidth,black ? 65:whiteKeyHeight);
        locks[(size_t)(note-generative::firstPitch)].setBounds(key.getBounds().getCentreX()-8,
            Keyboard::keyY-Keyboard::lockHeight-2,16,Keyboard::lockHeight);
        if (!black) ++white;
    }
}
void GenerativePadEditor::timerCallback() {
    const int root=padProcessor.selectedRoot();
    for (size_t i=0;i<rootKeys.size();++i)
        rootKeys[i].setToggleState((int)i==root,juce::dontSendNotification);
    const bool synced=padProcessor.parameters.getRawParameterValue("sync")->load()>.5f;
    if (syncDisplayed!=synced) {
        syncDisplayed=synced;
        playbackRanges[0].expandLowValues=!synced;
        playbackRanges[2].expandLowValues=!synced;
        for (auto& dial:playbackRanges) dial.repaint();
        for (auto& row:lfoRanges) for (auto& dial:row) dial.repaint();
    }
    const bool manual=padProcessor.parameters.getRawParameterValue("mode")->load()>.5f;
    toggles[0].setVisible(manual);
    const bool running=padProcessor.running.load();
    play.update(manual, manual ? toggles[0].getToggleState() : running, running);
    const bool listens=padProcessor.parameters.getRawParameterValue("tonicFromMidi")->load()>.5f;
    for (auto& label:tonicLabels) label.setVisible(listens);
    choices[1].setVisible(listens);
    choices[2].setVisible(listens);
    toggles[4].setVisible(listens);
    const auto selected=padProcessor.selectedPitches();
    const auto locked=padProcessor.lockedPitches();
    const auto now=juce::Time::getMillisecondCounterHiRes();
    bool particlesVisible=false;
    for (int note=generative::firstPitch;note<generative::endPitch;++note) {
        const auto index=(size_t)(note-generative::firstPitch);
        auto& key=keys[index];
        const int noteVelocity=padProcessor.noteVelocities[index].load(std::memory_order_relaxed);
        const bool playing=noteVelocity>0;
        particlesVisible|=keyboard.emitters[index].update(now,noteVelocity);
        const bool included=(selected & (uint64_t{1}<<(note-generative::firstPitch)))!=0;
        auto& lock=locks[(size_t)(note-generative::firstPitch)];
        lock.setVisible(included);
        lock.setToggleState((locked & (uint64_t{1}<<(note-generative::firstPitch)))!=0,juce::dontSendNotification);
        const bool black=juce::MidiMessage::isMidiNoteBlack(note);
        key.setColour(juce::TextButton::buttonColourId, juce::Colour(playing ? 0xff43c6b1 :
            included ? (black ? 0xff456ac3:0xff93aefa) : (black ? 0xff20252c:0xffe0e5e8)));
        key.setColour(juce::TextButton::textColourOffId,juce::Colour(0xff141d22));
    }
    if (particlesVisible || keyboard.particlesVisible)
        keyboard.repaint(0,Keyboard::keyY-Keyboard::particleHeight,keyboard.getWidth(),Keyboard::particleHeight);
    keyboard.particlesVisible=particlesVisible;
    for (size_t slot=0;slot<lfoReadout.size();++slot) {
        const int value=padProcessor.lfoValues[slot].load();
        lfoReadout[slot].setColour(juce::Slider::thumbColourId,
            value<0 ? juce::Colours::transparentWhite : juce::Colours::white);
        lfoReadout[slot].setValue(std::max(0,value),juce::dontSendNotification);
        lfoReadout[slot].updateText();
    }
}
