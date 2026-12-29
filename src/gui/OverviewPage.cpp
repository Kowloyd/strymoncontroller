#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;

OverviewPage::OverviewPage (DualControlProcessor& p)
    : Page (p), morph (Slider::LinearHorizontal, Slider::NoTextBox),
      morphAttachment (p.hostParameter (p.core.hostIndex ("morph_position")), morph)
{
    static const std::vector<const char*> shownParams[2]{ { "time", "repeats", "mix", "filter", "grit", "speed", "depth" },
                                                          { "decay", "pre_delay", "mix", "tone", "param1", "param2", "mod" } };
    for (auto d : allDevices)
    {
        auto& c = cards[index (d)];
        const int page = int (index (d)) + 1;
        for (auto* id : shownParams[index (d)])
        {
            c.controls.push_back (std::make_unique<ParamControl> (p, d, core.spec (d).indexOf (id)));
            addAndMakeVisible (*c.controls.back());
        }
        const auto step = [this, d] (int by)
        {
            const auto s = core.uiState().device[index (d)].slot;
            core.selectPreset (d, s ? (*s + by + core.spec (d).presetCount) % core.spec (d).presetCount : 0);
        };
        c.prev = &button ("<", [step] { step (-1); }, "Previous preset");
        c.next = &button (">", [step] { step (1); }, "Next preset");
        c.open = &button (
            "Open",
            [this, page]
            {
                if (goTo)
                    goTo (page);
            },
            "Show all controls");
        c.engage = &button (
            "Engage",
            [this, d]
            {
                const int b = core.spec (d).indexOf ("bypass");
                const auto v = core.uiState().device[index (d)].params[size_t (b)].value;
                core.sendCurrent (d, b, v.value_or (0) ? 0 : 1);
            },
            "Engage / bypass the pedal");
        c.engage->setColour (TextButton::buttonOnColourId, deviceColour (d));
    }
    for (int i = 0; i < numMacros; ++i)
        addAndMakeVisible (macros.add (new HostKnob (p, "macro" + std::to_string (i + 1), col::accent)));
    addAndMakeVisible (morph);
    morph.setTitle ("Morph position");
}

void OverviewPage::resized()
{
    auto r = getLocalBounds();
    statusArea = r.removeFromBottom (120);
    r.removeFromBottom (10);
    macroArea = r.removeFromBottom (160);
    r.removeFromBottom (10);
    cards[0].area = r.removeFromLeft ((r.getWidth() - 10) / 2);
    r.removeFromLeft (10);
    cards[1].area = r;
    for (auto& c : cards)
    {
        auto a = c.area.reduced (14);
        auto t = a.removeFromTop (30);
        c.open->setBounds (t.removeFromRight (72));
        t.removeFromRight (6);
        c.engage->setBounds (t.removeFromRight (90));
        t.removeFromRight (12);
        c.next->setBounds (t.removeFromRight (34));
        t.removeFromRight (4);
        c.prev->setBounds (t.removeFromRight (34));
        a.removeFromTop (92);
        const int w = a.getWidth() / 4, h = jmin (130, a.getHeight() / 2);
        for (size_t i = 0; i < c.controls.size(); ++i)
            c.controls[i]->setBounds (a.getX() + int (i % 4) * w + (i >= 4 ? w / 2 : 0), a.getY() + int (i / 4) * h, w, h);
    }
    auto m = macroArea.reduced (14, 0).withTrimmedTop (34).withTrimmedBottom (8);
    const int w = m.getWidth() / numMacros;
    for (auto* k : macros)
        k->setBounds (m.removeFromLeft (w));
    morph.setBounds (
        statusArea.reduced (14).removeFromLeft (statusArea.getWidth() / 2 - 20).withTrimmedTop (42).removeFromTop (30));
}

void OverviewPage::refresh (const UiState& s)
{
    state = s;
    for (auto d : allDevices)
    {
        auto& c = cards[index (d)];
        const auto& v = s.device[index (d)];
        for (auto& k : c.controls)
            k->update (v.params[size_t (core.spec (d).indexOf (k->spec().id))]);
        const auto b = v.params[size_t (core.spec (d).indexOf ("bypass"))];
        c.engage->setToggleState (b.value.value_or (0) != 0, dontSendNotification);
        c.engage->setButtonText (! b.value ? "Engage ?" : *b.value ? "Engaged" : "Bypassed");
        if (v.slot)
            names[index (d)] = core.withLibrary ([&] (auto&, auto& l) { return utf (l.slot (d, *v.slot).meta.name); });
        else
            names[index (d)] = {};
    }
    if (ticks++ % 15 == 0)
    {
        const auto m = core.macros();
        for (int i = 0; i < numMacros; ++i)
            macros[i]->setTitle2 (utf (m[size_t (i)].name));
        const auto mc = core.morphConfig();
        morphNames = mc.ready() ? utf (mc.nameA) + "  -  " + utf (mc.nameB) : String ("Set A and B on the MORPH page first");
        sceneName = {};
        if (s.activeScene >= 0)
            if (const auto all = core.scenes(); all[size_t (s.activeScene)])
                sceneName = String (s.activeScene + 1) + "   " + utf (all[size_t (s.activeScene)]->name);
    }
    repaint();
}

void OverviewPage::paint (Graphics& g)
{
    for (auto d : allDevices)
    {
        const auto& c = cards[index (d)];
        const auto& v = state.device[index (d)];
        const auto& spec = core.spec (d);
        drawPanel (g, c.area);
        auto a = c.area.reduced (14);
        g.setColour (deviceColour (d));
        g.setFont (font (20, true));
        g.drawText (utf (spec.name), a.removeFromTop (30), Justification::centredLeft);
        a.removeFromTop (6);
        auto row = a.removeFromTop (44);
        g.setColour (v.slot ? col::text : col::unknown);
        g.setFont (font (36, true));
        g.drawText (v.slot ? utf (spec.slotName (*v.slot)) : String ("--"), row.removeFromLeft (92), Justification::centredLeft);
        g.setFont (font (15));
        g.drawFittedText (v.slot ? (names[index (d)].isEmpty() ? String ("unnamed slot") : names[index (d)])
                                 : String ("No preset selected yet"),
                          row.removeFromTop (22), Justification::centredLeft, 1);
        g.setFont (font (13));
        g.setColour (col::dim);
        g.drawText (v.machine ? utf (spec.machines[size_t (*v.machine)].name) + " machine" : String ("Machine unknown"), row,
                    Justification::centredLeft);
        auto s = a.removeFromTop (28);
        g.setFont (font (12));
        int x = s.getX();
        const std::pair<SyncState, int> counts[]{ { SyncState::synced, v.synced },
                                                  { SyncState::pending, v.pending },
                                                  { SyncState::unknown, v.unknown } };
        for (auto [st, n] : counts)
        {
            g.setColour (syncColour (st));
            g.fillEllipse (float (x), float (s.getCentreY() - 4), 8, 8);
            g.setColour (col::dim);
            g.drawText (String (n) + " " + syncText (st), x + 13, s.getY(), 90, s.getHeight(), Justification::centredLeft);
            x += 104;
        }
    }
    drawPanel (g, macroArea, "MACROS");
    drawPanel (g, statusArea);
    auto l = statusArea.reduced (14).removeFromLeft (statusArea.getWidth() / 2 - 20);
    g.setFont (font (13, true));
    g.setColour (col::dim);
    g.drawText ("MORPH", l.removeFromTop (20), Justification::centredLeft);
    g.setFont (font (13));
    g.drawText (morphNames, l.removeFromTop (20), Justification::centredLeft);
    auto r = statusArea.reduced (14).withTrimmedLeft (statusArea.getWidth() / 2 + 10);
    const auto cellW = r.getWidth() / 2;
    auto r2 = r.removeFromRight (cellW);
    const auto item = [&] (Rectangle<int> b, const String& t, const String& v)
    {
        g.setFont (font (13, true));
        g.setColour (col::dim);
        g.drawText (t, b.removeFromTop (20), Justification::centredLeft);
        g.setFont (font (20));
        g.setColour (col::text);
        g.drawFittedText (v, b.removeFromTop (34), Justification::centredLeft, 1);
    };
    item (r, "ACTIVE SCENE", sceneName.isEmpty() ? String ("None") : sceneName);
    item (r2, "CLOCK", state.bpm > 0 ? String (state.bpm, 1) + " BPM" : String ("Off"));
}
} // namespace ui
