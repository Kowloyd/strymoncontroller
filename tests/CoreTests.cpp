#include "ApplicationCore.h"
#include "SpscQueue.h"
#include <cstdio>
#include <functional>
#include <iostream>
#include <set>
#include <thread>

using namespace sdc;

static int failures = 0, checks = 0;
#define CHECK(x)                                                                                                                 \
    do                                                                                                                           \
    {                                                                                                                            \
        ++checks;                                                                                                                \
        if (! (x))                                                                                                               \
        {                                                                                                                        \
            ++failures;                                                                                                          \
            std::printf ("  FAILED %s:%d  %s\n", __FILE__, __LINE__, #x);                                                        \
        }                                                                                                                        \
    } while (0)
#define CHECK_THROWS(x)                                                                                                          \
    do                                                                                                                           \
    {                                                                                                                            \
        bool t = false;                                                                                                          \
        try                                                                                                                      \
        {                                                                                                                        \
            x;                                                                                                                   \
        }                                                                                                                        \
        catch (const std::exception&)                                                                                            \
        {                                                                                                                        \
            t = true;                                                                                                            \
        }                                                                                                                        \
        CHECK (t&& #x);                                                                                                          \
    } while (0)

static const auto TL = DeviceId::timeline;
static const auto BS = DeviceId::bigsky;

static const ParameterRegistry& reg () { return ParameterRegistry::instance(); }

static int pi (DeviceId d, const char* id)
{
    const int i = reg().device (d).indexOf (id);
    if (i < 0)
    {
        std::printf ("unknown id %s\n", id);
        std::abort();
    }
    return i;
}

/** Core plus fake host parameters and a virtual clock. */
struct Rig
{
    ApplicationCore core;
    std::vector<std::unique_ptr<std::atomic<float>>> host;
    std::vector<OutputEvent> out;
    Micros now = 1'000'000;

    explicit Rig (Endpoint a = Endpoint::simulator, Endpoint b = Endpoint::simulator)
    {
        std::vector<const std::atomic<float>*> p;
        for (auto& h : core.hostParams())
        {
            host.push_back (std::make_unique<std::atomic<float>> (float (h.defaultValue)));
            p.push_back (host.back().get());
        }
        core.attachHost (p);
        route (TL, a, 2);
        route (BS, b, 3);
    }

    void route (DeviceId d, Endpoint e, int ch)
    {
        RouteConfig r;
        r.output = e;
        r.input = e;
        r.channel = ch;
        if (e == Endpoint::port)
        {
            r.outputPort = d == TL ? "outA" : "outB";
            r.inputPort = d == TL ? "inA" : "inB";
        }
        core.setRoute (d, r);
        if (e == Endpoint::port)
            core.setPortReady (d, true);
    }

    void run (int ms)
    {
        for (int i = 0; i < ms; ++i)
        {
            now += 1000;
            core.tick (now, out);
            auto u = core.takeHostUpdates();
            for (auto& x : u)
                host[std::size_t (x.index)]->store (float (x.value));
            core.hostUpdatesApplied (u);
        }
    }

    std::atomic<float>& param (const char* id) { return *host[std::size_t (core.hostIndex (id))]; }

    std::vector<MidiMsg> sent (DeviceId d) const
    {
        std::vector<MidiMsg> r;
        for (auto& e : out)
            if (e.device == d && ! e.msg.isRealtime())
                r.push_back (e.msg);
        return r;
    }

    int simValue (DeviceId d, const char* id)
    {
        int v = 0;
        core.editSimulator (d, [&] (auto& s) { v = s.value (pi (d, id)); });
        return v;
    }

    ParameterState st (DeviceId d, const char* id) { return core.uiState().device[index (d)].params[std::size_t (pi (d, id))]; }
};

// ------------------------------------------------------------------------------------------------
static void json ()
{
    auto j = Json::parse (R"({"a":[1,2.5,-3e2,true,null],"s":"\u017e\"\\\n\ud83c\udfb8"})");
    CHECK (j["a"].items().size() == 5);
    CHECK (j["a"].items()[2].num() == -300);
    CHECK (Json::parse (j.dump()).dump() == j.dump());
    CHECK (Json::parse (j.dump (true)).dump() == j.dump());
    for (auto* bad : { "", "{", "[1,]", "{\"a\" 1}", "tru", "\"x", "1 2", "[\"\\ud800\"]", "nan", "1e999", "--1" })
        CHECK (! Json::tryParse (bad));
    CHECK (! Json::tryParse (std::string (100000, '[')));
}

static void protocolTables ()
{
    // Written out by hand from the manuals (not generated from the JSON), so that a typo in either place is caught.
    struct Row
    {
        const char* id;
        int cc, max;
    };

    const Row t[]{ { "type", 19, 11 },
                   { "time", 3, 127 },
                   { "repeats", 9, 127 },
                   { "mix", 14, 127 },
                   { "filter", 15, 127 },
                   { "grit", 16, 127 },
                   { "speed", 17, 127 },
                   { "depth", 18, 127 },
                   { "tap_division", 21, 4 },
                   { "boost", 23, 60 },
                   { "persist", 22, 1 },
                   { "smear", 38, 18 },
                   { "high_pass", 47, 20 },
                   { "exp_enable", 60, 1 },
                   { "midi_clock", 63, 1 },
                   { "dtape_speed", 58, 1 },
                   { "dtape_low_end", 59, 20 },
                   { "dbucket_range", 45, 1 },
                   { "digital_repeat_dynamics", 56, 1 },
                   { "dual_time2", 32, 26 },
                   { "dual_repeats2", 34, 18 },
                   { "dual_mix2", 33, 18 },
                   { "dual_config", 36, 1 },
                   { "pattern_pattern", 39, 15 },
                   { "swell_rise", 44, 27 },
                   { "trem_speed", 61, 34 },
                   { "trem_depth", 57, 18 },
                   { "trem_lfo", 29, 4 },
                   { "filter_q", 40, 11 },
                   { "filter_lfo", 28, 10 },
                   { "filter_depth", 41, 18 },
                   { "filter_speed", 42, 34 },
                   { "filter_location", 43, 1 },
                   { "lofi_mix", 51, 20 },
                   { "lofi_vinyl", 52, 18 },
                   { "lofi_sample_rate", 49, 20 },
                   { "lofi_bit_depth", 50, 20 },
                   { "lofi_filter", 53, 8 },
                   { "ice_interval", 30, 29 },
                   { "ice_slice", 46, 2 },
                   { "ice_blend", 25, 20 },
                   { "duck_sensitivity", 37, 17 },
                   { "duck_release", 55, 20 },
                   { "duck_feedback", 54, 1 },
                   { "looper_level", 98, 127 },
                   { "expression", 100, 127 },
                   { "bypass", 102, 1 },
                   { "infinite", 97, 1 } };
    const Row b[]{ { "type", 19, 11 },
                   { "decay", 17, 127 },
                   { "pre_delay", 18, 127 },
                   { "mix", 15, 127 },
                   { "tone", 3, 127 },
                   { "param1", 9, 127 },
                   { "param2", 16, 127 },
                   { "mod", 14, 127 },
                   { "boost", 23, 60 },
                   { "persist", 22, 1 },
                   { "hold_mode", 70, 1 },
                   { "exp_enable", 60, 1 },
                   { "midi_clock", 71, 1 },
                   { "room_low_end", 61, 20 },
                   { "room_size", 59, 1 },
                   { "room_diffusion", 58, 20 },
                   { "hall_low_end", 39, 20 },
                   { "hall_size", 40, 1 },
                   { "hall_mid", 42, 20 },
                   { "plate_low_end", 69, 20 },
                   { "plate_size", 68, 1 },
                   { "spring_low_end", 64, 20 },
                   { "spring_dwell", 63, 3 },
                   { "spring_count", 62, 2 },
                   { "swell_low_end", 65, 20 },
                   { "swell_rise", 66, 22 },
                   { "swell_mode", 67, 1 },
                   { "bloom_low_end", 31, 20 },
                   { "bloom_length", 32, 17 },
                   { "bloom_feedback", 30, 17 },
                   { "cloud_low_end", 38, 20 },
                   { "cloud_diffusion", 37, 20 },
                   { "chorale_vowel", 33, 6 },
                   { "chorale_resonance", 34, 2 },
                   { "shimmer_shift1", 25, 27 },
                   { "shimmer_shift2", 26, 28 },
                   { "shimmer_amount", 27, 18 },
                   { "shimmer_mode", 28, 2 },
                   { "shimmer_low_end", 24, 20 },
                   { "magneto_low_end", 55, 20 },
                   { "magneto_diffusion", 56, 20 },
                   { "magneto_heads", 57, 2 },
                   { "magneto_spacing", 54, 1 },
                   { "nonlinear_low_end", 44, 20 },
                   { "nonlinear_shape", 46, 5 },
                   { "nonlinear_diffusion", 45, 20 },
                   { "nonlinear_late_decay", 47, 17 },
                   { "nonlinear_late_level", 48, 18 },
                   { "nonlinear_mod_speed", 43, 17 },
                   { "reflections_low_end", 52, 20 },
                   { "reflections_loc_y", 50, 6 },
                   { "reflections_loc_x", 49, 6 },
                   { "reflections_shape", 51, 2 },
                   { "expression", 100, 127 },
                   { "bypass", 102, 1 },
                   { "hold", 97, 1 } };
    const auto verify = [] (DeviceId d, auto& rows)
    {
        const auto& s = reg().device (d);
        CHECK (s.parameters.size() == std::size (rows));
        for (auto& r : rows)
        {
            const int i = s.indexOf (r.id);
            CHECK (i >= 0);
            if (i >= 0)
            {
                auto& p = s.parameters[std::size_t (i)];
                CHECK (p.cc == r.cc && p.min == 0 && p.max == r.max);
                if (p.cc != r.cc || p.max != r.max)
                    std::printf ("    %s\n", r.id);
            }
        }
        CHECK (s.machines.size() == 12);
    };
    verify (TL, t);
    verify (BS, b);
    const auto cc = [] (DeviceId d, const char* c)
    {
        auto* x = reg().device (d).command (c);
        return x ? x->cc : -1;
    };
    CHECK (cc (TL, "looper_record") == 87 && cc (TL, "looper_play") == 86 && cc (TL, "looper_stop") == 85 &&
           cc (TL, "looper_reverse") == 94 && cc (TL, "looper_half_speed") == 95);
    CHECK (cc (TL, "looper_pre_post") == 96 && cc (TL, "looper_undo") == 89 && cc (TL, "looper_redo") == 90 &&
           cc (TL, "phase_reset") == 125 && cc (TL, "remote_tap") == 93);
    CHECK (cc (TL, "footswitch_a") == 80 && cc (TL, "footswitch_b") == 82 && cc (TL, "footswitch_tap") == 81 &&
           cc (BS, "footswitch_c") == 81 && cc (BS, "remote_tap") == 93);

    auto broken = Json::parse (
        R"({"schemaVersion":1,"device":"timeline","prefix":"x","name":"x","source":"x","defaultChannel":1,"presets":{"count":200,"perBank":2},"machines":[{"id":"m","name":"M"}],
      "parameters":[{"id":"a","name":"A","cc":3,"min":0,"max":5,"type":"enumeration","group":"g","labels":["only one"]}],"commands":[]})");
    CHECK_THROWS (ParameterRegistry::parseDevice (broken));
}

static void presetMapping ()
{
    const auto check = [] (const DeviceDriver& d, const char* slot, int bank, int pc)
    {
        const auto s = d.spec().parseSlot (slot);
        CHECK (s.has_value());
        const auto m = d.encodePresetSelect (*s);
        CHECK (m.size() == 2 && m[0] == MidiMsg::cc (d.channel(), 0, bank) &&
               m[1] == MidiMsg::pc (d.channel(), pc)); // bank first
        CHECK (d.spec().slotName (*s) == slot);
    };
    TimeLineDriver t;
    BigSkyDriver b;
    check (t, "00A", 0, 0);
    check (t, "00B", 0, 1);
    check (t, "63B", 0, 127);
    check (t, "64A", 1, 0);
    check (t, "99B", 1, 71);
    check (b, "00A", 0, 0);
    check (b, "42B", 0, 127);
    check (b, "42C", 1, 0);
    check (b, "85A", 1, 127);
    check (b, "85B", 2, 0);
    check (b, "99C", 2, 43);
    CHECK (t.encodePresetSelect (200).empty() && t.encodePresetSelect (-1).empty() && b.encodePresetSelect (300).empty());
    CHECK (! t.spec().parseSlot ("00C") && ! b.spec().parseSlot ("1A") && ! b.spec().parseSlot ("xxA"));
    for (DeviceDriver* d : { static_cast<DeviceDriver*> (&t), static_cast<DeviceDriver*> (&b) })
        for (int s = 0; s < d->spec().presetCount; ++s) // every slot survives a round trip
        {
            DeviceDriver::Decoded r;
            for (auto& m : d->encodePresetSelect (s))
                r = d->decode (m);
            CHECK (r.kind == DeviceDriver::Decoded::Kind::preset && r.value == s);
        }
    TimeLineDriver fresh;
    CHECK (fresh.decode (MidiMsg::pc (2, 5)).kind == DeviceDriver::Decoded::Kind::presetInUnknownBank);
}

static void conversion ()
{
    for (auto d : allDevices)
        for (auto& p : reg().device (d).parameters)
            for (int v = p.min; v <= p.max; ++v)
            {
                CHECK (p.denormalise (p.normalise (v)) == v);
                CHECK (p.fromWire (p.toWire (v)) == v);
                CHECK (! p.display (v).empty());
            }
    const auto& t = reg().device (TL);
    const auto show = [&] (const char* id, int v)
    {
        return t.parameters[std::size_t (t.indexOf (id))].display (v);
    };
    CHECK (show ("boost", 0) == "-3.0 dB" && show ("boost", 30) == "0.0 dB" && show ("boost", 60) == "+3.0 dB" &&
           show ("mix", 127) == "100 %");
    CHECK (show ("ice_interval", 29) == "+2 Octaves" && show ("dual_time2", 13) == "1/1" && show ("dual_mix2", 0) == "Track" &&
           show ("trem_speed", 20) == "Step 20");
    const auto& e = t.parameters[std::size_t (t.indexOf ("bypass"))];
    CHECK (e.toWire (1) == 127 && ! e.fromWire (64));
    TimeLineDriver drv;
    const int type = t.machineIndex();
    CHECK (drv.encodeParameter (type, 0) == MidiMsg::cc (2, 19, 0));
    drv.setMachineOffset (2); // wire 0 = Digital
    CHECK (drv.encodeParameter (type, t.machineByName ("digital")) == MidiMsg::cc (2, 19, 0));
    CHECK (drv.encodeParameter (type, 0) == MidiMsg::cc (2, 19, 10));
    CHECK (drv.decode (MidiMsg::cc (2, 19, 10)).value == 0);
    CHECK (drv.decode (MidiMsg::cc (2, 21, 9)).kind == DeviceDriver::Decoded::Kind::invalidValue);
    CHECK (drv.decode (MidiMsg::cc (5, 3, 9)).kind == DeviceDriver::Decoded::Kind::none);
}

static void applicability ()
{
    TimeLineDriver d;
    const int ice = pi (TL, "ice_interval"), time = pi (TL, "time");
    CHECK (d.isApplicable (time) && ! d.isApplicable (ice)); // machine unknown: not guessed
    d.setMachine (d.spec().machineByName ("ice"));
    CHECK (d.isApplicable (ice));
    d.setMachine (d.spec().machineByName ("trem"));
    CHECK (! d.isApplicable (ice));
    for (auto dev : allDevices)
    {
        std::set<std::string> covered;
        for (auto& p : reg().device (dev).parameters)
            for (auto& m : p.machines)
                covered.insert (m);
        CHECK (covered.size() == 12);
    }
}

static void specialFunctions ()
{
    TimeLineDriver t;
    BigSkyDriver b;
    CHECK (t.looper (TimeLineDriver::Looper::undo) == std::vector{ MidiMsg::cc (2, 89, 127) });
    CHECK (t.looperLevel (99) == MidiMsg::cc (2, 98, 99));
    CHECK (t.infiniteRepeats (true) == MidiMsg::cc (2, 97, 127));
    CHECK ((b.engageHold (BigSkyDriver::Hold::freeze) == std::vector{ MidiMsg::cc (3, 70, 0), MidiMsg::cc (3, 97, 127) }));
    CHECK ((b.engageHold (BigSkyDriver::Hold::infinite) == std::vector{ MidiMsg::cc (3, 70, 1), MidiMsg::cc (3, 97, 127) }));
    CHECK (b.releaseHold() == MidiMsg::cc (3, 97, 0));
    CHECK ((b.encodeCommand (*b.spec().command ("footswitch_c")) ==
            std::vector{ MidiMsg::cc (3, 81, 0), MidiMsg::cc (3, 81, 127) }));
}

static void transport ()
{
    MidiTransport t;
    t.configure ({ 100, 100, 40, 30 });
    std::vector<MidiMsg> o;
    Micros now = 0;
    const auto run = [&] (int ms)
    {
        for (int i = 0; i < ms; ++i)
        {
            now += 1000;
            t.pump (now, o);
        }
    };
    t.pump (0, o);
    for (int v = 0; v < 100; ++v)
        t.enqueueParameter (MidiMsg::cc (2, 3, v));
    CHECK (t.queued() == 1);
    run (5);
    CHECK (o.size() == 1 && o[0].d[2] == 99); // newest value wins
    t.enqueueParameter (MidiMsg::cc (2, 3, 99));
    run (20);
    CHECK (o.size() == 1 && t.stats().duplicates == 1);
    t.forget (3);
    t.enqueueParameter (MidiMsg::cc (2, 3, 99));
    run (20);
    CHECK (o.size() == 2);

    o.clear();
    t.enqueueParameter (MidiMsg::cc (2, 9, 1));
    t.enqueuePreset ({ MidiMsg::cc (2, 0, 1), MidiMsg::pc (2, 5) });
    t.enqueueParameter (MidiMsg::cc (2, 14, 7));
    run (90);
    CHECK (o.size() == 2 && o[0] == MidiMsg::cc (2, 0, 1) && o[1] == MidiMsg::pc (2, 5)); // stale CC9 dropped, CC14 waits
    run (40);
    CHECK (o.size() == 3 && o[2] == MidiMsg::cc (2, 14, 7));

    o.clear();
    t.enqueueCommand ({ MidiMsg::cc (2, 80, 0), MidiMsg::cc (2, 80, 127) });
    run (20);
    CHECK (o.size() == 1);
    run (20);
    CHECK (o.size() == 2);
    run (1000);
    o.clear();
    for (int c = 1; c < 100; ++c)
        t.enqueueParameter (MidiMsg::cc (2, c, 5));
    run (500);
    CHECK (o.size() >= 45 && o.size() <= 56); // 100 msg/s
    t.clear();
    for (int i = 0; i < 2000; ++i)
        t.enqueueCommand ({ MidiMsg::cc (1, 93, 1) });
    CHECK (t.queued() == MidiTransport::maxQueued && t.stats().dropped > 1000);
}

static void routing ()
{
    MidiRouter r;
    RouteConfig a, b;
    a.output = a.input = b.output = b.input = Endpoint::port;
    a.inputPort = b.inputPort = "x";
    a.outputPort = b.outputPort = "y";
    a.channel = 2;
    b.channel = 3;
    r.setRoute (TL, a);
    r.setRoute (BS, b);
    const InputSource x{ Endpoint::port, "x", {} };
    CHECK (r.identify (x, 2) == TL && r.identify (x, 3) == BS && ! r.identify (x, 4) &&
           ! r.identify ({ Endpoint::port, "other", {} }, 2));
    CHECK (r.sharesOutput() && ! r.ambiguous());
    CHECK (! r.identifySysEx (x));
    b.channel = 2;
    r.setRoute (BS, b);
    CHECK (r.ambiguous() && ! r.identify (x, 2)); // refuses to guess
    CHECK (RouteConfig::fromJson (b.toJson(), {}) == b);
}

static void feedback ()
{
    Rig g (Endpoint::port, Endpoint::port);
    const InputSource in{ Endpoint::port, "inA", {} };
    CHECK (g.st (TL, "time").sync == SyncState::unknown && ! g.st (TL, "time").value);
    g.param ("tl_time") = 50;
    g.run (20);
    CHECK (g.sent (TL) == std::vector{ MidiMsg::cc (2, 3, 50) });
    CHECK (g.st (TL, "time").sync == SyncState::pending); // sent is not synced
    g.core.midiInput (in, MidiMsg::cc (2, 3, 50), g.now);
    CHECK (g.st (TL, "time").sync == SyncState::pending); // MIDI THRU echo
    g.core.midiInput (in, MidiMsg::cc (2, 3, 70), g.now);
    CHECK (g.st (TL, "time").sync == SyncState::synced && g.st (TL, "time").value == 70);
    g.out.clear();
    g.run (200);
    CHECK (g.param ("tl_time") == 70.0f);
    CHECK (g.sent (TL).empty()); // no loop
    g.param ("tl_time") = 50;
    g.run (20);
    CHECK (g.sent (TL).size() == 1); // old value goes out again although it was the last one sent
    g.run (500);
    g.core.midiInput (in, MidiMsg::cc (2, 3, 50), g.now);
    CHECK (g.st (TL, "time").sync == SyncState::synced); // outside the echo window
    g.core.midiInput (in, MidiMsg::cc (2, 21, 99), g.now);
    CHECK (! g.st (TL, "tap_division").value); // undocumented value ignored
    g.core.midiInput (in, MidiMsg::cc (3, 3, 1), g.now);
    CHECK (g.st (TL, "time").value == 50 && ! g.st (BS, "tone").value); // wrong channel
    g.core.setPortReady (TL, false);
    CHECK (g.st (TL, "time").sync == SyncState::unknown && g.st (TL, "time").value == 50);
    g.out.clear();
    g.param ("tl_time") = 9;
    g.run (20);
    CHECK (g.sent (TL).empty() && g.st (TL, "time").sync == SyncState::unknown);
    FeedbackConfig c;
    c.echoConfirms = true;
    g.core.setFeedbackConfig (c);
    g.core.setPortReady (TL, true);
    g.param ("tl_time") = 33;
    g.run (10);
    g.core.midiInput (in, MidiMsg::cc (2, 3, 33), g.now);
    CHECK (g.st (TL, "time").sync == SyncState::synced);
}

static void presetSync ()
{
    Rig g;
    g.core.selectPreset (TL, 150);
    g.core.selectPreset (BS, 260);
    CHECK (g.core.uiState().device[0].slotSync == SyncState::pending);
    g.run (400);
    int s0 = -1, s1 = -1;
    g.core.editSimulator (TL, [&] (auto& s) { s0 = s.slot(); });
    g.core.editSimulator (BS, [&] (auto& s) { s1 = s.slot(); });
    CHECK (s0 == 150 && s1 == 260);
    auto u = g.core.uiState();
    CHECK (u.device[0].machine.has_value() && g.st (TL, "time").sync == SyncState::synced &&
           g.st (TL, "time").value == g.simValue (TL, "time"));  // MIDI Send State
    CHECK (! u.device[1].machine && ! g.st (BS, "decay").value); // BigSky documents no such report: stays unknown
    CHECK (g.param ("tl_time") == float (g.simValue (TL, "time")));

    Rig p (Endpoint::port, Endpoint::port);
    const InputSource in{ Endpoint::port, "inB", {} };
    p.core.midiInput (in, MidiMsg::pc (3, 4), p.now);
    CHECK (! p.core.uiState().device[1].slot); // bank never seen
    p.core.midiInput (in, MidiMsg::cc (3, 0, 1), p.now);
    p.core.midiInput (in, MidiMsg::pc (3, 4), p.now);
    CHECK (p.core.uiState().device[1].slot == 132 && p.core.uiState().device[1].slotSync == SyncState::synced);
}

static void machineGating ()
{
    Rig g (Endpoint::port, Endpoint::port);
    g.param ("tl_ice_interval") = 5;
    g.run (30);
    CHECK (g.sent (TL).empty());
    g.param ("tl_type") = float (reg().device (TL).machineByName ("ice"));
    g.param ("tl_ice_interval") = 6;
    g.run (100);
    const auto s = g.sent (TL);
    CHECK (s.size() == 2 && s[0].d[1] == 19 && s[1] == MidiMsg::cc (2, 30, 6));
    g.out.clear();
    g.core.declareMachine (TL, 0);
    g.run (100);
    CHECK (g.sent (TL).empty());
    CHECK (g.core.uiState().device[0].machine == 0);
    g.core.sendCurrent (TL, pi (TL, "time"), 0);
    g.run (30);
    CHECK (g.sent (TL) == std::vector{ MidiMsg::cc (2, 3, 0) });
}

static void curves ()
{
    for (int t = 0; t < 4; ++t)
    {
        Curve c;
        c.type = CurveType (t);
        CHECK (std::abs (c (0)) < 1e-12 && std::abs (c (1) - 1) < 1e-12);
        double p = -1;
        for (int i = 0; i <= 100; ++i)
        {
            CHECK (c (i / 100.0) >= p);
            p = c (i / 100.0);
        }
    }
    Curve e;
    e.type = CurveType::exponential;
    Curve l;
    l.type = CurveType::logarithmic;
    CHECK (e (0.5) < 0.5 && l (0.5) > 0.5 && std::abs (e (l (0.3)) - 0.3) < 1e-9);
    Curve c;
    c.type = CurveType::custom;
    c.points = { { 0.5, 1 }, { 1, 0 } };
    CHECK (std::abs (c (0.25) - 0.5) < 1e-9 && std::abs (c (0.75) - 0.5) < 1e-9 && c (1) == 0);
    CHECK (Curve::fromJson (c.toJson()) (0.6) == c (0.6));
    CHECK (e (std::nan ("")) == 0);
}

static void morphing ()
{
    MorphEngine m (reg());
    MorphConfig c;
    c.a.params[0] = { { "time", 0 }, { "type", 1 }, { "tap_division", 0 }, { "grit", 5 } };
    c.b.params[0] = { { "time", 100 }, { "type", 9 }, { "tap_division", 4 } };
    c.a.params[1] = { { "decay", 127 } };
    c.b.params[1] = { { "decay", 27 } };
    c.smoothingMs = 0;
    c.updateHz = 100;
    m.setConfig (c);
    m.setTarget (0.25);
    auto r = m.update (1'000'000);
    std::map<int, int> v;
    for (auto& x : r)
        v[int (x.device) * 1000 + x.parameter] = x.value;
    CHECK (r.size() == 4 && r[0].parameter == pi (TL, "type"));
    CHECK (v[pi (TL, "time")] == 25 && v[pi (TL, "type")] == 1 && v[1000 + pi (BS, "decay")] == 102);
    std::set<int> types;
    Micros now = 1'000'000;
    for (int i = 0; i <= 100; ++i)
    {
        m.setTarget (i / 100.0);
        for (auto& x : m.update (now += 20'000))
            if (x.device == TL && x.parameter == pi (TL, "type"))
                types.insert (x.value);
    }
    CHECK ((types == std::set{ 9 }) || (types == std::set{ 1, 9 })); // never an in-between machine
    m.setTarget (1);
    CHECK (m.update (now + 20'000).empty()); // nothing changed
    c.smoothingMs = 100;
    m.setConfig (c);
    m.setSilently (0);
    m.setTarget (1);
    int n = 0;
    for (int i = 0; i < 2000; ++i)
        n += m.update (now += 1000).empty() ? 0 : 1;
    CHECK (m.currentPosition() == 1 && ! m.isMoving() && n > 5 && n <= 200);
    c.discrete = DiscretePolicy::atEnd;
    m.setConfig (c);
    const auto& ps = reg().device (TL).parameters[std::size_t (pi (TL, "tap_division"))];
    CHECK (m.interpolate (ps, 0, 4, 0.99) == 0 && m.interpolate (ps, 0, 4, 1) == 4);

    Rig g;
    g.core.editMorph (
        [&] (auto& x)
        {
            x = c;
            x.a.presets[0] = 10;
            x.b.presets[0] = 20;
            x.switchPresets = true;
            x.smoothingMs = 0;
            x.discrete = DiscretePolicy::midpoint;
        });
    g.param ("morph_position") = 0.2f;
    g.run (300);
    CHECK (g.simValue (TL, "time") == 20 && g.simValue (BS, "decay") == 107);
    g.param ("morph_position") = 0.8f;
    g.run (600);
    int slot = -1;
    g.core.editSimulator (TL, [&] (auto& s) { slot = s.slot(); });
    CHECK (slot == 20);
    CHECK (g.simValue (TL, "time") == 80 && g.simValue (TL, "type") == 9);
}

static void macros ()
{
    MacroAssignment a;
    a.min = 0.2;
    a.max = 0.8;
    CHECK (std::abs (a.evaluate (0.5) - 0.5) < 1e-9);
    a.invert = true;
    CHECK (std::abs (a.evaluate (0) - 0.8) < 1e-9);
    a.invert = false;
    a.scale = 2;
    CHECK (std::abs (a.evaluate (0.5) - 0.8) < 1e-9);
    MacroEngine e;
    CHECK (e.all()[0].name == "SPACE" && e.all()[7].name == "MASTER MORPH");
    for (auto& m : e.all())
        for (auto& x : m.assignments)
            CHECK (AutomationEngine (reg()).indexOf (x.target) >= 0);
    MacroEngine f;
    f.fromJson (Json::parse (e.toJson().dump()));
    CHECK (f.toJson().dump() == e.toJson().dump());

    Rig g;
    g.param ("macro2") = 1;
    g.run (100);
    CHECK (g.simValue (TL, "repeats") == 95 && g.simValue (TL, "mix") == 89);
    CHECK (g.param ("tl_repeats") == 95.0f);
    g.core.setControlPort ("ctl", "Controller");
    g.core.learnMacro (0);
    g.core.midiInput ({ Endpoint::port, "ctl", {} }, MidiMsg::cc (1, 74, 127), g.now);
    g.run (100);
    CHECK (g.core.macros()[0].midiCC == 74 && g.param ("macro1") == 1.0f && g.simValue (BS, "decay") == 114);
    g.core.editMacro (0, [] (Macro& m) { m.enabled = false; });
    g.param ("macro1") = 0;
    g.run (50);
    CHECK (g.simValue (BS, "decay") == 114);
}

static void scenesTest ()
{
    Rig g;
    g.core.selectPreset (TL, 3);
    g.core.selectPreset (BS, 4);
    g.run (300);
    g.core.setParameter (BS, reg().device (BS).machineIndex(), 8);
    g.core.setParameter (BS, pi (BS, "shimmer_amount"), 11);
    g.core.setParameter (BS, pi (BS, "decay"), 90);
    g.core.setParameter (TL, pi (TL, "time"), 64);
    g.run (300);
    g.core.storeScene (0, "One");
    const auto saved = g.core.scenes()[0];
    CHECK (saved && saved->state.presets[0] == 3 && saved->state.params[1].at ("shimmer_amount") == 11 &&
           ! saved->state.params[0].contains ("bypass"));
    g.core.selectPreset (TL, 100);
    g.core.selectPreset (BS, 200);
    g.run (300);
    CHECK (g.simValue (BS, "decay") != 90 || g.simValue (TL, "time") != 64);
    g.param ("scene_select") = 1;
    g.run (900);
    CHECK (g.simValue (BS, "decay") == 90 && g.simValue (BS, "shimmer_amount") == 11 && g.simValue (BS, "type") == 8 &&
           g.simValue (TL, "time") == 64);
    CHECK (g.core.uiState().activeScene == 0);
    int rejected = 0;
    for (auto d : allDevices)
        g.core.editSimulator (d, [&] (auto& s) { rejected += s.rejected; });
    CHECK (rejected == 0);
    CHECK (g.core.copyScene (0, 127) && ! g.core.copyScene (5, 6) && ! g.core.recallScene (50));
    const auto j = g.core.exportScenes();
    Rig h;
    h.core.importScenes (Json::parse (j.dump()));
    CHECK (h.core.exportScenes().dump() == j.dump() && h.core.scenes().size() == 128);
    SceneManager sm (reg());
    sm.fromJson (
        Json::parse (R"({"1":{"state":{"timeline":{"params":{"time":999,"nonsense":4,"mix":12},"preset":5000}}},"2":7})"));
    CHECK (sm.get (0) && sm.get (0)->state.params[0] == Snapshot ({ { "mix", 12 } }) && ! sm.get (0)->state.presets[0] &&
           ! sm.get (1));

    Rig order (Endpoint::port, Endpoint::port);
    order.core.importScenes (j);
    order.core.recallScene (0);
    order.run (900);
    const auto s = order.sent (BS);
    CHECK (s.size() > 4 && s[0].d[1] == 0 && s[1].isPC() && s[2].d[1] == 19); // bank, program, machine, then parameters
}

static void library ()
{
    PresetManager p;
    Json st = Json::object();
    st.set ("x", 1);
    const int a = p.save ({ "Ambient Wash", "Ambient", "for the intro", { "slow", "live" }, true }, st), b = p.duplicate (a);
    CHECK (b != a && p.find (b)->meta.name == "Ambient Wash copy" && p.rename (b, "Slap") && ! p.rename (99, "x") &&
           p.duplicate (99) == -1);
    p.editMeta (b)->favourite = false;
    CHECK (p.search ({ "INTRO", "", "", false }).size() == 2 && p.search ({ "slap", "", "", false }) == std::vector{ b } &&
           p.search ({ "", "live", "ambient", true }) == std::vector{ a });
    const int c = p.importPreset (Json::parse (p.exportPreset (a).dump()));
    CHECK (c > 0 && p.find (c)->state["x"].intOr (0) == 1 && p.importPreset (Json::parse ("{}")) == -1);
    CHECK (p.remove (a) && ! p.remove (a) && ! p.find (a));
    PresetManager q;
    q.fromJson (p.toJson());
    CHECK (q.search ({}).size() == 2);

    PresetLibrarian l (reg());
    l.edit (BS, 299).meta.name = "Last";
    l.edit (BS, 299).machine = "cloud";
    l.edit (TL, 199).meta.favourite = true;
    CHECK (l.search (BS, {}, true).size() == 300 && l.search (TL, {}, true).size() == 200 &&
           l.search (BS, { "99c", "", "", false }, true) == std::vector{ 299 } &&
           l.search (BS, { "cloud", "", "", false }, false) == std::vector{ 299 });
    PresetLibrarian m (reg());
    m.fromJson (Json::parse (l.toJson().dump()));
    CHECK (m.toJson().dump() == l.toJson().dump() && m.slot (BS, 299).machine == "cloud" && m.slot (BS, 0).empty());

    Rig g;
    g.core.selectPreset (TL, 7);
    g.run (300);
    g.core.storeSlotSnapshot (TL);
    g.core.withLibrary (
        [&] (auto&, auto& lib)
        {
            CHECK (lib.slot (TL, 7).snapshotConfirmed && ! lib.slot (TL, 7).snapshot.empty());
            return 0;
        });
    g.core.setParameter (TL, pi (TL, "time"), 1);
    g.run (30);
    g.core.storeSlotSnapshot (TL);
    g.core.withLibrary (
        [&] (auto&, auto& lib)
        {
            CHECK (! lib.slot (TL, 7).snapshotConfirmed);
            return 0;
        });
    const int id = g.core.savePreset ({ "Full", "", "", {}, false });
    g.core.setParameter (TL, pi (TL, "time"), 99);
    g.run (50);
    CHECK (g.core.loadPreset (id));
    g.run (600);
    CHECK (g.simValue (TL, "time") == 1);
}

static void sysex ()
{
    SysExManager s;
    const Bytes ok{ 0xF0, 1, 2, 0xF7 };
    CHECK (! s.receive (TL, ok));
    s.arm (TL, "d");
    CHECK (s.receive (TL, ok) && ! s.receive (BS, ok) && ! s.receive (TL, { 0xF0, 0x90, 0xF7 }) && ! s.receive (TL, { 0xF0, 1 }));
    auto c = s.finish();
    CHECK (c && c->messages.size() == 1 && ! s.finish());
    auto back = SysExManager::fromJson (Json::parse (SysExManager::toJson (*c).dump()));
    CHECK (back && back->messages == c->messages && SysExManager::toSyx (*c) == ok);
    CHECK (! s.replay (*c, BS));
    c->messages.push_back ({ 0xF0, 9, 0xF7 });
    CHECK (s.replay (*c, TL, 100));
    CHECK (s.nextToSend (0)->second == ok && ! s.nextToSend (50'000) && s.nextToSend (200'000));
    CHECK (! SysExManager::fromJson (Json::parse (R"({"device":"timeline","messages":["f0zz"]})")));
    Rig g (Endpoint::port, Endpoint::port);
    g.core.armSysEx (TL, "x");
    g.core.sysexInput ({ Endpoint::port, "inA", {} }, ok, g.now);
    CHECK (g.core.finishSysEx() && g.core.replaySysEx (0) && ! g.core.replaySysEx (1));
    g.run (10);
    CHECK (g.out.size() == 1 && g.out[0].sysex == ok);
}

static void clockTests ()
{
    ClockGenerator c;
    int n = 0;
    for (Micros t = 0; t < 60'000'000; t += 1000)
        n += c.pump (123.4, t);
    CHECK (std::abs (n - 123.4 * 24) < 2);
    CHECK (c.pump (120, 90'000'000) == 1);
    CHECK (c.pump (0, 90'001'000) == 0 && ! c.isRunning());
    BlockClock b;
    long total = 0, pos = 0;
    std::vector<long> at;
    for (int i = 0; i < 48000 * 10 / 137; ++i)
    {
        b.process (120, 48000, 137,
                   [&] (int o)
                   {
                       at.push_back (pos + o);
                       ++total;
                       CHECK (o >= 0 && o < 137);
                   });
        pos += 137;
    }
    CHECK (std::abs (total - 480) <= 1);
    for (std::size_t i = 1; i < at.size(); ++i)
        CHECK (std::abs (at[i] - at[i - 1] - 1000) <= 1);
    ClockFollower f;
    Micros t = 0;
    CHECK (! f.bpm (0));
    for (int i = 0; i < 60; ++i)
        f.tick (t += 25000);
    CHECK (std::abs (*f.bpm (t) - 100) < 0.01 && f.stable (t) && ! f.bpm (t + 1'000'000));
    for (int i = 0; i < 60; ++i)
        f.tick (t += (i % 2 ? 31000 : 19000));
    CHECK (! f.stable (t) && std::abs (*f.bpm (t) - 100) < 1);
    TapTempo tap;
    CHECK (! tap.tap (0));
    CHECK (std::abs (*tap.tap (500'000) - 120) < 1e-6);
    CHECK (! tap.tap (9'000'000));

    const auto ticks = [] (Rig& g, DeviceId d)
    {
        return std::count_if (g.out.begin(), g.out.end(), [d] (auto& e) { return e.device == d && e.msg.isRealtime(); });
    };
    Rig g (Endpoint::port, Endpoint::port);
    ClockConfig k;
    k.source = ClockSource::internal;
    k.bpm = 100;
    k.send[0] = k.send[1] = true;
    k.division[1] = 1;
    g.core.setClock (k);
    g.run (6000);
    CHECK (std::abs (ticks (g, TL) - 240) <= 1 && std::abs (ticks (g, BS) - 120) <= 1);
    auto r = g.core.route (BS);
    r.outputPort = "outA";
    g.core.setRoute (BS, r);
    g.core.setPortReady (BS, true);
    g.out.clear();
    g.run (6000);
    CHECK (std::abs (ticks (g, TL) + ticks (g, BS) - 240) <= 1 && g.core.uiState().sharedClock); // one stream per port
    k.source = ClockSource::host;
    g.core.setClock (k);
    g.core.setHostTransport (140, true);
    g.run (10);
    CHECK (g.core.uiState().bpm == 140);
    Rig h (Endpoint::host, Endpoint::off);
    k.source = ClockSource::internal;
    k.division[0] = 7;
    h.core.setClock (k);
    h.run (50);
    CHECK (h.core.hostClockBpm() == 200 && ticks (h, TL) == 0);
    CHECK (ClockConfig::fromJson (k.toJson()).toJson().dump() == k.toJson().dump());
}

static void state ()
{
    Rig g;
    g.core.selectPreset (TL, 42);
    g.run (300);
    g.core.setParameter (TL, pi (TL, "mix"), 77);
    g.core.storeScene (9, "Nine");
    g.core.editMacro (3, [] (Macro& m) { m.name = "Žica"; });
    g.run (100);
    std::string err;
    const auto text = StateManager::wrap ("state", g.core.stateJson());
    auto j = StateManager::unwrap ("state", text, err);
    CHECK (j.has_value());
    Rig h (Endpoint::port, Endpoint::port);
    h.core.beginRestore();
    h.param ("tl_mix") = 77;
    h.core.endRestore (*j);
    h.route (TL, Endpoint::port, 2);
    h.run (500);
    CHECK (h.out.empty()); // opening a project must not touch the pedal
    CHECK (h.core.macros()[3].name == "Žica" && h.core.scenes()[9]->name == "Nine" && h.core.uiState().device[0].slot == 42);
    CHECK (h.st (TL, "mix").value == 77 && h.st (TL, "mix").sync == SyncState::unknown);
    CHECK (Json (g.core.stateJson())["scenes"].dump() == h.core.stateJson()["scenes"].dump());
    CHECK (! StateManager::unwrap ("state", "garbage", err) && ! StateManager::unwrap ("library", text, err) &&
           ! StateManager::unwrap ("state", R"({"format":"sdc-state","version":99,"data":{}})", err));
    for (std::size_t cut = 0; cut < text.size(); cut += 97)
        CHECK (! StateManager::unwrap ("state", std::string_view (text).substr (0, cut), err));
    h.core.beginRestore();
    h.core.endRestore (Json::parse (R"({"routes":[1,"x"],"macros":{"a":1},"scenes":[],"morph":5,"clock":"no"})"));
    h.run (10);
    CHECK (h.core.macros()[0].name.size() > 0);

    g.core.setSendOnLoad (true);
    Rig s (Endpoint::port, Endpoint::port);
    auto sj = g.core.stateJson();
    s.core.beginRestore();
    s.core.endRestore (sj);
    s.run (900);
    CHECK (s.simValue (TL, "mix") == 77);
    std::set<std::string> ids;
    for (auto& p : g.core.hostParams())
        CHECK (ids.insert (p.id).second);
    for (auto* id : { "tl_time", "tl_dual_time2", "bs_decay", "bs_shimmer_shift1", "macro1", "macro8", "morph_position",
                      "scene_select", "clock_bpm" })
        CHECK (ids.contains (id)); // session compatibility
}

static void loopbackThru ()
{
    // Both pedals daisy-chained on one cable with MIDI THROUGH on: everything sent comes straight back.
    Rig g (Endpoint::port, Endpoint::port);
    auto r = g.core.route (BS);
    r.outputPort = "outA";
    r.inputPort = "inA";
    g.core.setRoute (BS, r);
    g.core.setPortReady (BS, true);
    const InputSource in{ Endpoint::port, "inA", {} };
    std::size_t seen = 0;
    g.core.selectPreset (TL, 30);
    g.core.declareMachine (TL, 0);
    for (int i = 0; i < 2000; ++i)
    {
        if (i % 10 == 0 && i < 600)
        {
            g.param ("tl_time") = float (i % 127);
            g.param ("bs_decay") = float ((i * 3) % 127);
        }
        g.run (1);
        while (seen < g.out.size())
        {
            const auto m = g.out[seen++].msg;
            g.core.midiInput (in, m, g.now);
        }
    }
    CHECK (g.out.size() < 260);
    const auto n = g.out.size();
    g.run (1000);
    CHECK (g.out.size() == n);
    CHECK (g.st (TL, "time").sync == SyncState::pending && g.core.uiState().device[0].slot == 30 &&
           g.param ("bs_decay") == float ((590 * 3) % 127));

    // MIDI thru from the host, including preset changes.
    Rig h (Endpoint::port, Endpoint::port);
    r = h.core.route (TL);
    r.thru = true;
    h.core.setRoute (TL, r);
    h.core.setPortReady (TL, true);
    const InputSource host{ Endpoint::host, {}, {} };
    h.core.midiInput (host, MidiMsg::cc (2, 14, 12), h.now);
    h.core.midiInput (host, MidiMsg::cc (3, 15, 12), h.now);
    h.run (20);
    CHECK (h.sent (TL) == std::vector{ MidiMsg::cc (2, 14, 12) } && h.sent (BS).empty());
    CHECK (h.param ("tl_mix") == 12.0f);
}

static void faults ()
{
    Rig g;
    g.core.editSimulator (TL, [] (auto& s) { s.connected = false; });
    g.param ("tl_time") = 5;
    g.run (50);
    CHECK (g.st (TL, "time").sync == SyncState::unknown);
    g.core.editSimulator (TL, [] (auto& s) { s.connected = true; });
    g.core.sendAll (TL);
    g.run (100);
    CHECK (g.simValue (TL, "time") == 5);
    unsigned seed = 1;
    const auto rnd = [&]
    {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 16;
    }; // random garbage must be survivable
    for (int i = 0; i < 20000; ++i)
    {
        MidiMsg m{ { std::uint8_t (rnd()), std::uint8_t (rnd() & 127), std::uint8_t (rnd() & 127) },
                   std::uint8_t (1 + rnd() % 3) };
        g.core.midiInput (
            { rnd() % 2 ? Endpoint::host : Endpoint::simulator, {}, rnd() % 2 ? std::optional (TL) : std::optional (BS) }, m,
            g.now);
        if (i % 20 == 0)
            g.run (1);
    }
    CHECK (g.core.logSince (0).size() <= DiagnosticsEngine::capacity);
}

static void threads ()
{
    SpscQueue<int, 256> q;
    long sum = 0;
    std::thread c (
        [&]
        {
            int v, n = 0;
            while (n < 200000)
                if (q.pop (v))
                {
                    sum += v;
                    ++n;
                }
        });
    for (int i = 0; i < 200000;)
        if (q.push (i))
            ++i;
    c.join();
    CHECK (sum == 199999L * 100000L);
    Rig g;
    std::atomic<bool> stop{ false };
    std::thread ui (
        [&]
        {
            int i = 0;
            while (! stop)
            {
                (void)g.core.uiState();
                g.core.storeScene (i % 128, "s");
                g.core.recallScene ((i * 7) % 128);
                g.core.setMacro (i % 8, (i % 100) / 100.0);
                (void)g.core.stateJson();
                ++i;
            }
        });
    std::thread audio (
        [&]
        {
            double b = 60;
            while (! stop)
            {
                g.core.setHostTransport (b, true);
                b = b > 200 ? 60 : b + 1;
                (void)g.core.hostClockBpm();
            }
        });
    g.run (1500);
    stop = true;
    ui.join();
    audio.join();
    CHECK (true);
}

int main ()
{
    const std::pair<const char*, void (*)()> tests[]{ { "JSON", json },
                                                      { "Protocol tables (both pedals)", protocolTables },
                                                      { "Bank Select / Program Change", presetMapping },
                                                      { "CC conversion & normalisation", conversion },
                                                      { "Machine applicability", applicability },
                                                      { "Looper, freeze, footswitches", specialFunctions },
                                                      { "MIDI transport", transport },
                                                      { "Channel routing", routing },
                                                      { "Feedback filtering & sync states", feedback },
                                                      { "Preset synchronisation", presetSync },
                                                      { "Machine gating", machineGating },
                                                      { "Curves", curves },
                                                      { "Morph interpolation", morphing },
                                                      { "Macro mapping", macros },
                                                      { "Scenes", scenesTest },
                                                      { "Preset library", library },
                                                      { "SysEx capture", sysex },
                                                      { "Clock", clockTests },
                                                      { "State restoration", state },
                                                      { "MIDI loopback & thru", loopbackThru },
                                                      { "Faults & fuzzing", faults },
                                                      { "Threads", threads } };
    for (auto& [name, fn] : tests)
    {
        const int before = failures;
        fn();
        std::printf ("[%s] %s\n", failures == before ? " ok " : "FAIL", name);
    }
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
