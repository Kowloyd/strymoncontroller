#include "MidiTransport.h"

namespace sdc
{
bool MidiTransport::enqueueCommand (const std::vector<MidiMsg>& ms)
{
    if (! room (ms.size()))
        return false;
    bool first = true;
    for (auto& m : ms)
    {
        commands.push_back ({ m, first ? 0 : Micros (config.gestureMs) * 1000, 0 });
        first = false;
    }
    return true;
}

bool MidiTransport::enqueuePreset (const std::vector<MidiMsg>& ms)
{
    changes.clear();
    parameters.clear();
    lastSent.clear();
    if (ms.empty() || ! room (ms.size()))
        return false;
    for (auto& m : ms)
        changes.push_back ({ m, 0, m.isPC() ? Micros (config.presetSettleMs) * 1000 : 0 });
    return true;
}

bool MidiTransport::enqueueMachine (const MidiMsg& m)
{
    for (auto& q : changes)
        if (q.msg.isCC() && q.msg.d[1] == m.d[1])
        {
            q.msg = m;
            ++counters.coalesced;
            return true;
        }
    if (! room (1))
        return false;
    changes.push_back ({ m, 0, Micros (config.machineSettleMs) * 1000 });
    return true;
}

bool MidiTransport::enqueueParameter (const MidiMsg& m)
{
    for (auto& q : parameters)
        if (q.msg.d[0] == m.d[0] && q.msg.d[1] == m.d[1])
        {
            q.msg = m;
            ++counters.coalesced;
            return true;
        }
    if (! room (1))
        return false;
    parameters.push_back ({ m });
    return true;
}

void MidiTransport::clear()
{
    commands.clear();
    changes.clear();
    parameters.clear();
    lastSent.clear();
}

void MidiTransport::pump (Micros now, std::vector<MidiMsg>& out)
{
    if (lastPump >= 0)
        tokens = std::min (4.0, tokens + double (now - lastPump) * 1e-6 * config.maxMessagesPerSecond);
    lastPump = now;
    const auto emit = [&] (const MidiMsg& m)
    {
        out.push_back (m);
        tokens -= 1;
        ++counters.sent;
    };

    while (tokens >= 1)
    {
        if (! commands.empty() && now - lastCommand >= commands.front().gapBefore)
        {
            emit (commands.front().msg);
            commands.pop_front();
            lastCommand = now;
        }
        else if (now < holdUntil)
            return;
        else if (! changes.empty())
        {
            const auto i = changes.front();
            changes.pop_front();
            emit (i.msg);
            if (i.holdAfter > 0)
                holdUntil = now + i.holdAfter;
        }
        else if (! parameters.empty())
        {
            const auto m = parameters.front().msg;
            parameters.pop_front();
            const auto it = lastSent.find (m.d[1]);
            if (it != lastSent.end() && it->second == m.d[2])
            {
                ++counters.duplicates;
                continue;
            }
            lastSent[m.d[1]] = m.d[2];
            emit (m);
        }
        else
            return;
    }
}
} // namespace sdc
