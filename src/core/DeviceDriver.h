#pragma once
#include "ParameterRegistry.h"

namespace sdc
{
/** Translates between logical device actions and documented MIDI messages. Knows nothing about GUI, ports or threads. */
class DeviceDriver
{
public:
    explicit DeviceDriver (const DeviceSpec& s) : specRef (s), midiChannel (s.defaultChannel) {}

    virtual ~DeviceDriver() = default;

    const DeviceSpec& spec () const { return specRef; }

    int channel () const { return midiChannel; }

    void setChannel (int c) { midiChannel = std::clamp (c, 1, 16); }

    /** CC19 value order is undocumented, so the machine that answers to wire value 0 is a user calibration. */
    int machineOffset () const { return offset; }

    void setMachineOffset (int o) { offset = std::clamp (o, 0, static_cast<int> (specRef.machines.size()) - 1); }

    std::optional<int> machine () const { return currentMachine; }

    void setMachine (std::optional<int> m) { currentMachine = m; }

    bool isApplicable (int parameter) const
    {
        return specRef.applies (specRef.parameters[static_cast<std::size_t> (parameter)], currentMachine);
    }

    MidiMsg encodeParameter (int parameter, int logicalValue) const;
    std::vector<MidiMsg> encodeCommand (const CommandSpec&) const;
    /** Always Bank Select (CC0) followed by Program Change, so a stale bank can never select the wrong preset. */
    std::vector<MidiMsg> encodePresetSelect (int slot) const;

    struct Decoded
    {
        enum class Kind
        {
            none,
            parameter,
            invalidValue,
            bank,
            preset,
            presetInUnknownBank
        } kind = Kind::none;
        int parameter = -1, value = 0; // value = logical value, slot, bank or raw program
    };

    Decoded decode (const MidiMsg&);

    void noteBank (std::optional<int> b) { bank = b; }

private:
    const DeviceSpec& specRef;
    int midiChannel, offset = 0;
    std::optional<int> currentMachine, bank;
};

class TimeLineDriver final : public DeviceDriver
{
public:
    enum class Looper
    {
        record,
        play,
        stop,
        reverse,
        halfSpeed,
        prePost,
        undo,
        redo
    };

    explicit TimeLineDriver (const ParameterRegistry& r = ParameterRegistry::instance())
        : DeviceDriver (r.device (DeviceId::timeline))
    {
    }

    std::vector<MidiMsg> looper (Looper) const;
    MidiMsg looperLevel (int value) const;
    MidiMsg infiniteRepeats (bool on) const;
};

class BigSkyDriver final : public DeviceDriver
{
public:
    enum class Hold
    {
        freeze,
        infinite
    };

    explicit BigSkyDriver (const ParameterRegistry& r = ParameterRegistry::instance())
        : DeviceDriver (r.device (DeviceId::bigsky))
    {
    }

    /** CC70 chooses the function, CC97 activates it; both are needed. */
    std::vector<MidiMsg> engageHold (Hold) const;
    MidiMsg releaseHold () const;
};
} // namespace sdc
