// SPDX-License-Identifier: AGPL-3.0-only
#include "ModulatorPanel.h"

using namespace modulator;
namespace {
constexpr juce::uint32 teal=0xff59d1bf, grid=0xff40515c, text=0xffe9f0f2;
void configureRange(keys_assist::RangeDial& range,int maximum) {
    range.minimum.setRange(0,maximum,1);
    range.maximum.setRange(0,maximum,1);
}
int index(const juce::ComboBox& selector) { return std::max(0,selector.getSelectedItemIndex()); }
}

ModulatorPanel::ModulatorPanel(GenerativeModulationProcessor& p) : processor(p)
{
    for (auto* control:std::initializer_list<juce::Component*>{&list,&add,&remove,&ccButton,&type,&wave,&length,&trigger,
         &loop,&waveLabel,&periodLabel,&limits,&envLengthLabel,&triggerLabel,&period,
         &lfoSync,&phaseLabel,&phase,&invert,&graph,&empty,&current})
        addAndMakeVisible(control);
    graph.setComponentID("modulatorGraph");
    list.setColour(juce::ListBox::backgroundColourId,juce::Colour(0xff152027));
    list.setRowHeight(37);
    add.setTitle("Add modulator");
    remove.setTitle("Remove selected modulator");
    ccButton.setTitle("MIDI CC");
    current.setJustificationType(juce::Justification::centredRight);
    empty.setJustificationType(juce::Justification::centred);
    for(auto label:typeNames) type.addItem(label,type.getNumItems()+1);
    for(auto label:waveNames) wave.addItem(label,wave.getNumItems()+1);
    for(auto label:lengthNames) length.addItem(label,length.getNumItems()+1);
    for(auto label:triggerNames) trigger.addItem(label,trigger.getNumItems()+1);
    type.setTitle("Modulator type");
    wave.setTitle("Waveform");
    length.setTitle("Envelope length");
    trigger.setTitle("Envelope trigger");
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
        update(syncDisplayed);
    };
    type.onChange=[this] { edit([&](Modulator& mod) { mod.type=(Type)(index(type)+1); }); };
    wave.onChange=[this] { edit([&](Modulator& mod) { mod.waveform=(Wave)index(wave); }); };
    length.onChange=[this] { edit([&](Modulator& mod) { mod.envelopeLength=index(length); }); };
    trigger.onChange=[this] { edit([&](Modulator& mod) { mod.trigger=(Trigger)index(trigger); }); };
    loop.onClick=[this] { edit([&](Modulator& mod) { mod.loop=loop.getToggleState(); }); };

    const char* rangeNames[]={"Value","Wait","Glide"};
    auto setupRange=[&](keys_assist::RangeDial& range,int max,int Modulator::* low,int Modulator::* high) {
        configureRange(range,max);
        range.minimum.onValueChange=[this,&range,low] { edit([&](Modulator& mod) { mod.*low=(int)range.minimum.getValue(); }); };
        range.maximum.onValueChange=[this,&range,high] { edit([&](Modulator& mod) { mod.*high=(int)range.maximum.getValue(); }); };
    };
    for (size_t i=0;i<randomRanges.size();++i) {
        randomLabels[i].setText(rangeNames[i],juce::dontSendNotification);
        randomLabels[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(randomLabels[i]);
        addAndMakeVisible(randomRanges[i]);
    }
    setupRange(randomRanges[0],127,&Modulator::minimum,&Modulator::maximum);
    setupRange(randomRanges[1],100,&Modulator::waitMin,&Modulator::waitMax);
    setupRange(randomRanges[2],100,&Modulator::glideMin,&Modulator::glideMax);
    setupRange(lfoRange,127,&Modulator::minimum,&Modulator::maximum);
    addAndMakeVisible(lfoRange);
    keys_assist::formatRandomRanges(randomRanges,false);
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
    invert.setTitle("Invert LFO");
    invert.onClick=[this] { edit([&](Modulator& mod) { mod.invert=invert.getToggleState(); }); };
    phase.setTitle("LFO Phase");
    phase.setSliderStyle(juce::Slider::LinearHorizontal);
    phase.setTextBoxStyle(juce::Slider::TextBoxRight,false,62,24);
    phase.setRange(0,360,1);
    phase.setTextValueSuffix(" deg");
    phase.onValueChange=[this] { edit([&](Modulator& mod) { mod.phaseDegrees=(int)phase.getValue(); }); };
    update(false);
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
    update(syncDisplayed);
}

void ModulatorPanel::select(int cc)
{
    selected=cc;
    graph.node=-1;
    revision=~uint64_t{0};
    update(syncDisplayed);
}

void ModulatorPanel::update(bool synced)
{
    if (syncDisplayed!=synced) {
        syncDisplayed=synced;
        keys_assist::formatRandomRanges(randomRanges,synced);
    }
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
        type.setSelectedId((int)shown.type,juce::dontSendNotification);
        wave.setSelectedItemIndex((int)shown.waveform,juce::dontSendNotification);
        length.setSelectedItemIndex(shown.envelopeLength,juce::dontSendNotification);
        trigger.setSelectedItemIndex((int)shown.trigger,juce::dontSendNotification);
        loop.setToggleState(shown.loop,juce::dontSendNotification);
        ccButton.setButtonText(selected>=0 ? keys_assist::controllerLabel(selected) : juce::String());
        period.setValue(shown.period,juce::dontSendNotification);
        period.updateText();
        lfoSync.setToggleState(shown.lfoSync,juce::dontSendNotification);
        invert.setToggleState(shown.invert,juce::dontSendNotification);
        phase.setValue(shown.phaseDegrees,juce::dontSendNotification);
        auto values=[](keys_assist::RangeDial& range,int a,int b) {
            const auto [low,high]=std::minmax(a,b);
            range.minimum.setValue(low,juce::dontSendNotification);
            range.maximum.setValue(high,juce::dontSendNotification);
            range.repaint();
        };
        values(randomRanges[0],shown.minimum,shown.maximum);
        values(randomRanges[1],shown.waitMin,shown.waitMax);
        values(randomRanges[2],shown.glideMin,shown.glideMax);
        values(lfoRange,shown.minimum,shown.maximum);
        remove.setEnabled(selected>=0);
        for(auto* control:std::initializer_list<juce::Component*>{&ccButton,&type,&current})
            control->setVisible(selected>=0);
        empty.setVisible(selected<0);
        for (size_t i=0;i<randomRanges.size();++i) {
            randomLabels[i].setVisible(shown.type==Type::random);
            randomRanges[i].setVisible(shown.type==Type::random);
        }
        for(auto* control:std::initializer_list<juce::Component*>{&wave,&waveLabel,&period,&periodLabel,&limits,&lfoRange,&lfoSync,&phaseLabel,&phase,&invert})
            control->setVisible(shown.type==Type::lfo);
        for(auto* control:std::initializer_list<juce::Component*>{&length,&envLengthLabel,&trigger,&triggerLabel,&loop})
            control->setVisible(shown.type==Type::envelope);
        graph.setVisible(shown.type==Type::envelope || shown.type==Type::lfo);
        graph.setTitle(shown.type==Type::envelope ? "Envelope curve" : "LFO waveform");
        graph.repaint();
        list.repaint();
    }
    const int meter=processor.beatsPerBar.load(std::memory_order_relaxed);
    if (meter!=beatsPerBar) {
        beatsPerBar=meter;
        if (shown.type==Type::envelope) graph.repaint();
    }
    const int value=selected>=0 ? processor.currentValue(selected) : -1;
    current.setText(value<0 ? "Current: -" : "Current: "+juce::String(value),juce::dontSendNotification);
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
    ccButton.setBounds(header.removeFromLeft(243));
    header.removeFromLeft(8);
    type.setBounds(header.removeFromLeft(118));
    current.setBounds(header);
    area.removeFromTop(16);
    empty.setBounds(area);

    auto form=area.removeFromTop(68);
    auto waveField=form.removeFromLeft(134);
    waveLabel.setBounds(waveField.removeFromTop(23));
    wave.setBounds(waveField.removeFromTop(30));
    auto periodField=form.withTrimmedLeft(14).removeFromLeft(181);
    periodLabel.setBounds(periodField.removeFromTop(23));
    period.setBounds(periodField.removeFromTop(30));
    limits.setBounds(form.getRight()-141,form.getY(),130,22);
    lfoRange.setBounds(form.getRight()-134,form.getY()+22,112,80);
    lfoSync.setBounds(wave.getX(),form.getY()+76,115,28);
    phaseLabel.setBounds(period.getX(),form.getY()+56,130,19);
    phase.setBounds(period.getX(),form.getY()+77,166,27);
    invert.setBounds(phase.getRight()+15,form.getY()+76,72,28);
    envLengthLabel.setBounds(waveLabel.getBounds());
    length.setBounds(wave.getBounds());
    triggerLabel.setBounds(periodLabel.getBounds());
    trigger.setBounds(period.getBounds().withWidth(165));
    loop.setBounds(trigger.getRight()+20,trigger.getY(),90,30);
    for (size_t i=0;i<randomRanges.size();++i) {
        const int x=area.getX()+28+(int)i*160, y=form.getY()+63;
        randomLabels[i].setBounds(x,y,112,24);
        randomRanges[i].setBounds(x,y+28,112,84);
    }
    area.removeFromTop(39);
    graph.setBounds(area);
}

void ModulatorPanel::Graph::paint(juce::Graphics& g)
{
    const auto bounds=plot();
    const auto& mod=panel.shown;
    g.setColour(juce::Colour(0xff152027));
    g.fillRoundedRectangle(getLocalBounds().toFloat(),5);
    g.setFont(juce::FontOptions(11.f));
    if(mod.type==Type::lfo) {
        const float low=std::min(mod.minimum,mod.maximum)/127.f;
        const float amplitude=std::abs(mod.maximum-mod.minimum)/127.f;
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
            const float y=bounds.getBottom()-bounds.getHeight()*(low+amplitude*(float)lfoValue(mod,cycle));
            if (i==0) waveform.startNewSubPath(x,y); else waveform.lineTo(x,y);
        }
        g.setColour(juce::Colour(teal));
        g.strokePath(waveform,juce::PathStrokeType(1.8f));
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
    g.setColour(juce::Colour(text).withAlpha(.75f));
    g.drawText("127",4,(int)bounds.getY()-8,24,16,juce::Justification::centredRight);
    g.drawText("0",4,(int)bounds.getBottom()-8,24,16,juce::Justification::centredRight);
    const auto point=[&](const Node& n) {
        return juce::Point<float>{bounds.getX()+bounds.getWidth()*n.tick/envelopeTicks,
                                  bounds.getBottom()-bounds.getHeight()*n.value/127.f};
    };
    if (mod.nodeCount==0) return;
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
}

void ModulatorPanel::Graph::mouseDown(const juce::MouseEvent& event)
{
    const auto& mod=panel.shown;
    if (mod.type!=Type::envelope) return;
    grabKeyboardFocus();
    const auto bounds=plot();
    const int tick=juce::jlimit(0,envelopeTicks,juce::roundToInt((event.position.x-bounds.getX())/bounds.getWidth()*envelopeTicks));
    const int value=juce::jlimit(0,127,juce::roundToInt((bounds.getBottom()-event.position.y)/bounds.getHeight()*127));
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
    if (panel.shown.type!=Type::envelope || node<0 || node>=panel.shown.nodeCount) return;
    const auto bounds=plot();
    panel.edit([&](Modulator& mod) {
        if (mod.type!=Type::envelope || node>=mod.nodeCount) return;
        const int min=node>0 ? mod.nodes[(size_t)(node-1)].tick+1 : 0;
        const int max=node+1<mod.nodeCount ? mod.nodes[(size_t)(node+1)].tick-1 : envelopeTicks;
        auto& point=mod.nodes[(size_t)node];
        point.tick=juce::jlimit(min,max,juce::roundToInt((event.position.x-bounds.getX())/bounds.getWidth()*envelopeTicks));
        point.value=juce::jlimit(0,127,juce::roundToInt((bounds.getBottom()-event.position.y)/bounds.getHeight()*127));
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
