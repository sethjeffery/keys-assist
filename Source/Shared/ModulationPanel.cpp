// SPDX-License-Identifier: AGPL-3.0-only
#include "ModulationPanel.h"

namespace keys_assist {
namespace {
constexpr float dialStart=juce::MathConstants<float>::pi*1.25f;
constexpr float dialEnd=juce::MathConstants<float>::pi*2.75f;
}
juce::Label* ModulationPanel::ReadoutLook::createSliderTextBox(juce::Slider& slider) {
    auto* label=juce::LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(juce::FontOptions(12.f));
    return label;
}
void ModulationPanel::ReadoutLook::drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,
        float position,float,float,juce::Slider::SliderStyle,juce::Slider& slider) {
    const float centre=(float)x+(float)width*.5f;
    g.setColour(juce::Colour(0xff43525c));
    g.fillRoundedRectangle(centre-2,(float)y,4,(float)height,2);
    const auto colour=slider.findColour(juce::Slider::thumbColourId);
    g.setColour(colour);
    g.fillRoundedRectangle(centre-2,position,4,std::max(4.f,(float)(y+height)-position),2);
    g.fillEllipse(centre-3,position-3,6,6);
}
RangeDial::RangeDial() {
    for (auto* endpoint:{&minimum,&maximum}) {
        endpoint->onValueChange=[this] { repaint(); };
    }
}
void RangeDial::paint(juce::Graphics& g) {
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
double RangeDial::valueAt(juce::Point<float> point) {
    float angle=std::atan2(point.x-(float)getWidth()*.5f,28-point.y);
    const float cycle=juce::MathConstants<float>::twoPi;
    if (angle<juce::MathConstants<float>::pi) angle+=cycle;
    const auto proportion=juce::jlimit(0.f,1.f,(angle-dialStart)/(dialEnd-dialStart));
    return minimum.proportionOfLengthToValue(expandLowValues ? proportion*proportion*proportion : proportion);
}
void RangeDial::mouseDown(const juce::MouseEvent& e) {
    const auto value=valueAt(e.position);
    const double low=minimum.getValue(), high=maximum.getValue();
    dragged=singleValue ? &minimum : (std::abs(low-high)<.5 ? value<low : std::abs(value-low)<std::abs(value-high)) ? &minimum : &maximum;
    mouseDrag(e);
}
void RangeDial::mouseDrag(const juce::MouseEvent& e) {
    if (dragged==nullptr) return;
    const double value=valueAt(e.position);
    dragged->setValue(singleValue ? value : dragged==&minimum ? std::min(value,maximum.getValue())
                                        : std::max(value,minimum.getValue()),juce::sendNotificationSync);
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
        readout.setLookAndFeel(&look);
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
            return readouts[slot].load()<0 ? juce::String() : juce::String((int)value);
        };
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
            controllerMenu({}, selected).showMenuAsync(
                juce::PopupMenu::Options().withTargetComponent(&button).withMinimumNumColumns(4),
                [panel=juce::Component::SafePointer<ModulationPanel>(this),slot](int result) {
                    if (panel && result>0) panel->ccAttachments[slot]->setValueAsCompleteGesture((float)(result-1));
                });
        };
        attachment->sendInitialUpdate();
        for (size_t i=0;i<lfoRanges[slot].size();++i) {
            auto& dial=lfoRanges[slot][i];
            addAndMakeVisible(dial);
            attach(dial.minimum,(int)i*2+2);
            attach(dial.maximum,(int)i*2+3);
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
    for(auto& dial:row) dial.repaint();
}

ModulationPanel::~ModulationPanel() {
    for (auto& slider:lfoReadout) slider.setLookAndFeel(nullptr);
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
    for (size_t slot=0;slot<lfoReadout.size();++slot) {
        const int value=readouts[slot].load();
        lfoReadout[slot].setColour(juce::Slider::thumbColourId,
            value<0 ? juce::Colours::transparentWhite : juce::Colours::white);
        lfoReadout[slot].setValue(std::max(0,value),juce::dontSendNotification);
        lfoReadout[slot].updateText();
    }
}
}
