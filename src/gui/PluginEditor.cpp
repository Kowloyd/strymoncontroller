#include "PluginEditor.h"
using namespace juce;

DualControlEditor::DualControlEditor (DualControlProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    state = proc.core.uiState();
    auto* overview = new ui::OverviewPage (p);
    overview->goTo = [this] (int i)
    {
        showPage (i);
    };
    pages.add (overview);
    pages.add (new ui::DevicePage (p, sdc::DeviceId::timeline));
    pages.add (new ui::DevicePage (p, sdc::DeviceId::bigsky));
    pages.add (new ui::ScenesPage (p));
    pages.add (new ui::MorphPage (p));
    pages.add (new ui::MacrosPage (p));
    pages.add (new ui::LibraryPage (p));
    pages.add (new ui::MidiPage (p));
    static constexpr const char* names[]{ "OVERVIEW", "TIMELINE", "BIGSKY",  "SCENES",
                                          "MORPH",    "MACROS",   "LIBRARY", "MIDI SETTINGS" };
    for (int i = 0; i < pages.size(); ++i)
    {
        addChildComponent (pages[i]);
        auto* b = nav.add (new TextButton (names[i]));
        b->setClickingTogglesState (false);
        b->onClick = [this, i]
        {
            showPage (i);
        };
        addAndMakeVisible (b);
    }
    setResizable (true, true);
    setResizeLimits (1100, 760, 4000, 3000);
    const auto size = p.editorSize;
    setSize (size.x, size.y);
    sendLookAndFeelChange(); // slider text boxes were created before the look was known
    showPage (0);
    startTimerHz (30);
}

DualControlEditor::~DualControlEditor()
{
    stopTimer();
    pages.clear();
    setLookAndFeel (nullptr);
}

void DualControlEditor::showPage (int n)
{
    current = jlimit (0, pages.size() - 1, n);
    for (int i = 0; i < pages.size(); ++i)
    {
        pages[i]->setVisible (i == current);
        nav[i]->setToggleState (i == current, dontSendNotification);
    }
    pages[current]->shown();
    pages[current]->refresh (state);
    repaint();
}

void DualControlEditor::timerCallback()
{
    state = proc.core.uiState();
    pages[current]->refresh (state);
    repaint (0, 0, getWidth(), 48);
}

void DualControlEditor::paint (Graphics& g)
{
    g.fillAll (ui::col::bg);
    auto h = getLocalBounds().removeFromTop (48).reduced (16, 0);
    g.setColour (ui::col::text);
    g.setFont (ui::font (17, true));
    g.drawText ("STRYMON DUAL CONTROL", h.removeFromLeft (240), Justification::centredLeft);
    const auto chip = [&] (const String& name, const String& value, Colour c)
    {
        auto r = h.removeFromRight (172).reduced (4, 11).toFloat();
        g.setColour (ui::col::panel);
        g.fillRoundedRectangle (r, 6);
        g.setColour (c);
        g.fillEllipse (r.removeFromLeft (20).withSizeKeepingCentre (8, 8));
        g.setFont (ui::font (12, true));
        g.setColour (ui::col::text);
        g.drawText (name, r.removeFromLeft (62), Justification::centredLeft);
        g.setFont (ui::font (12));
        g.setColour (ui::col::dim);
        g.drawText (value, r, Justification::centredLeft);
    };
    chip ("Clock", state.bpm > 0 ? String (state.bpm, 1) + " BPM" : "off", state.bpm > 0 ? ui::col::synced : ui::col::unknown);
    for (int i = 1; i >= 0; --i)
    {
        const auto& d = state.device[i];
        chip (i == 0 ? "TimeLine" : "BigSky",
              d.simulated ? "SIMULATED"
              : ! d.ready ? "no output"
              : d.hearing ? "receiving"
                          : "output open",
              d.simulated ? ui::col::pending
              : d.ready   ? ui::col::synced
                          : ui::col::error);
    }
    const auto warning = state.ambiguousRouting               ? String ("Both pedals share a port and channel")
                         : proc.midi.lastError().isNotEmpty() ? proc.midi.lastError()
                                                              : proc.libraryStatus();
    if (warning.isNotEmpty())
    {
        g.setColour (ui::col::error);
        g.setFont (ui::font (12));
        g.drawFittedText (warning, h.reduced (8, 0), Justification::centred, 2);
    }
}

void DualControlEditor::resized()
{
    proc.editorSize = { getWidth(), getHeight() };
    auto r = getLocalBounds().withTrimmedTop (48).reduced (12, 0);
    auto n = r.removeFromTop (34);
    const int w = n.getWidth() / nav.size();
    for (auto* b : nav)
        b->setBounds (n.removeFromLeft (w).reduced (2, 2));
    r.removeFromTop (8);
    r.removeFromBottom (12);
    for (auto* p : pages)
        p->setBounds (r);
}
