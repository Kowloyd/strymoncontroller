#pragma once
#include "Json.h"
#include "Types.h"
#include <optional>

namespace sdc
{
enum class ParamType
{
    continuous,
    discrete,
    boolean,
    enumeration
};
enum class Interpolation
{
    linear,
    step
};
enum class Gesture
{
    trigger,
    press
}; // press = "down" (0) followed by "up" (127)

struct ParameterSpec
{
    std::string id, name, group, format, note;
    std::string hostId; // stable host automation id, e.g. "tl_time"
    DeviceId device{};
    int cc = 0, min = 0, max = 127;
    std::optional<int> defaultValue; // only where the manual documents one
    int onValue = 1;                 // wire value of a boolean's "on"
    ParamType type = ParamType::continuous;
    Interpolation interpolation = Interpolation::linear;
    std::vector<std::string> machines; // empty = every machine
    std::vector<std::string> labels;
    bool isMachine = false;
    bool transient = false; // performance state: never stored in snapshots or morphed
    bool bidirectional = true, automatable = true;

    int clamp (int v) const { return std::clamp (v, min, max); }

    double normalise (int v) const { return max == min ? 0.0 : double (clamp (v) - min) / double (max - min); }

    int denormalise (double n) const;
    int toWire (int logical) const;
    std::optional<int> fromWire (int wire) const; // nullopt when the value is outside the documented range
    std::string display (int logical) const;

    int hostDefault () const { return defaultValue.value_or (format == "boost" ? 30 : min); }
};

struct CommandSpec
{
    std::string id, name, group, note;
    int cc = 0, value = 127;
    Gesture gesture = Gesture::trigger;
};

struct MachineSpec
{
    std::string id, name;
};

struct DeviceSpec
{
    DeviceId id{};
    std::string name, prefix, source, machineOrderNote, sendStateNote;
    int defaultChannel = 1, presetCount = 0, presetsPerBank = 0;
    std::vector<MachineSpec> machines; // clockwise front-panel order
    std::vector<ParameterSpec> parameters;
    std::vector<CommandSpec> commands;

    int indexOf (std::string_view parameterId) const; // -1 when absent
    int indexOfCC (int cc) const;

    int machineIndex () const { return machineParam; }

    int machineByName (std::string_view machineId) const;
    const CommandSpec* command (std::string_view commandId) const;
    std::string slotName (int slot) const; // 0 -> "00A"
    std::optional<int> parseSlot (std::string_view) const;
    bool applies (const ParameterSpec&, std::optional<int> machine) const;
    int machineParam = -1;
};

/** Central, versioned parameter database, loaded from protocol/ *.json and validated on construction. */
class ParameterRegistry
{
public:
    static constexpr int schemaVersion = 1;
    static const ParameterRegistry& instance (); // the JSON files embedded at build time
    static DeviceSpec parseDevice (const Json&); // throws JsonError when invalid

    explicit ParameterRegistry (std::array<DeviceSpec, 2> d) : devices (std::move (d)) {}

    const DeviceSpec& device (DeviceId d) const { return devices[index (d)]; }

private:
    std::array<DeviceSpec, 2> devices;
};
} // namespace sdc
