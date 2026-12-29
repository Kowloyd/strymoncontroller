#include "MidiClockEngine.h"

namespace sdc
{
Json ClockConfig::toJson() const
{
    Json j = Json::object();
    j.set ("source", static_cast<int> (source))
        .set ("bpm", bpm)
        .set ("send", Json::Array{ send[0], send[1] })
        .set ("division", Json::Array{ division[0], division[1] })
        .set ("sendTransport", sendTransport);
    return j;
}

ClockConfig ClockConfig::fromJson (const Json& j)
{
    ClockConfig c;
    c.source = static_cast<ClockSource> (std::clamp (j["source"].intOr (0), 0, 3));
    c.bpm = std::clamp (j["bpm"].numOr (120), minBpm, maxBpm);
    for (std::size_t i = 0; i < 2; ++i)
    {
        if (i < j["send"].items().size())
            c.send[i] = j["send"].items()[i].boolOr (false);
        if (i < j["division"].items().size())
            c.division[i] = std::clamp (j["division"].items()[i].intOr (unityDivision), 0, numDivisions - 1);
    }
    c.sendTransport = j["sendTransport"].boolOr (false);
    return c;
}

int ClockGenerator::pump (double bpm, Micros now)
{
    if (! (bpm > 0))
    {
        running = false;
        return 0;
    }
    const double iv = intervalUs (bpm), t = static_cast<double> (now);
    if (! running)
    {
        running = true;
        last = t;
        next = t + iv;
        return 1;
    }
    next = last + iv; // follows tempo changes without a phase jump
    if (t - next > 4 * iv)
    {
        last = t;
        next = t + iv;
        return 1;
    } // long stall: resynchronise instead of bursting
    int n = 0;
    while (next <= t)
    {
        ++n;
        last = next;
        next += iv;
    }
    return n;
}

void ClockFollower::tick (Micros now)
{
    if (! times.empty() && (now - times.back() > 250000 || now < times.back()))
        times.clear();
    times.push_back (now);
    if (times.size() > 49)
        times.pop_front();
}

std::optional<double> ClockFollower::bpm (Micros now) const
{
    if (times.size() < 25 || now - times.back() > 500000)
        return {};
    const double b = 60.0e6 * double (times.size() - 1) / (24.0 * double (times.back() - times.front()));
    return b >= 10 && b <= 400 ? std::optional (b) : std::nullopt;
}

double ClockFollower::jitterMs() const
{
    if (times.size() < 3)
        return 0;
    const double mean = double (times.back() - times.front()) / double (times.size() - 1);
    double sum = 0;
    for (std::size_t i = 1; i < times.size(); ++i)
    {
        const double e = double (times[i] - times[i - 1]) - mean;
        sum += e * e;
    }
    return std::sqrt (sum / double (times.size() - 1)) / 1000.0;
}

std::optional<double> TapTempo::tap (Micros now)
{
    if (! taps.empty() && now - taps.back() > 3000000)
        taps.clear();
    taps.push_back (now);
    if (taps.size() > 5)
        taps.pop_front();
    if (taps.size() < 2 || taps.back() <= taps.front())
        return {};
    return std::clamp (60.0e6 * double (taps.size() - 1) / double (taps.back() - taps.front()), minBpm, maxBpm);
}
} // namespace sdc
