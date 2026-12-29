#pragma once
#include "Json.h"
#include "Types.h"
#include <cmath>
#include <deque>

namespace sdc
{
enum class ClockSource
{
    off,
    internal,
    host,
    external
};

struct TempoDivision
{
    const char* name;
    double factor;
};

inline constexpr TempoDivision tempoDivisions[]{ { "1/4x", 0.25 }, { "1/2x", 0.5 },       { "2/3x", 2.0 / 3.0 }, { "3/4x", 0.75 },
                                                 { "1x", 1.0 },    { "4/3x", 4.0 / 3.0 }, { "3/2x", 1.5 },       { "2x", 2.0 } };
inline constexpr int unityDivision = 4, numDivisions = 8;
inline constexpr double minBpm = 20, maxBpm = 300;

struct ClockConfig
{
    ClockSource source = ClockSource::off;
    double bpm = 120;
    bool send[2]{ false, false };
    int division[2]{ unityDivision, unityDivision };
    bool sendTransport = false; // Start/Stop: not mentioned in either manual, hence off by default
    Json toJson () const;
    static ClockConfig fromJson (const Json&);
};

/** Drift-free 24 ppqn generator for direct MIDI ports. */
class ClockGenerator
{
public:
    static double intervalUs (double bpm) { return 60.0e6 / (bpm * 24.0); }

    void stop () { running = false; }

    bool isRunning () const { return running; }

    /** Returns how many ticks are due; more than one only after a very short stall. bpm <= 0 stops. */
    int pump (double bpm, Micros now);

    Micros nextDue () const { return static_cast<Micros> (next); }

private:
    bool running = false;
    double last = 0, next = 0;
};

/** Sample-accurate 24 ppqn generator for the plugin's own MIDI output. Real-time safe. */
class BlockClock
{
public:
    template <typename Fn>
    void process (double bpm, double sampleRate, int numSamples, Fn&& tick) noexcept
    {
        if (! (bpm > 0) || ! (sampleRate > 0))
        {
            phase = 0;
            return;
        }
        const double interval = sampleRate * 60.0 / (bpm * 24.0);
        double t = (1.0 - phase) * interval;
        if (phase <= 0)
            t = 0;
        for (; t < numSamples; t += interval)
            tick (static_cast<int> (t));
        phase = std::clamp (1.0 - (t - numSamples) / interval, 1e-12, 1.0);
    }

    void reset () noexcept { phase = 0; }

private:
    double phase = 0; // 0 = emit immediately
};

/** Measures incoming MIDI clock. */
class ClockFollower
{
public:
    void tick (Micros now);
    std::optional<double> bpm (Micros now) const; // empty until a full beat was measured, or when the clock stopped
    double jitterMs () const;

    bool stable (Micros now) const { return bpm (now).has_value() && jitterMs() < 2.0; }

    void reset () { times.clear(); }

private:
    std::deque<Micros> times;
};

class TapTempo
{
public:
    std::optional<double> tap (Micros now);

private:
    std::deque<Micros> taps;
};
} // namespace sdc
