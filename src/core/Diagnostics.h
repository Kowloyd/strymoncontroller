#pragma once
#include "Types.h"
#include <deque>

namespace sdc
{
enum class LogKind
{
    sent,
    received,
    echo,
    info,
    warning,
    simulated
};

struct LogEntry
{
    Micros at = 0;
    LogKind kind = LogKind::info;
    std::string source, text;
    std::uint64_t serial = 0;
};

/** Bounded MIDI monitor and event log. */
class DiagnosticsEngine
{
public:
    static constexpr std::size_t capacity = 400;
    bool monitorClock = false;

    void add (Micros at, LogKind k, std::string source, std::string text)
    {
        if (k == LogKind::warning)
            ++warningCount;
        entries.push_back ({ at, k, std::move (source), std::move (text), ++serial });
        if (entries.size() > capacity)
            entries.pop_front();
    }

    std::vector<LogEntry> since (std::uint64_t s) const
    {
        std::vector<LogEntry> r;
        for (auto& e : entries)
            if (e.serial > s)
                r.push_back (e);
        return r;
    }

    void clear ()
    {
        entries.clear();
        warningCount = 0;
    }

    std::uint64_t warnings () const { return warningCount; }

    static std::string describe (const MidiMsg& m)
    {
        if (m.isCC())
            return "ch" + std::to_string (m.channel()) + "  CC " + std::to_string (m.d[1]) + " = " + std::to_string (m.d[2]);
        if (m.isPC())
            return "ch" + std::to_string (m.channel()) + "  PC " + std::to_string (m.d[1]);
        static constexpr char hex[] = "0123456789ABCDEF";
        std::string s;
        for (int i = 0; i < m.size; ++i)
        {
            const auto b = m.d[static_cast<std::size_t> (i)];
            s += hex[b >> 4];
            s += hex[b & 15];
            s += ' ';
        }
        return s;
    }

private:
    std::deque<LogEntry> entries;
    std::uint64_t serial = 0, warningCount = 0;
};
} // namespace sdc
