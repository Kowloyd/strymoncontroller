#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;

MacrosPage::Row::Row (MacrosPage& o, int n)
    : owner (o), number (n), range (Slider::TwoValueHorizontal, Slider::NoTextBox),
      scale (Slider::LinearHorizontal, Slider::TextBoxRight), invert ("Invert"), enabled ("On")
{
    int id = 1;
    std::map<std::string, PopupMenu> groups;
    std::vector<std::string> order;
    for (auto& h : owner.core.hostParams())
    {
        ++id;
        if (h.kind == HostParam::Kind::device || h.kind == HostParam::Kind::morph)
        {
            if (! groups.contains (h.group))
                order.push_back (h.group);
            groups[h.group].addItem (id, utf (h.name));
        }
    }
    for (auto& g : order)
        target.getRootMenu()->addSubMenu (utf (g), groups[g]);
    for (int i = 0; i < 4; ++i)
        curve.addItem (curveNames[i], i + 1);
    curve.addItem ("Custom", 5);
    range.setRange (0, 1, 0.01);
    scale.setRange (0, 4, 0.05);
    scale.setTextBoxStyle (Slider::TextBoxRight, false, 44, 22);
    scale.setTextValueSuffix ("x");
    styleEditor (group, "Group");
    scale.setDoubleClickReturnValue (true, 1);
    range.setPopupDisplayEnabled (true, true, nullptr);
    for (Component* c : std::initializer_list<Component*>{ &target, &curve, &range, &scale, &invert, &enabled, &group, &remove })
        addAndMakeVisible (c);
    addChildComponent (shape);
    shape.setTooltip ("Edit the custom curve");
    const auto set = [this] (auto f)
    {
        owner.edit (
            [this, f] (Macro& m)
            {
                if (size_t (number) < m.assignments.size())
                    f (m.assignments[size_t (number)]);
            });
    };
    target.onChange = [this, set]
    {
        if (const int i = target.getSelectedId() - 2; i >= 0)
            set ([this, i] (MacroAssignment& a) { a.target = owner.core.hostParams()[size_t (i)].id; });
    };
    curve.onChange = [this, set]
    {
        set (
            [this] (MacroAssignment& a)
            {
                a.curve.type = CurveType (curve.getSelectedId() - 1);
                if (a.curve.type == CurveType::custom && a.curve.points.empty())
                    a.curve.points = { { 0, 0 }, { 0.5, 0.5 }, { 1, 1 } };
            });
        shape.setVisible (curve.getSelectedId() == 5);
        resized();
        if (shape.isVisible())
            shape.triggerClick();
    };
    shape.onClick = [this]
    {
        const int macro = owner.current;
        const auto& as = owner.macros[size_t (macro)].assignments;
        if (size_t (number) >= as.size())
            return;
        auto e = std::make_unique<CurveEditor>();
        e->curve = as[size_t (number)].curve;
        e->setSize (340, 260);
        e->onChange = [page = SafePointer (&owner), macro, n = number] (const Curve& c)
        {
            if (! page)
                return;
            page->core.editMacro (macro,
                                  [&] (Macro& m)
                                  {
                                      if (size_t (n) < m.assignments.size())
                                          m.assignments[size_t (n)].curve = c;
                                  });
            page->macros = page->core.macros();
        };
        CallOutBox::launchAsynchronously (std::move (e), shape.getScreenBounds(), nullptr);
    };
    range.onValueChange = [this, set]
    {
        set (
            [this] (MacroAssignment& a)
            {
                a.min = range.getMinValue();
                a.max = range.getMaxValue();
            });
    };
    scale.onValueChange = [this, set]
    {
        set ([this] (MacroAssignment& a) { a.scale = scale.getValue(); });
    };
    invert.onClick = [this, set]
    {
        set ([this] (MacroAssignment& a) { a.invert = invert.getToggleState(); });
    };
    enabled.onClick = [this, set]
    {
        set ([this] (MacroAssignment& a) { a.enabled = enabled.getToggleState(); });
    };
    group.onTextChange = [this, set]
    {
        set ([this] (MacroAssignment& a) { a.group = group.getText().toStdString(); });
    };
    remove.onClick = [this]
    {
        owner.edit (
            [n = number] (Macro& m)
            {
                if (size_t (n) < m.assignments.size())
                    m.assignments.erase (m.assignments.begin() + n);
            });
        MessageManager::callAsync (
            [safe = SafePointer (&owner)]
            {
                if (safe)
                    safe->reload();
            });
    };
}

void MacrosPage::Row::load (const MacroAssignment& a)
{
    for (size_t i = 0; i < owner.core.hostParams().size(); ++i)
        if (owner.core.hostParams()[i].id == a.target)
            target.setSelectedId (int (i) + 2, dontSendNotification);
    curve.setSelectedId (int (a.curve.type) + 1, dontSendNotification);
    shape.setVisible (a.curve.type == CurveType::custom);
    range.setMinAndMaxValues (std::min (a.min, a.max), std::max (a.min, a.max), dontSendNotification);
    scale.setValue (a.scale, dontSendNotification);
    invert.setToggleState (a.invert, dontSendNotification);
    enabled.setToggleState (a.enabled, dontSendNotification);
    group.setText (utf (a.group), dontSendNotification);
}

void MacrosPage::Row::resized()
{
    auto r = getLocalBounds().reduced (0, 4);
    enabled.setBounds (r.removeFromLeft (72));
    target.setBounds (r.removeFromLeft (230));
    r.removeFromLeft (10);
    remove.setBounds (r.removeFromRight (80));
    r.removeFromRight (10);
    group.setBounds (r.removeFromRight (100));
    r.removeFromRight (10);
    invert.setBounds (r.removeFromRight (88));
    r.removeFromRight (6);
    {
        auto c = r.removeFromRight (116);
        if (shape.isVisible())
        {
            shape.setBounds (c.removeFromRight (28));
            c.removeFromRight (4);
        }
        curve.setBounds (c);
    }
    r.removeFromRight (10);
    scale.setBounds (r.removeFromRight (140));
    r.removeFromRight (6);
    range.setBounds (r);
}

MacrosPage::MacrosPage (DualControlProcessor& p) : Page (p)
{
    for (int i = 0; i < numMacros; ++i)
    {
        addAndMakeVisible (knobs.add (new HostKnob (p, "macro" + std::to_string (i + 1), col::accent)));
        auto* b = selectors.add (new TextButton ("Edit"));
        b->onClick = [this, i]
        {
            select (i);
        };
        addAndMakeVisible (b);
    }
    styleEditor (name, "Macro name");
    addAndMakeVisible (name);
    addAndMakeVisible (enabled);
    name.onTextChange = [this]
    {
        const auto t = name.getText().toStdString();
        edit ([t] (Macro& m) { m.name = t; });
        knobs[current]->setTitle2 (name.getText());
    };
    enabled.onClick = [this]
    {
        edit ([b = enabled.getToggleState()] (Macro& m) { m.enabled = b; });
    };
    learn = &button (
        "Learn MIDI CC", [this] { core.learnMacro (learning == current ? -1 : current); },
        "Move a control on your MIDI controller. It must arrive through the host or the controller input chosen in MIDI "
        "SETTINGS.");
    unlearn = &button ("Clear",
                       [this]
                       {
                           edit ([] (Macro& m) { m.midiCC = -1; });
                           reload();
                       });
    cc = &label ("");
    add = &button ("Add assignment",
                   [this]
                   {
                       edit (
                           [] (Macro& m)
                           {
                               if (m.assignments.size() < 64)
                               {
                                   MacroAssignment a;
                                   a.target = "tl_mix";
                                   m.assignments.push_back (a);
                               }
                           });
                       reload();
                   });
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    reload();
}

void MacrosPage::edit (std::function<void (Macro&)> f)
{
    core.editMacro (current, f);
    macros = core.macros();
}

void MacrosPage::select (int i)
{
    current = i;
    reload();
}

void MacrosPage::reload()
{
    macros = core.macros();
    for (int i = 0; i < numMacros; ++i)
    {
        knobs[i]->setTitle2 (utf (macros[size_t (i)].name));
        selectors[i]->setToggleState (i == current, dontSendNotification);
    }
    const auto& m = macros[size_t (current)];
    name.setText (utf (m.name), dontSendNotification);
    enabled.setToggleState (m.enabled, dontSendNotification);
    cc->setText (m.midiCC < 0
                     ? String ("No MIDI CC assigned")
                     : "CC " + String (m.midiCC) + (m.midiChannel ? ", channel " + String (m.midiChannel) : ", any channel"),
                 dontSendNotification);
    rows.clear();
    for (int i = 0; i < int (m.assignments.size()); ++i)
    {
        auto* r = rows.add (new Row (*this, i));
        r->load (m.assignments[size_t (i)]);
        list.addAndMakeVisible (r);
    }
    resized();
    repaint();
}

void MacrosPage::refresh (const UiState& s)
{
    if (s.learningMacro != learning)
    {
        learning = s.learningMacro;
        reload();
    }
    learn->setButtonText (learning == current ? "Waiting for a control..." : "Learn MIDI CC");
    learn->setToggleState (learning == current, dontSendNotification);
}

void MacrosPage::resized()
{
    auto r = getLocalBounds();
    top = r.removeFromTop (190);
    r.removeFromTop (10);
    bottom = r;
    auto t = top.reduced (14, 10);
    const int w = t.getWidth() / numMacros;
    for (int i = 0; i < numMacros; ++i)
    {
        auto c = t.removeFromLeft (w);
        selectors[i]->setBounds (c.removeFromBottom (28).reduced (14, 0));
        c.removeFromBottom (4);
        knobs[i]->setBounds (c);
    }
    auto b = bottom.reduced (14).withTrimmedTop (24);
    auto row = b.removeFromTop (32);
    name.setBounds (row.removeFromLeft (200));
    row.removeFromLeft (12);
    enabled.setBounds (row.removeFromLeft (110));
    learn->setBounds (row.removeFromLeft (170));
    row.removeFromLeft (6);
    unlearn->setBounds (row.removeFromLeft (60));
    row.removeFromLeft (12);
    cc->setBounds (row.removeFromLeft (200));
    add->setBounds (row.removeFromRight (130));
    b.removeFromTop (30);
    view.setBounds (b);
    list.setSize (b.getWidth() - view.getScrollBarThickness(), jmax (10, rows.size() * 40));
    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * 40, list.getWidth(), 40);
}

void MacrosPage::paint (Graphics& g)
{
    drawPanel (g, top);
    drawPanel (g, bottom, "ASSIGNMENTS");
    auto h = view.getBounds().withHeight (20).translated (0, -22).withTrimmedRight (view.getScrollBarThickness());
    g.setFont (font (12));
    g.setColour (col::dim);
    if (rows.isEmpty())
    {
        g.setFont (font (14));
        g.drawText ("This macro has no assignments. Add one to make it do something.", view.getBounds().withHeight (60),
                    Justification::centred);
        return;
    }
    h.removeFromLeft (72);
    g.drawText ("Target", h.removeFromLeft (240), Justification::centredLeft);
    h.removeFromRight (90);
    g.drawText ("Group", h.removeFromRight (100), Justification::centredLeft);
    h.removeFromRight (10 + 94);
    g.drawText ("Curve", h.removeFromRight (116), Justification::centredLeft);
    h.removeFromRight (10);
    g.drawText ("Scale", h.removeFromRight (140), Justification::centredLeft);
    g.drawText ("Range (min - max)", h, Justification::centredLeft);
}
} // namespace ui
