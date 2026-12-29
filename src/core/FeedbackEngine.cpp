#include "FeedbackEngine.h"

namespace sdc
{
void FeedbackEngine::onTransmitted (int p, int v, Micros now)
{
    auto& r = recent[static_cast<std::size_t> (p)];
    r.push_back ({ v, now });
    if (r.size() > 32)
        r.pop_front();
}

FeedbackEngine::Result FeedbackEngine::onReceived (int p, int v, Micros now)
{
    auto& r = recent[static_cast<std::size_t> (p)];
    while (! r.empty() && now - r.front().at > Micros (config.echoWindowMs) * 1000)
        r.pop_front();

    for (auto it = r.begin(); it != r.end(); ++it)
        if (it->value == v)
        {
            r.erase (r.begin(), it + 1); // each transmission explains at most one echo
            auto& s = at (p);
            if (config.echoConfirms && s.value == v)
            {
                s.sync = SyncState::synced;
                return Result::confirmed;
            }
            return Result::echo;
        }
    at (p) = { v, SyncState::synced };
    return Result::hardwareChange;
}

void FeedbackEngine::invalidateAll()
{
    for (auto& s : states)
        s = {};
    for (auto& r : recent)
        r.clear();
}
} // namespace sdc
