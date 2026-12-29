#include "ApplicationCore.h"

namespace sdc
{
using Lock = std::scoped_lock<std::mutex>;

ApplicationCore::ApplicationCore (const ParameterRegistry& r)
    : registry (r), tlDriver (r), bsDriver (r), tl (tlDriver), bs (bsDriver), morph (r), sceneManager (r), librarian (r),
      automation (r)
{
}

// ================================================================================ output side
bool ApplicationCore::readyL (DeviceId d) const
{
    switch (router.route (d).output)
    {
        case Endpoint::off:
            return false;
        case Endpoint::host:
            return true;
        case Endpoint::simulator:
            return dev (d).simulator.connected;
        case Endpoint::port:
            return dev (d).portReady;
    }
    return false;
}

void ApplicationCore::applyL (DeviceId d, int p, int v, bool tellHost, bool force)
{
    auto& x = dev (d);
    const auto& ps = x.driver.spec().parameters[std::size_t (p)];
    v = ps.clamp (v);
    if (tellHost)
        automation.pushToHost (automation.indexOf (d, p), v);
    if (ps.isMachine)
        x.driver.setMachine (v);
    if (! x.driver.isApplicable (p))
        return; // meaningless for the active (or unknown) machine
    if (! readyL (d))
    {
        x.feedback.onLocalOnly (p, v);
        return;
    }
    const auto& st = x.feedback.state (p);
    if (! force && st.sync == SyncState::synced && st.value == v)
        return;
    if (force)
        x.transport.forget (ps.cc);
    const auto m = x.driver.encodeParameter (p, v);
    const bool ok = ps.isMachine ? x.transport.enqueueMachine (m) : x.transport.enqueueParameter (m);
    if (ok)
        x.feedback.onQueued (p, v);
    else
    {
        x.feedback.onLocalOnly (p, v);
        logL (LogKind::warning, nameL (d), "Output queue full, " + ps.name + " was not sent");
    }
}

void ApplicationCore::presetL (DeviceId d, int slot)
{
    auto& x = dev (d);
    const auto msgs = x.driver.encodePresetSelect (slot);
    if (msgs.empty())
        return;
    if (! readyL (d))
    {
        logL (LogKind::warning, nameL (d), "Preset " + x.driver.spec().slotName (slot) + " not sent: no MIDI output");
        return;
    }
    x.transport.enqueuePreset (msgs);
    x.driver.noteBank (slot / 128);
    x.feedback.invalidateAll();
    x.slot = slot;
    x.slotSync = SyncState::pending;
    x.presetSentAt = clockNow;
    const int m = x.driver.spec().machineByName (librarian.slot (d, slot).machine);
    x.driver.setMachine (m >= 0 ? std::optional (m) : std::nullopt);
}

void ApplicationCore::recallStateL (const MorphState& s)
{
    for (auto d : allDevices)
    {
        const auto i = index (d);
        auto& x = dev (d);
        const auto& spec = x.driver.spec();
        if (s.presets[i])
            presetL (d, *s.presets[i]);
        const auto type = s.params[i].find ("type");
        if (type != s.params[i].end() && ! (s.presets[i] && x.driver.machine() == type->second))
            applyL (d, spec.machineIndex(), type->second, true, true);
        for (auto& [id, v] : s.params[i])
            if (const int p = spec.indexOf (id); p >= 0 && p != spec.machineIndex())
                applyL (d, p, v, true, true);
    }
}

void ApplicationCore::applyTargetL (const std::string& id, double n)
{
    const int i = automation.indexOf (id);
    if (i < 0)
        return;
    const auto& hp = automation.params()[std::size_t (i)];
    if (hp.kind == HostParam::Kind::device)
        applyL (hp.device, hp.parameter, hp.spec->denormalise (n), true);
    else if (hp.kind == HostParam::Kind::morph)
    {
        morph.setTarget (n);
        automation.pushToHost (i, n);
    }
}

void ApplicationCore::applyMacroL (int m, double v, bool tellHost)
{
    if (tellHost)
        automation.pushToHost (automation.indexOf ("macro" + std::to_string (m + 1)), v);
    for (auto& o : macroEngine.setValue (m, v))
        applyTargetL (o.target, o.normalised);
}

void ApplicationCore::applyMorphChangesL()
{
    const auto changes = morph.update (clockNow);
    const auto& c = morph.configuration();
    if (c.switchPresets && c.ready() && (morph.currentPosition() >= 0.5) != morphPastMiddle)
    {
        morphPastMiddle = ! morphPastMiddle;
        const auto& s = morph.nearest();
        for (auto d : allDevices)
            if (s.presets[index (d)] && s.presets[index (d)] != dev (d).slot)
            {
                presetL (d, *s.presets[index (d)]);
                morph.restart();
                morph.setTarget (morph.targetPosition());
            }
    }
    for (auto& ch : changes)
        applyL (ch.device, ch.parameter, ch.value, true);
}

double ApplicationCore::clockBpmL() const
{
    switch (clockConfig.source)
    {
        case ClockSource::off:
            return 0;
        case ClockSource::internal:
            return clockConfig.bpm;
        case ClockSource::host:
            return hostBpm.load();
        case ClockSource::external:
            return follower.bpm (clockNow).value_or (0);
    }
    return 0;
}

void ApplicationCore::tick (Micros now, std::vector<OutputEvent>& out)
{
    const Lock l (mutex);
    clockNow = now;
    if (! restoring)
        automation.poll ([this] (int i, double v) { hostChangedL (i, v); });
    applyMorphChangesL();

    // Clock: one stream per physical output, never through the rate limiter.
    const double bpm = clockBpmL();
    const bool playing = hostPlaying.load(), edge = playing != wasPlaying;
    wasPlaying = playing;
    double blockBpm = 0;
    bool sharedDone = false;
    for (auto d : allDevices)
    {
        const auto i = index (d);
        auto& x = dev (d);
        const auto ep = router.route (d).output;
        const double b = clockConfig.send[i] && bpm > 0 ? bpm * tempoDivisions[clockConfig.division[i]].factor : 0;
        if (ep == Endpoint::host)
        {
            if (blockBpm == 0)
                blockBpm = b;
            x.generator.stop();
        }
        else if (b <= 0 || ! readyL (d) || (router.sharesOutput() && sharedDone))
            x.generator.stop();
        else
        {
            sharedDone = true;
            for (int n = x.generator.pump (b, now); n > 0; --n)
                out.push_back ({ d, MidiMsg::realtime (rt::clock), {} });
            if (clockConfig.sendTransport && edge && clockConfig.source == ClockSource::host)
                out.push_back ({ d, MidiMsg::realtime (playing ? rt::start : rt::stop), {} });
        }
    }
    hostClock.store (blockBpm);

    for (auto d : allDevices)
    {
        auto& x = dev (d);
        std::vector<MidiMsg> msgs;
        if (readyL (d))
            x.transport.pump (now, msgs);
        else if (! x.transport.idle())
            x.transport.clear();
        for (auto& m : msgs)
        {
            if (m.isPC())
                x.presetSentAt = now;
            if (const auto dec = x.driver.spec().indexOfCC (m.d[1]); m.isCC() && dec >= 0)
            {
                const auto& ps = x.driver.spec().parameters[std::size_t (dec)];
                if (auto v = ps.fromWire (m.d[2]))
                    x.feedback.onTransmitted (
                        dec, ps.isMachine ? (*v + x.driver.machineOffset()) % int (x.driver.spec().machines.size()) : *v, now);
            }
            logL (LogKind::sent, nameL (d), DiagnosticsEngine::describe (m));
            out.push_back ({ d, m, {} });
        }
    }
    if (auto s = sysex.nextToSend (now); s && readyL (s->first) && router.route (s->first).output == Endpoint::port)
    {
        logL (LogKind::sent, nameL (s->first), "SysEx " + std::to_string (s->second.size()) + " bytes");
        out.push_back ({ s->first, {}, std::move (s->second) });
    }

    // Simulated devices are served here so that they behave like any other endpoint.
    std::vector<std::pair<DeviceId, MidiMsg>> replies;
    std::erase_if (out,
                   [&] (const OutputEvent& e)
                   {
                       if (router.route (e.device).output != Endpoint::simulator)
                           return false;
                       std::vector<MidiMsg> r;
                       dev (e.device).simulator.receive (e.msg, r);
                       for (auto& m : r)
                           replies.emplace_back (e.device, m);
                       return true;
                   });
    for (auto& [d, m] : replies)
        inputL ({ Endpoint::simulator, {}, d }, m);
}

Micros ApplicationCore::nextClockDue() const
{
    const Lock l (mutex);
    Micros n = clockNow + 1000;
    for (auto d : allDevices)
        if (dev (d).generator.isRunning())
            n = std::min (n, dev (d).generator.nextDue());
    return n;
}

// ================================================================================ input side
void ApplicationCore::midiInput (const InputSource& s, const MidiMsg& m, Micros now)
{
    const Lock l (mutex);
    clockNow = std::max (clockNow, now);
    if (m.isRealtime())
    {
        if (m.d[0] == rt::clock)
        {
            const bool control = s.kind == Endpoint::host || (s.kind == Endpoint::port && s.port == controlPortId);
            if (control)
                follower.tick (now);
            if (diagnostics.monitorClock)
                logL (LogKind::received, "Clock", "F8");
        }
        return;
    }
    inputL (s, m);
}

void ApplicationCore::inputL (const InputSource& s, const MidiMsg& m)
{
    if (! m.isChannel())
        return;
    if (auto d = router.identify (s, m.channel()))
    {
        hardwareL (*d, m);
        return;
    }

    const bool control =
        s.kind == Endpoint::host || (s.kind == Endpoint::port && ! controlPortId.empty() && s.port == controlPortId);
    if (! control)
        return;
    if (m.isCC())
    {
        if (learning >= 0)
        {
            auto& mac = macroEngine.all()[std::size_t (learning)];
            mac.midiCC = m.d[1];
            mac.midiChannel = m.channel();
            logL (LogKind::info, "Macro", mac.name + " learned " + DiagnosticsEngine::describe (m));
            learning = -1;
        }
        const auto hit = macroEngine.macrosForCC (m.channel(), m.d[1]);
        for (int i : hit)
            applyMacroL (i, m.d[2] / 127.0, true);
        if (! hit.empty())
            return;
    }
    for (auto d : allDevices)
    {
        auto& x = dev (d);
        if (! router.route (d).thru || m.channel() != x.driver.channel() || ! readyL (d))
            continue;
        const int p = m.isCC() ? x.driver.spec().indexOfCC (m.d[1]) : -1;
        if (p >= 0) // keep our own picture consistent
        {
            const auto& ps = x.driver.spec().parameters[std::size_t (p)];
            if (auto v = ps.fromWire (m.d[2]))
                applyL (d, p, ps.isMachine ? (*v + x.driver.machineOffset()) % int (x.driver.spec().machines.size()) : *v, true);
        }
        else if (m.isPC() || m.isCC())
        {
            const auto dec = x.driver.decode (m);
            using K = DeviceDriver::Decoded::Kind;
            if (dec.kind == K::preset)
                presetL (d, dec.value);
            else if (dec.kind == K::presetInUnknownBank)
                logL (LogKind::warning, nameL (d), "Program Change ignored: send Bank Select (CC 0) first");
            else if (dec.kind != K::bank)
                x.transport.enqueueCommand ({ m });
        }
    }
}

void ApplicationCore::hardwareL (DeviceId d, const MidiMsg& m)
{
    using K = DeviceDriver::Decoded::Kind;
    auto& x = dev (d);
    const auto& spec = x.driver.spec();
    x.lastHeard = clockNow;
    const auto r = x.driver.decode (m);
    auto kind = LogKind::received;
    std::string extra;
    if (r.kind == K::parameter)
    {
        const auto& ps = spec.parameters[std::size_t (r.parameter)];
        extra = "  " + ps.name + " " + ps.display (r.value);
        switch (x.feedback.onReceived (r.parameter, r.value, clockNow))
        {
            case FeedbackEngine::Result::echo:
                kind = LogKind::echo;
                break;
            case FeedbackEngine::Result::confirmed:
                break;
            case FeedbackEngine::Result::hardwareChange:
                x.transport.forget (ps.cc);
                if (ps.isMachine)
                    x.driver.setMachine (r.value);
                automation.pushToHost (automation.indexOf (d, r.parameter), r.value);
                break;
        }
    }
    else if (r.kind == K::preset)
    {
        const bool echo = x.slot == r.value && clockNow - x.presetSentAt < Micros (feedbackCfg.echoWindowMs) * 1000;
        extra = "  preset " + spec.slotName (r.value);
        if (echo)
        {
            kind = LogKind::echo;
            if (feedbackCfg.echoConfirms)
                x.slotSync = SyncState::synced;
        }
        else
        {
            x.transport.clear();
            x.feedback.invalidateAll();
            x.slot = r.value;
            x.slotSync = SyncState::synced;
            const int mc = spec.machineByName (librarian.slot (d, r.value).machine);
            x.driver.setMachine (mc >= 0 ? std::optional (mc) : std::nullopt);
        }
    }
    else if (r.kind == K::presetInUnknownBank)
    {
        x.feedback.invalidateAll();
        x.slot.reset();
        x.slotSync = SyncState::unknown;
        x.driver.setMachine ({});
        extra = "  bank unknown, preset not identified";
    }
    else if (r.kind == K::invalidValue)
    {
        kind = LogKind::warning;
        extra = "  value outside the documented range, ignored";
    }
    logL (kind, nameL (d), DiagnosticsEngine::describe (m) + extra);
}

void ApplicationCore::sysexInput (const InputSource& s, const Bytes& b, Micros now)
{
    const Lock l (mutex);
    clockNow = std::max (clockNow, now);
    const auto d = router.identifySysEx (s);
    const bool kept = d && sysex.receive (*d, b);
    logL (LogKind::received, d ? nameL (*d) : "SysEx",
          "SysEx " + std::to_string (b.size()) + " bytes" + (kept ? ", recorded" : ""));
}

// ================================================================================ host bridge
void ApplicationCore::attachHost (std::vector<const std::atomic<float>*> s)
{
    const Lock l (mutex);
    automation.attach (std::move (s));
}

std::vector<AutomationEngine::Update> ApplicationCore::takeHostUpdates()
{
    const Lock l (mutex);
    return automation.takeUpdates();
}

void ApplicationCore::hostUpdatesApplied (const std::vector<AutomationEngine::Update>& u)
{
    const Lock l (mutex);
    automation.updatesApplied (u);
}

void ApplicationCore::hostChangedL (int i, double v)
{
    const auto& p = automation.params()[std::size_t (i)];
    switch (p.kind)
    {
        case HostParam::Kind::device:
            applyL (p.device, p.parameter, int (std::lround (v)), false);
            break;
        case HostParam::Kind::macro:
            applyMacroL (p.parameter, v, false);
            break;
        case HostParam::Kind::morph:
            morph.setTarget (v);
            break;
        case HostParam::Kind::scene:
            if (const int s = int (std::lround (v)); s > 0)
                recallL (s - 1);
            break;
        case HostParam::Kind::bpm:
            clockConfig.bpm = std::clamp (v, minBpm, maxBpm);
            break;
    }
}

// ================================================================================ actions
void ApplicationCore::setParameter (DeviceId d, int p, int v)
{
    const Lock l (mutex);
    applyL (d, p, v, true);
}

void ApplicationCore::sendCurrent (DeviceId d, int p, int v)
{
    const Lock l (mutex);
    applyL (d, p, v, true, true);
}

void ApplicationCore::command (DeviceId d, const std::string& id)
{
    const Lock l (mutex);
    const auto* c = dev (d).driver.spec().command (id);
    if (! c)
        return;
    if (! readyL (d))
    {
        logL (LogKind::warning, nameL (d), c->name + " not sent: no MIDI output");
        return;
    }
    dev (d).transport.enqueueCommand (dev (d).driver.encodeCommand (*c));
}

void ApplicationCore::selectPreset (DeviceId d, int s)
{
    const Lock l (mutex);
    presetL (d, s);
    activeScene = -1;
}

void ApplicationCore::declareMachine (DeviceId d, std::optional<int> m)
{
    const Lock l (mutex);
    auto& x = dev (d);
    if (m && (*m < 0 || *m >= int (x.driver.spec().machines.size())))
        return;
    x.driver.setMachine (m);
    if (m)
    {
        const int p = x.driver.spec().machineIndex();
        x.feedback.onLocalOnly (p, *m);
        automation.pushToHost (automation.indexOf (d, p), *m);
        if (x.slot)
        {
            librarian.edit (d, *x.slot).machine = x.driver.spec().machines[std::size_t (*m)].id;
            ++libraryRev;
        }
    }
}

void ApplicationCore::sendAll (DeviceId d)
{
    const Lock l (mutex);
    auto& x = dev (d);
    if (! readyL (d))
    {
        logL (LogKind::warning, nameL (d), "Nothing sent: no MIDI output");
        return;
    }
    MorphState s;
    s.params[index (d)] = captureL().params[index (d)];
    x.transport.forgetAll();
    recallStateL (s);
}

void ApplicationCore::panic()
{
    const Lock l (mutex);
    for (auto d : allDevices)
        dev (d).transport.clear();
    sysex.cancelReplay();
    morph.setSilently (morph.currentPosition());
    automation.pushToHost (automation.indexOf ("morph_position"), morph.currentPosition());
    logL (LogKind::info, "Core", "All queued messages discarded");
}

MorphState ApplicationCore::captureL() const
{
    MorphState s;
    for (auto d : allDevices)
    {
        const auto& x = dev (d);
        const auto& spec = x.driver.spec();
        auto& out = s.params[index (d)];
        s.presets[index (d)] = x.slot;
        for (int p = 0; p < int (spec.parameters.size()); ++p)
            if (auto& st = x.feedback.state (p);
                st.value && ! spec.parameters[std::size_t (p)].transient && x.driver.isApplicable (p))
                out[spec.parameters[std::size_t (p)].id] = *st.value;
        if (auto m = x.driver.machine())
            out["type"] = *m;
    }
    return s;
}

void ApplicationCore::storeScene (int i, const std::string& name)
{
    const Lock l (mutex);
    Scene s;
    if (auto* old = sceneManager.get (i))
    {
        s.description = old->description;
        s.category = old->category;
        s.colour = old->colour;
        s.recallRouting = old->recallRouting;
    }
    s.name = name;
    s.state = captureL();
    for (std::size_t m = 0; m < numMacros; ++m)
        s.macroValues[m] = macroEngine.all()[m].value;
    s.morph = morph.configuration();
    s.morphPosition = morph.targetPosition();
    s.clock = clockConfig;
    s.routing = { router.route (DeviceId::timeline), router.route (DeviceId::bigsky) };
    sceneManager.set (i, std::move (s));
    activeScene = i;
}

bool ApplicationCore::recallScene (int i)
{
    const Lock l (mutex);
    return recallL (i);
}

bool ApplicationCore::recallL (int i)
{
    const auto* s = sceneManager.get (i);
    if (! s)
        return false;
    if (s->recallRouting)
        for (auto d : allDevices)
        {
            const auto& r = s->routing[index (d)];
            if (! (r == router.route (d)))
            {
                router.setRoute (d, r);
                dev (d).driver.setChannel (r.channel);
                dev (d).driver.setMachineOffset (r.machineOffset);
            }
        }
    clockConfig = s->clock;
    automation.pushToHost (automation.indexOf ("clock_bpm"), clockConfig.bpm);
    morph.setConfig (s->morph);
    morph.setSilently (s->morphPosition);
    morphPastMiddle = s->morphPosition >= 0.5;
    automation.pushToHost (automation.indexOf ("morph_position"), s->morphPosition);
    // The snapshot already contains the result of the macros, so their positions are restored without re-applying them.
    for (std::size_t m = 0; m < numMacros; ++m)
        macroEngine.all()[m].value = s->macroValues[m];
    pushMacrosL();
    recallStateL (s->state);
    activeScene = i;
    automation.pushToHost (automation.indexOf ("scene_select"), i + 1);
    logL (LogKind::info, "Scene", "Recalled " + s->name);
    return true;
}

void ApplicationCore::pushMacrosL()
{
    for (int m = 0; m < numMacros; ++m)
        automation.pushToHost (automation.indexOf ("macro" + std::to_string (m + 1)), macroEngine.all()[std::size_t (m)].value);
}

void ApplicationCore::editScene (int i, const std::function<void (Scene&)>& f)
{
    const Lock l (mutex);
    if (auto* s = sceneManager.get (i))
        f (*s);
}

void ApplicationCore::clearScene (int i)
{
    const Lock l (mutex);
    sceneManager.clear (i);
    if (activeScene == i)
        activeScene = -1;
}

bool ApplicationCore::copyScene (int a, int b)
{
    const Lock l (mutex);
    return sceneManager.copy (a, b);
}

std::vector<std::optional<Scene>> ApplicationCore::scenes() const
{
    const Lock l (mutex);
    std::vector<std::optional<Scene>> r;
    for (int i = 0; i < SceneManager::numScenes; ++i)
    {
        auto* s = sceneManager.get (i);
        r.push_back (s ? std::optional (*s) : std::nullopt);
    }
    return r;
}

Json ApplicationCore::exportScenes() const
{
    const Lock l (mutex);
    return sceneManager.toJson();
}

void ApplicationCore::importScenes (const Json& j)
{
    const Lock l (mutex);
    sceneManager.fromJson (j);
    activeScene = -1;
}

void ApplicationCore::captureMorph (bool b)
{
    const Lock l (mutex);
    auto& c = morph.edit();
    (b ? c.b : c.a) = captureL();
    (b ? c.nameB : c.nameA) = "Captured";
}

bool ApplicationCore::morphFromScene (bool b, int i)
{
    const Lock l (mutex);
    const auto* s = sceneManager.get (i);
    if (! s)
        return false;
    auto& c = morph.edit();
    (b ? c.b : c.a) = s->state;
    (b ? c.nameB : c.nameA) = s->name;
    return true;
}

void ApplicationCore::editMorph (const std::function<void (MorphConfig&)>& f)
{
    const Lock l (mutex);
    f (morph.edit());
}

MorphConfig ApplicationCore::morphConfig() const
{
    const Lock l (mutex);
    return morph.configuration();
}

void ApplicationCore::setMorph (double v)
{
    const Lock l (mutex);
    applyTargetL ("morph_position", v);
}

void ApplicationCore::setMacro (int m, double v)
{
    const Lock l (mutex);
    applyMacroL (m, v, true);
}

void ApplicationCore::editMacro (int m, const std::function<void (Macro&)>& f)
{
    const Lock l (mutex);
    if (m >= 0 && m < numMacros)
        f (macroEngine.all()[std::size_t (m)]);
}

std::array<Macro, numMacros> ApplicationCore::macros() const
{
    const Lock l (mutex);
    return macroEngine.all();
}

void ApplicationCore::learnMacro (int m)
{
    const Lock l (mutex);
    learning = m;
}

void ApplicationCore::setClock (const ClockConfig& c)
{
    const Lock l (mutex);
    clockConfig = c;
    automation.pushToHost (automation.indexOf ("clock_bpm"), c.bpm);
}

ClockConfig ApplicationCore::clock() const
{
    const Lock l (mutex);
    return clockConfig;
}

void ApplicationCore::tapTempo (Micros now)
{
    const Lock l (mutex);
    if (auto b = tapper.tap (now))
    {
        clockConfig.bpm = *b;
        automation.pushToHost (automation.indexOf ("clock_bpm"), *b);
    }
}

RouteConfig ApplicationCore::route (DeviceId d) const
{
    const Lock l (mutex);
    return router.route (d);
}

void ApplicationCore::setRoute (DeviceId d, const RouteConfig& r)
{
    const Lock l (mutex);
    const auto old = router.route (d);
    router.setRoute (d, r);
    auto& x = dev (d);
    x.driver.setChannel (r.channel);
    x.driver.setMachineOffset (r.machineOffset);
    x.simulator.channel = x.driver.channel();
    x.simulator.machineOffset = r.machineOffset;
    if (old.output != r.output || old.outputPort != r.outputPort || old.channel != r.channel ||
        old.machineOffset != r.machineOffset)
    {
        x.transport.clear();
        x.feedback.demoteAll();
        x.slotSync = SyncState::unknown;
        x.driver.noteBank ({});
        if (old.outputPort != r.outputPort || old.output != r.output)
            x.portReady = false;
    }
}

void ApplicationCore::setControlPort (std::string id, std::string n)
{
    const Lock l (mutex);
    controlPortId = std::move (id);
    controlPortName = std::move (n);
    follower.reset();
}

std::pair<std::string, std::string> ApplicationCore::controlPort() const
{
    const Lock l (mutex);
    return { controlPortId, controlPortName };
}

void ApplicationCore::setPortReady (DeviceId d, bool ready)
{
    const Lock l (mutex);
    auto& x = dev (d);
    if (x.portReady == ready)
        return;
    x.portReady = ready;
    x.transport.clear();
    if (! ready)
    {
        x.feedback.demoteAll();
        x.slotSync = SyncState::unknown;
    }
    else if (x.sendWhenReady)
    {
        x.sendWhenReady = false;
        MorphState s;
        s.params[index (d)] = captureL().params[index (d)];
        s.presets[index (d)] = x.slot;
        recallStateL (s);
    }
    logL (ready ? LogKind::info : LogKind::warning, nameL (d), ready ? "MIDI output connected" : "MIDI output lost");
}

void ApplicationCore::setTransportConfig (const TransportConfig& c)
{
    const Lock l (mutex);
    transportCfg = c;
    transportCfg.maxMessagesPerSecond = std::clamp (c.maxMessagesPerSecond, 10.0, 1000.0);
    transportCfg.presetSettleMs = std::clamp (c.presetSettleMs, 0, 2000);
    transportCfg.machineSettleMs = std::clamp (c.machineSettleMs, 0, 2000);
    transportCfg.gestureMs = std::clamp (c.gestureMs, 1, 500);
    for (auto d : allDevices)
        dev (d).transport.configure (transportCfg);
}

TransportConfig ApplicationCore::transportConfig() const
{
    const Lock l (mutex);
    return transportCfg;
}

void ApplicationCore::setFeedbackConfig (const FeedbackConfig& c)
{
    const Lock l (mutex);
    feedbackCfg = c;
    feedbackCfg.echoWindowMs = std::clamp (c.echoWindowMs, 0, 2000);
    for (auto d : allDevices)
        dev (d).feedback.configure (feedbackCfg);
}

FeedbackConfig ApplicationCore::feedbackConfig() const
{
    const Lock l (mutex);
    return feedbackCfg;
}

void ApplicationCore::setSendOnLoad (bool b)
{
    const Lock l (mutex);
    sendAfterLoad = b;
}

bool ApplicationCore::sendOnLoad() const
{
    const Lock l (mutex);
    return sendAfterLoad;
}

void ApplicationCore::editSimulator (DeviceId d, const std::function<void (SimulatedPedal&)>& f)
{
    const Lock l (mutex);
    f (dev (d).simulator);
}

void ApplicationCore::simulateKnob (DeviceId d, int p, int v, Micros now)
{
    const Lock l (mutex);
    clockNow = std::max (clockNow, now);
    inputL ({ Endpoint::simulator, {}, d }, dev (d).simulator.turnKnob (p, v));
}

void ApplicationCore::armSysEx (DeviceId d, const std::string& n)
{
    const Lock l (mutex);
    sysex.arm (d, n);
}

bool ApplicationCore::finishSysEx()
{
    const Lock l (mutex);
    auto c = sysex.finish();
    if (! c)
        return false;
    librarian.captures().push_back (std::move (*c));
    ++libraryRev;
    return true;
}

bool ApplicationCore::replaySysEx (std::size_t i)
{
    const Lock l (mutex);
    if (i >= librarian.captures().size())
        return false;
    const auto& c = librarian.captures()[i];
    return router.route (c.device).output == Endpoint::port && readyL (c.device) && sysex.replay (c, c.device);
}

void ApplicationCore::cancelSysEx()
{
    const Lock l (mutex);
    sysex.cancelReplay();
    sysex.finish();
}

// ================================================================================ library & state
int ApplicationCore::savePreset (LibraryMeta m)
{
    const Lock l (mutex);
    auto s = configJsonL();
    ++libraryRev;
    return presets.save (std::move (m), std::move (s));
}

bool ApplicationCore::overwritePreset (int id)
{
    const Lock l (mutex);
    ++libraryRev;
    return presets.overwrite (id, configJsonL());
}

bool ApplicationCore::loadPreset (int id)
{
    const Lock l (mutex);
    const auto* p = presets.find (id);
    if (! p)
        return false;
    const Json s = p->state;
    loadConfigL (s, false);
    return true;
}

void ApplicationCore::storeSlotSnapshot (DeviceId d)
{
    const Lock l (mutex);
    auto& x = dev (d);
    if (! x.slot)
        return;
    auto& s = librarian.edit (d, *x.slot);
    s.snapshot = captureL().params[index (d)];
    s.snapshotConfirmed = ! s.snapshot.empty();
    for (auto& [id, v] : s.snapshot)
        if (x.feedback.state (x.driver.spec().indexOf (id)).sync != SyncState::synced)
            s.snapshotConfirmed = false;
    if (auto m = x.driver.machine())
        s.machine = x.driver.spec().machines[std::size_t (*m)].id;
    ++libraryRev;
}

Json ApplicationCore::libraryJson() const
{
    const Lock l (mutex);
    Json j = Json::object();
    return j.set ("presets", presets.toJson()).set ("hardware", librarian.toJson());
}

void ApplicationCore::loadLibrary (const Json& j)
{
    const Lock l (mutex);
    presets.fromJson (j["presets"]);
    librarian.fromJson (j["hardware"]);
}

Json ApplicationCore::configJsonL() const
{
    Json j = Json::object(), r = Json::array(), t = Json::object(), f = Json::object(), c = Json::object();
    for (auto d : allDevices)
        r.push (router.route (d).toJson());
    t.set ("rate", transportCfg.maxMessagesPerSecond)
        .set ("presetSettleMs", transportCfg.presetSettleMs)
        .set ("machineSettleMs", transportCfg.machineSettleMs)
        .set ("gestureMs", transportCfg.gestureMs);
    f.set ("echoWindowMs", feedbackCfg.echoWindowMs).set ("echoConfirms", feedbackCfg.echoConfirms);
    c.set ("id", controlPortId).set ("name", controlPortName);
    return j.set ("routes", r)
        .set ("transport", t)
        .set ("feedback", f)
        .set ("control", c)
        .set ("clock", clockConfig.toJson())
        .set ("macros", macroEngine.toJson())
        .set ("morph", morph.configuration().toJson())
        .set ("morphPosition", morph.targetPosition())
        .set ("values", captureL().toJson());
}

void ApplicationCore::loadConfigL (const Json& j, bool silent)
{
    for (auto d : allDevices)
        if (const auto i = index (d); i < j["routes"].items().size())
        {
            const auto r = RouteConfig::fromJson (j["routes"].items()[i], router.route (d));
            auto& x = dev (d);
            if (! (r.output == router.route (d).output && r.outputPort == router.route (d).outputPort))
                x.portReady = false;
            router.setRoute (d, r);
            x.driver.setChannel (r.channel);
            x.driver.setMachineOffset (r.machineOffset);
            x.simulator.channel = r.channel;
            x.simulator.machineOffset = r.machineOffset;
            x.transport.clear();
        }
    const auto& t = j["transport"];
    transportCfg = { std::clamp (t["rate"].numOr (250), 10.0, 1000.0), std::clamp (t["presetSettleMs"].intOr (120), 0, 2000),
                     std::clamp (t["machineSettleMs"].intOr (40), 0, 2000), std::clamp (t["gestureMs"].intOr (30), 1, 500) };
    feedbackCfg = { std::clamp (j["feedback"]["echoWindowMs"].intOr (300), 0, 2000),
                    j["feedback"]["echoConfirms"].boolOr (false) };
    for (auto d : allDevices)
    {
        dev (d).transport.configure (transportCfg);
        dev (d).feedback.configure (feedbackCfg);
    }
    controlPortId = j["control"]["id"].strOr ("");
    controlPortName = j["control"]["name"].strOr ("");
    clockConfig = ClockConfig::fromJson (j["clock"]);
    macroEngine.fromJson (j["macros"]);
    morph.setConfig (MorphConfig::fromJson (j["morph"], registry));
    morph.setSilently (j["morphPosition"].numOr (0));
    morphPastMiddle = morph.targetPosition() >= 0.5;

    const auto values = MorphState::fromJson (j["values"], registry);
    if (! silent)
    {
        automation.pushToHost (automation.indexOf ("clock_bpm"), clockConfig.bpm);
        automation.pushToHost (automation.indexOf ("morph_position"), morph.targetPosition());
        pushMacrosL();
        recallStateL (values);
        return;
    }
    for (auto d : allDevices) // remembered, but not claimed to match the pedal
    {
        auto& x = dev (d);
        const auto& s = values.params[index (d)];
        x.feedback.invalidateAll();
        x.slot = values.presets[index (d)];
        x.slotSync = SyncState::unknown;
        const auto m = s.find ("type");
        x.driver.setMachine (m != s.end() ? std::optional (m->second) : std::nullopt);
        for (auto& [id, v] : s)
            x.feedback.onLocalOnly (x.driver.spec().indexOf (id), v);
    }
}

Json ApplicationCore::stateJson() const
{
    const Lock l (mutex);
    return configJsonL().set ("scenes", sceneManager.toJson()).set ("activeScene", activeScene).set ("sendOnLoad", sendAfterLoad);
}

void ApplicationCore::beginRestore()
{
    const Lock l (mutex);
    restoring = true;
}

void ApplicationCore::endRestore (const Json& j)
{
    const Lock l (mutex);
    if (j.isObject())
    {
        loadConfigL (j, true);
        sceneManager.fromJson (j["scenes"]);
        activeScene = std::clamp (j["activeScene"].intOr (-1), -1, SceneManager::numScenes - 1);
        sendAfterLoad = j["sendOnLoad"].boolOr (false);
    }
    automation.adoptAll();
    restoring = false;
    for (auto d : allDevices) // ports open later, on the message thread
    {
        auto& x = dev (d);
        x.sendWhenReady = sendAfterLoad && j.isObject() && router.route (d).output == Endpoint::port && ! x.portReady;
        if (sendAfterLoad && j.isObject() && readyL (d))
        {
            MorphState s;
            const auto all = MorphState::fromJson (j["values"], registry);
            s.params[index (d)] = all.params[index (d)];
            s.presets[index (d)] = all.presets[index (d)];
            recallStateL (s);
        }
    }
}

// ================================================================================ observation
UiState ApplicationCore::uiState() const
{
    const Lock l (mutex);
    UiState u;
    for (auto d : allDevices)
    {
        const auto& x = dev (d);
        auto& v = u.device[index (d)];
        for (int p = 0; p < int (x.feedback.size()); ++p)
        {
            v.params.push_back (x.feedback.state (p));
            if (x.driver.isApplicable (p))
                ++(v.params.back().sync == SyncState::synced    ? v.synced
                   : v.params.back().sync == SyncState::pending ? v.pending
                                                                : v.unknown);
        }
        v.machine = x.driver.machine();
        v.slot = x.slot;
        v.slotSync = x.slotSync;
        v.ready = readyL (d);
        v.simulated = router.route (d).output == Endpoint::simulator;
        v.hearing = clockNow - x.lastHeard < 1'000'000;
        v.queued = x.transport.queued();
        v.stats = x.transport.stats();
    }
    u.activeScene = activeScene;
    u.morphTarget = morph.targetPosition();
    u.morphPosition = morph.currentPosition();
    u.bpm = clockBpmL();
    u.externalBpm = follower.bpm (clockNow);
    u.externalJitterMs = follower.jitterMs();
    u.externalStable = follower.stable (clockNow);
    u.hostPlaying = hostPlaying.load();
    for (std::size_t m = 0; m < numMacros; ++m)
        u.macros[m] = macroEngine.all()[m].value;
    u.ambiguousRouting = router.ambiguous();
    u.sharedClock = router.sharesOutput() && clockConfig.send[0] && clockConfig.send[1];
    u.sysexArmed = sysex.armedCount();
    u.sysexQueued = sysex.replayRemaining();
    u.sysexRecording = sysex.isArmed();
    u.warnings = diagnostics.warnings();
    u.learningMacro = learning;
    return u;
}

std::vector<LogEntry> ApplicationCore::logSince (std::uint64_t s) const
{
    const Lock l (mutex);
    return diagnostics.since (s);
}

void ApplicationCore::clearLog()
{
    const Lock l (mutex);
    diagnostics.clear();
}

void ApplicationCore::setMonitorClock (bool b)
{
    const Lock l (mutex);
    diagnostics.monitorClock = b;
}
} // namespace sdc
