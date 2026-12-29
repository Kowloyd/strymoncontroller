#pragma once
#include "ParameterRegistry.h"
#include <deque>

namespace sdc
{
struct FeedbackConfig
{
    int echoWindowMs = 300;
    /** Off by default: with MIDI THROUGH set to THRU/MERGE a pedal repeats whatever it receives,
        which proves the cable works but not that the value was applied. */
    bool echoConfirms = false;
};

struct ParameterState
{
    std::optional<int> value; // empty = genuinely unknown, never invented
    SyncState sync = SyncState::unknown;
};

/** Knowledge about one pedal, with loop protection. */
class FeedbackEngine
{
public:
    enum class Result
    {
        hardwareChange,
        confirmed,
        echo
    };

    explicit FeedbackEngine (const DeviceSpec& s) : states (s.parameters.size()), recent (s.parameters.size()) {}

    void configure (const FeedbackConfig& c) { config = c; }

    const FeedbackConfig& configuration () const { return config; }

    void onQueued (int p, int v)
    {
        auto& s = at (p);
        s.value = v;
        s.sync = SyncState::pending;
    }

    void onLocalOnly (int p, int v)
    {
        auto& s = at (p);
        s.value = v;
        s.sync = SyncState::unknown;
    } // nothing was sent

    void onTransmitted (int p, int v, Micros now);
    Result onReceived (int p, int v, Micros now);
    /** After a preset change nothing is known until the pedal reports it. */
    void invalidateAll ();

    /** The connection was lost: values stay visible, but no longer count as confirmed. */
    void demoteAll ()
    {
        for (auto& s : states)
            s.sync = SyncState::unknown;
    }

    const ParameterState& state (int p) const { return states[static_cast<std::size_t> (p)]; }

    std::size_t size () const { return states.size(); }

private:
    struct Sent
    {
        int value;
        Micros at;
    };

    ParameterState& at (int p) { return states[static_cast<std::size_t> (p)]; }

    std::vector<ParameterState> states;
    std::vector<std::deque<Sent>> recent;
    FeedbackConfig config;
};
} // namespace sdc
