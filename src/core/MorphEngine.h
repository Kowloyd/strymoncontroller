#pragma once
#include "Curves.h"
#include "ParameterRegistry.h"

namespace sdc
{
/** How on/off, enumerated and machine parameters behave. They are never interpolated. */
enum class DiscretePolicy
{
    midpoint,
    atStart,
    atEnd,
    hold
};
inline constexpr const char* discretePolicyNames[]{ "Switch at 50 %", "Switch when leaving A", "Switch when reaching B",
                                                    "Keep A" };

struct MorphState
{
    Snapshot params[2];
    std::optional<int> presets[2];

    bool empty () const { return params[0].empty() && params[1].empty(); }

    Json toJson () const;
    static MorphState fromJson (const Json&, const ParameterRegistry&);
};

Json snapshotToJson (const Snapshot&);
Snapshot snapshotFromJson (const Json&, const DeviceSpec&); // drops unknown ids and out-of-range values

struct MorphConfig
{
    MorphState a, b;
    std::string nameA, nameB;
    Curve curve;
    std::map<std::string, Curve> parameterCurves; // by host id
    DiscretePolicy discrete = DiscretePolicy::midpoint;
    double smoothingMs = 60, updateHz = 40;
    bool switchPresets = false; // ordered preset change at the 50 % point

    bool ready () const { return ! a.empty() && ! b.empty(); }

    Json toJson () const;
    static MorphConfig fromJson (const Json&, const ParameterRegistry&);
};

class MorphEngine
{
public:
    struct Change
    {
        DeviceId device;
        int parameter;
        int value;
    };

    explicit MorphEngine (const ParameterRegistry& r) : registry (r) {}

    void setConfig (MorphConfig c)
    {
        config = std::move (c);
        restart();
    }

    const MorphConfig& configuration () const { return config; }

    MorphConfig& edit ()
    {
        restart();
        return config;
    }

    /** Moves the target. The first call after restart() emits every value at that position. */
    void setTarget (double t)
    {
        target = std::clamp (t, 0.0, 1.0);
        moving = true;
    }

    /** Adopts a position without sending anything (state restore). */
    void setSilently (double t)
    {
        target = position = std::clamp (t, 0.0, 1.0);
        moving = false;
        restart();
    }

    double targetPosition () const { return target; }

    double currentPosition () const { return position; }

    bool isMoving () const { return moving; }

    /** Emits only changed values, at most updateHz times per second. */
    std::vector<Change> update (Micros now);
    std::optional<int> interpolate (const ParameterSpec&, int a, int b, double t) const;

    const MorphState& nearest () const { return position < 0.5 ? config.a : config.b; }

    void restart ()
    {
        last[0].clear();
        last[1].clear();
    }

private:
    const ParameterRegistry& registry;
    MorphConfig config;
    double target = 0, position = 0;
    bool moving = false;
    Micros lastUpdate = 0;
    std::map<int, int> last[2];
};
} // namespace sdc
