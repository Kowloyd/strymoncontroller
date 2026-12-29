#include "SysExManager.h"

namespace sdc
{
bool SysExManager::wellFormed (const Bytes& b)
{
    if (b.size() < 3 || b.size() > maxMessage || b.front() != 0xF0 || b.back() != 0xF7)
        return false;
    return std::all_of (b.begin() + 1, b.end() - 1, [] (auto x) { return x < 0x80; });
}

bool SysExManager::receive (DeviceId d, const Bytes& b)
{
    if (! armed || armed->device != d || ! wellFormed (b) || armed->messages.size() >= maxMessages)
        return false;
    armed->messages.push_back (b);
    return true;
}

std::optional<SysExManager::Capture> SysExManager::finish()
{
    auto c = std::move (armed);
    armed.reset();
    return c && ! c->messages.empty() ? c : std::nullopt;
}

bool SysExManager::replay (const Capture& c, DeviceId dest, int gapMs)
{
    if (c.device != dest || c.messages.empty() || ! std::all_of (c.messages.begin(), c.messages.end(), wellFormed))
        return false;
    for (auto& m : c.messages)
        queue.emplace_back (dest, m);
    gap = Micros (gapMs) * 1000;
    return true;
}

std::optional<std::pair<DeviceId, Bytes>> SysExManager::nextToSend (Micros now)
{
    if (queue.empty() || now < nextAt)
        return {};
    auto r = std::move (queue.front());
    queue.pop_front();
    nextAt = now + gap + Micros (r.second.size()) * 320; // 31250 baud: 320 us per byte
    return r;
}

Json SysExManager::toJson (const Capture& c)
{
    static constexpr char hex[] = "0123456789abcdef";
    Json j = Json::object(), a = Json::array();
    for (auto& m : c.messages)
    {
        std::string s;
        for (auto b : m)
        {
            s += hex[b >> 4];
            s += hex[b & 15];
        }
        a.push (s);
    }
    return j.set ("device", c.device == DeviceId::timeline ? "timeline" : "bigsky").set ("name", c.name).set ("messages", a);
}

std::optional<SysExManager::Capture> SysExManager::fromJson (const Json& j)
{
    Capture c;
    const auto dev = j["device"].strOr ("");
    if (dev != "timeline" && dev != "bigsky")
        return {};
    c.device = dev == "timeline" ? DeviceId::timeline : DeviceId::bigsky;
    c.name = j["name"].strOr ("Dump");
    const auto nib = [] (char x)
    {
        return x >= '0' && x <= '9' ? x - '0' : x >= 'a' && x <= 'f' ? x - 'a' + 10 : -1;
    };
    for (auto& e : j["messages"].items())
    {
        const auto s = e.strOr ("");
        Bytes b;
        if (s.size() % 2 != 0 || s.size() / 2 > maxMessage || c.messages.size() >= maxMessages)
            return {};
        for (std::size_t i = 0; i < s.size(); i += 2)
        {
            const int h = nib (s[i]), l = nib (s[i + 1]);
            if (h < 0 || l < 0)
                return {};
            b.push_back (static_cast<std::uint8_t> (h * 16 + l));
        }
        if (! wellFormed (b))
            return {};
        c.messages.push_back (std::move (b));
    }
    return c.messages.empty() ? std::nullopt : std::optional (c);
}

Bytes SysExManager::toSyx (const Capture& c)
{
    Bytes r;
    for (auto& m : c.messages)
        r.insert (r.end(), m.begin(), m.end());
    return r;
}
} // namespace sdc
