#include "ParameterRegistry.h"
#include "ProtocolData.h"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>

namespace sdc
{
int ParameterSpec::denormalise (double n) const
{
    if (! std::isfinite (n))
        return min;
    return clamp (min + static_cast<int> (std::lround (std::clamp (n, 0.0, 1.0) * (max - min))));
}

int ParameterSpec::toWire (int v) const { return type == ParamType::boolean ? (v != 0 ? onValue : 0) : clamp (v); }

std::optional<int> ParameterSpec::fromWire (int w) const
{
    if (type == ParamType::boolean)
    {
        if (w == 0)
            return 0;
        if (w == onValue)
            return 1;
        return std::nullopt;
    }
    return w >= min && w <= max ? std::optional<int> (w) : std::nullopt;
}

std::string ParameterSpec::display (int v) const
{
    v = clamp (v);
    if (! labels.empty())
        return labels[static_cast<std::size_t> (v - min)];
    if (type == ParamType::boolean)
        return v ? "On" : "Off";
    char b[32];
    if (format == "percent")
    {
        std::snprintf (b, sizeof b, "%d %%", static_cast<int> (std::lround (normalise (v) * 100)));
        return b;
    }
    if (format == "boost")
    {
        const int tenths = v - 30; // documented as +/-3 dB over 0-60
        std::snprintf (b, sizeof b, "%s%d.%d dB",
                       tenths > 0   ? "+"
                       : tenths < 0 ? "-"
                                    : "",
                       std::abs (tenths) / 10, std::abs (tenths) % 10);
        return b;
    }
    if (format == "off_steps" && v == 0)
        return "Off";
    if (format == "track_steps" && v == 0)
        return "Track";
    if (format == "steps")
        return "Step " + std::to_string (v);
    return std::to_string (v);
}

int DeviceSpec::indexOf (std::string_view pid) const
{
    for (std::size_t i = 0; i < parameters.size(); ++i)
        if (parameters[i].id == pid)
            return static_cast<int> (i);
    return -1;
}

int DeviceSpec::indexOfCC (int cc) const
{
    for (std::size_t i = 0; i < parameters.size(); ++i)
        if (parameters[i].cc == cc)
            return static_cast<int> (i);
    return -1;
}

int DeviceSpec::machineByName (std::string_view m) const
{
    for (std::size_t i = 0; i < machines.size(); ++i)
        if (machines[i].id == m)
            return static_cast<int> (i);
    return -1;
}

const CommandSpec* DeviceSpec::command (std::string_view cid) const
{
    for (auto& c : commands)
        if (c.id == cid)
            return &c;
    return nullptr;
}

std::string DeviceSpec::slotName (int slot) const
{
    if (slot < 0 || slot >= presetCount)
        return "--";
    char b[8];
    std::snprintf (b, sizeof b, "%02d%c", (slot / presetsPerBank) % 100, 'A' + slot % presetsPerBank);
    return b;
}

std::optional<int> DeviceSpec::parseSlot (std::string_view s) const
{
    if (s.size() != 3 || ! std::isdigit ((unsigned char)s[0]) || ! std::isdigit ((unsigned char)s[1]))
        return {};
    const int letter = std::toupper ((unsigned char)s[2]) - 'A';
    if (letter < 0 || letter >= presetsPerBank)
        return {};
    return ((s[0] - '0') * 10 + (s[1] - '0')) * presetsPerBank + letter;
}

bool DeviceSpec::applies (const ParameterSpec& p, std::optional<int> machine) const
{
    if (p.machines.empty())
        return true;
    if (! machine)
        return false; // unknown machine: do not guess
    const auto& id2 = machines[static_cast<std::size_t> (*machine)].id;
    return std::find (p.machines.begin(), p.machines.end(), id2) != p.machines.end();
}

DeviceSpec ParameterRegistry::parseDevice (const Json& j)
{
    const auto check = [] (bool ok, const std::string& what)
    {
        if (! ok)
            throw JsonError ("protocol: " + what);
    };
    check (j["schemaVersion"].integer() == schemaVersion, "unsupported schemaVersion");
    DeviceSpec s;
    const auto& dev = j["device"].str();
    check (dev == "timeline" || dev == "bigsky", "unknown device " + dev);
    s.id = dev == "timeline" ? DeviceId::timeline : DeviceId::bigsky;
    s.name = j["name"].str();
    s.prefix = j["prefix"].str();
    s.source = j["source"].str();
    s.machineOrderNote = j["machineOrderNote"].strOr ("");
    s.sendStateNote = j["sendState"].strOr ("");
    s.defaultChannel = j["defaultChannel"].integer();
    s.presetCount = j["presets"]["count"].integer();
    s.presetsPerBank = j["presets"]["perBank"].integer();
    check (s.presetsPerBank > 0 && s.presetCount == 100 * s.presetsPerBank, "bad preset layout");
    for (auto& m : j["machines"].arr())
        s.machines.push_back ({ m["id"].str(), m["name"].str() });

    std::set<int> ccs{ 0 }; // CC0 is reserved for Bank Select
    std::set<std::string> ids;
    for (auto& e : j["parameters"].arr())
    {
        ParameterSpec p;
        p.id = e["id"].str();
        p.name = e["name"].str();
        p.group = e["group"].str();
        p.format = e["format"].strOr ("");
        p.note = e["note"].strOr ("");
        p.hostId = s.prefix + "_" + p.id;
        p.device = s.id;
        p.cc = e["cc"].integer();
        p.min = e["min"].integer();
        p.max = e["max"].integer();
        p.onValue = e["on"].intOr (1);
        if (! e["default"].isNull())
            p.defaultValue = e["default"].integer();
        const auto& t = e["type"].str();
        check (t == "continuous" || t == "discrete" || t == "boolean" || t == "enumeration", p.id + ": bad type");
        p.type = t == "continuous" ? ParamType::continuous
                 : t == "discrete" ? ParamType::discrete
                 : t == "boolean"  ? ParamType::boolean
                                   : ParamType::enumeration;
        p.interpolation = e["interpolation"].strOr (p.type == ParamType::continuous ? "linear" : "step") == "linear"
                              ? Interpolation::linear
                              : Interpolation::step;
        p.isMachine = e["role"].strOr ("") == "machine";
        p.transient = e["transient"].boolOr (false);
        p.bidirectional = e["bidirectional"].boolOr (true);
        p.automatable = e["automatable"].boolOr (true);
        for (auto& m : e["machines"].items())
        {
            check (s.machineByName (m.str()) >= 0, p.id + ": unknown machine");
            p.machines.push_back (m.str());
        }
        for (auto& l : e["labels"].items())
            p.labels.push_back (l.str());
        if (p.isMachine)
        {
            for (auto& m : s.machines)
                p.labels.push_back (m.name);
            s.machineParam = static_cast<int> (s.parameters.size());
        }
        check (p.cc > 0 && p.cc < 128 && ccs.insert (p.cc).second, p.id + ": bad or duplicate CC");
        check (ids.insert (p.id).second, p.id + ": duplicate id");
        check (p.min >= 0 && p.max <= 127 && p.min < p.max, p.id + ": bad range");
        check (p.labels.empty() || static_cast<int> (p.labels.size()) == p.max - p.min + 1,
               p.id + ": label count does not match the range");
        s.parameters.push_back (std::move (p));
    }
    check (s.machineParam >= 0, "no machine parameter");
    for (auto& e : j["commands"].arr())
    {
        CommandSpec c{ e["id"].str(),
                       e["name"].str(),
                       e["group"].str(),
                       e["note"].strOr (""),
                       e["cc"].integer(),
                       e["value"].intOr (127),
                       e["gesture"].str() == "press" ? Gesture::press : Gesture::trigger };
        check (c.cc > 0 && c.cc < 128 && s.indexOfCC (c.cc) < 0, c.id + ": bad CC");
        s.commands.push_back (std::move (c));
    }
    return s;
}

const ParameterRegistry& ParameterRegistry::instance()
{
    static const ParameterRegistry r{ { parseDevice (Json::parse (protocol::timelineJson())),
                                        parseDevice (Json::parse (protocol::bigskyJson())) } };
    return r;
}
} // namespace sdc
