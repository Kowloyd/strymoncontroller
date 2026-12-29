#pragma once
#include "ParameterRegistry.h"

namespace sdc
{
/** Software stand-in that follows the published MIDI tables. Used by the tests and as an offline route.
    Its preset contents are synthetic test data, not factory presets, and it says nothing about real pedal timing. */
class SimulatedPedal
{
public:
    explicit SimulatedPedal (const DeviceSpec&);
    int channel, machineOffset = 0;
    bool sendStateOnPreset, midiThrough = false, connected = true;

    /** Processes one message and appends whatever the pedal would transmit. */
    void receive (const MidiMsg&, std::vector<MidiMsg>& replies);
    /** A person turns a knob on the pedal. */
    MidiMsg turnKnob (int parameter, int logicalValue);

    int value (int p) const { return values[std::size_t (p)]; }

    int slot () const { return currentSlot; }

    int commandCount (int cc) const
    {
        const auto it = commands.find (cc);
        return it == commands.end() ? 0 : it->second;
    }

    int clockTicks = 0, rejected = 0;
    int syntheticValue (int slot, int parameter) const;

private:
    MidiMsg message (int p) const;
    void load (int slot);
    const DeviceSpec& spec;
    std::vector<int> values;
    std::map<int, int> commands;
    int bank = 0, currentSlot = 0;
};
} // namespace sdc
