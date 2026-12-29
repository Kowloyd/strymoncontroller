#pragma once
#include "Types.h"
#include <deque>

namespace sdc
{
struct TransportConfig
{
    double maxMessagesPerSecond = 250; // DIN MIDI tops out near 1000 three-byte messages/s
    int presetSettleMs = 120;          // pause after Program Change before parameters are sent
    int machineSettleMs = 40;          // pause after a machine change
    int gestureMs = 30;                // footswitch down -> up
};

struct TransportStats
{
    std::uint64_t sent = 0, duplicates = 0, coalesced = 0, dropped = 0;
};

/** Bounded, prioritised, rate-limited output queue for ONE device. Not thread-safe; owned by ApplicationCore.
    Priority: commands, then preset/machine changes, then parameters. Clock bypasses it entirely. */
class MidiTransport
{
public:
    static constexpr std::size_t maxQueued = 512;

    void configure (const TransportConfig& c) { config = c; }

    const TransportConfig& configuration () const { return config; }

    bool enqueueCommand (const std::vector<MidiMsg>&);
    /** Discards queued parameters (they belong to the previous preset) and holds later ones until the pedal settles. */
    bool enqueuePreset (const std::vector<MidiMsg>&);
    bool enqueueMachine (const MidiMsg&);
    /** A newer value for the same CC replaces the queued one. */
    bool enqueueParameter (const MidiMsg&);

    /** Appends everything that may be sent now. */
    void pump (Micros now, std::vector<MidiMsg>& out);

    /** The pedal changed this controller itself, so the last transmitted value no longer describes it. */
    void forget (int cc) { lastSent.erase (cc); }

    void forgetAll () { lastSent.clear(); }

    void clear ();

    bool idle () const { return commands.empty() && changes.empty() && parameters.empty(); }

    std::size_t queued () const { return commands.size() + changes.size() + parameters.size(); }

    const TransportStats& stats () const { return counters; }

private:
    struct Item
    {
        MidiMsg msg;
        Micros gapBefore = 0, holdAfter = 0;
    };

    bool room (std::size_t n)
    {
        if (queued() + n <= maxQueued)
            return true;
        counters.dropped += n;
        return false;
    }

    TransportConfig config;
    std::deque<Item> commands, changes, parameters;
    std::map<int, int> lastSent;
    Micros lastCommand = 0, holdUntil = 0, lastPump = -1;
    double tokens = 4;
    TransportStats counters;
};
} // namespace sdc
