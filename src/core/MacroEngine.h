#pragma once
#include "Curves.h"
#include "ParameterRegistry.h"

namespace sdc
{
inline constexpr int numMacros = 8;

struct MacroAssignment
{
    std::string target; // host id ("tl_mix") or "morph_position"
    double min = 0, max = 1, scale = 1;
    bool invert = false, enabled = true;
    Curve curve;
    std::string group;

    double evaluate (double macro) const
    {
        double t = curve (macro);
        if (invert)
            t = 1 - t;
        return std::clamp (min + (max - min) * std::clamp (t * scale, 0.0, 1.0), 0.0, 1.0);
    }
};

struct Macro
{
    std::string name;
    double value = 0;
    bool enabled = true;
    int midiCC = -1, midiChannel = 0; // -1 = unmapped, channel 0 = omni
    std::vector<MacroAssignment> assignments;
};

class MacroEngine
{
public:
    struct Output
    {
        std::string target;
        double normalised;
    };

    MacroEngine();

    std::array<Macro, numMacros>& all () { return macros; }

    const std::array<Macro, numMacros>& all () const { return macros; }

    /** Stores the value and returns what the assignments resolve to. */
    std::vector<Output> setValue (int macro, double v);
    std::vector<int> macrosForCC (int channel, int cc) const;
    Json toJson () const;
    void fromJson (const Json&);

private:
    std::array<Macro, numMacros> macros;
};
} // namespace sdc
