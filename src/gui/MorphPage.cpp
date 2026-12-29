#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;

Point<float> CurveEditor::toScreen (double x, double y) const
{
    const auto r = getLocalBounds().toFloat().reduced (10);
    return { r.getX() + float (x) * r.getWidth(), r.getBottom() - float (y) * r.getHeight() };
}

int CurveEditor::hit (Point<float> p) const
{
    for (size_t i = 0; i < curve.points.size(); ++i)
        if (toScreen (curve.points[i].first, curve.points[i].second).getDistanceFrom (p) < 10)
            return int (i);
    return -1;
}

void CurveEditor::paint (Graphics& g)
{
    g.setColour (col::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
    g.setColour (col::line.withAlpha (0.5f));
    for (int i = 0; i <= 4; ++i)
    {
        const auto a = toScreen (i / 4.0, 0), b = toScreen (i / 4.0, 1), c = toScreen (0, i / 4.0), d = toScreen (1, i / 4.0);
        g.drawLine ({ a, b }, 1);
        g.drawLine ({ c, d }, 1);
    }
    Path p;
    for (int i = 0; i <= 200; ++i)
    {
        const auto q = toScreen (i / 200.0, curve (i / 200.0));
        i == 0 ? p.startNewSubPath (q) : p.lineTo (q);
    }
    g.setColour (colour);
    g.strokePath (p, PathStrokeType (2.5f));
    if (curve.type == CurveType::custom)
        for (auto& [x, y] : curve.points)
            g.fillEllipse (Rectangle<float> (10, 10).withCentre (toScreen (x, y)));
    if (marker >= 0)
    {
        g.setColour (col::text);
        g.fillEllipse (Rectangle<float> (9, 9).withCentre (toScreen (marker, curve (marker))));
    }
}

void CurveEditor::mouseDown (const MouseEvent& e)
{
    if (curve.type != CurveType::custom)
        return;
    dragged = hit (e.position);
    if (dragged >= 0 || curve.points.size() >= 32)
        return;
    const auto r = getLocalBounds().toFloat().reduced (10);
    const double x = jlimit (0.0, 1.0, double ((e.position.x - r.getX()) / r.getWidth())),
                 y = jlimit (0.0, 1.0, double ((r.getBottom() - e.position.y) / r.getHeight()));
    const auto it = std::lower_bound (curve.points.begin(), curve.points.end(), std::pair (x, y));
    dragged = int (it - curve.points.begin());
    curve.points.insert (it, { x, y });
    repaint();
    if (onChange)
        onChange (curve);
}

void CurveEditor::mouseDrag (const MouseEvent& e)
{
    if (dragged < 0 || size_t (dragged) >= curve.points.size())
        return;
    const auto r = getLocalBounds().toFloat().reduced (10);
    const double lo = dragged > 0 ? curve.points[size_t (dragged - 1)].first + 0.001 : 0,
                 hi = size_t (dragged) + 1 < curve.points.size() ? curve.points[size_t (dragged + 1)].first - 0.001 : 1;
    curve.points[size_t (dragged)] = { std::clamp (double ((e.position.x - r.getX()) / r.getWidth()), std::min (lo, hi),
                                                   std::max (lo, hi)),
                                       jlimit (0.0, 1.0, double ((r.getBottom() - e.position.y) / r.getHeight())) };
    repaint();
    if (onChange)
        onChange (curve);
}

void CurveEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (const int i = hit (e.position); i >= 0 && curve.type == CurveType::custom)
    {
        curve.points.erase (curve.points.begin() + i);
        dragged = -1;
        repaint();
        if (onChange)
            onChange (curve);
    }
}

MorphPage::MorphPage (DualControlProcessor& p)
    : Page (p), morph (Slider::LinearHorizontal, Slider::NoTextBox),
      attachment (p.hostParameter (p.core.hostIndex ("morph_position")), morph)
{
    addAndMakeVisible (morph);
    addAndMakeVisible (curveEditor);
    morph.setTitle ("Morph position");
    const auto fromScene = [this] (bool side)
    {
        return [this, side]
        {
            PopupMenu m;
            const auto s = core.scenes();
            for (int i = 0; i < int (s.size()); ++i)
                if (s[size_t (i)])
                    m.addItem (i + 1, String (i + 1) + "   " + utf (s[size_t (i)]->name));
            if (m.getNumItems() == 0)
                m.addItem (-1, "No scenes stored yet", false);
            m.setLookAndFeel (&getLookAndFeel());
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (side ? sceneB : sceneA),
                             [safe = SafePointer (this), side] (int r)
                             {
                                 if (safe && r > 0)
                                 {
                                     safe->core.morphFromScene (side, r - 1);
                                     safe->reload();
                                 }
                             });
        };
    };
    captureA = &button ("Capture current state",
                        [this]
                        {
                            core.captureMorph (false);
                            reload();
                        });
    sceneA = &button ("Use a scene...", fromScene (false));
    captureB = &button ("Capture current state",
                        [this]
                        {
                            core.captureMorph (true);
                            reload();
                        });
    sceneB = &button ("Use a scene...", fromScene (true));
    l1 = &label ("Curve applies to");
    l2 = &label ("Shape");
    l3 = &label ("On/off and list parameters");
    l4 = &label ("Smoothing");
    l5 = &label ("MIDI updates per second");
    for (int i = 0; i < 5; ++i)
        curveType.addItem (curveNames[i], i + 1);
    for (int i = 0; i < 4; ++i)
        discrete.addItem (discretePolicyNames[i], i + 1);
    for (auto* c : { &curveType, &discrete, &target })
        addAndMakeVisible (c);
    target.addItem ("All parameters", 1);
    for (size_t i = 0; i < core.hostParams().size(); ++i)
        if (const auto* s = core.hostParams()[i].spec; s && s->interpolation == Interpolation::linear && ! s->transient)
            target.addItem (utf (core.hostParams()[i].name), int (i) + 10);
    target.setSelectedId (1, dontSendNotification);
    target.onChange = [this]
    {
        reload();
    };
    const auto store = [this] (const Curve& c)
    {
        const int t = target.getSelectedId();
        core.editMorph (
            [&] (MorphConfig& m)
            {
                if (t < 10)
                    m.curve = c;
                else
                    m.parameterCurves[core.hostParams()[size_t (t - 10)].id] = c;
            });
    };
    curveEditor.onChange = store;
    curveType.onChange = [this, store]
    {
        auto c = curveEditor.curve;
        c.type = CurveType (curveType.getSelectedId() - 1);
        if (c.type == CurveType::custom && c.points.empty())
            c.points = { { 0, 0 }, { 0.5, 0.5 }, { 1, 1 } };
        store (c);
        reload();
    };
    resetCurve = &button ("Use the common curve",
                          [this]
                          {
                              const int t = target.getSelectedId();
                              if (t >= 10)
                                  core.editMorph ([&] (MorphConfig& m)
                                                  { m.parameterCurves.erase (core.hostParams()[size_t (t - 10)].id); });
                              reload();
                          });
    discrete.onChange = [this]
    {
        core.editMorph ([this] (MorphConfig& m) { m.discrete = DiscretePolicy (discrete.getSelectedId() - 1); });
    };
    for (auto* s : { &smoothing, &rate })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::TextBoxRight, false, 64, 24);
        addAndMakeVisible (s);
    }
    smoothing.setRange (0, 2000, 10);
    smoothing.setTextValueSuffix (" ms");
    smoothing.setSkewFactorFromMidPoint (300);
    rate.setRange (1, 100, 1);
    smoothing.onValueChange = [this]
    {
        core.editMorph ([this] (MorphConfig& m) { m.smoothingMs = smoothing.getValue(); });
    };
    rate.onValueChange = [this]
    {
        core.editMorph ([this] (MorphConfig& m) { m.updateHz = rate.getValue(); });
    };
    addAndMakeVisible (presets);
    presets.onClick = [this]
    {
        core.editMorph ([this] (MorphConfig& m) { m.switchPresets = presets.getToggleState(); });
    };
    presets.setTooltip ("Sends Bank Select, Program Change, waits for the settling time and then sends the parameters. The pedal "
                        "decides whether this is audible as a gap.");
}

void MorphPage::reload()
{
    config = core.morphConfig();
    const int t = target.getSelectedId();
    const auto it = t >= 10 ? config.parameterCurves.find (core.hostParams()[size_t (t - 10)].id) : config.parameterCurves.end();
    curveEditor.curve = it != config.parameterCurves.end() ? it->second : config.curve;
    resetCurve->setEnabled (it != config.parameterCurves.end());
    curveType.setSelectedId (int (curveEditor.curve.type) + 1, dontSendNotification);
    discrete.setSelectedId (int (config.discrete) + 1, dontSendNotification);
    smoothing.setValue (config.smoothingMs, dontSendNotification);
    rate.setValue (config.updateHz, dontSendNotification);
    presets.setToggleState (config.switchPresets, dontSendNotification);
    repaint();
    curveEditor.repaint();
}

void MorphPage::refresh (const UiState& s)
{
    if (std::abs (position - s.morphPosition) > 1e-6)
    {
        position = s.morphPosition;
        curveEditor.marker = position;
        curveEditor.repaint();
        repaint (middle);
    }
}

void MorphPage::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (190);
    a = top.removeFromLeft ((top.getWidth() - 10) / 2);
    top.removeFromLeft (10);
    b = top;
    r.removeFromTop (10);
    middle = r.removeFromTop (100);
    r.removeFromTop (10);
    settings = r.removeFromRight (r.getWidth() * 42 / 100);
    r.removeFromRight (10);
    curveArea = r;
    const auto buttons = [] (Rectangle<int> p, TextButton& x, TextButton& y)
    {
        auto q = p.reduced (14).removeFromBottom (34);
        x.setBounds (q.removeFromLeft (q.getWidth() / 2).withTrimmedRight (4));
        y.setBounds (q);
    };
    buttons (a, *captureA, *sceneA);
    buttons (b, *captureB, *sceneB);
    morph.setBounds (middle.reduced (60, 14).withTrimmedTop (26));
    auto c = curveArea.reduced (14).withTrimmedTop (24);
    auto row = c.removeFromTop (28);
    l1->setBounds (row.removeFromLeft (100));
    target.setBounds (row.removeFromLeft (190));
    row.removeFromLeft (10);
    l2->setBounds (row.removeFromLeft (44));
    curveType.setBounds (row.removeFromLeft (120));
    c.removeFromTop (8);
    resetCurve->setBounds (c.removeFromBottom (30).removeFromLeft (180));
    c.removeFromBottom (8);
    curveEditor.setBounds (c);
    auto s = settings.reduced (14).withTrimmedTop (24);
    const auto line = [&] (Component& l, Component& x)
    {
        auto q = s.removeFromTop (32);
        l.setBounds (q.removeFromLeft (170));
        x.setBounds (q.reduced (0, 2));
        s.removeFromTop (8);
    };
    line (*l3, discrete);
    line (*l4, smoothing);
    line (*l5, rate);
    presets.setBounds (s.removeFromTop (30));
}

void MorphPage::paint (Graphics& g)
{
    const auto side = [&] (Rectangle<int> r, const char* n, const std::string& name, const MorphState& m)
    {
        drawPanel (g, r);
        auto q = r.reduced (16);
        g.setColour (col::accent);
        g.setFont (font (30, true));
        g.drawText (n, q.removeFromLeft (38).removeFromTop (38), Justification::topLeft);
        g.setColour (m.empty() ? col::unknown : col::text);
        g.setFont (font (18));
        g.drawFittedText (m.empty() ? String ("Empty") : utf (name), q.removeFromTop (30), Justification::centredLeft, 1);
        g.setFont (font (13));
        g.setColour (col::dim);
        for (auto d : allDevices)
        {
            const auto i = index (d);
            g.drawText (utf (core.spec (d).name) + ":  " +
                            (m.presets[i] ? utf (core.spec (d).slotName (*m.presets[i])) + ",  " : String()) +
                            String (int (m.params[i].size())) + " parameters",
                        q.removeFromTop (22), Justification::centredLeft);
        }
    };
    side (a, "A", config.nameA, config.a);
    side (b, "B", config.nameB, config.b);
    drawPanel (g, middle);
    g.setFont (font (22, true));
    g.setColour (col::accent);
    auto m = middle.reduced (22, 0).withTrimmedTop (26);
    g.drawText ("A", m, Justification::centredLeft);
    g.drawText ("B", m, Justification::centredRight);
    g.setFont (font (18, true));
    g.setColour (col::text);
    g.drawText (String (roundToInt (position * 100)) + " %", middle.withHeight (36), Justification::centred);
    drawPanel (g, curveArea, "INTERPOLATION");
    drawPanel (g, settings, "TRANSITION");
    g.setColour (col::dim);
    g.setFont (font (13));
    g.drawFittedText (config.ready()
                          ? "Only parameters stored in both A and B are morphed. Machine types are switched, never interpolated."
                          : "Capture or choose a scene for both A and B. Morphing sends nothing until both are set.",
                      settings.reduced (14).withTrimmedTop (190), Justification::topLeft, 4);
}
} // namespace ui
