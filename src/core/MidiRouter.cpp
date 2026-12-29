#include "MidiRouter.h"

namespace sdc
{
static const char* const endpointNames[]{ "off", "port", "host", "simulator" };

static Endpoint endpointFrom (const std::string& s, Endpoint f)
{
    for (int i = 0; i < 4; ++i)
        if (s == endpointNames[i])
            return static_cast<Endpoint> (i);
    return f;
}

Json RouteConfig::toJson() const
{
    Json j = Json::object();
    j.set ("output", endpointNames[int (output)])
        .set ("input", endpointNames[int (input)])
        .set ("outputPort", outputPort)
        .set ("inputPort", inputPort)
        .set ("outputName", outputName)
        .set ("inputName", inputName)
        .set ("channel", channel)
        .set ("machineOffset", machineOffset)
        .set ("thru", thru);
    return j;
}

RouteConfig RouteConfig::fromJson (const Json& j, const RouteConfig& f)
{
    RouteConfig r = f;
    r.output = endpointFrom (j["output"].strOr (""), f.output);
    r.input = endpointFrom (j["input"].strOr (""), f.input);
    r.outputPort = j["outputPort"].strOr (f.outputPort);
    r.inputPort = j["inputPort"].strOr (f.inputPort);
    r.outputName = j["outputName"].strOr (f.outputName);
    r.inputName = j["inputName"].strOr (f.inputName);
    r.channel = std::clamp (j["channel"].intOr (f.channel), 1, 16);
    r.machineOffset = std::clamp (j["machineOffset"].intOr (f.machineOffset), 0, 11);
    r.thru = j["thru"].boolOr (f.thru);
    return r;
}

MidiRouter::MidiRouter()
{
    routes[0].channel = 2;
    routes[1].channel = 3;
}

bool MidiRouter::matches (DeviceId d, const InputSource& s) const
{
    const auto& r = route (d);
    if (s.simulated)
        return r.output == Endpoint::simulator && *s.simulated == d;
    return r.input == s.kind && s.kind != Endpoint::off &&
           (s.kind != Endpoint::port || (! s.port.empty() && r.inputPort == s.port));
}

std::optional<DeviceId> MidiRouter::identify (const InputSource& s, int channel) const
{
    std::optional<DeviceId> found;
    for (auto d : allDevices)
        if (matches (d, s) && route (d).channel == channel)
        {
            if (found)
                return {};
            found = d;
        }
    return found;
}

std::optional<DeviceId> MidiRouter::identifySysEx (const InputSource& s) const
{
    std::optional<DeviceId> found;
    for (auto d : allDevices)
        if (matches (d, s))
        {
            if (found)
                return {};
            found = d;
        }
    return found;
}

bool MidiRouter::ambiguous() const
{
    const auto &a = routes[0], &b = routes[1];
    if (a.channel != b.channel)
        return false;
    const bool in =
        a.input == b.input && (a.input == Endpoint::host || (a.input == Endpoint::port && a.inputPort == b.inputPort));
    return in || (sharesOutput() && a.output != Endpoint::simulator);
}

bool MidiRouter::sharesOutput() const
{
    const auto &a = routes[0], &b = routes[1];
    return a.output == b.output && (a.output == Endpoint::host || (a.output == Endpoint::port && a.outputPort == b.outputPort));
}
} // namespace sdc
