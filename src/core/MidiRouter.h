#pragma once
#include "Json.h"
#include "Types.h"
#include <optional>

namespace sdc
{
enum class Endpoint
{
    off,
    port,
    host,
    simulator
};

struct RouteConfig
{
    Endpoint output = Endpoint::off, input = Endpoint::off;
    std::string outputPort, inputPort; // system device identifiers
    std::string outputName, inputName; // remembered so a missing device can still be shown
    int channel = 1;
    int machineOffset = 0;
    bool thru = false; // host MIDI on this device's channel is forwarded to the pedal
    bool operator== (const RouteConfig&) const = default;
    Json toJson () const;
    static RouteConfig fromJson (const Json&, const RouteConfig& fallback);
};

struct InputSource
{
    Endpoint kind = Endpoint::off;
    std::string port;
    std::optional<DeviceId> simulated;
};

class MidiRouter
{
public:
    MidiRouter();

    const RouteConfig& route (DeviceId d) const { return routes[index (d)]; }

    void setRoute (DeviceId d, RouteConfig r)
    {
        r.channel = std::clamp (r.channel, 1, 16);
        routes[index (d)] = std::move (r);
    }

    /** Which pedal sent this? Ambiguous setups (same input AND same channel) return nullopt instead of guessing. */
    std::optional<DeviceId> identify (const InputSource&, int channel) const;
    /** For SysEx, which carries no channel: only answered when exactly one pedal uses the input. */
    std::optional<DeviceId> identifySysEx (const InputSource&) const;
    bool ambiguous () const;
    /** True when both pedals hang on the same physical output, so clock must be sent once. */
    bool sharesOutput () const;

private:
    bool matches (DeviceId, const InputSource&) const;
    std::array<RouteConfig, 2> routes;
};
} // namespace sdc
