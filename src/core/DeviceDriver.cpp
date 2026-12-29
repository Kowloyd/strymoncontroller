#include "DeviceDriver.h"

namespace sdc
{
MidiMsg DeviceDriver::encodeParameter (int parameter, int v) const
{
    const auto& p = specRef.parameters.at (static_cast<std::size_t> (parameter));
    if (p.isMachine)
    {
        const int n = static_cast<int> (specRef.machines.size());
        return MidiMsg::cc (midiChannel, p.cc, (p.clamp (v) - offset + n) % n);
    }
    return MidiMsg::cc (midiChannel, p.cc, p.toWire (v));
}

std::vector<MidiMsg> DeviceDriver::encodeCommand (const CommandSpec& c) const
{
    if (c.gesture == Gesture::press)
        return { MidiMsg::cc (midiChannel, c.cc, 0), MidiMsg::cc (midiChannel, c.cc, 127) };
    return { MidiMsg::cc (midiChannel, c.cc, c.value) };
}

std::vector<MidiMsg> DeviceDriver::encodePresetSelect (int slot) const
{
    if (slot < 0 || slot >= specRef.presetCount)
        return {};
    return { MidiMsg::cc (midiChannel, 0, slot / 128), MidiMsg::pc (midiChannel, slot % 128) };
}

DeviceDriver::Decoded DeviceDriver::decode (const MidiMsg& m)
{
    using K = Decoded::Kind;
    if (m.channel() != midiChannel)
        return {};
    if (m.isPC())
    {
        if (! bank)
            return { K::presetInUnknownBank, -1, m.d[1] };
        const int slot = *bank * 128 + m.d[1];
        return slot < specRef.presetCount ? Decoded{ K::preset, -1, slot } : Decoded{ K::presetInUnknownBank, -1, m.d[1] };
    }
    if (! m.isCC())
        return {};
    if (m.d[1] == 0)
    {
        if (m.d[2] > (specRef.presetCount - 1) / 128)
            return { K::invalidValue, -1, m.d[2] };
        bank = m.d[2];
        return { K::bank, -1, m.d[2] };
    }
    const int i = specRef.indexOfCC (m.d[1]);
    if (i < 0)
        return {};
    const auto& p = specRef.parameters[static_cast<std::size_t> (i)];
    if (! p.bidirectional)
        return {};
    auto v = p.fromWire (m.d[2]);
    if (! v)
        return { K::invalidValue, i, m.d[2] };
    if (p.isMachine)
        *v = (*v + offset) % static_cast<int> (specRef.machines.size());
    return { K::parameter, i, *v };
}

std::vector<MidiMsg> TimeLineDriver::looper (Looper l) const
{
    static constexpr const char* ids[]{ "looper_record",     "looper_play",     "looper_stop", "looper_reverse",
                                        "looper_half_speed", "looper_pre_post", "looper_undo", "looper_redo" };
    return encodeCommand (*spec().command (ids[static_cast<int> (l)]));
}

MidiMsg TimeLineDriver::looperLevel (int v) const { return encodeParameter (spec().indexOf ("looper_level"), v); }

MidiMsg TimeLineDriver::infiniteRepeats (bool on) const { return encodeParameter (spec().indexOf ("infinite"), on); }

std::vector<MidiMsg> BigSkyDriver::engageHold (Hold h) const
{
    return { encodeParameter (spec().indexOf ("hold_mode"), h == Hold::infinite), encodeParameter (spec().indexOf ("hold"), 1) };
}

MidiMsg BigSkyDriver::releaseHold() const { return encodeParameter (spec().indexOf ("hold"), 0); }
} // namespace sdc
