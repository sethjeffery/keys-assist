// SPDX-License-Identifier: AGPL-3.0-only
#include "ModulatorPanel.h"

using namespace modulator;
namespace {
constexpr juce::uint32 teal=0xff59d1bf, grid=0xff40515c, text=0xffe9f0f2;
int index(const juce::ComboBox& selector) { return std::max(0,selector.getSelectedItemIndex()); }
}

void ModulatorPanel::WaveButton::paintButton(juce::Graphics& g,bool highlighted,bool down)
{
    juce::TextButton::paintButton(g,highlighted,down);
    const auto bounds=getLocalBounds().toFloat().reduced(8.f,9.f);
    juce::Path shape;
    shape.startNewSubPath(bounds.getX(),bounds.getBottom()-(float)waveformValue(waveform,0)*bounds.getHeight());
    for (int i=1;i<=32;++i) {
        const float t=i/32.f;
        shape.lineTo(bounds.getX()+t*bounds.getWidth(),
                     bounds.getBottom()-(float)waveformValue(waveform,t)*bounds.getHeight());
    }
    const auto colourId=getToggleState() ? textColourOnId : textColourOffId;
    g.setColour(findColour(colourId));
    g.strokePath(shape,juce::PathStrokeType(1.5f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}

ModulatorPanel::ModulatorPanel(GenerativeModulationProcessor& p) : processor(p)
{
    for (auto* control:std::initializer_list<juce::Component*>{&list,&add,&remove,&ccButton,&length,&trigger,
         &loop,&waveLabel,&periodLabel,&envLengthLabel,&triggerLabel,&period,
         &lfoSync,&randomSync,&graph,&empty,&readout})
        addAndMakeVisible(control);
    graph.setComponentID("modulatorGraph");
    list.setColour(juce::ListBox::backgroundColourId,juce::Colour(0xff152027));
    list.setRowHeight(37);
    add.setTitle("Add modulator");
    remove.setTitle("Remove selected modulator");
    ccButton.setTitle("MIDI CC");
    empty.setJustificationType(juce::Justification::centred);
    for (size_t i=0;i<typeButtons.size();++i) {
        auto& button=typeButtons[i];
        button.setButtonText(typeNames[i]);
        button.setComponentID("modulatorType"+juce::String((int)i+1));
        button.setRadioGroupId(1);
        button.setClickingTogglesState(true);
        button.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff2b3b43));
        button.setColour(juce::TextButton::buttonOnColourId,juce::Colour(teal));
        button.setColour(juce::TextButton::textColourOnId,juce::Colour(0xff10181d));
        button.onClick=[this,i] { edit([i](Modulator& mod) { mod.type=(Type)(i+1); }); };
        addAndMakeVisible(button);
    }
    for (size_t i=0;i<waveButtons.size();++i) {
        auto& button=waveButtons[i];
        button.waveform=(Wave)i;
        button.setTitle(waveNames[i]);
        button.setTooltip(waveNames[i]);
        button.setRadioGroupId(2);
        button.setClickingTogglesState(true);
        const int left=i>0 ? juce::Button::ConnectedOnLeft : 0;
        const int right=i+1<waveButtons.size() ? juce::Button::ConnectedOnRight : 0;
        button.setConnectedEdges(left|right);
        button.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff2b3b43));
        button.setColour(juce::TextButton::buttonOnColourId,juce::Colour(teal));
        button.setColour(juce::TextButton::textColourOnId,juce::Colour(0xff10181d));
        button.onClick=[this,i] { edit([i](Modulator& mod) { mod.waveform=(Wave)i; }); };
        addAndMakeVisible(button);
    }
    for(auto label:lengthNames) length.addItem(label,length.getNumItems()+1);
    for(auto label:triggerNames) trigger.addItem(label,trigger.getNumItems()+1);
    length.setTitle("Envelope length");
    trigger.setTitle("Trigger");
    trigger.setTooltip("First note triggers when no MIDI notes were held before the note-on.");
    ccButton.onClick=[this] { showControllers(); };
    add.onClick=[this] {
        int cc=1;
        while(cc<controllerCount && !available(cc)) ++cc;
        if (cc==controllerCount && available(0)) cc=0;
        if (cc==controllerCount) return;
        Modulator mod;
        mod.type=Type::random;
        processor.setModulator(cc,mod);
        select(cc);
    };
    remove.onClick=[this] {
        if (selected<0) return;
        processor.setModulator(selected,{});
        update();
    };
    length.onChange=[this] { edit([&](Modulator& mod) { mod.envelopeLength=index(length); }); };
    trigger.onChange=[this] { edit([&](Modulator& mod) { mod.trigger=(Trigger)index(trigger); }); };
    loop.onClick=[this] { edit([&](Modulator& mod) { mod.loop=loop.getToggleState(); }); };

    const char* rangeNames[]={"Value","Wait","Glide"};
    auto setupRange=[&](size_t i,int max,keys_assist::Variation Modulator::* member) {
        auto& range=randomRanges[i];
        range.setTitle(rangeNames[i]);
        range.base.setRange(0,max,.5);
        range.variation.setRange(0,max,.5);
        auto updateRange=[this,&range,member] {
            edit([&](Modulator& mod) { mod.*member={range.base.getValue(),range.variation.getValue()}; });
        };
        range.base.onValueChange=updateRange;
        range.variation.onValueChange=updateRange;
    };
    for (size_t i=0;i<randomRanges.size();++i) {
        randomLabels[i].setText(rangeNames[i],juce::dontSendNotification);
        randomLabels[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(randomLabels[i]);
        addAndMakeVisible(randomRanges[i]);
    }
    setupRange(0,127,&Modulator::value);
    setupRange(1,100,&Modulator::wait);
    setupRange(2,100,&Modulator::glide);
    randomSync.setTooltip("Use host tempo for this Random modulator’s wait and glide.");
    randomSync.onClick=[this] { edit([&](Modulator& mod) { mod.randomSync=randomSync.getToggleState(); }); };
    period.setTitle("LFO cycle length");
    period.setSliderStyle(juce::Slider::LinearHorizontal);
    period.setTextBoxStyle(juce::Slider::TextBoxRight,true,62,24);
    period.setRange(0,100,1);
    period.textFromValueFunction=[this](double value) {
        return shown.lfoSync ? juce::String(generative::divisions[generative::divisionIndex(value*.01)].name)
            : juce::String(lfoSeconds((int)value),2)+" s";
    };
    period.onValueChange=[this] { edit([&](Modulator& mod) { mod.period=(int)period.getValue(); }); };
    lfoSync.setTitle("LFO Tempo Sync");
    lfoSync.setTooltip("Set the LFO length in beats using the host tempo.");
    lfoSync.onClick=[this] { edit([&](Modulator& mod) { mod.lfoSync=lfoSync.getToggleState(); }); };
    update();
}

bool ModulatorPanel::available(int cc) const
{
    return !std::binary_search(controllers.begin(),controllers.end(),cc);
}

void ModulatorPanel::showControllers()
{
    const int original=selected;
    keys_assist::UsedControllers used{};
    for(int cc:controllers) used[(size_t)cc]=cc!=original;
    keys_assist::showControllerPicker(ccButton,used,original,
        [panel=juce::Component::SafePointer<ModulatorPanel>(this),original](int cc) {
            if (panel && panel->selected==original && original>=0 &&
                panel->processor.moveModulator(original,cc)) panel->select(cc);
        });
}

void ModulatorPanel::edit(const std::function<void(Modulator&)>& change)
{
    if (selected<0) return;
    const auto bank=processor.modulators();
    auto mod=bank[(size_t)selected];
    if (mod.type==Type::absent) return;
    change(mod);
    processor.setModulator(selected,mod);
    update();
}

void ModulatorPanel::select(int cc)
{
    selected=cc;
    graph.node=-1;
    graph.handle=Graph::Handle::none;
    revision=~uint64_t{0};
    update();
}

void ModulatorPanel::update()
{
    const auto nextRevision=processor.modulatorRevision();
    if (nextRevision!=revision) {
        revision=nextRevision;
        const juce::ScopedValueSetter<bool> guard(refreshing,true);
        const auto bank=processor.modulators();
        controllers.clear();
        for (int cc=0;cc<controllerCount;++cc)
            if (bank[(size_t)cc].type!=Type::absent) controllers.push_back(cc);
        if (available(selected)) {
            selected=controllers.empty() ? -1 : controllers.front();
            graph.node=-1;
        }
        list.updateContent();
        list.selectRow(selected<0 ? -1 : (int)(std::lower_bound(controllers.begin(),controllers.end(),selected)-controllers.begin()));
        add.setEnabled(controllers.size()<controllerCount);
        shown=selected>=0 ? bank[(size_t)selected] : Modulator{};
        for (size_t i=0;i<typeButtons.size();++i) {
            typeButtons[i].setVisible(selected>=0);
            typeButtons[i].setToggleState((int)shown.type==(int)i+1,juce::dontSendNotification);
        }
        length.setSelectedItemIndex(shown.envelopeLength,juce::dontSendNotification);
        trigger.setSelectedItemIndex((int)shown.trigger,juce::dontSendNotification);
        loop.setToggleState(shown.loop,juce::dontSendNotification);
        ccButton.setButtonText(selected>=0 ? keys_assist::controllerLabel(selected) : juce::String());
        period.setValue(shown.period,juce::dontSendNotification);
        period.updateText();
        lfoSync.setToggleState(shown.lfoSync,juce::dontSendNotification);
        randomSync.setToggleState(shown.randomSync,juce::dontSendNotification);
        keys_assist::formatRandomRanges(randomRanges,shown.randomSync);
        auto values=[](keys_assist::RangeDial& range,keys_assist::Variation setting) {
            range.base.setValue(setting.base,juce::dontSendNotification);
            range.variation.setValue(setting.amount,juce::dontSendNotification);
            range.repaint();
        };
        values(randomRanges[0],shown.value);
        values(randomRanges[1],shown.wait);
        values(randomRanges[2],shown.glide);
        remove.setEnabled(selected>=0);
        ccButton.setVisible(selected>=0);
        empty.setVisible(selected<0);
        const bool random=shown.type==Type::random, lfo=shown.type==Type::lfo, envelope=shown.type==Type::envelope;
        for (size_t i=0;i<randomRanges.size();++i) {
            randomLabels[i].setVisible(random);
            randomRanges[i].setVisible(random);
        }
        readout.setVisible(random);
        randomSync.setVisible(random);
        for (size_t i=0;i<waveButtons.size();++i) {
            waveButtons[i].setVisible(lfo);
            waveButtons[i].setToggleState((int)shown.waveform==(int)i,juce::dontSendNotification);
        }
        for (auto* control:std::initializer_list<juce::Component*>{&waveLabel,&period,&periodLabel,&lfoSync})
            control->setVisible(lfo);
        for(auto* control:std::initializer_list<juce::Component*>{&length,&envLengthLabel,&loop})
            control->setVisible(envelope);
        trigger.setVisible(lfo || envelope);
        triggerLabel.setVisible(lfo || envelope);
        graph.setVisible(lfo || envelope);
        graph.setTitle(envelope ? "Envelope curve" : "LFO waveform");
        resized();
        graph.repaint();
        list.repaint();
    }
    const int meter=processor.beatsPerBar.load(std::memory_order_relaxed);
    if (meter!=beatsPerBar) {
        beatsPerBar=meter;
        if (shown.type==Type::envelope) graph.repaint();
    }
    const int value=selected>=0 ? processor.currentValue(selected) : -1;
    readout.update(value);
    const auto position=selected>=0 ? processor.currentPosition(selected) : -1.f;
    if (!juce::approximatelyEqual(position,graph.playPosition)) {
        graph.playPosition=position;
        if (graph.isVisible()) graph.repaint();
    }
}

void ModulatorPanel::selectedRowsChanged(int row)
{
    if (!refreshing && row>=0 && row<(int)controllers.size()) select(controllers[(size_t)row]);
}

void ModulatorPanel::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool isSelected)
{
    if (row<0 || row>=(int)controllers.size()) return;
    if (isSelected) g.fillAll(juce::Colour(0xff2a4249));
    const int cc=controllers[(size_t)row];
    g.setColour(juce::Colour(text));
    g.setFont(juce::FontOptions(13.f));
    g.drawFittedText(keys_assist::controllerLabel(cc),10,0,width-20,height,juce::Justification::centredLeft,1);
}

void ModulatorPanel::resized()
{
    auto area=getLocalBounds().reduced(14);
    auto sidebar=area.removeFromLeft(195);
    auto actions=sidebar.removeFromTop(32);
    add.setBounds(actions.removeFromLeft(35));
    remove.setBounds(actions.removeFromRight(74));
    sidebar.removeFromTop(8);
    list.setBounds(sidebar);
    area.removeFromLeft(16);
    auto header=area.removeFromTop(32);
    const int buttonWidth=84;
    auto types=header.removeFromRight((buttonWidth+2)*(int)typeButtons.size()-2);
    for (auto& button:typeButtons) {
        button.setBounds(types.removeFromLeft(buttonWidth));
        types.removeFromLeft(2);
    }
    ccButton.setBounds(header.withTrimmedRight(12));
    area.removeFromTop(14);
    empty.setBounds(area);

    if (shown.type==Type::random) {
        auto row=area.withSizeKeepingCentre(area.getWidth(),112);
        randomSync.setBounds(area.getX()+8,row.getY()-38,80,28);
        const int column=row.getWidth()/4;
        for (size_t i=0;i<randomRanges.size();++i) {
            auto field=row.removeFromLeft(column);
            randomLabels[i].setBounds(field.removeFromTop(24));
            randomRanges[i].setBounds(field.withSizeKeepingCentre(112,80));
        }
        readout.setBounds(row.withSizeKeepingCentre(64,80).translated(0,9));
        return;
    }

    const auto controls=area.removeFromTop(54);
    const int x=controls.getX(), y=controls.getY();
    if (shown.type==Type::lfo) {
        constexpr int waveButtonWidth=34;
        waveLabel.setBounds(x,y,waveButtonWidth*(int)waveButtons.size(),20);
        for (size_t i=0;i<waveButtons.size();++i)
            waveButtons[i].setBounds(x+waveButtonWidth*(int)i,y+22,waveButtonWidth,32);
        GlobalPanel::field(periodLabel,period,x+148,y,160);
        lfoSync.setBounds(x+314,period.getY(),58,32);
        GlobalPanel::field(triggerLabel,trigger,x+384,y,140);
    } else {
        GlobalPanel::field(envLengthLabel,length,x,y,134);
        GlobalPanel::field(triggerLabel,trigger,x+148,y,152);
        loop.setBounds(x+318,trigger.getY(),100,32);
    }
    area.removeFromTop(10);
    graph.setBounds(area);
}

void ModulatorPanel::Graph::paint(juce::Graphics& g)
{
    const auto bounds=plot();
    const auto& mod=panel.shown;
    g.setColour(juce::Colour(0xff152027));
    g.fillRoundedRectangle(getLocalBounds().toFloat(),5);
    g.setFont(juce::FontOptions(11.f));
    g.setColour(juce::Colour(text).withAlpha(.75f));
    g.drawText("127",4,(int)bounds.getY()-8,24,16,juce::Justification::centredRight);
    g.drawText("0",4,(int)bounds.getBottom()-8,24,16,juce::Justification::centredRight);
    auto drawPlayhead=[&] {
        if (playPosition<0) return;
        const float x=bounds.getX()+playPosition*bounds.getWidth();
        g.setColour(juce::Colours::white.withAlpha(.8f));
        g.drawLine(x,bounds.getY(),x,bounds.getBottom(),1.5f);
    };
    if(mod.type==Type::lfo) {
        g.setColour(juce::Colour(grid));
        for (int guide=0;guide<=4;++guide) {
            const float distance=guide*.25f;
            g.drawVerticalLine((int)(bounds.getX()+bounds.getWidth()*distance),bounds.getY(),bounds.getBottom());
            g.drawHorizontalLine((int)(bounds.getY()+bounds.getHeight()*distance),bounds.getX(),bounds.getRight());
        }
        juce::Path waveform;
        for (int i=0;i<=256;++i) {
            const auto cycle=i/256.;
            const float x=bounds.getX()+bounds.getWidth()*(float)cycle;
            const float y=valueY(mod.waveformAt(cycle));
            if (i==0) waveform.startNewSubPath(x,y); else waveform.lineTo(x,y);
        }
        g.setColour(juce::Colour(teal));
        g.strokePath(waveform,juce::PathStrokeType(1.8f));
        const auto baseY=valueY(mod.lfoBase);
        const auto range=rangePosition();
        const float dashes[]={2.f,3.f};
        g.setColour(juce::Colour(0xff68b9ff).withAlpha(.48f));
        g.drawDashedLine({range.x,baseY,range.x,range.y},dashes,2,1.5f);
        drawPlayhead();
        g.setColour(juce::Colours::white);
        g.fillEllipse(range.x-4,baseY-4,8,8);
        g.setColour(juce::Colour(0xff68b9ff));
        g.fillEllipse(range.x-4,range.y-4,8,8);
        return;
    }

    g.setColour(juce::Colour(grid));
    for (int line=0;line<=4;++line) {
        const float y=bounds.getY()+bounds.getHeight()*line*.25f;
        g.drawHorizontalLine((int)y,bounds.getX(),bounds.getRight());
    }
    const double bars=barLengths[mod.envelopeLength];
    const int beats=panel.beatsPerBar;
    const double pixelsPerBar=bounds.getWidth()/bars, pixelsPerBeat=pixelsPerBar/beats;
    for (int bar=0;bar<bars;++bar) {
        const int marks=pixelsPerBeat>=8 ? beats : 1;
        for (int beat=0;beat<marks;++beat) {
            const double position=bar+(double)beat/beats;
            if (position>=bars) break;
            const int x=juce::roundToInt(bounds.getX()+position*pixelsPerBar);
            g.setColour(juce::Colour(grid).withAlpha(beat==0 ? 1.f : .55f));
            g.drawVerticalLine(x,bounds.getY()-(beat==0 ? 8.f : 4.f),bounds.getBottom());
            if (beat==0 || pixelsPerBeat>=42) {
                auto label=juce::String(bar+1);
                if (beat>0) label+="."+juce::String(beat+1);
                g.setColour(juce::Colour(text).withAlpha(beat==0 ? .95f : .7f));
                g.drawText(label,x+3,(int)bounds.getY()-24,38,16,juce::Justification::centredLeft);
            }
        }
    }
    const auto endX=juce::roundToInt(bounds.getRight());
    g.setColour(juce::Colour(grid));
    g.drawVerticalLine(endX,bounds.getY()-8.f,bounds.getBottom());
    const double endBeat=bars*beats;
    if (bars<1. && juce::approximatelyEqual(endBeat,std::floor(endBeat))) {
        g.setColour(juce::Colour(text).withAlpha(.7f));
        g.drawText("1."+juce::String((int)endBeat+1),endX-38,(int)bounds.getY()-24,35,16,
                   juce::Justification::centredRight);
    }
    const auto point=[&](const Node& n) {
        return juce::Point<float>{bounds.getX()+bounds.getWidth()*n.tick/envelopeTicks,
                                  bounds.getBottom()-bounds.getHeight()*n.value/127.f};
    };
    if (mod.nodeCount==0) { drawPlayhead(); return; }
    juce::Path curve;
    curve.startNewSubPath(bounds.getX(),point(mod.nodes[0]).y);
    for (int i=0;i<mod.nodeCount;++i) curve.lineTo(point(mod.nodes[(size_t)i]));
    curve.lineTo(bounds.getRight(),point(mod.nodes[(size_t)(mod.nodeCount-1)]).y);
    g.setColour(juce::Colour(teal));
    g.strokePath(curve,juce::PathStrokeType(1.8f));
    for (int i=0;i<mod.nodeCount;++i) {
        const auto p=point(mod.nodes[(size_t)i]);
        g.setColour(i==node ? juce::Colours::white : juce::Colour(teal));
        g.fillEllipse(p.x-4,p.y-4,8,8);
    }
    drawPlayhead();
}

float ModulatorPanel::Graph::valueY(double value) const
{
    const auto bounds=plot();
    return bounds.getBottom()-bounds.getHeight()*(float)(value/127);
}

juce::Point<float> ModulatorPanel::Graph::rangePosition() const
{
    const auto bounds=plot();
    const auto& mod=panel.shown;
    const auto phase=mod.phaseDegrees>180 ? mod.phaseDegrees-360 : mod.phaseDegrees;
    // A positive phase advances the waveform to the left.
    return {bounds.getCentreX()-bounds.getWidth()*phase/360.f,valueY(mod.lfoEnd())};
}

int ModulatorPanel::Graph::snappedValue(float y,std::initializer_list<int> targets) const
{
    for (const auto target:targets)
        if (std::abs(y-valueY(target))<=5.f) return target;
    const auto bounds=plot();
    return juce::jlimit(0,127,juce::roundToInt((bounds.getBottom()-y)/bounds.getHeight()*127));
}

int ModulatorPanel::Graph::snappedTick(float x) const
{
    const auto bounds=plot();
    const auto bars=barLengths[panel.shown.envelopeLength];
    const auto pixelsPerBeat=bounds.getWidth()/(bars*panel.beatsPerBar);
    const auto spacing=pixelsPerBeat>=8 ? pixelsPerBeat : bounds.getWidth()/bars;
    auto offset=x-bounds.getX();
    const auto marker=std::round(offset/spacing)*spacing;
    if (std::abs(offset-marker)<=5. && marker<=bounds.getWidth()) offset=(float)marker;
    if (std::abs(offset-bounds.getWidth())<=5.f) return envelopeTicks;
    return juce::jlimit(0,envelopeTicks,juce::roundToInt(offset/bounds.getWidth()*envelopeTicks));
}

void ModulatorPanel::Graph::mouseDown(const juce::MouseEvent& event)
{
    const auto& mod=panel.shown;
    handle=Handle::none;
    const auto bounds=plot();
    if (mod.type==Type::lfo && event.mods.isLeftButtonDown()) {
        const auto range=rangePosition();
        const juce::Point<float> base{range.x,valueY(mod.lfoBase)};
        if (event.position.getDistanceFrom(range)<=9.f) handle=Handle::range;
        else if (event.position.getDistanceFrom(base)<=9.f) handle=Handle::base;
        if (handle!=Handle::none) {
            lfoGrabOffset=(handle==Handle::range ? range : base)-event.position;
            lastLfoPointer=event.position;
        }
        return;
    }
    if (mod.type!=Type::envelope) return;
    grabKeyboardFocus();
    const int tick=snappedTick(event.position.x);
    const int value=snappedValue(event.position.y,{0,127});
    node=-1;
    for (int i=0;i<mod.nodeCount;++i) {
        const auto& n=mod.nodes[(size_t)i];
        const float dx=(n.tick-tick)*bounds.getWidth()/envelopeTicks;
        const float dy=(n.value-value)*bounds.getHeight()/127;
        if (dx*dx+dy*dy<81 || n.tick==tick) { node=i; break; }
    }
    if (event.mods.isPopupMenu()) { keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)); return; }
    if (node<0 && mod.nodeCount<maxNodes) {
        panel.edit([&](Modulator& edited) {
            if (edited.type!=Type::envelope || edited.nodeCount==maxNodes) return;
            auto first=edited.nodes.begin(), end=first+edited.nodeCount;
            auto at=std::lower_bound(first,end,tick,[](Node n,int position) { return n.tick<position; });
            node=(int)(at-first);
            if (at!=end && at->tick==tick) return;
            std::move_backward(at,end,end+1);
            *at={tick,value};
            ++edited.nodeCount;
        });
    }
    repaint();
}

void ModulatorPanel::Graph::mouseDrag(const juce::MouseEvent& event)
{
    if (panel.shown.type==Type::lfo && handle!=Handle::none) {
        const auto point=event.position+lfoGrabOffset;
        panel.edit([&](Modulator& mod) {
            if (!juce::approximatelyEqual(event.position.y,lastLfoPointer.y)) {
                if (handle==Handle::base) mod.lfoBase=snappedValue(point.y,{0,64,127});
                else mod.lfoRange=snappedValue(point.y,{mod.lfoBase})-mod.lfoBase;
            }
            if (!juce::approximatelyEqual(event.position.x,lastLfoPointer.x)) {
                const auto bounds=plot();
                constexpr float snapPixels=5.f;
                const auto offset=bounds.getCentreX()-point.x;
                const auto phase=std::abs(offset)<=snapPixels ? 0 : juce::roundToInt(offset*360.f/bounds.getWidth());
                mod.phaseDegrees=(juce::jlimit(-179,180,phase)+360)%360;
            }
        });
        lastLfoPointer=event.position;
        return;
    }
    if (panel.shown.type!=Type::envelope || node<0 || node>=panel.shown.nodeCount) return;
    panel.edit([&](Modulator& mod) {
        if (mod.type!=Type::envelope || node>=mod.nodeCount) return;
        const int min=node>0 ? mod.nodes[(size_t)(node-1)].tick+1 : 0;
        const int max=node+1<mod.nodeCount ? mod.nodes[(size_t)(node+1)].tick-1 : envelopeTicks;
        auto& point=mod.nodes[(size_t)node];
        point.tick=juce::jlimit(min,max,snappedTick(event.position.x));
        point.value=snappedValue(event.position.y,{0,127});
    });
}

bool ModulatorPanel::Graph::keyPressed(const juce::KeyPress& key)
{
    if (panel.shown.type!=Type::envelope || node<0 || node>=panel.shown.nodeCount ||
        (key.getKeyCode()!=juce::KeyPress::deleteKey && key.getKeyCode()!=juce::KeyPress::backspaceKey)) return false;
    panel.edit([&](Modulator& mod) {
        if (mod.type!=Type::envelope || node>=mod.nodeCount) return;
        auto at=mod.nodes.begin()+node;
        std::move(at+1,mod.nodes.begin()+mod.nodeCount,at);
        --mod.nodeCount;
        node=-1;
    });
    return true;
}
