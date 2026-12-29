#pragma once
#include "Widgets.h"

namespace ui
{
class OverviewPage final : public Page
{
public:
    explicit OverviewPage (DualControlProcessor&);
    void refresh (const sdc::UiState&) override;
    void resized () override;
    void paint (juce::Graphics&) override;
    std::function<void (int)> goTo;

private:
    struct Card
    {
        std::vector<std::unique_ptr<ParamControl>> controls;
        juce::TextButton *open, *prev, *next, *engage;
        juce::Rectangle<int> area;
    };

    Card cards[2];
    juce::OwnedArray<HostKnob> macros;
    juce::Slider morph;
    juce::SliderParameterAttachment morphAttachment;
    juce::Rectangle<int> macroArea, statusArea;
    sdc::UiState state;
    juce::String names[2], sceneName, morphNames;
    int ticks = 0;
};

class DevicePage final : public Page
{
public:
    DevicePage (DualControlProcessor&, sdc::DeviceId);
    void refresh (const sdc::UiState&) override;
    void resized () override;
    void paint (juce::Graphics&) override;

private:
    void chooseSlot ();
    void rebuildMachineControls ();
    sdc::DeviceId device;
    const sdc::DeviceSpec& spec;
    sdc::UiState state;
    bool declareMode = false;
    std::vector<std::unique_ptr<ParamControl>> controls; // one per parameter except the machine selector
    juce::OwnedArray<juce::TextButton> machines, commands;
    juce::OwnedArray<juce::TextButton> looper;
    juce::TextButton *slotButton, *declareButton;
    juce::Rectangle<int> machineArea, knobArea, commonArea, specificArea, performArea, looperArea;
    std::optional<int> shownMachine;
    juce::String slotLabel;
};

class ScenesPage final : public Page
{
public:
    explicit ScenesPage (DualControlProcessor&);
    void refresh (const sdc::UiState&) override;

    void shown () override { reload(); }

    void resized () override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void reload ();
    void select (int);
    int cellAt (juce::Point<int>) const;
    juce::Rectangle<int> cell (int) const;
    std::vector<std::optional<sdc::Scene>> scenes;
    int selected = 0, active = -1, ticks = 0, copySource = -1;
    juce::Rectangle<int> grid, side;
    juce::TextEditor name, category, description, filter;
    juce::ToggleButton routing{ "Recall MIDI routing too" };
    juce::ComboBox colour;
    juce::TextButton *recall, *store, *copy, *paste, *clear, *exportB, *importB;
    juce::Label* info;
    std::unique_ptr<juce::FileChooser> chooser;
};

class CurveEditor final : public juce::Component
{
public:
    sdc::Curve curve;
    juce::Colour colour = col::accent;
    std::function<void (const sdc::Curve&)> onChange;
    double marker = -1;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Point<float> toScreen (double, double) const;
    int hit (juce::Point<float>) const;
    int dragged = -1;
};

class MorphPage final : public Page
{
public:
    explicit MorphPage (DualControlProcessor&);
    void refresh (const sdc::UiState&) override;

    void shown () override { reload(); }

    void resized () override;
    void paint (juce::Graphics&) override;

private:
    void reload ();
    sdc::MorphConfig config;
    double position = 0;
    juce::Rectangle<int> a, b, middle, settings, curveArea;
    juce::Slider morph;
    juce::SliderParameterAttachment attachment;
    CurveEditor curveEditor;
    juce::ComboBox curveType, discrete, target;
    juce::Slider smoothing, rate;
    juce::ToggleButton presets{ "Switch presets at 50 %" };
    juce::TextButton *captureA, *captureB, *sceneA, *sceneB, *resetCurve;
    juce::Label *l1, *l2, *l3, *l4, *l5;
};

class MacrosPage final : public Page
{
public:
    explicit MacrosPage (DualControlProcessor&);
    void refresh (const sdc::UiState&) override;

    void shown () override { reload(); }

    void resized () override;
    void paint (juce::Graphics&) override;

private:
    struct Row final : juce::Component
    {
        Row (MacrosPage&, int);
        void resized () override;
        void load (const sdc::MacroAssignment&);
        MacrosPage& owner;
        int number;
        juce::ComboBox target, curve;
        juce::Slider range, scale;
        juce::ToggleButton invert, enabled;
        juce::TextEditor group;
        juce::TextButton remove{ "Remove" }, shape{ "..." };
    };

    void reload ();
    void select (int);
    void edit (std::function<void (sdc::Macro&)>);
    std::array<sdc::Macro, sdc::numMacros> macros;
    int current = 0, learning = -1;
    juce::OwnedArray<HostKnob> knobs;
    juce::OwnedArray<juce::TextButton> selectors;
    juce::OwnedArray<Row> rows;
    juce::TextEditor name;
    juce::ToggleButton enabled{ "Enabled" };
    juce::TextButton *learn, *unlearn, *add;
    juce::Label* cc;
    juce::Viewport view;
    juce::Component list;
    juce::Rectangle<int> top, bottom;
};

class LibraryPage final : public Page, private juce::ListBoxModel
{
public:
    explicit LibraryPage (DualControlProcessor&);
    void refresh (const sdc::UiState&) override;

    void shown () override { reload(); }

    void resized () override;
    void paint (juce::Graphics&) override;

private:
    enum Tab
    {
        timelineSlots,
        bigskySlots,
        pluginPresets,
        dumps
    };

    int getNumRows () override { return int (items.size()); }

    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override;
    void setTab (Tab);
    void reload ();
    void loadEditor ();
    void storeEditor ();
    void activate ();
    int item () const;

    sdc::DeviceId device () const { return tab == bigskySlots ? sdc::DeviceId::bigsky : sdc::DeviceId::timeline; }

    sdc::LibraryMeta* meta (sdc::PresetManager&, sdc::PresetLibrarian&);
    Tab tab = timelineSlots;
    std::vector<int> items;
    juce::ListBox list;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::TextEditor search, name, category, tags, notes;
    juce::ToggleButton favourite{ "Favourite" }, onlyFavourites{ "Favourites" }, onlyNamed{ "Named only" };
    juce::TextButton *load, *save, *overwrite, *duplicate, *remove, *exportB, *importB, *backup, *restore, *snapshot, *record,
        *replay;
    juce::Label* info;
    std::uint64_t revision = 0;
    bool loading = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> side;
    sdc::UiState state;
    sdc::DeviceId recordDevice = sdc::DeviceId::timeline;
};

class MidiPage final : public Page, private juce::ListBoxModel
{
public:
    explicit MidiPage (DualControlProcessor&);
    void refresh (const sdc::UiState&) override;

    void shown () override { reload(); }

    void resized () override;
    void paint (juce::Graphics&) override;

private:
    struct Strip
    {
        juce::ComboBox output, input, channel, machine, division;
        juce::ToggleButton thru{ "Thru from host" }, clock{ "Send clock" };
        juce::Rectangle<int> area;
        juce::Label* status = nullptr;
        juce::TextButton* sendAll = nullptr;
    };

    int getNumRows () override { return int (log.size()); }

    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void reload ();
    void applyRoute (int);
    void applyClock ();
    Strip strips[2];
    juce::ComboBox source, control;
    juce::Slider bpm, rate, settle, echo;
    juce::SliderParameterAttachment bpmAttachment;
    juce::ToggleButton transport{ "Send Start / Stop" }, echoConfirms{ "Treat echo as confirmation" },
        sendOnLoad{ "Send state when a project opens" }, showClock{ "Show clock messages in the monitor" };
    juce::TextButton *tap, *panic, *clear, *pause;
    juce::Label *clockInfo, *stats, *l[8];
    juce::ListBox monitor;
    std::vector<sdc::LogEntry> log;
    std::uint64_t last = 0;
    bool paused = false, loading = false;
    juce::Array<juce::MidiDeviceInfo> ins, outs;
    juce::Rectangle<int> clockArea, engineArea, monitorArea;
    int ticks = 0;
};
} // namespace ui
