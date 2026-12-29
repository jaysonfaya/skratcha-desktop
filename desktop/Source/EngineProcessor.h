/* SKRATCHA Desktop (JJ DA PLUG): the plug-in around the MPC engine (../plugin/src/SKRATCHA.cpp or
 * ../feed/src/SKRATCHAFEED.cpp, built with SKR_DESKTOP). The engine is the MPC's mpc::Plugin class, unchanged:
 *   - every engine parameter is a host parameter with the same stable id (VST3/AU) and the same index (VST2);
 *     the MPC's "fixed" parameters (displays, helpers, scan keys, language) are not automatable
 *   - the state is the MPC's own chunk ("MPCP ..."): projects move between the MPC and the desktop
 *   - one engine process() per host sub-block (at most 4096 frames), MIDI at its sample position
 *   - the engine's own parameter changes (pads, SC6000M, teacher) reach the host from a timer on the message thread
 *   - SKRATCHA only: the SC6000M through juce::MidiInput / juce::MidiOutput (skrdesk::MidiPorts) */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "mpc_plugin.h"
namespace skrdesk { class PhoneLink; }

namespace skr
{
juce::File baseDir();                      /* Documents/JJ DA PLUG/SKRATCHA */
void log (const juce::String& line);       /* baseDir()/log.txt */
std::string path8 (const juce::File& f);
}

class EngineProcessor;

/* one engine parameter as a host parameter */
class EngineParam : public juce::AudioProcessorParameterWithID
{
public:
    EngineParam (EngineProcessor& o, int index);
    float getValue() const override;
    void setValue (float v) override;
    float getDefaultValue() const override;
    juce::String getName (int maximumStringLength) const override;
    juce::String getLabel() const override;
    juce::String getText (float normalised, int maximumStringLength) const override;
    float getValueForText (const juce::String& text) const override;
    int getNumSteps() const override;
    bool isDiscrete() const override;
    bool isBoolean() const override;
    bool isAutomatable() const override;
    Category getCategory() const override;
    juce::StringArray getAllValueStrings() const override;
    const int index;
private:
    EngineProcessor& owner;
};

/* MPC 2 only: the finger on the platter as an XY pad on the MPC touchscreen (0..1 each). MPC 2.15 does not turn
   the on-screen record with its rotary knob, XY pads it does play (as with STRUMMA); the shell turns X/Y into the
   platter angle. Parameter 287 = X, 288 = Y (behind the engine's 287). */
class TouchXYParam : public juce::AudioProcessorParameterWithID
{
public:
    TouchXYParam (EngineProcessor& o, int axis);
    float getValue() const override { return value.load(); }
    void setValue (float v) override;
    float getDefaultValue() const override { return 0.5f; }
    juce::String getName (int maxLen) const override { return juce::String (axis == 0 ? "Touch X" : "Touch Y").substring (0, maxLen); }
    juce::String getLabel() const override { return {}; }
    float getValueForText (const juce::String& t) const override { return t.getFloatValue(); }
    const int axis;
private:
    EngineProcessor& owner;
    std::atomic<float> value { 0.5f };
};

class EngineProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    EngineProcessor();
    ~EngineProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /* for the screen (message thread) */
    mpc::Plugin& engine() { return *eng; }
    int numEngineParams() const { return eng->numParams(); }
    int paramIndex (const std::string& name) const;            /* by the MPC name, -1 if none */
    juce::String text (int index);                             /* the engine's value text (translated in ENGLISH) */
    void setFromUi (int index, float normalised);              /* a host parameter: with a gesture */
    void gestureBegin (int index);
    void gestureEnd (int index);
    void uiMidi (const mpc::MidiEvent& e);                     /* the screen plays like a pad / the touch strip */
    std::atomic<uint32_t> uiChanges { 0 };                     /* +1 whenever the engine reports a change */
    bool savePreset (const juce::File& f);
    bool loadPreset (const juce::File& f);
    juce::File presetDir() const;

    /* MPC 2 (the MPC software on the computer, MPC Live as controller): the touchscreen shows our skin (the PC
       skin in C:\ProgramData\Akai\MPC\Synths) and needs every display value (label, strobe, texts) reported */
    bool hostIsMpc() const { return mpcHost; }
    void engineValueSet (int index, float normalised);         /* every value from the host or the screen */
    void touchXY (int axis, float v);                          /* MPC 2: the finger on the platter (XY pad) */

    /* the phone web app (SKRATCHA only): a small server for the home network; on/off and the code are remembered for all
       projects in Documents/JJ DA PLUG/SKRATCHA/handy.txt, so the phone's home screen icon keeps working */
    bool phoneOn() const { return phone != nullptr; }
    bool setPhone (bool on);                                    /* false: no free port */
    int phonePort() const;
    int phonesConnected() const;
    double phoneDelayMs() const;
    juce::String phoneCode();

    std::atomic<float> uiScale { 0.0f };
    std::atomic<int> uiTab { 0 };

private:
    friend class EngineParam;
    std::unique_ptr<mpc::Plugin> eng;
    std::unique_ptr<skrdesk::PhoneLink> phone;
    juce::String phCode;
    bool phWanted = false, phTried = false;
    std::vector<EngineParam*> hostParams;
    std::unique_ptr<std::atomic<uint32_t>[]> dirty;            /* engine -> host, bit per parameter */
    int dirtyWords = 0, nParams = 0;
    std::atomic<bool> displayUpdate { false };
    juce::AudioPlayHead::PositionInfo lastPos;
    bool havePos = false;
    int maxChunk = 4096;
    std::vector<float> zero;
    /* MIDI from the screen (message thread -> audio thread) */
    juce::AbstractFifo uiFifo { 512 };
    mpc::MidiEvent uiBuf[512];
    juce::SpinLock uiWrite;
    std::atomic<bool> inSetState { false };
    bool mpcHost = false;
    int jogIndex = -1, scratchIndex = -1;
    /* touch measurement (message thread / host thread): gaps between the values of one gesture */
    juce::SpinLock touchLock;
    double tFirst = 0, tLast = 0, gapMin = 1e9, gapMax = 0;
    int tCount = 0;
    int tInPacket = 0;
    juce::String xyStart;
    void touchStatsLocked (double nowMs);                       /* under touchLock, steadyNs in ms */
    /* XY touch: X and Y of one point arrive one after the other; a point is complete when both arrived (or a
       coordinate repeats); a half point is sent at the next audio block. touchLock serialises the producers. */
    float tx = 0.5f, ty = 0.5f;
    bool pendX = false, pendY = false;
    uint64_t pendNs = 0, lastXYNs = 0;
    bool xyFlip = false;
    double lastAngle = 0.0;
    int pkSmall = 0;
    void flushXY();                                             /* under touchLock */
    void touchReport();

    static BusesProperties buses();
    void timerCallback() override;
    static void hAutomate (void* ctx, int index, float);
    static void hUpdate (void* ctx);
    static bool hTime (void* ctx, mpc::Transport& t);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EngineProcessor)
};
