#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <chrono>
#include <thread>

using namespace sdc;

static juce::String utf (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

DualControlProcessor::DualControlProcessor()
    : juce::AudioProcessor (BusesProperties()), juce::Thread ("SDC engine"), apvts (*this, nullptr, "SDC", createLayout())
{
    std::vector<const std::atomic<float>*> sources;
    for (auto& p : core.hostParams())
    {
        parameters.push_back (apvts.getParameter (utf (p.id)));
        sources.push_back (apvts.getRawParameterValue (utf (p.id)));
        jassert (parameters.back() != nullptr && sources.back() != nullptr);
    }
    core.attachHost (std::move (sources));
    loadLibrary();
    deviceListConnection = juce::MidiDeviceListConnection::make ([this] { midi.refresh(); });
    startThread (juce::Thread::Priority::high);
    startTimerHz (30);
}

DualControlProcessor::~DualControlProcessor()
{
    stopTimer();
    deviceListConnection.reset();
    signalThreadShouldExit();
    stopThread (2000);
    if (core.libraryRevision() != savedRevision)
        saveLibrary();
}

juce::AudioProcessorValueTreeState::ParameterLayout DualControlProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    std::map<std::string, std::unique_ptr<AudioProcessorParameterGroup>> groups;
    std::vector<std::string> order;
    for (auto& p : core.hostParams())
    {
        auto& g = groups[p.group];
        if (! g)
        {
            order.push_back (p.group);
            g = std::make_unique<AudioProcessorParameterGroup> (utf (p.group).removeCharacters (" "), utf (p.group), " | ");
        }
        const ParameterID id{ utf (p.id), 1 };
        const auto name = utf (p.name);
        if (p.kind == HostParam::Kind::device)
        {
            const auto* s = p.spec;
            if (s->type == ParamType::boolean)
                g->addChild (std::make_unique<AudioParameterBool> (id, name, p.defaultValue > 0.5));
            else
                g->addChild (std::make_unique<AudioParameterInt> (
                    id, name, s->min, s->max, int (p.defaultValue),
                    AudioParameterIntAttributes()
                        .withStringFromValueFunction ([s] (int v, int) { return utf (s->display (v)); })
                        .withValueFromStringFunction (
                            [s] (const String& t)
                            {
                                for (int v = s->min; v <= s->max; ++v)
                                    if (utf (s->display (v)).equalsIgnoreCase (t.trim()))
                                        return v;
                                return s->clamp (t.getIntValue());
                            })));
        }
        else if (p.kind == HostParam::Kind::scene)
            g->addChild (std::make_unique<AudioParameterInt> (id, name, 0, SceneManager::numScenes, 0,
                                                              AudioParameterIntAttributes().withStringFromValueFunction (
                                                                  [] (int v, int)
                                                                  { return v == 0 ? String ("None") : "Scene " + String (v); })));
        else if (p.kind == HostParam::Kind::bpm)
            g->addChild (std::make_unique<AudioParameterFloat> (
                id, name, NormalisableRange<float> (float (p.min), float (p.max)), float (p.defaultValue),
                AudioParameterFloatAttributes().withLabel ("BPM").withStringFromValueFunction ([] (float v, int)
                                                                                               { return String (v, 1); })));
        else
            g->addChild (
                std::make_unique<AudioParameterFloat> (id, name, NormalisableRange<float> (0, 1), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (
                                                           [] (float v, int) { return String (roundToInt (v * 100)) + " %"; })));
    }
    for (auto& g : order)
        layout.add (std::move (groups[g]));
    return layout;
}

// ---- audio thread: no locks, no allocation ------------------------------------------------------
void DualControlProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    blockClock.reset();
}

void DualControlProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& buffer)
{
    const juce::ScopedNoDenormals noDenormals;
    audio.clear();
    const int n = audio.getNumSamples();
    double bpm = 0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            bpm = pos->getBpm().orFallback (0);
            playing = pos->getIsPlaying();
        }
    core.setHostTransport (bpm, playing);
    lastBlock.store (MidiDeviceManager::now(), std::memory_order_relaxed);

    for (const auto m : buffer)
        if (m.numBytes >= 1 && m.numBytes <= 3)
        {
            MidiMsg x;
            x.size = std::uint8_t (m.numBytes);
            std::copy (m.data, m.data + m.numBytes, x.d.begin());
            fromHost.push (x);
        }
    buffer.clear(); // capacity is kept, so the few events below do not allocate
    MidiMsg out;
    for (int i = 0; i < 64 && toHost.pop (out); ++i)
        buffer.addEvent (out.d.data(), out.size, 0);
    blockClock.process (core.hostClockBpm(), sampleRate, n, [&buffer] (int at) { buffer.addEvent (&rt::clock, 1, at); });
}

// ---- engine thread ------------------------------------------------------------------------------
void DualControlProcessor::run()
{
    std::vector<OutputEvent> out;
    out.reserve (256);
    while (! threadShouldExit())
    {
        const auto t = MidiDeviceManager::now();
        MidiMsg m;
        for (int i = 0; i < 1024 && fromHost.pop (m); ++i)
            core.midiInput ({ Endpoint::host, {}, {} }, m, t);
        out.clear();
        core.tick (t, out);
        const bool hostAlive = t - lastBlock.load (std::memory_order_relaxed) < 500000;
        for (auto& e : out)
        {
            const auto ep = core.route (e.device).output;
            if (ep == Endpoint::port)
                midi.send (e);
            else if (ep == Endpoint::host && hostAlive && e.msg.size > 0)
                toHost.push (e.msg);
        }
        const auto due = std::max (core.nextClockDue(), MidiDeviceManager::now() + 100);
        std::this_thread::sleep_until (std::chrono::steady_clock::time_point (std::chrono::microseconds (due)));
    }
}

// ---- message thread -----------------------------------------------------------------------------
void DualControlProcessor::serviceMessageThread()
{
    const auto u = core.takeHostUpdates();
    for (auto& x : u)
    {
        auto& p = hostParameter (x.index);
        p.setValueNotifyingHost (p.convertTo0to1 (float (x.value)));
    }
    core.hostUpdatesApplied (u);
}

void DualControlProcessor::timerCallback()
{
    serviceMessageThread();
    if (++timerTicks % 30 == 1)
        midi.refresh();
    if (timerTicks % 60 == 0)
    {
        if (core.libraryRevision() != savedRevision)
            saveLibrary();
        else if (const auto f = libraryFile(); f.existsAsFile() && f.getLastModificationTime() != libraryTime)
            loadLibrary(); // saved by another instance
    }
}

juce::AudioProcessorEditor* DualControlProcessor::createEditor() { return new DualControlEditor (*this); }

void DualControlProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    Json host = Json::object();
    for (std::size_t i = 0; i < parameters.size(); ++i)
        host.set (core.hostParams()[i].id, double (parameters[i]->convertFrom0to1 (parameters[i]->getValue())));
    const auto text = StateManager::wrap (
        "state", core.stateJson().set ("host", host).set ("editor", Json::Array{ editorSize.x, editorSize.y }));
    dest.replaceAll (text.data(), text.size());
}

void DualControlProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0)
        return;
    std::string error;
    const auto j = StateManager::unwrap ("state", { static_cast<const char*> (data), std::size_t (size) }, error);
    if (! j)
    {
        DBG (error);
        return;
    } // damaged session data leaves the current state untouched
    core.beginRestore();
    for (std::size_t i = 0; i < parameters.size(); ++i)
        if (const auto& v = (*j)["host"][core.hostParams()[i].id]; v.isNumber())
            parameters[i]->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, parameters[i]->convertTo0to1 (float (v.num()))));
    core.endRestore (*j);
    if (const auto& e = (*j)["editor"].items(); e.size() == 2)
        editorSize = { juce::jlimit (1100, 4000, e[0].intOr (1240)), juce::jlimit (760, 3000, e[1].intOr (820)) };
}

// ---- library file -------------------------------------------------------------------------------
juce::File DualControlProcessor::libraryFile() const
{
    const auto custom = juce::SystemStats::getEnvironmentVariable ("SDC_LIBRARY_DIR", {});
    auto dir = custom.isNotEmpty() ? juce::File (custom)
                                   : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                                         .getChildFile ("Application Support")
#endif
                                         .getChildFile ("StrymonDualControl");
    return dir.getChildFile ("library.json");
}

void DualControlProcessor::loadLibrary()
{
    const auto f = libraryFile();
    if (! f.existsAsFile())
        return;
    std::string error;
    if (auto j = StateManager::unwrap ("library", f.loadFileAsString().toStdString(), error))
    {
        core.loadLibrary (*j);
        libraryMessage.clear();
    }
    else
    {
        const auto kept =
            f.getSiblingFile ("library-damaged-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".json");
        f.copyFileTo (kept); // never overwrite something we could not read
        libraryMessage = "The library could not be read (" + utf (error) + "). A copy was kept as " + kept.getFileName();
    }
    libraryTime = f.getLastModificationTime();
    savedRevision = core.libraryRevision();
}

bool DualControlProcessor::saveLibrary()
{
    const auto f = libraryFile();
    const auto revision = core.libraryRevision();
    const juce::String text = utf (StateManager::wrap ("library", core.libraryJson()));
    const bool ok = f.getParentDirectory().createDirectory().wasOk() &&
                    f.replaceWithText (text, false, false, "\n"); // written to a temporary file first
    if (ok)
    {
        savedRevision = revision;
        libraryTime = f.getLastModificationTime();
        libraryMessage.clear();
    }
    else
        libraryMessage = "The library could not be saved to " + f.getFullPathName();
    return ok;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter () { return new DualControlProcessor(); }
