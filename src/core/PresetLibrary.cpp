#include "PresetLibrary.h"
#include <cctype>

namespace sdc
{
namespace
{
std::string lower (std::string s)
{
    for (auto& c : s)
        c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
    return s;
}

Json metaJson (const LibraryMeta& m)
{
    Json t = Json::array();
    for (auto& x : m.tags)
        t.push (x);
    Json j = Json::object();
    return j.set ("name", m.name)
        .set ("category", m.category)
        .set ("notes", m.notes)
        .set ("tags", t)
        .set ("favourite", m.favourite);
}

LibraryMeta metaFrom (const Json& j)
{
    LibraryMeta m{ j["name"].strOr (""), j["category"].strOr (""), j["notes"].strOr (""), {}, j["favourite"].boolOr (false) };
    for (auto& t : j["tags"].items())
        if (t.isString() && m.tags.size() < 32)
            m.tags.push_back (t.str());
    return m;
}
} // namespace

bool LibraryQuery::matches (const LibraryMeta& m) const
{
    if (favouritesOnly && ! m.favourite)
        return false;
    if (! category.empty() && lower (m.category) != lower (category))
        return false;
    if (! tag.empty() && std::none_of (m.tags.begin(), m.tags.end(), [&] (auto& t) { return lower (t) == lower (tag); }))
        return false;
    if (text.empty())
        return true;
    std::string hay = m.name + "\n" + m.category + "\n" + m.notes;
    for (auto& t : m.tags)
        hay += "\n" + t;
    return lower (hay).find (lower (text)) != std::string::npos;
}

int PresetManager::save (LibraryMeta m, Json state)
{
    presets.push_back ({ nextId, std::move (m), std::move (state) });
    return nextId++;
}

const PresetManager::Preset* PresetManager::find (int id) const
{
    for (auto& p : presets)
        if (p.id == id)
            return &p;
    return nullptr;
}

LibraryMeta* PresetManager::editMeta (int id)
{
    for (auto& p : presets)
        if (p.id == id)
            return &p.meta;
    return nullptr;
}

bool PresetManager::overwrite (int id, Json s)
{
    for (auto& p : presets)
        if (p.id == id)
        {
            p.state = std::move (s);
            return true;
        }
    return false;
}

bool PresetManager::rename (int id, const std::string& n)
{
    if (auto* m = editMeta (id); m && ! n.empty())
    {
        m->name = n;
        return true;
    }
    return false;
}

int PresetManager::duplicate (int id)
{
    const auto* p = find (id);
    if (! p)
        return -1;
    auto m = p->meta;
    m.name += " copy";
    auto s = p->state;
    return save (std::move (m), std::move (s));
}

bool PresetManager::remove (int id)
{
    return std::erase_if (presets, [id] (auto& p) { return p.id == id; }) > 0;
}

std::vector<int> PresetManager::search (const LibraryQuery& q) const
{
    std::vector<int> r;
    for (auto& p : presets)
        if (q.matches (p.meta))
            r.push_back (p.id);
    return r;
}

Json PresetManager::exportPreset (int id) const
{
    const auto* p = find (id);
    if (! p)
        return {};
    Json j = Json::object();
    return j.set ("format", "sdc-preset").set ("version", 1).set ("meta", metaJson (p->meta)).set ("state", p->state);
}

int PresetManager::importPreset (const Json& j)
{
    if (j["format"].strOr ("") != "sdc-preset" || j["version"].intOr (0) != 1 || ! j["state"].isObject())
        return -1;
    auto m = metaFrom (j["meta"]);
    if (m.name.empty())
        m.name = "Imported";
    return save (std::move (m), j["state"]);
}

Json PresetManager::toJson() const
{
    Json a = Json::array();
    for (auto& p : presets)
        a.push (exportPreset (p.id));
    return a;
}

void PresetManager::fromJson (const Json& j)
{
    presets.clear();
    nextId = 1;
    for (auto& e : j.items())
        importPreset (e);
}

const PresetLibrarian::Slot& PresetLibrarian::slot (DeviceId d, int i) const
{
    static const Slot none;
    const auto it = slots[index (d)].find (i);
    return it == slots[index (d)].end() ? none : it->second;
}

std::vector<int> PresetLibrarian::search (DeviceId d, const LibraryQuery& q, bool includeUnnamed) const
{
    const auto& spec = registry.device (d);
    std::vector<int> r;
    for (int i = 0; i < spec.presetCount; ++i)
    {
        auto m = slot (d, i).meta;
        if (m.name.empty() && ! includeUnnamed)
            continue;
        m.notes += "\n" + spec.slotName (i) + "\n" + slot (d, i).machine;
        if (q.matches (m))
            r.push_back (i);
    }
    return r;
}

Json PresetLibrarian::toJson() const
{
    Json j = Json::object();
    for (auto d : allDevices)
    {
        Json o = Json::object();
        for (auto& [i, s] : slots[index (d)])
            if (! s.empty())
            {
                Json e = metaJson (s.meta);
                e.set ("machine", s.machine).set ("snapshot", snapshotToJson (s.snapshot)).set ("confirmed", s.snapshotConfirmed);
                o.set (registry.device (d).slotName (i), e);
            }
        j.set (d == DeviceId::timeline ? "timeline" : "bigsky", o);
    }
    Json c = Json::array();
    for (auto& x : dumps)
        c.push (SysExManager::toJson (x));
    return j.set ("dumps", c);
}

void PresetLibrarian::fromJson (const Json& j)
{
    dumps.clear();
    for (auto d : allDevices)
    {
        const auto& spec = registry.device (d);
        auto& m = slots[index (d)];
        m.clear();
        for (auto& [k, e] : j[d == DeviceId::timeline ? "timeline" : "bigsky"].members())
            if (auto i = spec.parseSlot (k))
            {
                Slot s;
                s.meta = metaFrom (e);
                s.machine = e["machine"].strOr ("");
                if (spec.machineByName (s.machine) < 0)
                    s.machine.clear();
                s.snapshot = snapshotFromJson (e["snapshot"], spec);
                s.snapshotConfirmed = e["confirmed"].boolOr (false);
                m[*i] = std::move (s);
            }
    }
    for (auto& e : j["dumps"].items())
        if (auto c = SysExManager::fromJson (e))
            dumps.push_back (std::move (*c));
}
} // namespace sdc
