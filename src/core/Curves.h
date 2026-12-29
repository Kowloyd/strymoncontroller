#pragma once
#include "Json.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace sdc
{
enum class CurveType
{
    linear,
    exponential,
    logarithmic,
    sCurve,
    custom
};
inline constexpr const char* curveNames[]{ "Linear", "Exponential", "Logarithmic", "S-Curve", "Custom" };

/** Monotonic-domain mapping 0..1 -> 0..1. Endpoints of the built-in curves are exact. */
struct Curve
{
    CurveType type = CurveType::linear;
    std::vector<std::pair<double, double>> points; // custom breakpoints, sorted by x

    double operator() (double t) const
    {
        t = std::isfinite (t) ? std::clamp (t, 0.0, 1.0) : 0.0;
        constexpr double k = 4.0;
        switch (type)
        {
            case CurveType::exponential:
                return std::expm1 (k * t) / std::expm1 (k);
            case CurveType::logarithmic:
                return std::log1p (std::expm1 (k) * t) / k;
            case CurveType::sCurve:
                return t * t * (3 - 2 * t);
            case CurveType::custom:
                break;
            case CurveType::linear:
                return t;
        }
        double x0 = 0, y0 = 0;
        for (auto [x1, y1] : points)
        {
            if (t <= x1)
                return x1 > x0 ? y0 + (y1 - y0) * (t - x0) / (x1 - x0) : y1;
            x0 = x1;
            y0 = y1;
        }
        return x0 < 1 ? y0 + (1 - y0) * (t - x0) / (1 - x0) : y0;
    }

    Json toJson () const
    {
        Json j = Json::object();
        j.set ("type", static_cast<int> (type));
        if (! points.empty())
        {
            Json a = Json::array();
            for (auto& [x, y] : points)
                a.push (Json::Array{ x, y });
            j.set ("points", a);
        }
        return j;
    }

    static Curve fromJson (const Json& j)
    {
        Curve c;
        c.type = static_cast<CurveType> (std::clamp (j["type"].intOr (0), 0, 4));
        for (auto& p : j["points"].items())
            if (p.items().size() == 2 && c.points.size() < 64)
                c.points.emplace_back (std::clamp (p.items()[0].numOr (0), 0.0, 1.0),
                                       std::clamp (p.items()[1].numOr (0), 0.0, 1.0));
        std::sort (c.points.begin(), c.points.end());
        return c;
    }
};
} // namespace sdc
