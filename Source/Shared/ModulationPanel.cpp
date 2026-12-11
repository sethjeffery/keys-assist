// SPDX-License-Identifier: AGPL-3.0-only
#include "ModulationPanel.h"

namespace keys_assist {
namespace {
constexpr float dialStart=juce::MathConstants<float>::pi*1.25f;
constexpr float dialEnd=juce::MathConstants<float>::pi*2.75f;
constexpr float dialSweep=dialEnd-dialStart;
constexpr float baseRadius=21, variationRadius=29;
constexpr float cycle=juce::MathConstants<float>::twoPi;

juce::Point<float> dialPoint(juce::Point<float> centre,float radius,float angle) {
    return centre+juce::Point<float>{radius*std::sin(angle),-radius*std::cos(angle)};
}
}
juce::Label* ModulationReadout::ReadoutLook::createSliderTextBox(juce::Slider& slider) {
    auto* label=juce::LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(juce::FontOptions(12.f));
    return label;
}
void ModulationReadout::ReadoutLook::drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,
        float position,float,float,juce::Slider::SliderStyle,juce::Slider& slider) {
    const float centre=(float)x+(float)width*.5f;
    g.setColour(juce::Colour(0xff43525c));
    g.fillRoundedRectangle(centre-2,(float)y,4,(float)height,2);
    const auto colour=slider.findColour(juce::Slider::thumbColourId);
    g.setColour(colour);
    g.fillRoundedRectangle(centre-2,position,4,std::max(4.f,(float)(y+height)-position),2);
    g.fillEllipse(centre-3,position-3,6,6);
}
ModulationReadout::ModulationReadout() {
    setLookAndFeel(&look);
    setTitle("Current MIDI CC value (read only)");
    setSliderStyle(LinearVertical);
    setRange(0,127,1);
    setTextBoxStyle(TextBoxBelow,true,48,20);
    setColour(trackColourId,juce::Colours::white);
    setColour(textBoxTextColourId,juce::Colours::white);
    setColour(textBoxOutlineColourId,juce::Colours::transparentBlack);
    setInterceptsMouseClicks(false,false);
    setWantsKeyboardFocus(false);
    setScrollWheelEnabled(false);
    textFromValueFunction=[this](double value) {
        return displayed<0 ? juce::String() : juce::String((int)value);
    };
    update(-1);
}

void ModulationReadout::update(int value) {
    if (value==displayed) return;
    displayed=value;
    setColour(thumbColourId,value<0 ? juce::Colours::transparentWhite : juce::Colours::white);
    setValue(std::max(0,value),juce::dontSendNotification);
    updateText();
}

RangeDial::RangeDial() {
    setWantsKeyboardFocus(true);
    base.getValueObject().addListener(this);
    variation.getValueObject().addListener(this);
}

void RangeDial::setVariationEnabled(bool enabled) {
    variationEnabled=enabled;
    if (!canVary() && dragged==&variation) {
        gesture.reset();
        dragged=nullptr;
    }
    repaint();
}

void RangeDial::setSyncSteps(int steps) {
    syncSteps=steps;
    if (!canVary() && dragged==&variation) {
        gesture.reset();
        dragged=nullptr;
    }
    repaint();
}

juce::Point<float> RangeDial::centre() const {
    return {(float)getWidth()*.5f,32};
}

float RangeDial::angleAt(juce::Point<float> point) const {
    const auto offset=point-centre();
    return std::atan2(offset.x,-offset.y);
}

float RangeDial::position(double value) {
    const auto proportion=(float)base.valueToProportionOfLength(value);
    return dialStart+dialSweep*(expandLowValues ? std::cbrt(proportion) : proportion);
}

float RangeDial::variationHandleAngle(double value,double low,double high) {
    // Use the other end when the preferred end is clipped all the way to the base.
    if (variationOnUpperSide) return position(high>value ? high : low);
    return position(low<value ? low : high);
}

double RangeDial::valueAtAngle(float angle) {
    auto proportion=juce::jlimit(0.f,1.f,(angle-dialStart)/dialSweep);
    if (expandLowValues) proportion=proportion*proportion*proportion;
    return base.proportionOfLengthToValue(proportion);
}

double RangeDial::snappedBase(double value) {
    if (syncSteps==0) return value;
    const auto proportion=base.valueToProportionOfLength(value);
    return base.proportionOfLengthToValue(std::round(proportion*syncSteps)/syncSteps);
}

void RangeDial::paint(juce::Graphics& g) {
    const auto origin=centre();
    auto arc=[&](float radius,float start,float end,float width,juce::Colour colour) {
        if (end<=start) return;
        juce::Path path;
        path.addCentredArc(origin.x,origin.y,radius,radius,0,start,end,true);
        g.setColour(colour);
        g.strokePath(path,juce::PathStrokeType(width,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    };
    const auto value=snappedBase(base.getValue());
    const auto amount=canVary() ? variation.getValue() : 0.;
    const auto angle=position(value);
    const auto [low,high]=Variation{value,amount}.bounds(base.getMinimum(),base.getMaximum());
    const juce::Colour yellow(0xfff3cc57);
    arc(baseRadius,dialStart,dialEnd,4,juce::Colour(0xff43525c));
    arc(baseRadius,dialStart,angle,4,yellow);
    if (amount>0) arc(variationRadius,position(low),position(high),3,juce::Colour(0xff68b9ff));

    g.setColour(yellow);
    g.setFont(juce::FontOptions(12.f));
    auto text=[&](double number) { return format ? format(number) : juce::String(juce::roundToInt(number)); };
    const auto label=amount>0 ? text(low)+juce::String::fromUTF8(" – ")+text(high) : text(value);
    g.drawText(label+unit,getLocalBounds().withTop(58).withHeight(21),juce::Justification::centred);
    if (isMouseOverOrDragging() || hasKeyboardFocus(false)) {
        auto dot=[&](float radius,float at) {
            const auto point=dialPoint(origin,radius,at);
            g.fillEllipse(point.x-3,point.y-3,6,6);
        };
        g.setColour(juce::Colours::white);
        dot(baseRadius,angle);
        if (canVary()) dot(variationRadius,variationHandleAngle(value,low,high));
    }
}

void RangeDial::mouseDown(const juce::MouseEvent& e) {
    if (!e.mods.isLeftButtonDown()) return;
    const auto value=base.getValue();
    const auto [low,high]=Variation{value,variation.getValue()}.bounds(base.getMinimum(),base.getMaximum());
    dragAngle=variationHandleAngle(value,low,high);
    const auto handle=dialPoint(centre(),variationRadius,dragAngle);
    dragged=canVary() && handle.getDistanceFrom(e.position)<=5 ? &variation : &base;
    gesture=std::make_unique<juce::Slider::ScopedDragNotification>(*dragged);
    previousAngle=angleAt(e.position);
    if (dragged==&base) mouseDrag(e);
    repaint();
}

void RangeDial::mouseDrag(const juce::MouseEvent& e) {
    if (dragged==nullptr) return;
    auto angle=angleAt(e.position);
    if (dragged==&variation) {
        if (e.position.getDistanceFrom(centre())<8) return;
        dragAngle=juce::jlimit(dialStart,dialEnd,dragAngle+std::remainder(angle-previousAngle,cycle));
        previousAngle=angle;
        const auto value=base.getValue();
        constexpr float snapAngle=4/variationRadius;
        const auto offset=dragAngle-position(value);
        const auto amount=std::abs(offset)<=snapAngle ? 0. : std::abs(valueAtAngle(dragAngle)-value);
        if (amount>0) variationOnUpperSide=offset>0;
        variation.setValue(amount,juce::sendNotificationSync);
    } else {
        if (angle<juce::MathConstants<float>::pi) angle+=cycle;
        base.setValue(snappedBase(valueAtAngle(angle)),juce::sendNotificationSync);
    }
    repaint();
}

void RangeDial::mouseUp(const juce::MouseEvent&) {
    gesture.reset();
    dragged=nullptr;
    repaint();
}

bool RangeDial::keyPressed(const juce::KeyPress& key) {
    const auto code=key.getKeyCode();
    const bool increase=code==juce::KeyPress::upKey || code==juce::KeyPress::rightKey;
    if (!increase && code!=juce::KeyPress::downKey && code!=juce::KeyPress::leftKey) return false;

    const bool editVariation=key.getModifiers().isShiftDown();
    if (editVariation && !canVary()) return false;
    auto& control=editVariation ? variation : base;
    const auto step=syncSteps>0 ? (base.getMaximum()-base.getMinimum())/syncSteps : control.getInterval();
    const auto current=editVariation ? control.getValue() : snappedBase(control.getValue());
    const juce::Slider::ScopedDragNotification keyGesture(control);
    control.setValue(current+(increase ? step : -step),juce::sendNotificationSync);
    return true;
}

ModulationPanel::ModulationPanel(State& state, const ModulationParameters& modulation)
    : readouts(modulation.current) {
    const char* headings[]={"MIDI CC","Value","Wait","Glide","Current"};
    for (size_t i=0;i<lfoLabels.size();++i) {
        lfoLabels[i].setText(headings[i],juce::dontSendNotification);
        addAndMakeVisible(lfoLabels[i]);
    }
    for (size_t slot=0;slot<lfoRanges.size();++slot) {
        auto& enabled=lfoEnabled[slot];
        enabled.setButtonText("Modulator "+juce::String((int)slot+1));
        addAndMakeVisible(enabled);
        auto& readout=lfoReadout[slot];
        readout.setTitle("Modulator "+juce::String((int)slot+1)+" current CC value (read only)");
        addAndMakeVisible(readout);
        buttonAttachments.push_back(std::make_unique<State::ButtonAttachment>(state,ModulationParameters::id((int)slot,0),enabled));
        auto attach=[&](juce::Slider& control,int index) {
            const auto id=ModulationParameters::id((int)slot,index);
            const auto name=state.getParameter(id)->getName(40);
            control.setTitle(name);
            control.setTooltip(name);
            sliderAttachments.push_back(std::make_unique<State::SliderAttachment>(state,id,control));
        };
        auto& cc=lfoCC[slot];
        auto& parameter=*state.getParameter(ModulationParameters::id((int)slot,1));
        cc.setTitle(parameter.getName(40));
        addAndMakeVisible(cc);
        auto& attachment=ccAttachments[slot];
        attachment=std::make_unique<juce::ParameterAttachment>(parameter,[&cc](float value) {
            const int number=juce::roundToInt(value);
            cc.setButtonText("CC "+juce::String(number));
            cc.setTooltip(controllerLabel(number));
        });
        cc.onClick=[this,slot,&parameter] {
            auto& button=lfoCC[slot];
            const int selected=juce::roundToInt(parameter.convertFrom0to1(parameter.getValue()));
            showControllerPicker(button,{},selected,
                [panel=juce::Component::SafePointer<ModulationPanel>(this),slot](int ccNumber) {
                    if (panel) panel->ccAttachments[slot]->setValueAsCompleteGesture((float)ccNumber);
                });
        };
        attachment->sendInitialUpdate();
        for (size_t i=0;i<lfoRanges[slot].size();++i) {
            auto& dial=lfoRanges[slot][i];
            addAndMakeVisible(dial);
            attach(dial.base,(int)i*2+2);
            attach(dial.variation,(int)i*2+3);
        }
    }
    for (auto& row:lfoRanges) formatRandomRanges(row,false);
}

void formatRandomRanges(std::array<RangeDial,3>& row,bool synced) {
    auto time=[synced](double seconds,double proportion) {
        if (!synced) return juce::String(seconds,1)+" s";
        return juce::String(generative::divisions[generative::divisionIndex(proportion)].name);
    };
    row[1].format=[time](double value) { return time(generative::randomWaitSeconds(value/100),value/100); };
    row[2].format=[time](double value) { return time(generative::randomGlideSeconds(value/100),value/100); };
    row[1].setSyncSteps(synced ? generative::divisionCount-1 : 0);
    row[2].setSyncSteps(synced ? generative::divisionCount-1 : 0);
}

void ModulationPanel::resized() {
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
}

void ModulationPanel::update(bool synced) {
    if (syncDisplayed!=synced) {
        syncDisplayed=synced;
        for (auto& row:lfoRanges) formatRandomRanges(row,synced);
    }
    for (size_t slot=0;slot<lfoReadout.size();++slot)
        lfoReadout[slot].update(readouts[slot].load());
}
}
