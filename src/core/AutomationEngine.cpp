#include "AutomationEngine.h"

namespace sdc
{
AutomationEngine::AutomationEngine (const ParameterRegistry& r)
{
    for (auto d : allDevices)
    {
        const auto& spec = r.device (d);
        for (std::size_t p = 0; p < spec.parameters.size(); ++p)
        {
            const auto& ps = spec.parameters[p];
            if (! ps.automatable)
            {
                deviceIndex[index (d)].push_back (-1);
                continue;
            }
            deviceIndex[index (d)].push_back (int (list.size()));
            std::string machine;
            if (ps.machines.size() == 1)
                machine = spec.machines[std::size_t (spec.machineByName (ps.machines[0]))].name + " ";
            const auto prefix = d == DeviceId::timeline ? "TL " : "BS ";
            list.push_back ({ HostParam::Kind::device, ps.hostId, prefix + machine + ps.name,
                              spec.name + (ps.machines.empty() ? "" : " machines"), d, int (p), double (ps.min), double (ps.max),
                              double (ps.hostDefault()), &ps });
        }
    }
    for (int i = 0; i < numMacros; ++i)
        list.push_back (
            { HostParam::Kind::macro, "macro" + std::to_string (i + 1), "Macro " + std::to_string (i + 1), "Control", {}, i });
    list.push_back ({ HostParam::Kind::morph, "morph_position", "Morph Position", "Control" });
    list.push_back ({ HostParam::Kind::scene, "scene_select", "Scene Select", "Control", {}, 0, 0, SceneManager::numScenes, 0 });
    list.push_back ({ HostParam::Kind::bpm, "clock_bpm", "Clock BPM", "Control", {}, 0, minBpm, maxBpm, 120 });
    slots.resize (list.size());
}

int AutomationEngine::indexOf (std::string_view id) const
{
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id)
            return int (i);
    return -1;
}

void AutomationEngine::adoptAll()
{
    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        auto& s = slots[i];
        s.seen = sources[i]->load();
        s.pending = s.queued = false;
        ++s.generation;
    }
}

void AutomationEngine::pushToHost (int i, double value)
{
    if (i < 0 || std::size_t (i) >= sources.size())
        return;
    auto& s = slots[std::size_t (i)];
    if (! s.pending && s.seen == value)
        return;
    s.value = value;
    s.pending = s.queued = true;
    ++s.generation;
}

std::vector<AutomationEngine::Update> AutomationEngine::takeUpdates()
{
    std::vector<Update> r;
    for (std::size_t i = 0; i < slots.size(); ++i)
        if (auto& s = slots[i]; s.queued)
        {
            s.queued = false;
            r.push_back ({ int (i), s.value, s.generation });
        }
    return r;
}

void AutomationEngine::updatesApplied (const std::vector<Update>& u)
{
    for (auto& x : u)
        if (auto& s = slots[std::size_t (x.index)]; s.pending && s.generation == x.generation)
        {
            s.pending = false;
            s.seen = sources[std::size_t (x.index)]->load();
        }
}
} // namespace sdc
