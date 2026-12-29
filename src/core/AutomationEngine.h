#pragma once
#include "MacroEngine.h"
#include "SceneManager.h"
#include <atomic>
#include <functional>

namespace sdc
{
struct HostParam
{
    enum class Kind
    {
        device,
        macro,
        morph,
        scene,
        bpm
    } kind = Kind::device;
    std::string id, name, group;
    DeviceId device{};
    int parameter = 0; // parameter index, or macro number
    double min = 0, max = 1, defaultValue = 0;
    const ParameterSpec* spec = nullptr;
};

/** Bridge to the host's parameters. The host (or GUI) writes atomics on any thread; ApplicationCore polls them,
    and values coming from the hardware travel back through takeUpdates() on the message thread.
    An index with an update in flight is not polled, so hardware changes are never echoed back to the pedal. */
class AutomationEngine
{
public:
    struct Update
    {
        int index;
        double value;
        std::uint32_t generation;
    };

    explicit AutomationEngine (const ParameterRegistry&);

    const std::vector<HostParam>& params () const { return list; }

    int indexOf (std::string_view id) const;

    int indexOf (DeviceId d, int parameter) const { return deviceIndex[index (d)][std::size_t (parameter)]; }

    void attach (std::vector<const std::atomic<float>*> s)
    {
        sources = std::move (s);
        adoptAll();
    }

    /** Treats the current host values as already handled: nothing is sent. */
    void adoptAll ();

    /** Calls fn (index, value) for each parameter the host changed since the last poll. */
    template <typename Fn>
    void poll (Fn&& fn)
    {
        for (std::size_t i = 0; i < sources.size(); ++i)
        {
            auto& s = slots[i];
            if (s.pending)
                continue;
            const double v = sources[i]->load (std::memory_order_relaxed);
            if (std::not_equal_to<>() (v, s.seen))
            {
                s.seen = v;
                fn (int (i), v);
            }
        }
    }

    void pushToHost (int i, double value);
    std::vector<Update> takeUpdates ();
    void updatesApplied (const std::vector<Update>&);

private:
    struct Slot
    {
        double seen = 0, value = 0;
        bool pending = false, queued = false;
        std::uint32_t generation = 0;
    };

    std::vector<HostParam> list;
    std::vector<int> deviceIndex[2];
    std::vector<const std::atomic<float>*> sources;
    std::vector<Slot> slots;
};
} // namespace sdc
