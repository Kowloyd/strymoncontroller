#pragma once
#include "MacroEngine.h"
#include "MidiClockEngine.h"
#include "MidiRouter.h"
#include "MorphEngine.h"

namespace sdc
{
struct Scene
{
    std::string name, description, category;
    std::uint32_t colour = 0xff4fb3a5;
    MorphState state; // preset references and parameter snapshots of both pedals
    std::array<double, numMacros> macroValues{};
    MorphConfig morph;
    double morphPosition = 0;
    ClockConfig clock;
    std::array<RouteConfig, 2> routing;
    bool recallRouting = false;
    Json toJson () const;
    static Scene fromJson (const Json&, const ParameterRegistry&);
};

class SceneManager
{
public:
    static constexpr int numScenes = 128;

    explicit SceneManager (const ParameterRegistry& r) : registry (r), scenes (numScenes) {}

    static bool valid (int i) { return i >= 0 && i < numScenes; }

    const Scene* get (int i) const { return valid (i) && scenes[std::size_t (i)] ? &*scenes[std::size_t (i)] : nullptr; }

    Scene* get (int i) { return valid (i) && scenes[std::size_t (i)] ? &*scenes[std::size_t (i)] : nullptr; }

    void set (int i, Scene s)
    {
        if (valid (i))
            scenes[std::size_t (i)] = std::move (s);
    }

    void clear (int i)
    {
        if (valid (i))
            scenes[std::size_t (i)].reset();
    }

    bool copy (int from, int to)
    {
        if (! get (from) || ! valid (to))
            return false;
        scenes[std::size_t (to)] = scenes[std::size_t (from)];
        return true;
    }

    int firstFree () const
    {
        for (int i = 0; i < numScenes; ++i)
            if (! get (i))
                return i;
        return -1;
    }

    Json toJson () const;
    void fromJson (const Json&);

private:
    const ParameterRegistry& registry;
    std::vector<std::optional<Scene>> scenes;
};
} // namespace sdc
