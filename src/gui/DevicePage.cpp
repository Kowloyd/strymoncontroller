#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;

DevicePage::DevicePage (DualControlProcessor& p, DeviceId d) : Page (p), device (d), spec (p.core.spec (d))
{
    slotButton = &button ("", [this] { chooseSlot(); }, "Choose a preset slot (Bank Select + Program Change)");
    button ("<",
            [this]
            {
                if (state.device[index (device)].slot)
                    core.selectPreset (device, (*state.device[index (device)].slot + spec.presetCount - 1) % spec.presetCount);
            });
    button (">",
            [this]
            {
                const auto s = state.device[index (device)].slot;
                core.selectPreset (device, s ? (*s + 1) % spec.presetCount : 0);
            });
    declareButton = &button (
        "Tell app what pedal shows", [this] { declareMode = ! declareMode; },
        "Pick the machine the pedal is showing right now. Nothing is sent.");
    button ("Send all", [this] { core.sendAll (device); }, "Transmit every known value again");
    for (int i = 0; i < int (spec.machines.size()); ++i)
    {
        auto* b = machines.add (new TextButton (utf (spec.machines[size_t (i)].name)));
        b->setColour (TextButton::buttonOnColourId, deviceColour (d));
        addAndMakeVisible (b);
        b->onClick = [this, i]
        {
            if (declareMode)
            {
                core.declareMachine (device, i);
                declareMode = false;
            }
            else
                core.sendCurrent (device, spec.machineIndex(), i);
        };
    }
    for (int i = 0; i < int (spec.parameters.size()); ++i)
        if (i != spec.machineIndex())
        {
            controls.push_back (std::make_unique<ParamControl> (p, d, i));
            addChildComponent (*controls.back());
        }
    for (auto& c : spec.commands)
    {
        auto* b = (c.group == "looper" ? looper : commands).add (new TextButton (utf (c.name)));
        b->setTooltip ("CC " + String (c.cc) + (c.note.empty() ? "" : "\n" + utf (c.note)));
        b->onClick = [this, id = c.id]
        {
            core.command (device, id);
        };
        addAndMakeVisible (b);
        if (c.id == "looper_record")
            b->setColour (TextButton::buttonColourId, col::error.darker (0.5f));
    }
}

void DevicePage::chooseSlot()
{
    PopupMenu m;
    const auto cur = state.device[index (device)].slot;
    core.withLibrary (
        [&] (auto&, auto& lib)
        {
            for (int tens = 0; tens < 10; ++tens)
            {
                PopupMenu sub;
                bool ticked = false;
                for (int s = tens * 10 * spec.presetsPerBank; s < (tens + 1) * 10 * spec.presetsPerBank; ++s)
                {
                    const auto n = utf (lib.slot (device, s).meta.name);
                    sub.addItem (s + 1, utf (spec.slotName (s)) + (n.isEmpty() ? "" : "   " + n), true, cur == s);
                    ticked |= cur == s;
                }
                m.addSubMenu ("Banks " + String (tens) + "0 - " + String (tens) + "9", sub, true, nullptr, ticked);
            }
            return 0;
        });
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (slotButton).withMaximumNumColumns (3),
                     [safe = SafePointer (this)] (int r)
                     {
                         if (safe && r > 0)
                             safe->core.selectPreset (safe->device, r - 1);
                     });
}

void DevicePage::rebuildMachineControls()
{
    for (auto& c : controls)
        c->setVisible (c->spec().machines.empty() || spec.applies (c->spec(), shownMachine));
    resized();
    repaint();
}

void DevicePage::resized()
{
    if (getWidth() < 100)
        return;
    auto r = getLocalBounds();
    auto top = r.removeFromTop (44).reduced (0, 6);
    auto* prev = owned[1];
    auto* next = owned[2];
    auto* all = owned[4];
    top.removeFromLeft (130);
    prev->setBounds (top.removeFromLeft (36));
    top.removeFromLeft (4);
    slotButton->setBounds (top.removeFromLeft (250));
    top.removeFromLeft (4);
    next->setBounds (top.removeFromLeft (36));
    all->setBounds (top.removeFromRight (90));
    top.removeFromRight (6);
    declareButton->setBounds (top.removeFromRight (210));
    machineArea = r.removeFromTop (76);
    r.removeFromTop (8);
    {
        auto m = machineArea.reduced (10, 8);
        const int w = m.getWidth() / 6, h = m.getHeight() / 2;
        for (int i = 0; i < machines.size(); ++i)
            machines[i]->setBounds (Rectangle<int> (m.getX() + i % 6 * w, m.getY() + i / 6 * h, w, h).reduced (3));
    }
    const bool hasLooper = ! looper.isEmpty();
    auto bottom = r.removeFromBottom (184);
    r.removeFromBottom (8);
    if (hasLooper)
    {
        looperArea = bottom.removeFromRight (bottom.getWidth() * 45 / 100);
        bottom.removeFromRight (8);
    }
    performArea = bottom;
    commonArea = r.removeFromRight (236);
    r.removeFromRight (8);
    knobArea = r.removeFromTop (jmin (150, r.getHeight() * 45 / 100));
    r.removeFromTop (8);
    specificArea = r;
    const auto place = [this] (Rectangle<int> area, auto&& pick, int minW, int maxH)
    {
        std::vector<ParamControl*> v;
        for (auto& c : controls)
            if (c->isVisible() && pick (*c))
                v.push_back (c.get());
        if (v.empty())
            return;
        area = area.reduced (10, 6).withTrimmedTop (28);
        const int cols = jmin (int (v.size()), jmax (1, area.getWidth() / minW)), rows = (int (v.size()) + cols - 1) / cols,
                  w = area.getWidth() / cols, h = jmin (maxH, area.getHeight() / rows);
        for (size_t i = 0; i < v.size(); ++i)
            v[i]->setBounds (area.getX() + int (i) % cols * w, area.getY() + int (i) / cols * h, w, h);
    };
    // Knobs need more height than switches, so the narrow column is shared out by weight.
    const auto placeColumn = [this] (Rectangle<int> area)
    {
        area = area.reduced (10, 6).withTrimmedTop (28);
        const auto weight = [] (const ParamControl& c)
        {
            return c.isKnob() ? 2.2f : c.spec().labels.empty() ? 0.8f : 1.3f;
        };
        float total = 0;
        for (auto& c : controls)
            if (c->spec().group == "common")
                total += weight (*c);
        const float unit = jmin (52.0f, float (area.getHeight()) / total);
        for (auto& c : controls)
            if (c->spec().group == "common")
                c->setBounds (area.removeFromTop (roundToInt (unit * weight (*c))));
    };
    for (auto& c : controls)
        if (! c->isVisible() && (c->spec().machines.empty()))
            c->setVisible (true);
    place (knobArea, [] (auto& c) { return c.spec().group == "knob"; }, 90, 130);
    placeColumn (commonArea);
    place (specificArea, [] (auto& c) { return c.spec().group == "machine_param"; }, 122, 130);
    auto pa = performArea;
    auto btns = pa.removeFromBottom (50).reduced (10, 9);
    {
        const int w = btns.getWidth() / jmax (1, commands.size());
        for (auto* b : commands)
            b->setBounds (btns.removeFromLeft (w).reduced (3, 0));
    }
    place (pa, [] (auto& c) { return c.spec().group == "performance"; }, 130, 110);
    if (hasLooper)
    {
        auto l = looperArea.reduced (10, 8).withTrimmedTop (26);
        for (auto& c : controls)
            if (c->spec().group == "looper")
                c->setBounds (l.removeFromRight (100));
        l.removeFromRight (6);
        const int w = l.getWidth() / 4, h = l.getHeight() / 2;
        for (int i = 0; i < looper.size(); ++i)
            looper[i]->setBounds (Rectangle<int> (l.getX() + i % 4 * w, l.getY() + i / 4 * h, w, h).reduced (3));
    }
}

void DevicePage::refresh (const UiState& s)
{
    state = s;
    const auto& v = s.device[index (device)];
    if (v.machine != shownMachine)
    {
        shownMachine = v.machine;
        rebuildMachineControls();
    }
    for (auto& c : controls)
        c->update (v.params[size_t (spec.indexOf (c->spec().id))]);
    for (int i = 0; i < machines.size(); ++i)
        machines[i]->setToggleState (v.machine == i, dontSendNotification);
    const auto n =
        v.slot ? core.withLibrary ([&] (auto&, auto& l) { return utf (l.slot (device, *v.slot).meta.name); }) : String();
    slotButton->setButtonText (v.slot ? utf (spec.slotName (*v.slot)) + (n.isEmpty() ? "" : "   " + n) + "   (" +
                                            syncText (v.slotSync) + ")"
                                      : String ("Choose preset"));
    declareButton->setToggleState (declareMode, dontSendNotification);
    declareButton->setButtonText (declareMode ? "Now click the machine it shows" : "Tell app what pedal shows");
    repaint (0, 0, 130, 44);
}

void DevicePage::paint (Graphics& g)
{
    g.setColour (deviceColour (device));
    g.setFont (font (22, true));
    g.drawText (utf (spec.name), 4, 0, 126, 44, Justification::centredLeft);
    drawPanel (g, machineArea);
    drawPanel (g, knobArea, "MAIN CONTROLS");
    drawPanel (g, commonArea, "COMMON PARAMETERS");
    drawPanel (g, specificArea,
               shownMachine ? utf (spec.machines[size_t (*shownMachine)].name).toUpperCase() + " PARAMETERS"
                            : String ("MACHINE PARAMETERS"),
               deviceColour (device));
    drawPanel (g, performArea, "PERFORMANCE");
    if (! looper.isEmpty())
        drawPanel (g, looperArea, "LOOPER");
    if (! shownMachine)
    {
        g.setColour (col::dim);
        g.setFont (font (14));
        g.drawFittedText ("The active machine is not known. Select one above to change it on the pedal,\nor use \"Tell app what "
                          "pedal shows\" to match the app to the pedal without sending anything.",
                          specificArea.reduced (30), Justification::centred, 4);
    }
}
} // namespace ui
