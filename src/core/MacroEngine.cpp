#include "MacroEngine.h"

namespace sdc
{
MacroEngine::MacroEngine()
{
    static constexpr const char* names[]{
        "SPACE", "ECHO", "DEPTH", "MOVEMENT", "SHIMMER", "TEXTURE", "INFINITE", "MASTER MORPH"
    };
    const auto a = [] (const char* t, double lo = 0, double hi = 1)
    {
        MacroAssignment m;
        m.target = t;
        m.min = lo;
        m.max = hi;
        return m;
    };
    for (std::size_t i = 0; i < numMacros; ++i)
        macros[i].name = names[i];
    macros[0].assignments = { a ("bs_decay", 0.1, 0.9), a ("bs_mix", 0, 0.7) };
    macros[1].assignments = { a ("tl_repeats", 0, 0.75), a ("tl_mix", 0, 0.7) };
    macros[2].assignments = { a ("bs_pre_delay", 0, 0.5), a ("tl_depth", 0, 0.6) };
    macros[3].assignments = { a ("bs_mod", 0, 0.8), a ("tl_speed", 0, 0.6) };
    macros[4].assignments = { a ("bs_shimmer_amount") };
    macros[5].assignments = { a ("tl_grit", 0, 0.8), a ("tl_smear") };
    macros[6].assignments = { a ("bs_hold"), a ("tl_infinite") };
    macros[7].assignments = { a ("morph_position") };
}

std::vector<MacroEngine::Output> MacroEngine::setValue (int i, double v)
{
    if (i < 0 || i >= numMacros)
        return {};
    auto& m = macros[static_cast<std::size_t> (i)];
    m.value = std::isfinite (v) ? std::clamp (v, 0.0, 1.0) : 0;
    std::vector<Output> out;
    if (m.enabled)
        for (auto& a : m.assignments)
            if (a.enabled)
                out.push_back ({ a.target, a.evaluate (m.value) });
    return out;
}

std::vector<int> MacroEngine::macrosForCC (int channel, int cc) const
{
    std::vector<int> r;
    for (int i = 0; i < numMacros; ++i)
        if (auto& m = macros[static_cast<std::size_t> (i)]; m.midiCC == cc && (m.midiChannel == 0 || m.midiChannel == channel))
            r.push_back (i);
    return r;
}

Json MacroEngine::toJson() const
{
    Json arr = Json::array();
    for (auto& m : macros)
    {
        Json j = Json::object(), as = Json::array();
        for (auto& a : m.assignments)
        {
            Json e = Json::object();
            e.set ("target", a.target)
                .set ("min", a.min)
                .set ("max", a.max)
                .set ("scale", a.scale)
                .set ("invert", a.invert)
                .set ("enabled", a.enabled)
                .set ("curve", a.curve.toJson())
                .set ("group", a.group);
            as.push (e);
        }
        j.set ("name", m.name)
            .set ("value", m.value)
            .set ("enabled", m.enabled)
            .set ("midiCC", m.midiCC)
            .set ("midiChannel", m.midiChannel)
            .set ("assignments", as);
        arr.push (j);
    }
    return arr;
}

void MacroEngine::fromJson (const Json& arr)
{
    for (std::size_t i = 0; i < std::min<std::size_t> (numMacros, arr.items().size()); ++i)
    {
        const auto& j = arr.items()[i];
        auto& m = macros[i];
        m.name = j["name"].strOr (m.name);
        m.value = std::clamp (j["value"].numOr (0), 0.0, 1.0);
        m.enabled = j["enabled"].boolOr (true);
        m.midiCC = std::clamp (j["midiCC"].intOr (-1), -1, 127);
        m.midiChannel = std::clamp (j["midiChannel"].intOr (0), 0, 16);
        m.assignments.clear();
        for (auto& e : j["assignments"].items())
        {
            if (m.assignments.size() >= 64)
                break;
            MacroAssignment a;
            a.target = e["target"].strOr ("");
            a.min = std::clamp (e["min"].numOr (0), 0.0, 1.0);
            a.max = std::clamp (e["max"].numOr (1), 0.0, 1.0);
            a.scale = std::clamp (e["scale"].numOr (1), 0.0, 4.0);
            a.invert = e["invert"].boolOr (false);
            a.enabled = e["enabled"].boolOr (true);
            a.curve = Curve::fromJson (e["curve"]);
            a.group = e["group"].strOr ("");
            if (! a.target.empty())
                m.assignments.push_back (std::move (a));
        }
    }
}
} // namespace sdc
