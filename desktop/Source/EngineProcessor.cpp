/* SKRATCHA Desktop (JJ DA PLUG): the plug-in around the MPC engine. See EngineProcessor.h. */
#include "EngineProcessor.h"
#include "skr_desktop.h"
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#if ! SKR_IS_FEED
 #include <juce_audio_devices/juce_audio_devices.h>
 #include "BinaryData.h"
 #include "skr_phone_link.h"
 #include "WebData.h"
#else
namespace skrdesk { class PhoneLink {}; }
#endif

juce::AudioProcessorEditor* createSkrEditor (EngineProcessor&);   /* SkratchaEditor.cpp / FeedEditor.cpp */

namespace skr
{
juce::File baseDir()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("JJ DA PLUG").getChildFile ("SKRATCHA");
}
void log (const juce::String& line)
{
    static std::mutex m;   /* std, not JUCE: no static JUCE objects (hosts unload plug-ins in odd orders) */
    std::lock_guard<std::mutex> g (m);
    auto f = baseDir().getChildFile ("log.txt");
    static bool first = true;
    if (first) { first = false; if (f.getSize() > 400000) f.deleteFile(); }
    f.getParentDirectory().createDirectory();
    f.appendText (juce::Time::getCurrentTime().toString (true, true, true, true) + "  " + line + "\n", false, false, "\n");
}
std::string path8 (const juce::File& f) { return f.getFullPathName().replaceCharacter ('\\', '/').toStdString(); }
}

static void engineLog (const char* line) { skr::log (juce::String::fromUTF8 (line)); }

#if ! SKR_IS_FEED
/* ---- the SC6000M straight through the computer's MIDI ports (any DAW, independent of its routing) ---------------- */
namespace
{
struct JucePorts final : skrdesk::MidiPorts, juce::MidiInputCallback
{
    std::unique_ptr<juce::MidiInput> in;
    std::unique_ptr<juce::MidiOutput> out;
    juce::String inId, devName;
    std::mutex m;
    std::condition_variable cv;
    struct Msg { uint8_t b[3]; uint64_t t; };
    std::deque<Msg> q;

    ~JucePorts() override { close(); }

    bool open (const std::string& want, std::string& log) override
    {
        close();
        const juce::String w = juce::String::fromUTF8 (want.c_str());
        for (auto& d : juce::MidiInput::getAvailableDevices())
        {
            if (! d.name.containsIgnoreCase (w)) continue;
            in = juce::MidiInput::openDevice (d.identifier, this);
            if (in == nullptr) { log += "MIDI-Eingang " + d.name.toStdString() + " ist belegt (haelt ihn die DAW?)\n"; continue; }
            inId = d.identifier; devName = d.name;
            in->start();
            break;
        }
        if (in == nullptr) return false;
        for (auto& d : juce::MidiOutput::getAvailableDevices())
        {
            if (! d.name.containsIgnoreCase (w)) continue;
            out = juce::MidiOutput::openDevice (d.identifier);
            if (out != nullptr) break;
            log += "MIDI-Ausgang " + d.name.toStdString() + " ist belegt: kein Motor, keine LEDs\n";
        }
        skr::log ("SC6000M: " + devName + (out != nullptr ? " (Ein- und Ausgang)" : " (nur Eingang)"));
        return true;
    }
    void close() override
    {
        if (in != nullptr) in->stop();
        in.reset(); out.reset(); inId = {};
    }
    bool isOpen() const override { return in != nullptr; }
    bool present (const std::string&) override
    {
        if (in == nullptr) return false;
        for (auto& d : juce::MidiInput::getAvailableDevices()) if (d.identifier == inId) return true;
        return false;
    }
    bool canSend() const override { return out != nullptr; }
    bool send (uint8_t a, uint8_t b, uint8_t c) override
    {
        if (out == nullptr) return false;
        out->sendMessageNow (juce::MidiMessage ((int) a, (int) b, (int) c));
        return true;
    }
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg) override
    {
        const auto* d = msg.getRawData();
        const int n = msg.getRawDataSize();
        if (n < 2 || n > 3 || d[0] < 0x80 || d[0] >= 0xF0) return;   /* channel messages only (no clock, no sysex) */
        Msg x; x.b[0] = d[0]; x.b[1] = d[1]; x.b[2] = n > 2 ? d[2] : 0; x.t = skrdesk::steadyNs();
        std::lock_guard<std::mutex> g (m);
        if (q.size() < 20000) q.push_back (x);
        cv.notify_all();
    }
    int read (int waitMs, const std::function<void (uint8_t, uint8_t, uint8_t, uint64_t)>& fn) override
    {
        std::deque<Msg> take;
        {
            std::unique_lock<std::mutex> lk (m);
            if (q.empty() && waitMs > 0) cv.wait_for (lk, std::chrono::milliseconds (waitMs));
            take.swap (q);
        }
        for (auto& x : take) fn (x.b[0], x.b[1], x.b[2], x.t);
        return (int) take.size();
    }
    std::string name() const override { return devName.toStdString(); }
};
skrdesk::MidiPorts* makePorts() { return new JucePorts(); }

/* the recording output: "SKRATCHA" made in loopMIDI (Windows), an own virtual port elsewhere */
struct JuceTakePort final : skrdesk::TakePort
{
    std::unique_ptr<juce::MidiOutput> out;
    bool open (const char* name) override
    {
        close();
        const auto ports = juce::MidiOutput::getAvailableDevices();
        auto take = [&] (const juce::String& want)
        {
            for (auto& d : ports)
                if (d.name.containsIgnoreCase (want) && (out = juce::MidiOutput::openDevice (d.identifier)) != nullptr) { called = d.name.toStdString(); skr::log ("MIDI-AUFNAHME: Port " + d.name); return true; }
            return false;
        };
        if (take (name)) return true;
       #if JUCE_WINDOWS
        /* no port of its own yet: STRUMMA's works as well (same channel 16, the MPC software knows it already) */
        if (take ("STRUMMA")) return true;
       #else
        if ((out = juce::MidiOutput::createNewDevice (name)) != nullptr) called = name;
       #endif
        return out != nullptr;
    }
    void close() override { out.reset(); }
    const char* name() const override { return called.c_str(); }
    std::string called;
    bool send (const uint8_t* b) override
    {
        if (out == nullptr) return false;
        out->sendMessageNow (juce::MidiMessage ((int) b[0], (int) b[1], (int) b[2]));
        return true;
    }
};
skrdesk::TakePort* makeTakePort() { return new JuceTakePort(); }
}

/* the built-in records (plugin/Content/Samples) go to Documents/JJ DA PLUG/SKRATCHA/Content/Samples */
static void unpackSamples()
{
    auto dir = skr::baseDir().getChildFile ("Content").getChildFile ("Samples");
    dir.createDirectory();
    for (int i = 0; i < BinaryData::namedResourceListSize; i++)
    {
        juce::String fn (BinaryData::originalFilenames[i]);
        if (! fn.endsWithIgnoreCase (".wav")) continue;
        auto f = dir.getChildFile (fn);
        int sz = 0;
        if (auto* d = BinaryData::getNamedResource (BinaryData::namedResourceList[i], sz))
            if (! f.existsAsFile() || f.getSize() != (juce::int64) sz) f.replaceWithData (d, (size_t) sz);
    }
}
#endif

/* ---- EngineParam ------------------------------------------------------------------------------------------------ */
static juce::String pid (mpc::Plugin& e, int i) { return juce::String::fromUTF8 (e.param (i).id.c_str()); }

EngineParam::EngineParam (EngineProcessor& o, int i)
    : juce::AudioProcessorParameterWithID (juce::ParameterID { pid (*o.eng, i), 1 }, juce::String::fromUTF8 (o.eng->param (i).name.c_str())),
      index (i), owner (o) {}
float EngineParam::getValue() const { return owner.eng->getNormalised (index); }
void EngineParam::setValue (float v) { owner.eng->setNormalised (index, v); owner.engineValueSet (index, v); }
float EngineParam::getDefaultValue() const { const auto& p = owner.eng->param (index); return p.toNormalised (p.def); }
juce::String EngineParam::getName (int maxLen) const { return juce::String::fromUTF8 (owner.eng->param (index).name.c_str()).substring (0, maxLen); }
juce::String EngineParam::getLabel() const { return juce::String::fromUTF8 (owner.eng->param (index).unit.c_str()); }
juce::String EngineParam::getText (float v, int maxLen) const
{
    const auto& p = owner.eng->param (index);
    std::string s;
    const float plain = p.toPlain (v);
    if (! owner.eng->formatValue (index, plain, s)) s = p.display (plain);
    return juce::String::fromUTF8 (s.c_str()).substring (0, juce::jmax (1, maxLen));
}
float EngineParam::getValueForText (const juce::String& t) const
{
    const auto& p = owner.eng->param (index);
    if (p.kind == mpc::Param::Kind::Choice)
    {
        for (size_t k = 0; k < p.choices.size(); ++k) if (t.equalsIgnoreCase (juce::String::fromUTF8 (p.choices[k].c_str()))) return p.toNormalised ((float) k);
        return getValue();
    }
    if (p.kind == mpc::Param::Kind::Bool) return (t.equalsIgnoreCase ("on") || t.getIntValue() != 0) ? 1.0f : 0.0f;
    return p.toNormalised (t.retainCharacters ("-+0123456789.").getFloatValue());
}
int EngineParam::getNumSteps() const
{
    const auto& p = owner.eng->param (index);
    if (p.kind == mpc::Param::Kind::Bool) return 2;
    if (p.kind == mpc::Param::Kind::Choice) return juce::jmax (2, (int) p.choices.size());
    if (p.kind == mpc::Param::Kind::Int) return juce::jmax (2, (int) std::lround (p.max - p.min) + 1);
    return AudioProcessorParameter::getDefaultNumParameterSteps();
}
bool EngineParam::isDiscrete() const { return owner.eng->param (index).kind != mpc::Param::Kind::Float; }
bool EngineParam::isBoolean() const { return owner.eng->param (index).kind == mpc::Param::Kind::Bool; }
/* The "current deck" controls (the screen's DECK page) mirror deck A or B: the engine keeps both equal, so the host
   automates "A ..." / "B ..." instead (unambiguous) and sees these as read-only displays. */
static bool isDeckMirror (const std::string& id)
{
    static const char* ids[] = { "cplay", "cspeed", "cpitch", "cprange", "cstart", "cbrake", "con", "crev", "cloop", "cslot", "cstyle", "cvol" };
    for (auto* m : ids) if (id == m) return true;
    return false;
}
bool EngineParam::isAutomatable() const
{
    if (owner.mpcHost && (index == owner.touchXIndex || index == owner.touchYIndex || owner.isFinger (index))) return true;   /* MPC 2 only plays XY pads it may automate */
    const auto& p = owner.eng->param (index); return p.automatable && ! isDeckMirror (p.id);
}
/* the MPC's "fixed" parameters (displays, LEDs, texts, screen helpers) are read-only for the host (AU: MeterReadOnly);
   the screen still sets them directly, and the project state (MPC chunk) holds them */
juce::AudioProcessorParameter::Category EngineParam::getCategory() const
{
    return isAutomatable() ? genericParameter : otherMeter;
}
juce::StringArray EngineParam::getAllValueStrings() const
{
    const auto& p = owner.eng->param (index);
    juce::StringArray a;
    if (p.kind == mpc::Param::Kind::Choice) for (auto& c : p.choices) a.add (juce::String::fromUTF8 (c.c_str()));
    return a;
}

/* ---- EngineProcessor -------------------------------------------------------------------------------------------- */
juce::AudioProcessor::BusesProperties EngineProcessor::buses()
{
#if SKR_IS_FEED
    return BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                                  .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
#else
    return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
#endif
}

EngineProcessor::EngineProcessor() : juce::AudioProcessor (buses())
{
    skrdesk::setLogSink (&engineLog);
    mpc::desktop::setPluginFolder (skr::path8 (skr::baseDir()));
    skr::baseDir().getChildFile ("My Samples").createDirectory();
#if ! SKR_IS_FEED
    static std::once_flag once;
    std::call_once (once, [] { unpackSamples(); skrdesk::setMidiPortsFactory (&makePorts); skrdesk::setTakePortFactory (&makeTakePort); });
#endif
    eng.reset (mpcDesktopCreate());
    mpc::DesktopHost h;
    h.ctx = this; h.automate = &hAutomate; h.updateDisplay = &hUpdate; h.getTime = &hTime;
    eng->attachDesktopHost (h);
    nParams = eng->numParams();
    dirtyWords = (nParams + 31) / 32;
    dirty.reset (new std::atomic<uint32_t>[(size_t) dirtyWords]);
    for (int w = 0; w < dirtyWords; ++w) dirty[w].store (0);
    const juce::String hp = juce::PluginHostType::getHostPath();
    {
        const juce::String exe = juce::File (hp).getFileNameWithoutExtension();
        mpcHost = exe.startsWithIgnoreCase ("MPC") || juce::SystemStats::getEnvironmentVariable ("SKR_MPC_HOST", {}) == "1"
               || skr::baseDir().getChildFile ("mpc-host.txt").existsAsFile();
    }
    for (int i = 0; i < eng->numParams(); ++i)
    {
        auto* p = new EngineParam (*this, i);
        hostParams.push_back (p);
        addParameter (p);
    }
    jogIndex = paramIndex ("Platter");
    scratchIndex = paramIndex ("Scratch");
#if ! SKR_IS_FEED
    /* the XY field over the record (engine parameters 287 / 288, as on the MPC): the shell turns it into the platter angle */
    touchXIndex = paramIndex ("Touch X");
    touchYIndex = paramIndex ("Touch Y");
    jassert (touchXIndex == 287 && touchYIndex == 288);
    xyFlip = skr::baseDir().getChildFile ("touch-richtung-umdrehen.txt").existsAsFile();
#endif
    skr::log (juce::String (JucePlugin_Name) + " " + JucePlugin_VersionString + " geladen (" + juce::SystemStats::getOperatingSystemName() + ", Host "
              + hp + (mpcHost ? " = MPC-Software: Touchscreen-Modus" : "") + ", " + juce::String (eng->numParams()) + " Parameter"
              + (xyFlip ? ", Touch-Richtung umgedreht" : "") + ")");
    startTimerHz (mpcHost ? 60 : 30);
}

EngineProcessor::~EngineProcessor()
{
    stopTimer();
    phone.reset();      /* its threads use the engine */
    delete eng.get();   /* joins the engine's threads (they may still report: hAutomate does not touch eng) */
    eng.release();
}

const juce::String EngineProcessor::getName() const { return JucePlugin_Name; }
bool EngineProcessor::acceptsMidi() const { return eng->info().isInstrument || eng->info().wantsMidi; }
bool EngineProcessor::producesMidi() const
{
#if SKR_IS_FEED
    return false;
#else
    return true;            /* the scratches as notes and curves */
#endif
}
double EngineProcessor::getTailLengthSeconds() const { return 0.0; }

bool EngineProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
#if SKR_IS_FEED
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
#else
    return true;
#endif
}

void EngineProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxChunk = juce::jlimit (32, 4096, samplesPerBlock > 0 ? samplesPerBlock : 512);
    eng->internalSetSampleRate (sampleRate > 1000.0 ? sampleRate : 44100.0);
    eng->internalSetBlockSize (maxChunk);
    eng->internalResume();
    zero.assign ((size_t) 4096, 0.0f);
    midiOut.ensureSize (8192);
#if ! SKR_IS_FEED
    if (! phTried) { phTried = true; phoneCode(); if (phWanted) setPhone (true); }     /* it was on last time */
#endif
    skr::log ("prepare " + juce::String (sampleRate, 0) + " Hz, Block " + juce::String (samplesPerBlock));
}

bool EngineProcessor::hTime (void* ctx, mpc::Transport& t)
{
    auto* self = static_cast<EngineProcessor*> (ctx);
    if (! self->havePos) return false;
    const auto& p = self->lastPos;
    t.playing = p.getIsPlaying(); t.recording = p.getIsRecording(); t.cycling = p.getIsLooping();
    if (auto b = p.getBpm()) { t.tempoValid = true; t.bpm = *b; }
    if (auto q = p.getPpqPosition()) { t.ppqValid = true; t.ppqPos = *q; }
    if (auto bs = p.getPpqPositionOfLastBarStart()) t.barStartPpq = *bs;
    if (auto lp = p.getLoopPoints()) { t.cycleStartPpq = lp->ppqStart; t.cycleEndPpq = lp->ppqEnd; }
    if (auto ts = p.getTimeSignature()) { t.timeSigNumerator = ts->numerator; t.timeSigDenominator = ts->denominator; }
    if (auto s = p.getTimeInSamples()) t.samplePos = (double) *s;
    return true;
}

void EngineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    havePos = false;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) { lastPos = *pos; havePos = true; }
    const int total = buffer.getNumSamples();
    const int outs = juce::jmin (2, buffer.getNumChannels());
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
    if (outs < 2) { buffer.clear(); return; }
    if (mpcHost)
    {   // a half XY point (only X or only Y moved) is sent here, with its own arrival time
        const juce::SpinLock::ScopedTryLockType g (touchLock);
        if (g.isLocked()) flushXY();
    }

    /* MIDI from the screen first (at the start of the block) */
    {
        int s1, n1, s2, n2;
        uiFifo.prepareToRead (uiFifo.getNumReady(), s1, n1, s2, n2);
        for (int k = 0; k < n1; ++k) { auto e = uiBuf[s1 + k]; e.sampleOffset = 0; eng->internalAddMidi (e); }
        for (int k = 0; k < n2; ++k) { auto e = uiBuf[s2 + k]; e.sampleOffset = 0; eng->internalAddMidi (e); }
        uiFifo.finishedRead (n1 + n2);
    }
    auto it = midi.cbegin();
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jmin (maxChunk, total - pos);
        for (; it != midi.cend(); ++it)
        {
            const auto md = *it;
            if (md.samplePosition >= pos + n) break;
            const auto* d = md.data;
            if (md.numBytes < 1 || md.numBytes > 3 || d[0] >= 0xF0) continue;   /* channel messages */
            mpc::MidiEvent e;
            e.sampleOffset = juce::jlimit (0, n - 1, md.samplePosition - pos);
            e.size = (uint8_t) md.numBytes;
            for (int k = 0; k < md.numBytes; ++k) e.data[k] = d[k];
            eng->internalAddMidi (e);
        }
        float* o[2] = { buffer.getWritePointer (0, pos), buffer.getWritePointer (1, pos) };
#if SKR_IS_FEED
        float* in[2] = { o[0], o[1] };   /* insert: in place */
        eng->internalProcess (in, o, n);
#else
        eng->internalProcess (nullptr, o, n);
        {
            uint8_t b[3]; int off = 0;
            while (eng->desktopMidiOut (b, off)) midiOut.addEvent (b, 3, pos + juce::jlimit (0, n - 1, off));
        }
#endif
        pos += n;
    }
    midi.clear();
#if ! SKR_IS_FEED
    midi.swapWith (midiOut);
    midiOut.clear();
#endif
}

/* the engine reports a parameter (its reporter thread): the timer passes it on */
void EngineProcessor::hAutomate (void* ctx, int index, float)
{
    auto* self = static_cast<EngineProcessor*> (ctx);
    /* (not eng->numParams(): while the engine shuts down its threads, eng is already null) */
    if (index < 0 || index >= self->nParams) return;
    self->dirty[index >> 5].fetch_or (1u << (index & 31), std::memory_order_relaxed);
}
void EngineProcessor::hUpdate (void* ctx) { static_cast<EngineProcessor*> (ctx)->displayUpdate.store (true); }

void EngineProcessor::timerCallback()
{
    bool any = false;
    for (int w = 0; w < dirtyWords; ++w)
    {
        uint32_t bits = dirty[w].exchange (0u, std::memory_order_relaxed);
        if (bits == 0) continue;
        any = true;
        for (int b = 0; b < 32; ++b)
        {
            if (! (bits & (1u << b))) continue;
            const int i = w * 32 + b;
            /* MPC 2 draws the touchscreen from the values it is told about: there the displays (label, strobe,
               texts, LEDs) are reported too; other hosts only get the sound parameters */
            if (i < (int) hostParams.size() && (mpcHost || hostParams[(size_t) i]->isAutomatable()) && ! inSetState.load()
                && i != jogIndex && i != scratchIndex && i != touchXIndex && i != touchYIndex)
                hostParams[(size_t) i]->sendValueChangedMessageToListeners (eng->getNormalised (i));
        }
    }
    if (any) uiChanges.fetch_add (1);
    touchReport();
    if (displayUpdate.exchange (false)) updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

int EngineProcessor::paramIndex (const std::string& name) const
{
    for (int i = 0; i < eng->numParams(); ++i) if (eng->param (i).name == name) return i;
    return -1;
}
juce::String EngineProcessor::text (int index)
{
    if (index < 0 || index >= eng->numParams()) return {};
    return juce::String::fromUTF8 (eng->displayText (index).c_str());
}
void EngineProcessor::gestureBegin (int i) { if (i >= 0 && i < (int) hostParams.size() && hostParams[(size_t) i]->isAutomatable()) hostParams[(size_t) i]->beginChangeGesture(); }
void EngineProcessor::gestureEnd (int i) { if (i >= 0 && i < (int) hostParams.size() && hostParams[(size_t) i]->isAutomatable()) hostParams[(size_t) i]->endChangeGesture(); }
void EngineProcessor::setFromUi (int i, float v)
{
    if (i < 0 || i >= (int) hostParams.size()) return;
    v = juce::jlimit (0.0f, 1.0f, v);
    if (hostParams[(size_t) i]->isAutomatable()) hostParams[(size_t) i]->setValueNotifyingHost (v);
    else { eng->setNormalised (i, v); engineValueSet (i, v); }
    uiChanges.fetch_add (1);
}
EngineProcessor::TakeInfo EngineProcessor::take()
{
    TakeInfo t;
    std::string pn;
    eng->desktopTake (t.mid, t.scratches, t.seconds, t.port, pn, t.sent, t.back);
    t.portName = juce::String::fromUTF8 (pn.c_str());
    return t;
}
juce::File EngineProcessor::writeTake()
{
    const auto t = take();
    if (t.mid.empty()) return {};
    auto f = skr::baseDir().getChildFile ("SKRATCHA MIDI").getChildFile ("SKRATCHA " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + ".mid");
    f.getParentDirectory().createDirectory();
    return f.replaceWithData (t.mid.data(), t.mid.size()) ? f : juce::File();
}
/* ---- the phone web app ---- */
#if ! SKR_IS_FEED
static juce::File phoneFile() { return skr::baseDir().getChildFile ("handy.txt"); }
juce::String EngineProcessor::phoneCode()
{
    if (phCode.isEmpty())
    {
        juce::StringArray l; l.addLines (phoneFile().loadFileAsString());
        if (l.size() > 0 && l[0].trim().length() == 6 && l[0].trim().containsOnly ("0123456789")) { phCode = l[0].trim(); phWanted = l.size() > 1 && l[1].trim() == "AN"; if (l.size() > 2 && l[2].trim().length() == 8 && l[2].trim().containsOnly ("0123456789abcdef")) phId = l[2].trim(); }
        if (phId.isEmpty()) phId = juce::String::toHexString (juce::Random::getSystemRandom().nextInt()).paddedLeft ('0', 8).substring (0, 8);
        if (phCode.isEmpty()) phCode = juce::String (100000 + juce::Random (juce::Time::getHighResolutionTicks() ^ juce::Time::currentTimeMillis()).nextInt (900000));
    }
    return phCode;
}
bool EngineProcessor::setPhone (bool on)
{
    phoneCode();
    if (on == phoneOn()) return true;
    if (on)
    {
        auto p = std::make_unique<skrdesk::PhoneLink> (*eng);
        p->file = [] (const std::string& name, std::string& data)      /* the web app travels inside the plug-in */
        {
            for (int i = 0; i < WebData::namedResourceListSize; ++i)
                if (name == WebData::originalFilenames[i]) { int sz = 0; if (auto* d = WebData::getNamedResource (WebData::namedResourceList[i], sz)) { data.assign (d, (size_t) sz); return true; } }
            return false;
        };
        if (! p->start (phCode.toStdString(), phId.toStdString(), "PC")) { skr::log ("HANDY: kein freier Port (8390-8399)"); return false; }
        skr::log ("HANDY an: http://" + juce::String (skrdesk::mainAddress()) + ":" + juce::String (p->srv.port()));
        phone = std::move (p);
    }
    else { phone.reset(); skr::log ("HANDY aus"); }
    phWanted = on;
    phoneFile().replaceWithText (phCode + "\n" + (on ? "AN" : "AUS") + "\n" + phId + "\n");
    return true;
}
int EngineProcessor::phonePort() const { return phone != nullptr ? phone->srv.port() : 0; }
int EngineProcessor::phonesConnected() const { return phone != nullptr ? phone->srv.phones() : 0; }
double EngineProcessor::phoneDelayMs() const { return phone != nullptr ? phone->srv.delayMs() : 0.0; }
#endif

/* Platter / Scratch: the engine plays each value at its arrival time (desktopCommand 3/4) */
void EngineProcessor::engineValueSet (int i, float v)
{
    if (i >= 0 && (i == touchXIndex || i == touchYIndex)) { if (mpcHost && ! inSetState.load()) touchXY (i == touchXIndex ? 0 : 1, v); return; }
    if (i < 0 || (i != jogIndex && i != scratchIndex) || inSetState.load()) return;
    const auto& p = eng->param (i);
    {
        const juce::SpinLock::ScopedLockType g (touchLock);
        const uint64_t ns = skrdesk::steadyNs();
        eng->desktopTouch (i == jogIndex ? 3 : 4, (double) p.toPlain (v), ns);
        touchStatsLocked ((double) ns / 1.0e6);
    }
}

/* The XY pad lies exactly on the record (same bounds as the MPC's rotary platter knob, 510 x 443 / 306 x 265): the
   record is drawn tilted (an ellipse that fills the pad), so the angle is taken in pad fractions, centre 0.5 / 0.5.
   Angle clockwise from the top, like the record turns; Y = 1 at the top (MPC XY pads). */
void EngineProcessor::touchXY (int axis, float v)
{
    if (inSetState.load()) return;
    const uint64_t now = skrdesk::steadyNs();
    {
        const juce::SpinLock::ScopedLockType g (touchLock);
        // a coordinate that repeats before the other arrived: the earlier point had only that one changed
        if ((axis == 0 && pendX) || (axis == 1 && pendY)) flushXY();
        if (! pendX && ! pendY) pendNs = now;
        if (axis == 0) { tx = v; pendX = true; } else { ty = v; pendY = true; }
        if (pendX && pendY) flushXY();
    }
}

void EngineProcessor::flushXY()
{
    if (! pendX && ! pendY) return;
    pendX = pendY = false;
    const double dx = (double) tx - 0.5;
    const double dy = (xyFlip ? 0.5 - (double) ty : (double) ty - 0.5);
    double deg = std::atan2 (dx, dy) * 180.0 / juce::MathConstants<double>::pi;
    if (deg < 0.0) deg += 360.0;
    // a new finger: 300 ms without a point (MPC 2 drops packets: gaps up to 200 ms while the finger is down), or
    // after 100 ms a jump of more than 60 degrees (lifted and put down elsewhere)
    double jump = std::abs (deg - lastAngle);
    if (jump > 180.0) jump = 360.0 - jump;
    const uint64_t gapNs = lastXYNs == 0 ? ~0ull : pendNs - lastXYNs;
    const bool newFinger = lastXYNs == 0 || gapNs > 300000000ull || (gapNs > 100000000ull && jump > 60.0);
    lastXYNs = pendNs;
    // near the centre the angle means nothing: hold the record there (reference only)
    const bool centre = std::sqrt (dx * dx + dy * dy) < 0.08;
    if (centre) ++pkSmall;
    eng->desktopTouch (newFinger || centre ? 5 : 3, deg, pendNs);
    if (newFinger) xyStart << juce::String (tx, 2) << "/" << juce::String (ty, 2) << " ";
    lastAngle = deg;
    touchStatsLocked ((double) pendNs / 1.0e6);
}

void EngineProcessor::touchStatsLocked (double now)
{
    if (tCount > 0 && now - tLast < 250.0)
    {
        const double gap = now - tLast;
        gapMin = juce::jmin (gapMin, gap); gapMax = juce::jmax (gapMax, gap);
        if (gap < 4.0) ++tInPacket;
    }
    else { tFirst = now; tCount = 0; tInPacket = 0; gapMin = 1e9; gapMax = 0; }
    tLast = now; ++tCount;
}

/* after a gesture (400 ms quiet): how often did the touch arrive? -> log.txt (the measure for touch accuracy) */
void EngineProcessor::touchReport()
{
    juce::String line;
    {
        const juce::SpinLock::ScopedLockType g (touchLock);
        if (tCount < 4 || (double) skrdesk::steadyNs() / 1.0e6 - tLast < 400.0) return;
        const double len = tLast - tFirst;
        const int packets = tCount - tInPacket;
        line << "TOUCH: " << tCount << " Werte in " << juce::String (len / 1000.0, 2) << " s = "
             << juce::String (len > 0 ? (tCount - 1) * 1000.0 / len : 0.0, 0) << " pro Sekunde, Abstand "
             << juce::String (gapMin, 1) << " bis " << juce::String (gapMax, 1) << " ms, "
             << packets << " Pakete (" << juce::String (packets > 1 && len > 0 ? len / (packets - 1) : 0.0, 1) << " ms)";
        if (xyStart.isNotEmpty()) line << ", Finger auf X/Y " << xyStart;
        if (pkSmall > 0) line << ", " << pkSmall << " Punkte in der Mitte";
        tCount = 0; xyStart.clear(); pkSmall = 0;
    }
    skr::log (line);
}

void EngineProcessor::uiMidi (const mpc::MidiEvent& e)
{
    const juce::SpinLock::ScopedLockType g (uiWrite);
    int s1, n1, s2, n2;
    uiFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) uiBuf[s1] = e; else if (n2 > 0) uiBuf[s2] = e;
    uiFifo.finishedWrite (n1 + n2);
}

int EngineProcessor::getNumPrograms() { return eng->numPrograms(); }
int EngineProcessor::getCurrentProgram() { return eng->currentProgram(); }
const juce::String EngineProcessor::getProgramName (int i) { return juce::String::fromUTF8 (eng->programName (i)); }
void EngineProcessor::setCurrentProgram (int i)
{
    if (i < 0 || i >= eng->numPrograms()) return;
    eng->setProgram (i);
    for (int w = 0; w < dirtyWords; ++w) dirty[w].store (0xffffffffu);
}

void EngineProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const std::vector<uint8_t>& s = eng->internalSaveState();   /* the MPC's chunk, unchanged */
    dest.append (s.data(), s.size());
}
void EngineProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size < 12) return;
    inSetState.store (true);
    const bool ok = eng->internalLoadState (static_cast<const uint8_t*> (data), (size_t) size);
    inSetState.store (false);
    skr::log (ok ? "Projekt geladen (" + juce::String (size) + " Bytes)" : "Projekt-State nicht lesbar");
    uiChanges.fetch_add (1);
}

juce::File EngineProcessor::presetDir() const { return skr::baseDir().getChildFile ("Presets"); }
bool EngineProcessor::savePreset (const juce::File& f)
{
    f.getParentDirectory().createDirectory();
    const std::vector<uint8_t>& s = eng->internalSaveState();
    return f.replaceWithData (s.data(), s.size());
}
bool EngineProcessor::loadPreset (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb) || mb.getSize() < 12) return false;
    const bool ok = eng->internalLoadState (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
    for (int w = 0; w < dirtyWords; ++w) dirty[w].store (0xffffffffu);
    return ok;
}

juce::AudioProcessorEditor* EngineProcessor::createEditor() { return createSkrEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EngineProcessor(); }
