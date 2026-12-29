#pragma once
#include "Pages.h"

class DualControlEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DualControlEditor (DualControlProcessor&);
    ~DualControlEditor() override;
    void paint (juce::Graphics&) override;
    void resized () override;
    void showPage (int);

    int numPages () const { return pages.size(); }

private:
    void timerCallback () override;
    DualControlProcessor& proc;
    ui::Look look;
    juce::TooltipWindow tips{ this, 600 };
    juce::OwnedArray<juce::TextButton> nav;
    juce::OwnedArray<ui::Page> pages;
    int current = 0;
    sdc::UiState state;
};
