// Exercises the real processor and editor: host automation -> engine thread -> simulated pedals -> host parameters.
// Usage: sdc_plugin_tests [folder for page screenshots]
#include "PluginEditor.h"
#include <iostream>
using namespace sdc;
static int failures = 0;
#define CHECK(x)                                                                                                                 \
    do                                                                                                                           \
    {                                                                                                                            \
        if (! (x))                                                                                                               \
        {                                                                                                                        \
            ++failures;                                                                                                          \
            std::cout << "  FAILED line " << __LINE__ << "  " #x "\n";                                                           \
        }                                                                                                                        \
    } while (0)

struct PlayHead final : juce::AudioPlayHead
{
    double bpm = 120;
    bool playing = false;

    juce::Optional<PositionInfo> getPosition () const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        return p;
    }
};

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static juce::RangedAudioParameter& par (DualControlProcessor& p, const char* id) { return *p.apvts.getParameter (id); }

static float value (DualControlProcessor& p, const char* id)
{
    auto& x = par (p, id);
    return x.convertFrom0to1 (x.getValue());
}

static void set (DualControlProcessor& p, const char* id, float v)
{
    auto& x = par (p, id);
    x.setValueNotifyingHost (x.convertTo0to1 (v));
}

static int sim (DualControlProcessor& p, DeviceId d, const char* id)
{
    int v = 0;
    p.core.editSimulator (d, [&] (auto& s) { v = s.value (p.core.spec (d).indexOf (id)); });
    return v;
}

static void route (DualControlProcessor& p, DeviceId d, Endpoint e)
{
    auto r = p.core.route (d);
    r.output = r.input = e;
    p.core.setRoute (d, r);
}

int main (int argc, char** argv)
{
    const auto dir = juce::File::createTempFile ("sdc");
    dir.createDirectory();
#if JUCE_WINDOWS
    _putenv_s ("SDC_LIBRARY_DIR", dir.getFullPathName().toRawUTF8());
#else
    setenv ("SDC_LIBRARY_DIR", dir.getFullPathName().toRawUTF8(), 1);
#endif
    const juce::ScopedJuceInitialiser_GUI gui;
    juce::MemoryBlock saved;
    {
        auto p = std::make_unique<DualControlProcessor>();
        CHECK (p->getParameters().size() == int (p->core.hostParams().size()));
        CHECK (p->isMidiEffect() && p->producesMidi());
        CHECK (par (*p, "tl_ice_interval").getText (1.0f, 64) == "+2 Octaves");
        CHECK (par (*p, "tl_boost").getValueForText ("+3.0 dB") == 1.0f);
        pump (100);
        route (*p, DeviceId::timeline, Endpoint::simulator);
        route (*p, DeviceId::bigsky, Endpoint::simulator);

        set (*p, "tl_time", 99);
        set (*p, "macro1", 1);
        pump (400);
        CHECK (sim (*p, DeviceId::timeline, "time") == 99 && sim (*p, DeviceId::bigsky, "decay") == 114);
        CHECK (value (*p, "bs_decay") == 114);
        p->core.simulateKnob (DeviceId::timeline, p->core.spec (DeviceId::timeline).indexOf ("mix"), 33,
                              MidiDeviceManager::now());
        pump (200);
        CHECK (value (*p, "tl_mix") == 33); // hardware -> host parameter
        p->core.selectPreset (DeviceId::timeline, 77);
        pump (600);
        CHECK (value (*p, "tl_time") == float (sim (*p, DeviceId::timeline, "time")));
        p->core.declareMachine (DeviceId::bigsky, 8);
        set (*p, "bs_shimmer_amount", 9);
        pump (100);
        p->core.storeScene (0, "Intro");
        p->core.withLibrary (
            [] (auto&, auto& l)
            {
                l.edit (DeviceId::bigsky, 5).meta.name = "Wide Hall";
                return 0;
            });
        p->core.touchLibrary();
        CHECK (p->saveLibrary());
        p->core.editMorph ([] (auto& m) { m.nameA = "Intro"; });
        p->core.morphFromScene (false, 0);
        set (*p, "tl_mix", 120);
        set (*p, "bs_decay", 10);
        pump (100);
        p->core.captureMorph (true);
        p->core.storeScene (1, "Chorus");

        // Host route: messages and sample-accurate clock leave through processBlock.
        route (*p, DeviceId::bigsky, Endpoint::host);
        ClockConfig c;
        c.source = ClockSource::host;
        c.send[1] = true;
        p->core.setClock (c);
        PlayHead ph;
        p->setPlayHead (&ph);
        p->setRateAndBufferSizeDetails (48000, 512);
        p->prepareToPlay (48000, 512);
        juce::AudioBuffer<float> audio (0, 512);
        juce::MidiBuffer midi;
        int clocks = 0, ccs = 0;
        const auto block = [&]
        {
            midi.clear();
            p->processBlock (audio, midi);
            for (const auto m : midi)
            {
                if (m.data[0] == 0xF8)
                    ++clocks;
                else if (m.data[0] == 0xB2 && m.data[1] == 17 && m.data[2] == 55)
                    ++ccs;
            }
        };
        block();
        pump (30);
        set (*p, "bs_decay", 55);
        for (int i = 0; i < 100; ++i)
        {
            block();
            if (i % 10 == 0)
                pump (12);
        }
        CHECK (ccs == 1);
        CHECK (std::abs (clocks - 51) <= 2);
        p->setPlayHead (nullptr);
        route (*p, DeviceId::bigsky, Endpoint::simulator);
        pump (50);
        p->core.sendAll (DeviceId::bigsky);
        pump (300);

        std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditorIfNeeded());
        auto* ed = dynamic_cast<DualControlEditor*> (e.get());
        CHECK (ed != nullptr && ed->numPages() == 8);
        for (auto size : { juce::Point<int> (1240, 820), juce::Point<int> (1100, 760) })
        {
            ed->setSize (size.x, size.y);
            for (int i = 0; i < ed->numPages(); ++i)
            {
                ed->showPage (i);
                pump (120);
                const auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                CHECK (img.isValid());
                if (argc > 1)
                {
                    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getChildFile (
                        "page" + juce::String (i) + "-" + juce::String (size.x) + ".png");
                    f.getParentDirectory().createDirectory();
                    f.deleteFile();
                    juce::FileOutputStream o (f);
                    juce::PNGImageFormat().writeImageToStream (img, o);
                }
            }
        }
        p->editorBeingDeleted (e.get());
        e.reset();
        p->getStateInformation (saved);
        CHECK (saved.getSize() > 1000);
    }
    {
        DualControlProcessor q;
        q.setStateInformation (saved.getData(), int (saved.getSize()));
        CHECK (q.core.scenes()[0]->name == "Intro");
        CHECK (value (q, "bs_decay") == 55);
        pump (200);
        CHECK (sim (q, DeviceId::bigsky, "decay") != 55); // opening a project sends nothing
        CHECK (q.core.withLibrary ([] (auto&, auto& l) { return l.slot (DeviceId::bigsky, 5).meta.name; }) == "Wide Hall");
        q.setStateInformation ("junk", 4);
        CHECK (q.core.scenes()[0].has_value());
        q.libraryFile().replaceWithText ("{ broken");
    }
    {
        DualControlProcessor r;
        CHECK (r.libraryStatus().isNotEmpty() && dir.getNumberOfChildFiles (juce::File::findFiles, "library-damaged-*") >= 1);
    }
    dir.deleteRecursively();
    std::cout << (failures ? "FAILED\n" : "plugin tests ok\n");
    return failures ? 1 : 0;
}
