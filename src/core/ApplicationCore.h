#pragma once
#include "AutomationEngine.h"
#include "DeviceDriver.h"
#include "Diagnostics.h"
#include "FeedbackEngine.h"
#include "MidiTransport.h"
#include "PresetLibrary.h"
#include "SimulatedPedal.h"
#include "StateManager.h"
#include <functional>
#include <mutex>

namespace sdc
{
struct OutputEvent
{
    DeviceId device;
    MidiMsg msg;
    Bytes sysex;
};

struct DeviceView
{
    std::vector<ParameterState> params;
    std::optional<int> machine, slot;
    SyncState slotSync = SyncState::unknown;
    bool ready = false, simulated = false, hearing = false;
    std::size_t queued = 0;
    TransportStats stats;
    int synced = 0, pending = 0, unknown = 0;
};

struct UiState
{
    DeviceView device[2];
    int activeScene = -1;
    double morphTarget = 0, morphPosition = 0;
    double bpm = 0;
    std::optional<double> externalBpm;
    double externalJitterMs = 0;
    bool externalStable = false, hostPlaying = false;
    std::array<double, numMacros> macros{};
    bool ambiguousRouting = false, sharedClock = false;
    std::size_t sysexArmed = 0, sysexQueued = 0;
    bool sysexRecording = false;
    std::uint64_t warnings = 0;
    int learningMacro = -1;
};

/** Owns all application logic. Every public method is thread-safe; none may be called from the audio thread
    except those marked real-time safe. Never performs device I/O: tick() returns what has to be sent. */
class ApplicationCore
{
public:
    explicit ApplicationCore (const ParameterRegistry& = ParameterRegistry::instance());

    // --- engine thread ---------------------------------------------------------------------------
    void tick (Micros now, std::vector<OutputEvent>& out);
    /** Next moment a clock tick is due, for precise sleeping. */
    Micros nextClockDue () const;
    void midiInput (const InputSource&, const MidiMsg&, Micros now);
    void sysexInput (const InputSource&, const Bytes&, Micros now);

    // --- real-time safe --------------------------------------------------------------------------
    void setHostTransport (double bpm, bool playing) noexcept
    {
        hostBpm.store (bpm);
        hostPlaying.store (playing);
    }

    /** Tempo of the clock for the host MIDI output, or 0. */
    double hostClockBpm () const noexcept { return hostClock.load(); }

    // --- host parameter bridge -------------------------------------------------------------------
    const std::vector<HostParam>& hostParams () const { return automation.params(); }

    int hostIndex (DeviceId d, int p) const { return automation.indexOf (d, p); }

    int hostIndex (std::string_view id) const { return automation.indexOf (id); }

    void attachHost (std::vector<const std::atomic<float>*>);
    std::vector<AutomationEngine::Update> takeHostUpdates ();
    void hostUpdatesApplied (const std::vector<AutomationEngine::Update>&);

    // --- actions ---------------------------------------------------------------------------------
    void setParameter (DeviceId, int parameter, int value);
    /** Sends a value even though the host parameter did not move (first touch of an UNKNOWN control). */
    void sendCurrent (DeviceId, int parameter, int value);
    void command (DeviceId, const std::string& id);
    void selectPreset (DeviceId, int slot);
    /** Records which machine the pedal shows. Sends nothing. */
    void declareMachine (DeviceId, std::optional<int>);
    void sendAll (DeviceId);
    void panic (); // drops everything that is queued

    void storeScene (int, const std::string& name);
    bool recallScene (int);
    void editScene (int, const std::function<void (Scene&)>&);
    void clearScene (int);
    bool copyScene (int from, int to);
    std::vector<std::optional<Scene>> scenes () const;
    Json exportScenes () const;
    void importScenes (const Json&);

    void captureMorph (bool sideB);
    bool morphFromScene (bool sideB, int scene);
    void editMorph (const std::function<void (MorphConfig&)>&);
    MorphConfig morphConfig () const;
    void setMorph (double);

    void setMacro (int, double);
    void editMacro (int, const std::function<void (Macro&)>&);
    std::array<Macro, numMacros> macros () const;
    void learnMacro (int); // -1 cancels

    void setClock (const ClockConfig&);
    ClockConfig clock () const;
    void tapTempo (Micros now);

    RouteConfig route (DeviceId) const;
    void setRoute (DeviceId, const RouteConfig&);
    void setControlPort (std::string id, std::string name);
    std::pair<std::string, std::string> controlPort () const;
    /** Reported by the MIDI device layer. */
    void setPortReady (DeviceId, bool);
    void setTransportConfig (const TransportConfig&);
    TransportConfig transportConfig () const;
    void setFeedbackConfig (const FeedbackConfig&);
    FeedbackConfig feedbackConfig () const;
    void setSendOnLoad (bool);
    bool sendOnLoad () const;
    void editSimulator (DeviceId, const std::function<void (SimulatedPedal&)>&);
    void simulateKnob (DeviceId, int parameter, int value, Micros now);

    void armSysEx (DeviceId, const std::string& name);
    bool finishSysEx ();
    bool replaySysEx (std::size_t capture);
    void cancelSysEx ();

    // --- library & state -------------------------------------------------------------------------
    template <typename Fn>
    auto withLibrary (Fn&& fn)
    {
        const std::scoped_lock l (mutex);
        return fn (presets, librarian);
    }

    int savePreset (LibraryMeta);
    bool overwritePreset (int id);
    bool loadPreset (int id);
    void storeSlotSnapshot (DeviceId); // known values -> current slot's library entry
    Json libraryJson () const;
    void loadLibrary (const Json&);

    Json stateJson () const;
    /** Between begin and end host parameters may be replaced without anything reaching the pedals. */
    void beginRestore ();
    void endRestore (const Json& state);

    // --- observation -----------------------------------------------------------------------------
    UiState uiState () const;
    std::vector<LogEntry> logSince (std::uint64_t) const;
    void clearLog ();
    void setMonitorClock (bool);

    const DeviceSpec& spec (DeviceId d) const { return registry.device (d); }

    std::uint64_t libraryRevision () const { return libraryRev.load(); }

    void touchLibrary () { ++libraryRev; }

private:
    struct Device
    {
        Device (DeviceDriver& d) : driver (d), feedback (d.spec()), simulator (d.spec()) {}

        DeviceDriver& driver;
        MidiTransport transport;
        FeedbackEngine feedback;
        SimulatedPedal simulator;
        ClockGenerator generator;
        std::optional<int> slot;
        SyncState slotSync = SyncState::unknown;
        Micros presetSentAt = -10'000'000, lastHeard = -10'000'000;
        bool portReady = false, sendWhenReady = false;
    };

    Device& dev (DeviceId d) { return d == DeviceId::timeline ? tl : bs; }

    const Device& dev (DeviceId d) const { return d == DeviceId::timeline ? tl : bs; }

    bool readyL (DeviceId) const;
    void applyL (DeviceId, int p, int v, bool tellHost, bool force = false);
    void applyTargetL (const std::string& hostId, double normalised);
    void applyMacroL (int, double, bool tellHost);
    void applyMorphChangesL ();
    void presetL (DeviceId, int slot);
    void recallStateL (const MorphState&);
    bool recallL (int);
    void hostChangedL (int index, double value);
    void inputL (const InputSource&, const MidiMsg&);
    void hardwareL (DeviceId, const MidiMsg&);
    MorphState captureL () const;
    Json configJsonL () const;
    void loadConfigL (const Json&, bool silent);
    void pushMacrosL ();
    double clockBpmL () const;

    void logL (LogKind k, std::string s, std::string t) { diagnostics.add (clockNow, k, std::move (s), std::move (t)); }

    const char* nameL (DeviceId d) const { return d == DeviceId::timeline ? "TimeLine" : "BigSky"; }

    mutable std::mutex mutex;
    const ParameterRegistry& registry;
    TimeLineDriver tlDriver;
    BigSkyDriver bsDriver;
    Device tl, bs;
    MidiRouter router;
    MacroEngine macroEngine;
    MorphEngine morph;
    SceneManager sceneManager;
    PresetManager presets;
    PresetLibrarian librarian;
    SysExManager sysex;
    DiagnosticsEngine diagnostics;
    AutomationEngine automation;
    ClockConfig clockConfig;
    ClockFollower follower;
    TapTempo tapper;
    TransportConfig transportCfg;
    FeedbackConfig feedbackCfg;
    std::string controlPortId, controlPortName;
    int activeScene = -1, learning = -1;
    bool sendAfterLoad = false, restoring = false, wasPlaying = false, morphPastMiddle = false;
    Micros clockNow = 0;
    std::atomic<double> hostBpm{ 0 }, hostClock{ 0 };
    std::atomic<bool> hostPlaying{ false };
    std::atomic<std::uint64_t> libraryRev{ 0 };
};
} // namespace sdc
