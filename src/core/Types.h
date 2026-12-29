#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sdc
{
using Micros = std::int64_t;

enum class DeviceId
{
    timeline = 0,
    bigsky = 1
};
inline constexpr int numDevices = 2;
inline constexpr std::array<DeviceId, 2> allDevices{ DeviceId::timeline, DeviceId::bigsky };

inline constexpr std::size_t index (DeviceId d) { return static_cast<std::size_t> (d); }

/** SYNCED means the pedal itself reported the value. Transmitting is never enough. */
enum class SyncState
{
    unknown,
    pending,
    synced
};

/** A short MIDI message (1-3 bytes). Trivially copyable so it can cross real-time FIFOs. */
struct MidiMsg
{
    std::array<std::uint8_t, 3> d{};
    std::uint8_t size = 0;

    static constexpr std::uint8_t data (int v) { return static_cast<std::uint8_t> (std::clamp (v, 0, 127)); }

    static constexpr std::uint8_t status (int type, int channel)
    {
        return static_cast<std::uint8_t> (type | (std::clamp (channel, 1, 16) - 1));
    }

    static constexpr MidiMsg cc (int channel, int number, int value)
    {
        return { { status (0xB0, channel), data (number), data (value) }, 3 };
    }

    static constexpr MidiMsg pc (int channel, int program) { return { { status (0xC0, channel), data (program), 0 }, 2 }; }

    static constexpr MidiMsg realtime (std::uint8_t b) { return { { b, 0, 0 }, 1 }; }

    constexpr bool isChannel () const { return size > 0 && d[0] >= 0x80 && d[0] < 0xF0; }

    constexpr int channel () const { return isChannel() ? (d[0] & 0x0F) + 1 : 0; }

    constexpr bool isCC () const { return size == 3 && (d[0] & 0xF0) == 0xB0; }

    constexpr bool isPC () const { return size >= 2 && (d[0] & 0xF0) == 0xC0; }

    constexpr bool isRealtime () const { return size == 1 && d[0] >= 0xF8; }

    friend constexpr bool operator== (const MidiMsg&, const MidiMsg&) = default;
};

namespace rt
{
inline constexpr std::uint8_t clock = 0xF8, start = 0xFA, cont = 0xFB, stop = 0xFC;
}

/** Parameter id -> logical value. Only values that are actually known are stored. */
using Snapshot = std::map<std::string, int>;
using Bytes = std::vector<std::uint8_t>;
} // namespace sdc
