#pragma once
#include "PluginProcessor.h"

namespace ui
{
namespace col
{
inline const juce::Colour bg{ 0xff17191c }, panel{ 0xff212428 }, panelHi{ 0xff2b2f34 }, line{ 0xff3a3f46 }, text{ 0xffe6e8ea },
    dim{ 0xff9aa1a9 }, timeline{ 0xffe0a458 }, bigsky{ 0xff5fb8d9 }, accent{ 0xff8fd19e }, synced{ 0xff7ed491 },
    pending{ 0xfff0b849 }, unknown{ 0xff6b727a }, error{ 0xffe5695f };
}

inline juce::Colour deviceColour (sdc::DeviceId d) { return d == sdc::DeviceId::timeline ? col::timeline : col::bigsky; }

inline juce::Colour syncColour (sdc::SyncState s)
{
    return s == sdc::SyncState::synced ? col::synced : s == sdc::SyncState::pending ? col::pending : col::unknown;
}

inline const char* syncText (sdc::SyncState s)
{
    return s == sdc::SyncState::synced ? "SYNCED" : s == sdc::SyncState::pending ? "PENDING" : "UNKNOWN";
}

inline juce::String utf (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

juce::Font font (float size, bool bold = false);

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle,
                           juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13); }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13); }

    juce::Font getPopupMenuFont () override { return font (14); }

    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
};

void drawPanel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title = {}, juce::Colour = col::dim);

/** One device parameter with its synchronisation light. Picks knob, menu or switch from the registry. */
class ParamControl final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamControl (DualControlProcessor&, sdc::DeviceId, int parameter);
    void update (const sdc::ParameterState&);
    void resized () override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    const sdc::ParameterSpec& spec () const { return parameter; }

    bool isKnob () const { return slider != nullptr; }

private:
    void touched ();
    DualControlProcessor& proc;
    sdc::DeviceId device;
    int number;
    const sdc::ParameterSpec& parameter;
    sdc::ParameterState state;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::SliderParameterAttachment> sliderAttachment;
    std::unique_ptr<juce::ComboBoxParameterAttachment> comboAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> toggleAttachment;
};

/** Knob for a host-level control (macro, morph). */
class HostKnob final : public juce::Component
{
public:
    HostKnob (DualControlProcessor&, const std::string& hostId, juce::Colour);

    void setTitle2 (const juce::String& t)
    {
        if (t != title)
        {
            title = t;
            repaint();
        }
    }

    void resized () override;
    void paint (juce::Graphics&) override;

private:
    juce::String title;
    juce::Slider slider;
    juce::SliderParameterAttachment attachment;
};

class Page : public juce::Component
{
public:
    explicit Page (DualControlProcessor& p) : proc (p), core (p.core) {}

    virtual void refresh (const sdc::UiState&) = 0; // 30 Hz while visible

    virtual void shown () {}

protected:
    juce::TextButton& button (const juce::String& text, std::function<void()> onClick, const juce::String& tip = {});
    juce::Label& label (const juce::String& text, float size = 13, juce::Colour = col::dim);
    DualControlProcessor& proc;
    sdc::ApplicationCore& core;
    juce::OwnedArray<juce::Component> owned;
};

void styleEditor (juce::TextEditor&, const juce::String& placeholder);
/** Asks before something irreversible happens. */
void confirm (juce::Component&, const juce::String& title, const juce::String& text, const juce::String& action,
              std::function<void()>);
void saveTextFile (std::unique_ptr<juce::FileChooser>&, const juce::String& title, const juce::String& name,
                   const juce::MemoryBlock&);
void openTextFile (std::unique_ptr<juce::FileChooser>&, const juce::String& title, const juce::String& pattern,
                   std::function<void (std::string)>);
void notify (juce::Component&, const juce::String& title, const juce::String& text);
} // namespace ui
