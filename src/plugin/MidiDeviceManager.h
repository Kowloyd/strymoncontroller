#pragma once
#include "ApplicationCore.h"
#include <juce_audio_devices/juce_audio_devices.h>

/** Opens the system MIDI ports selected in the routing, follows hot-plugging and performs the actual device I/O.
    refresh() runs on the message thread, send() on the engine thread, input callbacks on the system's MIDI thread. */
class MidiDeviceManager final : private juce::MidiInputCallback
{
public:
    explicit MidiDeviceManager (sdc::ApplicationCore&);
    ~MidiDeviceManager() override;

    void refresh (); // compare routing with open ports, open/close/reconnect
    void send (const sdc::OutputEvent&);
    static sdc::Micros now ();

    juce::String lastError () const { return error; }

private:
    struct Out
    {
        juce::String id;
        std::shared_ptr<juce::MidiOutput> port;
    };

    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    static juce::String resolve (const juce::Array<juce::MidiDeviceInfo>&, const std::string& id, const std::string& name);

    sdc::ApplicationCore& core;
    juce::CriticalSection lock; // guards 'outs' between message and engine thread only
    std::array<Out, 2> outs;

    struct In
    {
        juce::String id;
        std::unique_ptr<juce::MidiInput> port;
    };

    std::vector<In> ins;
    std::mutex aliasLock;
    std::map<juce::String, std::string> aliases; // opened id -> id stored in the routing
    juce::String error;
};
