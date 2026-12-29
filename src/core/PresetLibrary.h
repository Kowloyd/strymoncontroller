#pragma once
#include "MorphEngine.h"
#include "SysExManager.h"

namespace sdc
{
struct LibraryMeta
{
    std::string name, category, notes;
    std::vector<std::string> tags;
    bool favourite = false;
};

struct LibraryQuery
{
    std::string text, tag, category;
    bool favouritesOnly = false;
    bool matches (const LibraryMeta&) const;
};

/** Layer B: complete controller configurations, stored on the computer. */
class PresetManager
{
public:
    struct Preset
    {
        int id = 0;
        LibraryMeta meta;
        Json state;
    };

    int save (LibraryMeta, Json state);
    bool overwrite (int id, Json state);
    const Preset* find (int id) const;
    LibraryMeta* editMeta (int id);
    bool rename (int id, const std::string& name);
    int duplicate (int id); // -1 when absent
    bool remove (int id);
    std::vector<int> search (const LibraryQuery&) const;
    Json exportPreset (int id) const;
    int importPreset (const Json&); // -1 when invalid
    Json toJson () const;
    void fromJson (const Json&);

private:
    std::vector<Preset> presets;
    int nextId = 1;
};

/** Layer A: what the user knows about the 200 + 300 hardware slots. Names are only ever typed by the user,
    because preset names cannot be read over the documented protocol. */
class PresetLibrarian
{
public:
    struct Slot
    {
        LibraryMeta meta;
        std::string machine;            // declared by the user or reported by the pedal
        Snapshot snapshot;              // optional local copy of CC values
        bool snapshotConfirmed = false; // true only when every stored value came from the pedal

        bool empty () const
        {
            return meta.name.empty() && meta.category.empty() && meta.notes.empty() && meta.tags.empty() && ! meta.favourite &&
                   machine.empty() && snapshot.empty();
        }
    };

    explicit PresetLibrarian (const ParameterRegistry& r) : registry (r) {}

    const Slot& slot (DeviceId d, int i) const;

    Slot& edit (DeviceId d, int i) { return slots[index (d)][i]; }

    std::vector<int> search (DeviceId, const LibraryQuery&, bool includeUnnamed) const;

    std::vector<SysExManager::Capture>& captures () { return dumps; }

    const std::vector<SysExManager::Capture>& captures () const { return dumps; }

    Json toJson () const;
    void fromJson (const Json&);

private:
    const ParameterRegistry& registry;
    std::map<int, Slot> slots[2];
    std::vector<SysExManager::Capture> dumps;
};
} // namespace sdc
