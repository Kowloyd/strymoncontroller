#include "SimulatedPedal.h"

namespace sdc
{
SimulatedPedal::SimulatedPedal (const DeviceSpec& s)
    : channel (s.defaultChannel), sendStateOnPreset (s.id == DeviceId::timeline), spec (s), values (s.parameters.size())
{
    load (0);
}

int SimulatedPedal::syntheticValue (int slot, int p) const
{
    const auto& ps = spec.parameters[std::size_t (p)];
    if (ps.transient)
        return ps.id == "bypass" ? 1 : ps.min;
    return ps.min + (slot * 7 + p * 13) % (ps.max - ps.min + 1);
}

void SimulatedPedal::load (int slot)
{
    currentSlot = slot;
    for (int p = 0; p < int (values.size()); ++p)
        values[std::size_t (p)] = syntheticValue (slot, p);
}

MidiMsg SimulatedPedal::message (int p) const
{
    const auto& ps = spec.parameters[std::size_t (p)];
    int v = values[std::size_t (p)];
    if (ps.isMachine)
    {
        const int n = int (spec.machines.size());
        v = (v - machineOffset + n) % n;
        return MidiMsg::cc (channel, ps.cc, v);
    }
    return MidiMsg::cc (channel, ps.cc, ps.toWire (v));
}

MidiMsg SimulatedPedal::turnKnob (int p, int v)
{
    values[std::size_t (p)] = spec.parameters[std::size_t (p)].clamp (v);
    return message (p);
}

void SimulatedPedal::receive (const MidiMsg& m, std::vector<MidiMsg>& replies)
{
    if (! connected)
        return;
    if (m.isRealtime())
    {
        if (m.d[0] == rt::clock)
            ++clockTicks;
        return;
    }
    if (midiThrough)
        replies.push_back (m);
    if (m.channel() != channel)
        return;
    if (m.isPC())
    {
        const int s = bank * 128 + m.d[1];
        if (s >= spec.presetCount)
        {
            ++rejected;
            return;
        }
        load (s);
        if (sendStateOnPreset)
        {
            const auto type = spec.machineIndex();
            replies.push_back (message (type));
            for (int p = 0; p < int (values.size()); ++p)
                if (p != type && ! spec.parameters[std::size_t (p)].transient &&
                    spec.applies (spec.parameters[std::size_t (p)], values[std::size_t (type)]))
                    replies.push_back (message (p));
        }
        return;
    }
    if (! m.isCC())
        return;
    if (m.d[1] == 0)
    {
        if (m.d[2] <= (spec.presetCount - 1) / 128)
            bank = m.d[2];
        else
            ++rejected;
        return;
    }
    if (const int p = spec.indexOfCC (m.d[1]); p >= 0)
    {
        const auto& ps = spec.parameters[std::size_t (p)];
        auto v = ps.fromWire (m.d[2]);
        if (! v)
        {
            ++rejected;
            return;
        }
        if (ps.isMachine)
            v = (*v + machineOffset) % int (spec.machines.size());
        if (! spec.applies (ps, values[std::size_t (spec.machineIndex())]))
        {
            ++rejected;
            return;
        }
        values[std::size_t (p)] = *v;
    }
    else
        ++commands[m.d[1]];
}
} // namespace sdc
