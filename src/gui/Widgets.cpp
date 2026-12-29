#include "Widgets.h"

namespace ui
{
using namespace juce;

Font font (float size, bool bold) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }

Look::Look()
{
    setColour (ResizableWindow::backgroundColourId, col::bg);
    setColour (Label::textColourId, col::text);
    setColour (TextButton::buttonColourId, col::panelHi);
    setColour (TextButton::buttonOnColourId, col::accent);
    setColour (TextButton::textColourOffId, col::text);
    setColour (TextButton::textColourOnId, col::bg);
    setColour (ComboBox::backgroundColourId, col::panelHi);
    setColour (ComboBox::textColourId, col::text);
    setColour (ComboBox::outlineColourId, col::line);
    setColour (ComboBox::arrowColourId, col::dim);
    setColour (PopupMenu::backgroundColourId, col::panelHi);
    setColour (PopupMenu::textColourId, col::text);
    setColour (PopupMenu::highlightedBackgroundColourId, col::line);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (TextEditor::backgroundColourId, col::bg);
    setColour (TextEditor::textColourId, col::text);
    setColour (TextEditor::outlineColourId, col::line);
    setColour (TextEditor::focusedOutlineColourId, col::accent);
    setColour (TextEditor::highlightColourId, col::line);
    setColour (ListBox::backgroundColourId, col::bg);
    setColour (ListBox::outlineColourId, col::line);
    setColour (ListBox::textColourId, col::text);
    setColour (ToggleButton::textColourId, col::text);
    setColour (ToggleButton::tickColourId, col::accent);
    setColour (Slider::textBoxTextColourId, col::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::rotarySliderFillColourId, col::accent);
    setColour (Slider::trackColourId, col::accent);
    setColour (ScrollBar::thumbColourId, col::line);
    setColour (TooltipWindow::backgroundColourId, col::panelHi);
    setColour (TooltipWindow::textColourId, col::text);
    setColour (TooltipWindow::outlineColourId, col::line);
    setColour (AlertWindow::backgroundColourId, col::panel);
    setColour (AlertWindow::textColourId, col::text);
    setColour (AlertWindow::outlineColourId, col::line);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto r = Rectangle<float> (float (x), float (y), float (w), float (h)).reduced (3);
    const float d = jmin (r.getWidth(), r.getHeight()), rad = d / 2 - 2;
    const auto c = r.getCentre();
    const float a = a0 + pos * (a1 - a0);
    const auto on = s.isEnabled() ? s.findColour (Slider::rotarySliderFillColourId) : col::unknown;
    Path track;
    track.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true);
    g.setColour (col::bg);
    g.strokePath (track, PathStrokeType (4, PathStrokeType::curved, PathStrokeType::rounded));
    Path val;
    val.addCentredArc (c.x, c.y, rad, rad, 0, a0, a, true);
    g.setColour (on);
    g.strokePath (val, PathStrokeType (4, PathStrokeType::curved, PathStrokeType::rounded));
    const float k = rad - 6;
    const auto body = Rectangle<float> (k * 2, k * 2).withCentre (c);
    g.setGradientFill (ColourGradient (col::line.brighter (0.12f), c.x, body.getY(), col::panel, c.x, body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (body, 1);
    Path tick;
    tick.addRoundedRectangle (-1.5f, -k + 3, 3, jmax (5.0f, k * 0.42f), 1.5f);
    g.setColour (s.hasKeyboardFocus (true) ? Colours::white : col::text);
    g.fillPath (tick, AffineTransform::rotation (a).translated (c));
}

void Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float lo, float hi, Slider::SliderStyle,
                             Slider& s)
{
    const float cy = float (y) + float (h) / 2;
    const Rectangle<float> tr (float (x), cy - 3, float (w), 6);
    g.setColour (col::bg);
    g.fillRoundedRectangle (tr, 3);
    const auto thumb = [&] (float px)
    {
        g.setColour (col::text);
        g.fillRoundedRectangle (Rectangle<float> (10, 22).withCentre ({ px, cy }), 3);
    };
    g.setColour (s.findColour (Slider::trackColourId));
    if (s.isTwoValue())
    {
        g.fillRect (Rectangle<float>::leftTopRightBottom (lo, cy - 3, hi, cy + 3));
        thumb (lo);
        thumb (hi);
        return;
    }
    g.fillRoundedRectangle (tr.withRight (jmax (tr.getX(), pos)), 3);
    thumb (pos);
}

void Look::drawButtonBackground (Graphics& g, Button& b, const Colour& c, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? c.darker (0.25f) : over ? c.brighter (0.12f) : c);
    g.fillRoundedRectangle (r, 5);
    g.setColour (b.hasKeyboardFocus (true) ? col::text : col::line);
    g.drawRoundedRectangle (r, 5, 1);
}

void Look::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    const float h = float (b.getHeight());
    const Rectangle<float> t (1, h / 2 - 9, 34, 18);
    const bool on = b.getToggleState();
    g.setColour (on ? b.findColour (ToggleButton::tickColourId) : col::bg);
    g.fillRoundedRectangle (t, 9);
    g.setColour (over || b.hasKeyboardFocus (true) ? col::text : col::line);
    g.drawRoundedRectangle (t, 9, 1);
    g.setColour (on ? col::bg : col::dim);
    g.fillEllipse (Rectangle<float> (12, 12).withCentre ({ on ? t.getRight() - 9 : t.getX() + 9, t.getCentreY() }));
    g.setColour (col::text);
    g.setFont (font (13));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (42), Justification::centredLeft, 1);
}

void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& c)
{
    const auto r = Rectangle<float> (0, 0, float (w), float (h)).reduced (0.5f);
    g.setColour (c.findColour (ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 5);
    g.setColour (c.hasKeyboardFocus (true) ? col::text : col::line);
    g.drawRoundedRectangle (r, 5, 1);
    Path p;
    p.addTriangle (float (w) - 16, float (h) / 2 - 2, float (w) - 8, float (h) / 2 - 2, float (w) - 12, float (h) / 2 + 3);
    g.setColour (col::dim);
    g.fillPath (p);
}

void Look::positionComboBoxText (ComboBox& c, Label& l)
{
    l.setBounds (4, 1, c.getWidth() - 22, c.getHeight() - 2);
    l.setFont (font (13));
}

void drawPanel (Graphics& g, Rectangle<int> r, const String& title, Colour c)
{
    if (r.isEmpty())
        return;
    const auto f = r.toFloat().reduced (0.5f);
    g.setGradientFill (ColourGradient (col::panel.brighter (0.03f), 0, f.getY(), col::panel, 0, f.getY() + 60, false));
    g.fillRoundedRectangle (f, 8);
    g.setColour (col::line.withAlpha (0.7f));
    g.drawRoundedRectangle (f, 8, 1);
    if (title.isNotEmpty())
    {
        g.setColour (c);
        g.setFont (font (13, true));
        g.drawText (title, r.reduced (14, 0).removeFromTop (34), Justification::centredLeft);
    }
}

ParamControl::ParamControl (DualControlProcessor& p, sdc::DeviceId d, int n)
    : proc (p), device (d), number (n), parameter (p.core.spec (d).parameters[size_t (n)])
{
    auto& hp = proc.hostParameter (proc.core.hostIndex (d, n));
    const auto c = deviceColour (d);
    const auto name = utf (parameter.name);
    setTitle (name);
    setTooltip (name + "  (CC " + String (parameter.cc) + ")" + (parameter.note.empty() ? "" : "\n" + utf (parameter.note)));
    if (parameter.type == sdc::ParamType::boolean)
    {
        toggle = std::make_unique<ToggleButton> (name);
        toggle->setColour (ToggleButton::tickColourId, c);
        addAndMakeVisible (*toggle);
        toggleAttachment = std::make_unique<ButtonParameterAttachment> (hp, *toggle);
        toggle->addMouseListener (this, false);
    }
    else if (! parameter.labels.empty() && parameter.interpolation == sdc::Interpolation::step)
    {
        combo = std::make_unique<ComboBox>();
        for (int v = parameter.min; v <= parameter.max; ++v)
            combo->addItem (utf (parameter.display (v)), v - parameter.min + 1);
        combo->setTitle (name);
        addAndMakeVisible (*combo);
        comboAttachment = std::make_unique<ComboBoxParameterAttachment> (hp, *combo);
    }
    else
    {
        slider = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox);
        slider->setColour (Slider::rotarySliderFillColourId, c);
        slider->setTitle (name);
        slider->setWantsKeyboardFocus (true);
        addAndMakeVisible (*slider);
        sliderAttachment = std::make_unique<SliderParameterAttachment> (hp, *slider);
        slider->onDragEnd = [this]
        {
            touched();
        };
        slider->onValueChange = [this]
        {
            repaint();
        };
    }
}

/** A control whose hardware value is unknown is sent even when it was released at its old position. */
void ParamControl::touched()
{
    if (state.value)
        return;
    const auto& hp = proc.hostParameter (proc.core.hostIndex (device, number));
    proc.core.sendCurrent (device, number, roundToInt (hp.convertFrom0to1 (hp.getValue())));
}

void ParamControl::mouseUp (const MouseEvent& e)
{
    if (toggle && e.eventComponent == toggle.get())
        touched();
}

void ParamControl::update (const sdc::ParameterState& s)
{
    if (s.value != state.value || s.sync != state.sync)
    {
        state = s;
        if (combo)
            combo->setAlpha (s.value ? 1.0f : 0.55f);
        if (toggle)
            toggle->setAlpha (s.value ? 1.0f : 0.6f);
        repaint();
    }
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (slider)
        slider->setBounds (r.withTrimmedTop (18).withTrimmedBottom (18));
    else if (combo)
        combo->setBounds (r.withSizeKeepingCentre (r.getWidth() - 8, 28));
    else
        toggle->setBounds (r.withSizeKeepingCentre (r.getWidth() - 16, 28).translated (6, 0));
}

void ParamControl::paint (Graphics& g)
{
    auto r = getLocalBounds();
    const auto dot = [&] (Point<float> c)
    {
        g.setColour (syncColour (state.sync));
        const auto e = Rectangle<float> (7, 7).withCentre (c);
        if (state.sync == sdc::SyncState::unknown)
            g.drawEllipse (e, 1.3f);
        else
            g.fillEllipse (e);
    };
    if (toggle)
    {
        dot ({ 5, float (r.getCentreY()) });
        return;
    }
    const int top = slider ? 0 : r.getCentreY() - 32;
    g.setFont (font (12));
    g.setColour (col::dim);
    const auto name = utf (parameter.name);
    const auto nameRow = r.withY (top).withHeight (18);
    const float half = jmin (GlyphArrangement::getStringWidth (font (12), name) / 2, float (r.getWidth()) / 2 - 12);
    g.drawFittedText (name, nameRow.reduced (10, 0), Justification::centred, 1);
    dot ({ float (r.getCentreX()) - half - 8, float (top) + 9 });
    if (slider)
    {
        const auto& hp = proc.hostParameter (proc.core.hostIndex (device, number));
        g.setColour (state.value ? col::text : col::unknown);
        g.setFont (font (13, state.value.has_value()));
        g.drawText (state.value ? utf (parameter.display (roundToInt (hp.convertFrom0to1 (hp.getValue())))) : String ("?"),
                    r.removeFromBottom (18), Justification::centred);
    }
}

HostKnob::HostKnob (DualControlProcessor& p, const std::string& id, Colour c)
    : slider (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox),
      attachment (p.hostParameter (p.core.hostIndex (id)), slider)
{
    slider.setColour (Slider::rotarySliderFillColourId, c);
    addAndMakeVisible (slider);
    slider.onValueChange = [this]
    {
        repaint();
    };
}

void HostKnob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (18).withTrimmedBottom (18)); }

void HostKnob::paint (Graphics& g)
{
    auto r = getLocalBounds();
    g.setFont (font (12, true));
    g.setColour (col::dim);
    g.drawFittedText (title, r.removeFromTop (18), Justification::centred, 1);
    g.setColour (col::text);
    g.setFont (font (13));
    g.drawText (String (roundToInt (slider.getValue() * 100)) + " %", r.removeFromBottom (18), Justification::centred);
}

TextButton& Page::button (const String& t, std::function<void()> f, const String& tip)
{
    auto* b = new TextButton (t);
    b->onClick = std::move (f);
    b->setTooltip (tip);
    owned.add (b);
    addAndMakeVisible (b);
    return *b;
}

Label& Page::label (const String& t, float size, Colour c)
{
    auto* l = new Label ({}, t);
    l->setFont (font (size));
    l->setColour (Label::textColourId, c);
    l->setBorderSize ({});
    l->setMinimumHorizontalScale (0.85f);
    owned.add (l);
    addAndMakeVisible (l);
    return *l;
}

void styleEditor (TextEditor& e, const String& p)
{
    e.setFont (font (14));
    e.setTextToShowWhenEmpty (p, col::unknown);
    e.setIndents (8, 7);
    e.setTitle (p);
}

void confirm (Component& c, const String& title, const String& text, const String& action, std::function<void()> f)
{
    AlertWindow::showAsync (MessageBoxOptions()
                                .withIconType (MessageBoxIconType::WarningIcon)
                                .withTitle (title)
                                .withMessage (text)
                                .withButton (action)
                                .withButton ("Cancel")
                                .withAssociatedComponent (&c),
                            [f = std::move (f)] (int r)
                            {
                                if (r == 1)
                                    f();
                            });
}

void notify (Component& c, const String& title, const String& text)
{
    AlertWindow::showAsync (MessageBoxOptions()
                                .withIconType (MessageBoxIconType::InfoIcon)
                                .withTitle (title)
                                .withMessage (text)
                                .withButton ("OK")
                                .withAssociatedComponent (&c),
                            nullptr);
}

void saveTextFile (std::unique_ptr<FileChooser>& ch, const String& title, const String& name, const MemoryBlock& data)
{
    ch = std::make_unique<FileChooser> (title, File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (name),
                                        "*" + File::createFileWithoutCheckingPath (name).getFileExtension());
    ch->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles |
                         FileBrowserComponent::warnAboutOverwriting,
                     [data] (const FileChooser& c)
                     {
                         if (const auto f = c.getResult(); f != File() && ! f.replaceWithData (data.getData(), data.getSize()))
                             AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Not saved",
                                                               "The file could not be written:\n" + f.getFullPathName());
                     });
}

void openTextFile (std::unique_ptr<FileChooser>& ch, const String& title, const String& pattern,
                   std::function<void (std::string)> f)
{
    ch = std::make_unique<FileChooser> (title, File::getSpecialLocation (File::userDocumentsDirectory), pattern);
    ch->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                     [f = std::move (f)] (const FileChooser& c)
                     {
                         if (const auto x = c.getResult(); x.existsAsFile() && x.getSize() < 64 * 1024 * 1024)
                             f (x.loadFileAsString().toStdString());
                     });
}
} // namespace ui
