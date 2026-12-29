#pragma once
#include "Json.h"
#include "Types.h"
#include <deque>
#include <optional>

namespace sdc
{
/** Opaque capture and replay of preset dumps.

    The manuals document only that a dump started on the pedal (GLOBLS > PR DMP) can be recorded by a MIDI recorder.
    The message layout and any "request" command are NOT documented, so this class never decodes, edits or invents
    SysEx: it stores the exact bytes and can play the same bytes back to the same type of pedal. */
class SysExManager
{
public:
    static constexpr std::size_t maxMessage = 64 * 1024, maxMessages = 1024;

    struct Capture
    {
        DeviceId device{};
        std::string name;
        std::vector<Bytes> messages;
    };

    void arm (DeviceId d, std::string name) { armed = Capture{ d, std::move (name), {} }; }

    bool isArmed () const { return armed.has_value(); }

    std::size_t armedCount () const { return armed ? armed->messages.size() : 0; }

    /** Returns true when stored. Malformed, oversized or foreign messages are rejected. */
    bool receive (DeviceId d, const Bytes&);
    /** Ends the recording; nullopt when nothing arrived. */
    std::optional<Capture> finish ();

    /** Queues the exact recorded bytes. Refuses a capture that was made from the other pedal. */
    bool replay (const Capture&, DeviceId destination, int gapMs = 250);

    void cancelReplay () { queue.clear(); }

    std::size_t replayRemaining () const { return queue.size(); }

    std::optional<std::pair<DeviceId, Bytes>> nextToSend (Micros now);

    static bool wellFormed (const Bytes&);
    static Json toJson (const Capture&);
    static std::optional<Capture> fromJson (const Json&);
    static Bytes toSyx (const Capture&);

private:
    std::optional<Capture> armed;
    std::deque<std::pair<DeviceId, Bytes>> queue;
    Micros gap = 0, nextAt = 0;
};
} // namespace sdc
