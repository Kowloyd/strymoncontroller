#include "SceneManager.h"

namespace sdc
{
Json Scene::toJson() const
{
    Json j = Json::object(), mv = Json::array(), r = Json::array();
    for (auto v : macroValues)
        mv.push (v);
    for (auto& x : routing)
        r.push (x.toJson());
    j.set ("name", name)
        .set ("description", description)
        .set ("category", category)
        .set ("colour", static_cast<double> (colour))
        .set ("state", state.toJson())
        .set ("macros", mv)
        .set ("clock", clock.toJson())
        .set ("routing", r)
        .set ("recallRouting", recallRouting)
        .set ("morphPosition", morphPosition);
    if (! morph.a.empty() || ! morph.b.empty())
        j.set ("morph", morph.toJson());
    return j;
}

Scene Scene::fromJson (const Json& j, const ParameterRegistry& r)
{
    Scene s;
    s.name = j["name"].strOr ("Scene");
    s.description = j["description"].strOr ("");
    s.category = j["category"].strOr ("");
    s.colour = static_cast<std::uint32_t> (std::clamp (j["colour"].numOr (0xff4fb3a5), 0.0, 4294967295.0));
    s.state = MorphState::fromJson (j["state"], r);
    for (std::size_t i = 0; i < std::min<std::size_t> (numMacros, j["macros"].items().size()); ++i)
        s.macroValues[i] = std::clamp (j["macros"].items()[i].numOr (0), 0.0, 1.0);
    s.morph = MorphConfig::fromJson (j["morph"], r);
    s.morphPosition = std::clamp (j["morphPosition"].numOr (0), 0.0, 1.0);
    s.clock = ClockConfig::fromJson (j["clock"]);
    s.routing[0].channel = 2;
    s.routing[1].channel = 3;
    for (std::size_t i = 0; i < std::min<std::size_t> (2, j["routing"].items().size()); ++i)
        s.routing[i] = RouteConfig::fromJson (j["routing"].items()[i], s.routing[i]);
    s.recallRouting = j["recallRouting"].boolOr (false);
    return s;
}

Json SceneManager::toJson() const
{
    Json j = Json::object();
    for (int i = 0; i < numScenes; ++i)
        if (auto* s = get (i))
            j.set (std::to_string (i + 1), s->toJson());
    return j;
}

void SceneManager::fromJson (const Json& j)
{
    for (auto& s : scenes)
        s.reset();
    for (int i = 0; i < numScenes; ++i)
        if (auto& e = j[std::to_string (i + 1)]; e.isObject())
            set (i, Scene::fromJson (e, registry));
}
} // namespace sdc
