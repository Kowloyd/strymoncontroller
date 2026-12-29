#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;
static constexpr int firstPort = 10;

MidiPage::MidiPage (DualControlProcessor& p)
    : Page (p), bpm (Slider::LinearHorizontal, Slider::TextBoxRight),
      bpmAttachment (p.hostParameter (p.core.hostIndex ("clock_bpm")), bpm)
{
    for (int i = 0; i < 2; ++i)
    {
        auto& s = strips[i];
        const auto d = DeviceId (i);
        for (int c = 1; c <= 16; ++c)
            s.channel.addItem ("Channel " + String (c), c);
        for (int m = 0; m < 12; ++m)
            s.machine.addItem (utf (core.spec (d).machines[size_t (m)].name), m + 1);
        for (int k = 0; k < numDivisions; ++k)
            s.division.addItem (tempoDivisions[k].name, k + 1);
        s.machine.setTooltip (utf (core.spec (d).machineOrderNote));
        for (Component* c :
             std::initializer_list<Component*>{ &s.output, &s.input, &s.channel, &s.machine, &s.division, &s.thru, &s.clock })
            addAndMakeVisible (c);
        for (auto* c : { &s.output, &s.input, &s.channel, &s.machine })
            c->onChange = [this, i]
            {
                applyRoute (i);
            };
        s.thru.onClick = [this, i]
        {
            applyRoute (i);
        };
        s.thru.setTooltip ("Forwards host MIDI on this channel to the pedal");
        s.division.onChange = [this]
        {
            applyClock();
        };
        s.clock.onClick = [this]
        {
            applyClock();
        };
        s.clock.setTooltip ("The active preset must also have its MIDI Clock parameter switched on");
        s.status = &label ("", 12);
        s.sendAll = &button ("Send all values", [this, d] { core.sendAll (d); });
    }
    const char* t[]{ "Source", "Tempo", "Controller input", "Messages per second", "Settling after preset", "Echo window" };
    for (int i = 0; i < 6; ++i)
        l[i] = &label (t[i]);
    source.addItemList ({ "Off", "Internal", "Host (DAW)", "External MIDI Clock" }, 1);
    addAndMakeVisible (source);
    addAndMakeVisible (control);
    source.onChange = [this]
    {
        applyClock();
    };
    transport.onClick = [this]
    {
        applyClock();
    };
    addAndMakeVisible (transport);
    transport.setTooltip ("The manuals do not mention Start/Stop, so this is off by default");
    control.onChange = [this]
    {
        if (loading)
            return;
        const int k = control.getSelectedId() - firstPort;
        if (k >= 0 && k < ins.size())
            core.setControlPort (ins[k].identifier.toStdString(), ins[k].name.toStdString());
        else
            core.setControlPort ({}, {});
        proc.midi.refresh();
    };
    control.setTooltip ("A MIDI controller for macro CCs, and the source for External MIDI Clock");
    tap = &button ("Tap", [this] { core.tapTempo (MidiDeviceManager::now()); });
    for (auto* s : { &bpm, &rate, &settle, &echo })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::TextBoxRight, false, 66, 24);
        addAndMakeVisible (s);
    }
    rate.setRange (10, 1000, 10);
    settle.setRange (0, 1000, 10);
    settle.setTextValueSuffix (" ms");
    echo.setRange (0, 1000, 10);
    echo.setTextValueSuffix (" ms");
    const auto engine = [this]
    {
        if (loading)
            return;
        auto c = core.transportConfig();
        c.maxMessagesPerSecond = rate.getValue();
        c.presetSettleMs = int (settle.getValue());
        core.setTransportConfig (c);
        core.setFeedbackConfig ({ int (echo.getValue()), echoConfirms.getToggleState() });
        core.setSendOnLoad (sendOnLoad.getToggleState());
    };
    rate.onValueChange = settle.onValueChange = echo.onValueChange = engine;
    echoConfirms.onClick = sendOnLoad.onClick = engine;
    for (auto* b : { &echoConfirms, &sendOnLoad, &showClock })
        addAndMakeVisible (b);
    echoConfirms.setTooltip (
        "Only useful when MIDI THROUGH is on in the pedal. An echo proves the connection, not that the value was applied.");
    showClock.onClick = [this]
    {
        core.setMonitorClock (showClock.getToggleState());
    };
    clockInfo = &label ("", 12);
    stats = &label ("", 12);
    panic = &button ("Discard queue", [this] { core.panic(); }, "Drops everything that is waiting to be sent");
    clear = &button ("Clear",
                     [this]
                     {
                         core.clearLog();
                         log.clear();
                         last = 0;
                         monitor.updateContent();
                         monitor.repaint();
                     });
    pause = &button ("Pause",
                     [this]
                     {
                         paused = ! paused;
                         pause->setButtonText (paused ? "Resume" : "Pause");
                     });
    monitor.setModel (this);
    monitor.setRowHeight (20);
    monitor.setOutlineThickness (1);
    addAndMakeVisible (monitor);
    reload();
}

void MidiPage::reload()
{
    const ScopedValueSetter<bool> guard (loading, true);
    ins = MidiInput::getAvailableDevices();
    outs = MidiOutput::getAvailableDevices();
    const auto fill = [] (ComboBox& c, const Array<MidiDeviceInfo>& list, bool output, Endpoint e, const std::string& id,
                          const std::string& name)
    {
        c.clear (dontSendNotification);
        c.addItem ("None", 1);
        c.addItem (output ? "Plugin MIDI output (host)" : "Plugin MIDI input (host)", 2);
        c.addItem (output ? "Simulated pedal" : "Simulated pedal (follows output)", 3);
        if (! list.isEmpty())
            c.addSeparator();
        int sel = int (e) == 0 ? 1 : e == Endpoint::host ? 2 : e == Endpoint::simulator ? 3 : 0;
        for (int k = 0; k < list.size(); ++k)
        {
            c.addItem (list[k].name, firstPort + k);
            if (e == Endpoint::port && list[k].identifier == utf (id))
                sel = firstPort + k;
        }
        if (e == Endpoint::port && sel == 0)
        {
            c.addItem (utf (name) + " (not connected)", 9);
            sel = 9;
        }
        c.setSelectedId (sel, dontSendNotification);
    };
    const auto ck = core.clock();
    for (int i = 0; i < 2; ++i)
    {
        auto& s = strips[i];
        const auto r = core.route (DeviceId (i));
        fill (s.output, outs, true, r.output, r.outputPort, r.outputName);
        fill (s.input, ins, false, r.input, r.inputPort, r.inputName);
        s.channel.setSelectedId (r.channel, dontSendNotification);
        s.machine.setSelectedId (r.machineOffset + 1, dontSendNotification);
        s.thru.setToggleState (r.thru, dontSendNotification);
        s.clock.setToggleState (ck.send[i], dontSendNotification);
        s.division.setSelectedId (ck.division[i] + 1, dontSendNotification);
    }
    control.clear (dontSendNotification);
    control.addItem ("None", 1);
    int sel = 1;
    const auto cp = core.controlPort();
    for (int k = 0; k < ins.size(); ++k)
    {
        control.addItem (ins[k].name, firstPort + k);
        if (ins[k].identifier == utf (cp.first))
            sel = firstPort + k;
    }
    if (sel == 1 && ! cp.first.empty())
    {
        control.addItem (utf (cp.second) + " (not connected)", 9);
        sel = 9;
    }
    control.setSelectedId (sel, dontSendNotification);
    source.setSelectedId (int (ck.source) + 1, dontSendNotification);
    transport.setToggleState (ck.sendTransport, dontSendNotification);
    rate.setValue (core.transportConfig().maxMessagesPerSecond, dontSendNotification);
    settle.setValue (core.transportConfig().presetSettleMs, dontSendNotification);
    echo.setValue (core.feedbackConfig().echoWindowMs, dontSendNotification);
    echoConfirms.setToggleState (core.feedbackConfig().echoConfirms, dontSendNotification);
    sendOnLoad.setToggleState (core.sendOnLoad(), dontSendNotification);
}

void MidiPage::applyRoute (int i)
{
    if (loading)
        return;
    auto& s = strips[i];
    auto r = core.route (DeviceId (i));
    const auto pick = [] (int id, const Array<MidiDeviceInfo>& list, Endpoint& e, std::string& port, std::string& name)
    {
        if (id == 9)
            return;
        if (id >= firstPort && id - firstPort < list.size())
        {
            e = Endpoint::port;
            port = list[id - firstPort].identifier.toStdString();
            name = list[id - firstPort].name.toStdString();
        }
        else
        {
            e = id == 2 ? Endpoint::host : id == 3 ? Endpoint::simulator : Endpoint::off;
            port.clear();
            name.clear();
        }
    };
    pick (s.output.getSelectedId(), outs, r.output, r.outputPort, r.outputName);
    pick (s.input.getSelectedId(), ins, r.input, r.inputPort, r.inputName);
    r.channel = s.channel.getSelectedId();
    r.machineOffset = s.machine.getSelectedId() - 1;
    r.thru = s.thru.getToggleState();
    core.setRoute (DeviceId (i), r);
    proc.midi.refresh();
}

void MidiPage::applyClock()
{
    if (loading)
        return;
    auto c = core.clock();
    c.source = ClockSource (source.getSelectedId() - 1);
    c.sendTransport = transport.getToggleState();
    for (int i = 0; i < 2; ++i)
    {
        c.send[i] = strips[i].clock.getToggleState();
        c.division[i] = strips[i].division.getSelectedId() - 1;
    }
    core.setClock (c);
}

void MidiPage::refresh (const UiState& s)
{
    if (++ticks % 60 == 0 && (MidiInput::getAvailableDevices() != ins || MidiOutput::getAvailableDevices() != outs))
        reload();
    for (int i = 0; i < 2; ++i)
    {
        const auto& d = s.device[i];
        strips[i].status->setText ((d.simulated ? String ("Simulated, no hardware involved.  ")
                                    : d.ready   ? String ("Output open.  ")
                                                : String ("No output.  ")) +
                                       String (int64 (d.stats.sent)) + " sent, " +
                                       String (int64 (d.stats.duplicates + d.stats.coalesced)) + " suppressed, " +
                                       String (int64 (d.stats.dropped)) + " dropped, " + String (int (d.queued)) + " waiting",
                                   dontSendNotification);
    }
    clockInfo->setText (s.sharedClock ? "Both pedals use one port: one clock stream is sent, with TimeLine's division"
                        : s.externalBpm
                            ? "External: " + String (*s.externalBpm, 1) + " BPM, jitter " + String (s.externalJitterMs, 2) +
                                  " ms, " + (s.externalStable ? "stable" : "unstable")
                            : String ("No external clock detected"),
                        dontSendNotification);
    stats->setText (String (int64 (s.warnings)) + " warnings", dontSendNotification);
    if (paused)
        return;
    auto fresh = core.logSince (last);
    if (fresh.empty())
        return;
    last = fresh.back().serial;
    log.insert (log.end(), fresh.begin(), fresh.end());
    if (log.size() > DiagnosticsEngine::capacity)
        log.erase (log.begin(), log.begin() + long (log.size() - DiagnosticsEngine::capacity));
    monitor.updateContent();
    monitor.scrollToEnsureRowIsOnscreen (int (log.size()) - 1);
    monitor.repaint();
}

void MidiPage::paintListBoxItem (int row, Graphics& g, int w, int h, bool)
{
    if (! isPositiveAndBelow (row, int (log.size())))
        return;
    const auto& e = log[size_t (row)];
    static constexpr const char* kinds[]{ "OUT", "IN", "ECHO", "INFO", "WARN", "SIM" };
    const Colour c = e.kind == LogKind::sent       ? col::accent
                     : e.kind == LogKind::received ? col::bigsky
                     : e.kind == LogKind::warning  ? col::error
                                                   : col::dim;
    g.setFont (font (12));
    g.setColour (col::dim);
    g.drawText (String (double (e.at % 1000000000) / 1e6, 3), 8, 0, 60, h, Justification::centredLeft);
    g.setColour (c);
    g.drawText (kinds[int (e.kind)], 74, 0, 44, h, Justification::centredLeft);
    g.setColour (col::text);
    g.drawText (utf (e.source), 122, 0, 66, h, Justification::centredLeft);
    g.drawText (utf (e.text), 192, 0, w - 196, h, Justification::centredLeft);
}

void MidiPage::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (222);
    strips[0].area = top.removeFromLeft ((top.getWidth() - 10) / 2);
    top.removeFromLeft (10);
    strips[1].area = top;
    r.removeFromTop (10);
    auto left = r.removeFromLeft (r.getWidth() * 46 / 100);
    r.removeFromLeft (10);
    monitorArea = r;
    clockArea = left.removeFromTop (190);
    left.removeFromTop (10);
    engineArea = left;
    for (auto& s : strips)
    {
        auto a = s.area.reduced (14).withTrimmedTop (22);
        const auto line = [&] (Component& c, Component* d, int dw)
        {
            auto q = a.removeFromTop (28);
            q.removeFromLeft (104);
            if (d)
            {
                d->setBounds (q.removeFromRight (dw));
                q.removeFromRight (10);
            }
            c.setBounds (q);
            a.removeFromTop (6);
        };
        line (s.output, &s.channel, 116);
        line (s.input, &s.thru, 150);
        line (s.machine, s.sendAll, 150);
        auto q = a.removeFromTop (28);
        s.clock.setBounds (q.removeFromLeft (130));
        s.division.setBounds (q.removeFromLeft (90));
        a.removeFromTop (4);
        s.status->setBounds (a.removeFromTop (22));
    }
    auto c = clockArea.reduced (14).withTrimmedTop (22);
    const auto line = [] (Rectangle<int>& a, Component& n, Component& x)
    {
        auto q = a.removeFromTop (28);
        n.setBounds (q.removeFromLeft (150));
        x.setBounds (q);
        a.removeFromTop (5);
    };
    line (c, *l[0], source);
    {
        auto q = c.removeFromTop (28);
        l[1]->setBounds (q.removeFromLeft (150));
        tap->setBounds (q.removeFromRight (60));
        q.removeFromRight (6);
        bpm.setBounds (q);
        c.removeFromTop (5);
    }
    line (c, *l[2], control);
    transport.setBounds (c.removeFromTop (26));
    clockInfo->setBounds (c.removeFromTop (20));
    auto e = engineArea.reduced (14).withTrimmedTop (22);
    line (e, *l[3], rate);
    line (e, *l[4], settle);
    line (e, *l[5], echo);
    echoConfirms.setBounds (e.removeFromTop (28));
    sendOnLoad.setBounds (e.removeFromTop (28));
    showClock.setBounds (e.removeFromTop (28));
    auto m = monitorArea.reduced (14);
    auto h = m.removeFromTop (28);
    pause->setBounds (h.removeFromRight (76));
    h.removeFromRight (6);
    clear->setBounds (h.removeFromRight (64));
    h.removeFromRight (6);
    panic->setBounds (h.removeFromRight (112));
    h.removeFromRight (8);
    h.removeFromLeft (112);
    stats->setBounds (h);
    m.removeFromTop (8);
    monitor.setBounds (m);
}

void MidiPage::paint (Graphics& g)
{
    for (int i = 0; i < 2; ++i)
    {
        const auto a = strips[i].area;
        drawPanel (g, a, i == 0 ? "TIMELINE CONNECTION" : "BIGSKY CONNECTION", deviceColour (DeviceId (i)));
        g.setFont (font (13));
        g.setColour (col::dim);
        const char* n[]{ "MIDI output", "MIDI input", "CC19 = 0 means" };
        for (int k = 0; k < 3; ++k)
            g.drawText (n[k], a.getX() + 14, a.getY() + 36 + k * 34, 102, 28, Justification::centredLeft);
    }
    drawPanel (g, clockArea, "CLOCK");
    drawPanel (g, engineArea, "MIDI ENGINE");
    drawPanel (g, monitorArea);
    g.setFont (font (13, true));
    g.setColour (col::dim);
    g.drawText ("MIDI MONITOR", monitorArea.reduced (14).withHeight (28), Justification::centredLeft);
}
} // namespace ui
