#include "MorphEngine.h"

namespace sdc
{
Json snapshotToJson (const Snapshot& s)
{
    Json j = Json::object();
    for (auto& [k, v] : s)
        j.set (k, v);
    return j;
}

Snapshot snapshotFromJson (const Json& j, const DeviceSpec& d)
{
    Snapshot s;
    for (auto& [k, v] : j.members())
        if (const int i = d.indexOf (k); i >= 0 && v.isNumber())
        {
            const auto& p = d.parameters[static_cast<std::size_t> (i)];
            if (const int n = v.intOr (-1); n >= p.min && n <= p.max && ! p.transient)
                s[k] = n;
        }
    return s;
}

Json MorphState::toJson() const
{
    Json j = Json::object();
    for (int d = 0; d < numDevices; ++d)
    {
        Json e = Json::object();
        e.set ("params", snapshotToJson (params[d]));
        if (presets[d])
            e.set ("preset", *presets[d]);
        j.set (d == 0 ? "timeline" : "bigsky", e);
    }
    return j;
}

MorphState MorphState::fromJson (const Json& j, const ParameterRegistry& r)
{
    MorphState m;
    for (auto d : allDevices)
    {
        const auto& e = j[d == DeviceId::timeline ? "timeline" : "bigsky"];
        m.params[index (d)] = snapshotFromJson (e["params"], r.device (d));
        if (const int p = e["preset"].intOr (-1); p >= 0 && p < r.device (d).presetCount)
            m.presets[index (d)] = p;
    }
    return m;
}

Json MorphConfig::toJson() const
{
    Json j = Json::object(), pc = Json::object();
    for (auto& [k, c] : parameterCurves)
        pc.set (k, c.toJson());
    j.set ("a", a.toJson())
        .set ("b", b.toJson())
        .set ("nameA", nameA)
        .set ("nameB", nameB)
        .set ("curve", curve.toJson())
        .set ("parameterCurves", pc)
        .set ("discrete", static_cast<int> (discrete))
        .set ("smoothingMs", smoothingMs)
        .set ("updateHz", updateHz)
        .set ("switchPresets", switchPresets);
    return j;
}

MorphConfig MorphConfig::fromJson (const Json& j, const ParameterRegistry& r)
{
    MorphConfig c;
    c.a = MorphState::fromJson (j["a"], r);
    c.b = MorphState::fromJson (j["b"], r);
    c.nameA = j["nameA"].strOr ("");
    c.nameB = j["nameB"].strOr ("");
    c.curve = Curve::fromJson (j["curve"]);
    for (auto& [k, v] : j["parameterCurves"].members())
        c.parameterCurves[k] = Curve::fromJson (v);
    c.discrete = static_cast<DiscretePolicy> (std::clamp (j["discrete"].intOr (0), 0, 3));
    c.smoothingMs = std::clamp (j["smoothingMs"].numOr (60), 0.0, 5000.0);
    c.updateHz = std::clamp (j["updateHz"].numOr (40), 1.0, 100.0);
    c.switchPresets = j["switchPresets"].boolOr (false);
    return c;
}

std::optional<int> MorphEngine::interpolate (const ParameterSpec& p, int a, int b, double t) const
{
    if (p.interpolation == Interpolation::linear && ! p.isMachine)
    {
        const auto it = config.parameterCurves.find (p.hostId);
        const double shaped = (it != config.parameterCurves.end() ? it->second : config.curve) (t);
        return p.clamp (static_cast<int> (std::lround (a + (b - a) * shaped)));
    }
    switch (config.discrete)
    {
        case DiscretePolicy::midpoint:
            return t < 0.5 ? a : b;
        case DiscretePolicy::atStart:
            return t <= 0 ? a : b;
        case DiscretePolicy::atEnd:
            return t >= 1 ? b : a;
        case DiscretePolicy::hold:
            return a;
    }
    return {};
}

std::vector<MorphEngine::Change> MorphEngine::update (Micros now)
{
    if (! moving || double (now - lastUpdate) < 1e6 / config.updateHz)
        return {};
    const double dtMs = std::min (double (now - lastUpdate) / 1000.0, 100.0);
    lastUpdate = now;
    position = config.smoothingMs <= 0 ? target : position + (target - position) * (1 - std::exp (-dtMs / config.smoothingMs));
    if (std::abs (target - position) < 0.001)
    {
        position = target;
        moving = false;
    }
    if (! config.ready())
        return {};

    std::vector<Change> out;
    for (auto d : allDevices)
    {
        const auto i = index (d);
        const auto& spec = registry.device (d);
        const auto add = [&] (int p)
        {
            const auto& ps = spec.parameters[static_cast<std::size_t> (p)];
            const auto ia = config.a.params[i].find (ps.id), ib = config.b.params[i].find (ps.id);
            if (ps.transient || ia == config.a.params[i].end() || ib == config.b.params[i].end())
                return;
            if (auto v = interpolate (ps, ia->second, ib->second, position))
                if (auto it = last[i].find (p); it == last[i].end() || it->second != *v)
                {
                    last[i][p] = *v;
                    out.push_back ({ d, p, *v });
                }
        };
        add (spec.machineIndex()); // machine first, its parameters afterwards
        for (int p = 0; p < static_cast<int> (spec.parameters.size()); ++p)
            if (p != spec.machineIndex())
                add (p);
    }
    return out;
}
} // namespace sdc
