// Loads the built .vst3 bundle through JUCE's own VST3 host, as a DAW would.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <iostream>

int main (int argc, char** argv)
{
    if (argc < 2)
        return 2;
    const juce::ScopedJuceInitialiser_GUI gui;
    int failures = 0;
    const auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << (ok ? "  ok      " : "  FAILED  ") << what << "\n";
        failures += ok ? 0 : 1;
    };

    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, juce::String::fromUTF8 (argv[1]));
    check (found.size() == 1, "scan finds one plugin");
    if (found.isEmpty())
        return 1;
    std::cout << "  " << found[0]->name << " " << found[0]->version << ", category " << found[0]->category << "\n";

    juce::MemoryBlock state;
    for (int pass = 0; pass < 3; ++pass)
    {
        juce::String error;
        auto p = format.createInstanceFromDescription (*found[0], 48000, 512, error);
        check (p != nullptr, "instantiate");
        if (! p)
        {
            std::cout << error << "\n";
            return 1;
        }
        check (p->acceptsMidi() && p->producesMidi(), "MIDI in and out");
        juce::AudioProcessorParameter* time = nullptr;
        for (auto* x : p->getParameters())
            if (x->getName (64) == "TL Time")
                time = x;
        check (time != nullptr && p->getParameters().size() >= 100, "parameters are visible to the host");
        if (pass > 0)
        {
            p->setStateInformation (state.getData(), int (state.getSize()));
            check (time && std::abs (time->getValue() - 0.5f) < 0.01f, "state restored");
        }
        p->prepareToPlay (48000, 512);
        juce::AudioBuffer<float> audio (juce::jmax (1, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), 512);
        juce::MidiBuffer midi;
        for (int i = 0; i < 200; ++i)
        {
            midi.clear();
            midi.addEvent (juce::MidiMessage::controllerEvent (1, 74, i % 128), 0);
            p->processBlock (audio, midi);
        }
        check (true, "200 blocks processed");
        if (time)
            time->setValue (0.5f);
        p->processBlock (audio, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        p->getStateInformation (state);
        check (state.getSize() > 1000, "state saved");
        p->releaseResources();
    }
    return failures ? 1 : 0;
}
