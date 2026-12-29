#pragma once
#include "MidiDeviceManager.h"
#include "SpscQueue.h"
#include <juce_audio_processors/juce_audio_processors.h>

/** Host adapter. The audio thread only touches atomics and lock-free queues; all logic runs on the engine thread. */
class DualControlProcessor final : public juce::AudioProcessor, private juce::Thread, private juce::Timer
{
public:
    DualControlProcessor();
    ~DualControlProcessor() override;

    void prepareToPlay (double, int) override;

    void releaseResources () override {}

    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor () override;

    bool hasEditor () const override { return true; }

    const juce::String getName () const override { return JucePlugin_Name; }

    bool acceptsMidi () const override { return true; }

    bool producesMidi () const override { return true; }

    bool isMidiEffect () const override { return true; }

    double getTailLengthSeconds () const override { return 0; }

    int getNumPrograms () override { return 1; }

    int getCurrentProgram () override { return 0; }

    void setCurrentProgram (int) override {}

    const juce::String getProgramName (int) override { return "Default"; }

    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::RangedAudioParameter& hostParameter (int index) { return *parameters[std::size_t (index)]; }

    juce::File libraryFile () const;
    bool saveLibrary ();

    juce::String libraryStatus () const { return libraryMessage; }

    /** Pushes hardware-originated values into the host parameters. Runs on the message thread. */
    void serviceMessageThread ();

    sdc::ApplicationCore core;
    MidiDeviceManager midi{ core };
    juce::AudioProcessorValueTreeState apvts;
    juce::Point<int> editorSize{ 1240, 820 };

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout ();
    void run () override;
    void timerCallback () override;
    void loadLibrary ();

    std::vector<juce::RangedAudioParameter*> parameters;
    sdc::SpscQueue<sdc::MidiMsg, 1024> fromHost, toHost;
    sdc::BlockClock blockClock;
    std::atomic<sdc::Micros> lastBlock{ 0 };
    double sampleRate = 48000;
    int timerTicks = 0;
    std::uint64_t savedRevision = 0;
    juce::Time libraryTime;
    juce::String libraryMessage;
    juce::MidiDeviceListConnection deviceListConnection;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DualControlProcessor)
};
