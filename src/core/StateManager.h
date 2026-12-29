#pragma once
#include "Json.h"

namespace sdc
{
/** Versioned envelope around everything that is written to disk or into a host session. */
class StateManager
{
public:
    static constexpr int version = 1;

    static std::string wrap (const std::string& kind, Json payload)
    {
        Json j = Json::object();
        return j.set ("format", "sdc-" + kind).set ("version", version).set ("data", std::move (payload)).dump (true);
    }

    /** Returns nullopt and a readable reason instead of loading damaged, foreign or newer data. */
    static std::optional<Json> unwrap (const std::string& kind, std::string_view text, std::string& error)
    {
        auto j = Json::tryParse (text, &error);
        if (! j)
            return {};
        if ((*j)["format"].strOr ("") != "sdc-" + kind)
        {
            error = "This is not a " + kind + " file.";
            return {};
        }
        const int v = (*j)["version"].intOr (0);
        if (v > version)
        {
            error = "The file was written by a newer version.";
            return {};
        }
        if (v < 1 || ! (*j)["data"].isObject())
        {
            error = "The file is damaged.";
            return {};
        }
        return (*j)["data"];
    }
};
} // namespace sdc
