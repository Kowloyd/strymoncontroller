#include "MidiDeviceManager.h"
#include <chrono>
#include <set>

using namespace sdc;

sdc::Micros MidiDeviceManager::now()
{
    return std::chrono::duration_cast<std::chrono::microseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

MidiDeviceManager::MidiDeviceManager (ApplicationCore& c) : core (c) {}

MidiDeviceManager::~MidiDeviceManager()
{
    for (auto& i : ins)
        if (i.port)
            i.port->stop();
    ins.clear();
}

juce::String MidiDeviceManager::resolve (const juce::Array<juce::MidiDeviceInfo>& list, const std::string& id,
                                         const std::string& name)
{
    if (id.empty())
        return {};
    for (auto& d : list)
        if (d.identifier == juce::String::fromUTF8 (id.c_str()))
            return d.identifier;
    // Identifiers may change after re-plugging; fall back to the name, but only when it is unique.
    juce::String found;
    int n = 0;
    for (auto& d : list)
        if (! name.empty() && d.name == juce::String::fromUTF8 (name.c_str()))
        {
            found = d.identifier;
            ++n;
        }
    return n == 1 ? found : juce::String();
}

void MidiDeviceManager::refresh()
{
    const auto outputs = juce::MidiOutput::getAvailableDevices();
    const auto inputs = juce::MidiInput::getAvailableDevices();
    error.clear();

    for (auto d : allDevices)
    {
        const auto i = index (d);
        const auto r = core.route (d);
        const auto want = r.output == Endpoint::port ? resolve (outputs, r.outputPort, r.outputName) : juce::String();
        if (want != outs[i].id || (want.isNotEmpty() && outs[i].port == nullptr))
        {
            std::shared_ptr<juce::MidiOutput> p;
            if (want.isNotEmpty())
            {
                if (outs[1 - i].id == want)
                    p = outs[1 - i].port; // both pedals on one port share the handle
                if (! p)
                    p = std::shared_ptr<juce::MidiOutput> (juce::MidiOutput::openDevice (want));
                if (! p)
                    error = "Could not open the MIDI output for " +
                            juce::String (d == DeviceId::timeline ? "TimeLine" : "BigSky") + ". Another program may be using it.";
            }
            const juce::ScopedLock l (lock);
            outs[i] = { p ? want : juce::String(), std::move (p) };
        }
        core.setPortReady (d, outs[i].port != nullptr);
    }

    std::map<juce::String, std::string> wanted;
    const auto add = [&] (const std::string& id, const std::string& name)
    {
        if (const auto r = resolve (inputs, id, name); r.isNotEmpty())
            wanted[r] = id;
    };
    for (auto d : allDevices)
        if (const auto r = core.route (d); r.input == Endpoint::port)
            add (r.inputPort, r.inputName);
    add (core.controlPort().first, core.controlPort().second);
    {
        const std::scoped_lock l (aliasLock);
        aliases = wanted;
    }

    for (auto it = ins.begin(); it != ins.end();)
        if (! wanted.contains (it->id))
        {
            it->port->stop();
            it = ins.erase (it);
        }
        else
            ++it;
    for (auto& [id, original] : wanted)
    {
        if (std::any_of (ins.begin(), ins.end(), [&id = id] (auto& x) { return x.id == id; }))
            continue;
        if (auto p = juce::MidiInput::openDevice (id, this))
        {
            p->start();
            ins.push_back ({ id, std::move (p) });
        }
        else
            error = "Could not open a MIDI input. Another program may be using it.";
    }
}

void MidiDeviceManager::send (const OutputEvent& e)
{
    std::shared_ptr<juce::MidiOutput> p;
    {
        const juce::ScopedLock l (lock);
        p = outs[index (e.device)].port;
    }
    if (! p)
        return;
    if (! e.sysex.empty())
        p->sendMessageNow (juce::MidiMessage (e.sysex.data(), int (e.sysex.size())));
    else if (e.msg.size > 0)
        p->sendMessageNow (juce::MidiMessage (e.msg.d.data(), e.msg.size));
}

void MidiDeviceManager::handleIncomingMidiMessage (juce::MidiInput* src, const juce::MidiMessage& m)
{
    if (src == nullptr)
        return;
    InputSource s{ Endpoint::port, {}, {} };
    {
        const std::scoped_lock l (aliasLock);
        const auto it = aliases.find (src->getIdentifier());
        if (it == aliases.end())
            return;
        s.port = it->second;
    }
    const auto* raw = m.getRawData();
    const int n = m.getRawDataSize();
    if (n > 0 && raw[0] == 0xF0)
    {
        core.sysexInput (s, Bytes (raw, raw + n), now());
        return;
    }
    if (n < 1 || n > 3)
        return;
    MidiMsg x;
    x.size = std::uint8_t (n);
    std::copy (raw, raw + n, x.d.begin());
    core.midiInput (s, x, now());
}
