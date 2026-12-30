// mpc_plugin.h (DESKTOP) - the MPC Plugin SDK framework (framework/mpc_plugin.h @ febd2ca5, MIT, see
// LICENSE-MPC-SDK.txt) with the VST2 dispatcher replaced by a small bridge to the desktop shell (JUCE).
// The Plugin API the MPC code sees is unchanged: same parameters, values, programs, state chunk ("MPCP"),
// so a SKRATCHA project moves between the MPC and the desktop unchanged.
//
// Changes against the SDK header:
//   * no VST2 ABI: the shell feeds MIDI with internalAddMidi(), reads/writes state, calls internalProcess()
//   * host callbacks (automate, display update, transport, MIDI out) go through DesktopHost
//   * MSVC: denormals off with _mm_getcsr/_mm_setcsr (no GCC inline assembly)
//   * MPC_PLUGIN_ENTRY(Class) defines the factory mpcDesktopCreate() instead of VSTPluginMain

#ifndef MPC_PLUGIN_H
#define MPC_PLUGIN_H

#include "mpc_resources.h"

#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>
#if defined(_MSC_VER)
  #include <xmmintrin.h>
#endif

#define MPC_FOURCC(a, b, c, d) \
    ((int32_t)(((uint32_t)(uint8_t)(a) << 24) | ((uint32_t)(uint8_t)(b) << 16) | \
               ((uint32_t)(uint8_t)(c) << 8)  |  (uint32_t)(uint8_t)(d)))

namespace mpc {

// ---------------------------------------------------------------------------
// Small utilities
// ---------------------------------------------------------------------------

inline void copyString(char* dst, size_t dstSize, const char* src)
{
    if (dst == nullptr || dstSize == 0) return;
    size_t n = 0;
    while (src != nullptr && src[n] != '\0' && n + 1 < dstSize) { dst[n] = src[n]; ++n; }
    dst[n] = '\0';
}

// Logs to stderr. Safe to call from any thread EXCEPT the audio thread.
inline void log(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    std::fprintf(stderr, "[plugin] ");
    std::vfprintf(stderr, fmt, args);
    std::fprintf(stderr, "\n");
    va_end(args);
}

template <typename T> inline T clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Flush-to-zero / denormals-are-zero for the duration of a scope.
// On 64-bit MPCs the host does not do this for you, and denormals in feedback
// paths (filters, delays, reverbs) can make a plugin 10-50x slower.
class ScopedDenormalsOff
{
public:
    ScopedDenormalsOff()
    {
#if defined(__aarch64__)
        uint64_t fpcr;
        __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
        saved_ = fpcr;
        fpcr |= (1u << 24); // FZ
        __asm__ __volatile__("msr fpcr, %0" : : "r"(fpcr));
#elif defined(__arm__)
        uint32_t fpscr;
        __asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
        saved_ = fpscr;
        fpscr |= (1u << 24); // FZ
        __asm__ __volatile__("vmsr fpscr, %0" : : "r"(fpscr));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
        saved_ = _mm_getcsr();
        _mm_setcsr(static_cast<unsigned>(saved_) | 0x8040u); // FTZ | DAZ
#elif defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
        saved_ = getMxcsr();
        setMxcsr(static_cast<uint32_t>(saved_) | 0x8040u); // FTZ | DAZ
#else
        saved_ = 0;
#endif
    }
    ~ScopedDenormalsOff()
    {
#if defined(__aarch64__)
        uint64_t v = saved_;
        __asm__ __volatile__("msr fpcr, %0" : : "r"(v));
#elif defined(__arm__)
        uint32_t v = static_cast<uint32_t>(saved_);
        __asm__ __volatile__("vmsr fpscr, %0" : : "r"(v));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
        _mm_setcsr(static_cast<unsigned>(saved_));
#elif defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
        setMxcsr(static_cast<uint32_t>(saved_));
#endif
    }
private:
#if !defined(_MSC_VER) && (defined(__SSE__) || defined(_M_X64) || defined(__x86_64__))
    static uint32_t getMxcsr() { uint32_t v; __asm__ __volatile__("stmxcsr %0" : "=m"(v)); return v; }
    static void setMxcsr(uint32_t v) { __asm__ __volatile__("ldmxcsr %0" : : "m"(v)); }
#endif
    uint64_t saved_ = 0;
};

// ---------------------------------------------------------------------------
// MIDI
// ---------------------------------------------------------------------------

struct MidiEvent
{
    int sampleOffset = 0;      // position inside the current block
    uint8_t data[3] = {0, 0, 0};
    uint8_t size = 0;          // 1..3

    uint8_t status()  const { return data[0] & 0xF0; }
    uint8_t channel() const { return data[0] & 0x0F; }   // 0..15
    bool isNoteOn()   const { return status() == 0x90 && data[2] != 0; }
    bool isNoteOff()  const { return status() == 0x80 || (status() == 0x90 && data[2] == 0); }
    bool isController() const { return status() == 0xB0; }
    bool isPitchBend()  const { return status() == 0xE0; }
    bool isAftertouch() const { return status() == 0xD0; }
    bool isProgramChange() const { return status() == 0xC0; }
    int note()     const { return data[1]; }
    int velocity() const { return data[2]; }
    int controller() const { return data[1]; }
    int controllerValue() const { return data[2]; }
    int pitchBend() const { return (data[1] | (data[2] << 7)) - 8192; }   // -8192..8191
    bool isAllNotesOff() const { return isController() && (data[1] == 123 || data[1] == 120); }

    static MidiEvent noteOn(int ch, int note, int vel, int offset = 0)
    { MidiEvent e; e.sampleOffset = offset; e.size = 3; e.data[0] = (uint8_t)(0x90 | (ch & 15)); e.data[1] = (uint8_t)note; e.data[2] = (uint8_t)vel; return e; }
    static MidiEvent noteOff(int ch, int note, int offset = 0)
    { MidiEvent e; e.sampleOffset = offset; e.size = 3; e.data[0] = (uint8_t)(0x80 | (ch & 15)); e.data[1] = (uint8_t)note; e.data[2] = 0; return e; }
    static MidiEvent cc(int ch, int controller, int value, int offset = 0)
    { MidiEvent e; e.sampleOffset = offset; e.size = 3; e.data[0] = (uint8_t)(0xB0 | (ch & 15)); e.data[1] = (uint8_t)controller; e.data[2] = (uint8_t)value; return e; }
};

inline float noteToHz(float midiNote, float a4 = 440.0f) { return a4 * std::pow(2.0f, (midiNote - 69.0f) / 12.0f); }

// ---------------------------------------------------------------------------
// Transport information from the host (valid only inside process())
// ---------------------------------------------------------------------------

struct Transport
{
    bool   valid = false;        // false if the host gave us nothing
    bool   playing = false;
    bool   recording = false;
    bool   cycling = false;
    bool   tempoValid = false;
    bool   ppqValid = false;
    double bpm = 120.0;
    double ppqPos = 0.0;         // song position in quarter notes
    double barStartPpq = 0.0;
    double cycleStartPpq = 0.0;
    double cycleEndPpq = 0.0;
    double samplePos = 0.0;
    int    timeSigNumerator = 4;
    int    timeSigDenominator = 4;
};

// ---------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------

struct Param
{
    enum class Kind { Float, Int, Bool, Choice };

    Kind kind = Kind::Float;
    std::string id;          // stable machine name, used in saved state. Never rename.
    std::string name;        // shown on the MPC screen (keep it short, ~12 chars)
    std::string unit;        // "Hz", "dB", "%", "ms" ...
    float min = 0.0f;
    float max = 1.0f;
    float def = 0.0f;
    float skew = 1.0f;       // 1 = linear, <1 gives more resolution at the low end
    bool  logarithmic = false;
    int   decimals = 2;
    bool  automatable = true;
    std::vector<std::string> choices;   // for Kind::Choice

    // --- mapping between the 0..1 host range and real ("plain") values -------
    float toPlain(float norm) const
    {
        norm = clamp(norm, 0.0f, 1.0f);
        switch (kind)
        {
            case Kind::Bool:   return norm >= 0.5f ? 1.0f : 0.0f;
            case Kind::Choice: { int n = (int)choices.size(); if (n < 2) return 0.0f;
                                 return (float)clamp((int)std::lround(norm * (float)(n - 1)), 0, n - 1); }
            case Kind::Int:    return std::round(min + norm * (max - min));
            case Kind::Float:
            default:
                if (logarithmic && min > 0.0f && max > 0.0f)
                    return min * std::pow(max / min, norm);
                if (skew != 1.0f)
                    return min + (max - min) * std::pow(norm, 1.0f / skew);
                return min + (max - min) * norm;
        }
    }

    float toNormalised(float plain) const
    {
        switch (kind)
        {
            case Kind::Bool:   return plain >= 0.5f ? 1.0f : 0.0f;
            case Kind::Choice: { int n = (int)choices.size(); if (n < 2) return 0.0f;
                                 return clamp(plain / (float)(n - 1), 0.0f, 1.0f); }
            case Kind::Int:
            case Kind::Float:
            default:
            {
                if (max == min) return 0.0f;
                plain = clamp(plain, std::fmin(min, max), std::fmax(min, max));
                if (kind == Kind::Float && logarithmic && min > 0.0f && max > 0.0f)
                    return clamp(std::log(plain / min) / std::log(max / min), 0.0f, 1.0f);
                float lin = (plain - min) / (max - min);
                if (kind == Kind::Float && skew != 1.0f)
                    return clamp(std::pow(lin, skew), 0.0f, 1.0f);
                return clamp(lin, 0.0f, 1.0f);
            }
        }
    }

    // Text shown on screen for a plain value (without the unit).
    std::string display(float plain) const
    {
        char buf[64];
        switch (kind)
        {
            case Kind::Bool:   return plain >= 0.5f ? "On" : "Off";
            case Kind::Choice: { int i = clamp((int)std::lround(plain), 0, (int)choices.size() - 1);
                                 return choices.empty() ? std::string() : choices[(size_t)i]; }
            case Kind::Int:    std::snprintf(buf, sizeof(buf), "%d", (int)std::lround(plain)); return buf;
            case Kind::Float:
            default:
            {
                std::snprintf(buf, sizeof(buf), "%.*f", decimals, (double)plain);
                if (buf[0] == '-') // turn "-0.0" into "0.0"
                {
                    bool allZero = true;
                    for (const char* q = buf + 1; *q; ++q) if (*q != '0' && *q != '.') { allZero = false; break; }
                    if (allZero) return std::string(buf + 1);
                }
                return buf;
            }
        }
    }
};

// Convenience constructors ----------------------------------------------------
inline Param floatParam(const char* id, const char* name, float min, float max, float def,
                        const char* unit = "", int decimals = 2, float skew = 1.0f)
{
    Param p; p.kind = Param::Kind::Float; p.id = id; p.name = name; p.unit = unit;
    p.min = min; p.max = max; p.def = def; p.decimals = decimals; p.skew = skew; return p;
}
// Logarithmic mapping: good for frequencies (20..20000 Hz) and times (1..5000 ms). min must be > 0.
inline Param logParam(const char* id, const char* name, float min, float max, float def,
                      const char* unit = "", int decimals = 1)
{
    Param p = floatParam(id, name, min, max, def, unit, decimals); p.logarithmic = true; return p;
}
inline Param intParam(const char* id, const char* name, int min, int max, int def, const char* unit = "")
{
    Param p; p.kind = Param::Kind::Int; p.id = id; p.name = name; p.unit = unit;
    p.min = (float)min; p.max = (float)max; p.def = (float)def; p.decimals = 0; return p;
}
inline Param boolParam(const char* id, const char* name, bool def)
{
    Param p; p.kind = Param::Kind::Bool; p.id = id; p.name = name; p.min = 0; p.max = 1; p.def = def ? 1.0f : 0.0f; return p;
}
inline Param choiceParam(const char* id, const char* name, std::vector<std::string> choices, int def = 0)
{
    Param p; p.kind = Param::Kind::Choice; p.id = id; p.name = name; p.choices = std::move(choices);
    p.min = 0; p.max = (float)(p.choices.empty() ? 0 : p.choices.size() - 1); p.def = (float)def; return p;
}

// ---------------------------------------------------------------------------
// Plugin description
// ---------------------------------------------------------------------------

struct PluginInfo
{
    const char* name = "Untitled";       // plugin name as shown on the MPC
    const char* vendor = "Unknown";      // your name or brand (the "manufacturer")
    uint32_t    uniqueId = MPC_FOURCC('N','o','I','d');  // four-char code, must be unique per plugin
    int         version = 1000;          // 1000 = 1.0.0.0
    bool        isInstrument = false;    // true = synth/drum machine/sequencer, false = effect
    int         numInputs = 2;           // audio inputs (effects: 2; instruments usually 0 or 2)
    int         numOutputs = 2;          // audio outputs (2 = stereo)
    bool        wantsMidi = false;       // effects that react to MIDI set this; instruments always get MIDI
    bool        sendsMidi = false;       // MIDI output (note: the MPC host currently ignores plugin MIDI output)
    int         latencySamples = 0;
    int         tailSamples = 0;         // 0 = unknown, 1 = no tail, n = n samples of decay after input stops
};

struct ProcessContext
{
    const float* const* inputs = nullptr;   // inputs[channel][frame]; may be nullptr when numInputs == 0
    float* const* outputs = nullptr;        // outputs[channel][frame]. Output channels that are not also
                                            // inputs are cleared before process(). Inputs and outputs are
                                            // USUALLY THE SAME BUFFERS (in-place): read the input sample(s)
                                            // of a frame before writing that frame's output, and never read
                                            // ahead into later input frames after writing earlier outputs.
    int numInputs = 0;
    int numOutputs = 0;
    int numFrames = 0;
    const MidiEvent* midi = nullptr;        // sorted by sampleOffset
    int numMidiEvents = 0;
    double sampleRate = 44100.0;
    Transport transport;
};

// A built-in preset ("program" in VST2 language).
struct Program
{
    std::string name;
    std::vector<float> plainValues;         // one per parameter, in parameter order
};

// ---------------------------------------------------------------------------
// The base class
// ---------------------------------------------------------------------------

// The desktop shell (JUCE) fills this in; every pointer may be null (tests).
struct DesktopHost
{
    void* ctx = nullptr;
    void (*automate)(void* ctx, int index, float normalised) = nullptr;   // any thread except audio
    void (*updateDisplay)(void* ctx) = nullptr;
    bool (*getTime)(void* ctx, Transport& t) = nullptr;                    // audio thread, inside process()
    void (*midiOut)(void* ctx, const MidiEvent* ev, int n) = nullptr;     // audio thread, end of process()
    void (*latencyChanged)(void* ctx, int samples) = nullptr;
    // the MPC code tests "host_ != nullptr" before it reports
    bool operator==(std::nullptr_t) const { return automate == nullptr; }
    bool operator!=(std::nullptr_t) const { return automate != nullptr; }
};

class Plugin
{
public:
    explicit Plugin(const PluginInfo& info) : info_(info) {}
    virtual ~Plugin() { for (std::atomic<float>* v : values_) delete v; }

    // ----- things you implement --------------------------------------------
    // Called before processing starts and whenever sample rate / block size changes.
    virtual void prepare(double sampleRate, int maxBlockSize) { (void)sampleRate; (void)maxBlockSize; }
    // Clear delay lines, voices, envelopes. Called on resume and after a state load.
    virtual void reset() {}
    // The audio callback. Real-time: no allocation, locks, I/O, or logging.
    virtual void process(ProcessContext& ctx) = 0;
    // Optional: react immediately when a parameter changes (called from any thread; keep it trivial).
    virtual void parameterChanged(int index, float plainValue) { (void)index; (void)plainValue; }
    // Optional: extra state beyond parameters (sequencer patterns, sample data...).
    virtual void saveExtraState(std::vector<uint8_t>& out) { (void)out; }
    virtual void loadExtraState(const uint8_t* data, size_t size) { (void)data; (void)size; }
    // DESKTOP ONLY: live values for the desktop screen (e.g. the exact record angle at 60 fps) and commands from it
    // (e.g. the mouse holding the record). Called from the message thread; keep them lock-free.
    virtual bool desktopMidiOut(uint8_t* b, int& offset) { (void)b; (void)offset; return false; }      // audio thread, after the block
    virtual void desktopTake(std::vector<uint8_t>& midiFile, int& scratches, double& seconds, bool& port, std::string& portName, int& sent, int& back) { midiFile.clear(); portName.clear(); sent = back = 0; scratches = 0; seconds = 0.0; port = false; }
    virtual double desktopValue(int what) { (void)what; return 0.0; }
    virtual void desktopCommand(int what, double value) { (void)what; (void)value; }
    // a touch with its own arrival time (skrdesk::steadyNs clock): kind 3 = Platter degrees, 4 = Scratch percent,
    // 5 = Platter degrees where a finger has just been put down (reference only, the record does not move)
    virtual void desktopTouch(int kind, double value, uint64_t ns) { (void)kind; (void)value; (void)ns; }
    // the phone web app (skr_phone.h): an event with its play time; PhoneKind in skr_phonecurve.h. One caller at a time.
    virtual void desktopPhone(int kind, double value, double playNs) { (void)kind; (void)value; (void)playNs; }
    virtual std::string desktopText(int what) { (void)what; return std::string(); }   // 0-7 / 8-15: names of the 8 records of deck A / B
    // Optional: custom value text. Return false to use the default formatting.
    virtual bool formatValue(int index, float plainValue, std::string& out) { (void)index; (void)plainValue; (void)out; return false; }

    // ----- parameter declaration (call from your constructor) --------------
    int addParam(const Param& p)
    {
        params_.push_back(p);
        values_.push_back(new std::atomic<float>(p.toNormalised(p.def)));
        return (int)params_.size() - 1;
    }
    // Optional built-in presets. Values are plain values in parameter order.
    void addProgram(const char* name, std::vector<float> plainValues)
    {
        Program pr; pr.name = name; pr.plainValues = std::move(plainValues); programs_.push_back(std::move(pr));
    }

    // ----- parameter access (safe from any thread) ------------------------
    int numParams() const { return (int)params_.size(); }
    const Param& param(int i) const { return params_[(size_t)i]; }
    float getNormalised(int i) const { return values_[(size_t)i]->load(std::memory_order_relaxed); }
    float get(int i) const { return params_[(size_t)i].toPlain(getNormalised(i)); }       // plain value
    bool  getBool(int i) const { return get(i) >= 0.5f; }
    int   getInt(int i) const { return (int)std::lround(get(i)); }
    void  setNormalised(int i, float norm)
    {
        if (i < 0 || i >= numParams()) return;
        norm = clamp(norm, 0.0f, 1.0f);
        values_[(size_t)i]->store(norm, std::memory_order_relaxed);
        parameterChanged(i, params_[(size_t)i].toPlain(norm));
    }
    void  set(int i, float plain) { if (i >= 0 && i < numParams()) setNormalised(i, params_[(size_t)i].toNormalised(plain)); }

    // Tell the host a parameter moved (e.g. from a MIDI CC). Not from the audio thread if avoidable.
    void notifyHostParameterChanged(int i)
    {
        if (host_.automate) host_.automate(host_.ctx, i, getNormalised(i));
    }
    // Ask the host to re-read parameter names/values (needed if your names change dynamically).
    void requestDisplayUpdate() { if (host_.updateDisplay) host_.updateDisplay(host_.ctx); }
    // Queue a MIDI event to send to the host at the end of this process() call.
    void sendMidi(const MidiEvent& e) { if (numMidiOut_ < kMaxMidiEvents) midiOut_[numMidiOut_++] = e; }
    // Change latency after construction.
    void setLatency(int samples)
    {
        info_.latencySamples = samples;
        if (host_.latencyChanged) host_.latencyChanged(host_.ctx, samples);
    }

    const PluginInfo& info() const { return info_; }
    double sampleRate() const { return sampleRate_; }
    int    maxBlockSize() const { return blockSize_; }

    // ----- glue, used by the dispatcher below (do not call yourself) -------
    DesktopHost host_;
    void* effect_ = nullptr;   // set by the shell when it attaches (the MPC code tests "effect_ != nullptr")
    void attachDesktopHost(const DesktopHost& h) { host_ = h; effect_ = h.automate != nullptr ? this : nullptr; }

    void internalSetSampleRate(double sr) { sampleRate_ = sr; prepared_ = false; }
    void internalSetBlockSize(int bs) { blockSize_ = bs; prepared_ = false; }
    void internalResume()
    {
        if (!prepared_) { prepare(sampleRate_, blockSize_); prepared_ = true; }
        reset();
        numMidiIn_ = 0;
    }
    void internalSuspend() {}

    // MIDI for the next internalProcess() (sampleOffset relative to that block)
    void internalAddMidi(const MidiEvent& e)
    {
        if (numMidiIn_ < kMaxMidiEvents) midiIn_[numMidiIn_++] = e;
    }

    void internalProcess(float** inputs, float** outputs, int numFrames)
    {
        ScopedDenormalsOff denormalsOff;
        // Hosts normally prepare (sample rate, block size, resume) before processing, so this
        // lazy prepare only runs if a host changes the sample rate without suspending first.
        if (!prepared_) { prepare(sampleRate_, blockSize_ > 0 ? blockSize_ : numFrames); prepared_ = true; }
        if (stateLoadPending_.exchange(false, std::memory_order_acq_rel)) reset();
        if (numFrames > blockSize_) blockSize_ = numFrames;

        ProcessContext ctx;
        ctx.inputs = inputs; ctx.outputs = outputs;
        ctx.numInputs = info_.numInputs; ctx.numOutputs = info_.numOutputs;
        ctx.numFrames = numFrames;
        // Sort MIDI by offset (insertion sort; events arrive nearly sorted and are few).
        for (int i = 1; i < numMidiIn_; ++i)
        {
            MidiEvent key = midiIn_[i]; int j = i - 1;
            while (j >= 0 && midiIn_[j].sampleOffset > key.sampleOffset) { midiIn_[j + 1] = midiIn_[j]; --j; }
            midiIn_[j + 1] = key;
        }
        for (int i = 0; i < numMidiIn_; ++i) if (midiIn_[i].sampleOffset >= numFrames) midiIn_[i].sampleOffset = numFrames - 1;
        ctx.midi = midiIn_; ctx.numMidiEvents = numMidiIn_;
        ctx.sampleRate = sampleRate_;
        ctx.transport = fetchTransport();

        // Clear output buffers that do not alias an input buffer. Hosts (including the MPC)
        // usually process in place, passing the same buffers as inputs and outputs, so
        // those must be left intact for process() to read.
        for (int c = 0; c < info_.numOutputs; ++c)
        {
            if (outputs[c] == nullptr) continue;
            bool aliasesInput = false;
            for (int i = 0; i < info_.numInputs && inputs != nullptr; ++i)
                if (inputs[i] == outputs[c]) { aliasesInput = true; break; }
            if (!aliasesInput) std::memset(outputs[c], 0, sizeof(float) * (size_t)numFrames);
        }

        numMidiOut_ = 0;
        process(ctx);
        numMidiIn_ = 0;
        flushMidiOut();
    }

    // State: "MPCP" | u32 version(2) | u32 nParams | { u8 idLen, id, f32 plain, f32 normalised }* | u32 extraLen | extra
    // Version 1 chunks (no normalised value) are still accepted. On load the normalised value is used when it
    // agrees with the plain value (exact round trip); otherwise the plain value wins (the parameter range changed).
    const std::vector<uint8_t>& internalSaveState()
    {
        std::vector<uint8_t>& out = stateBuffer_;
        out.clear();
        auto putU32 = [&out](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(v >> (8 * i))); };
        auto putF32 = [&out](float f) { uint32_t v; std::memcpy(&v, &f, 4); for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(v >> (8 * i))); };
        out.push_back('M'); out.push_back('P'); out.push_back('C'); out.push_back('P');
        putU32(2);
        putU32((uint32_t)params_.size());
        for (int i = 0; i < numParams(); ++i)
        {
            const std::string& id = params_[(size_t)i].id;
            out.push_back((uint8_t)clamp<size_t>(id.size(), 0, 255));
            for (size_t k = 0; k < id.size() && k < 255; ++k) out.push_back((uint8_t)id[k]);
            putF32(get(i));
            putF32(getNormalised(i));
        }
        std::vector<uint8_t> extra;
        saveExtraState(extra);
        putU32((uint32_t)extra.size());
        out.insert(out.end(), extra.begin(), extra.end());
        return out;
    }

    bool internalLoadState(const uint8_t* data, size_t size)
    {
        if (data == nullptr || size < 12 || std::memcmp(data, "MPCP", 4) != 0) return false;
        size_t pos = 4;
        auto getU32 = [&](uint32_t& v) { if (pos + 4 > size) return false; v = 0; for (int i = 0; i < 4; ++i) v |= (uint32_t)data[pos + (size_t)i] << (8 * i); pos += 4; return true; };
        uint32_t version = 0, n = 0;
        if (!getU32(version) || !getU32(n)) return false;
        for (uint32_t k = 0; k < n; ++k)
        {
            if (pos >= size) return false;
            uint8_t idLen = data[pos++];
            if (pos + idLen + 4 > size) return false;
            std::string id(reinterpret_cast<const char*>(data + pos), idLen); pos += idLen;
            uint32_t bits; getU32(bits); float plain; std::memcpy(&plain, &bits, 4);
            float norm = -1.0f;
            if (version >= 2) { if (pos + 4 > size) return false; getU32(bits); std::memcpy(&norm, &bits, 4); }
            for (int i = 0; i < numParams(); ++i)
            {
                if (params_[(size_t)i].id != id) continue;
                const Param& pr = params_[(size_t)i];
                if (norm >= 0.0f && norm <= 1.0f && std::fabs(pr.toPlain(norm) - plain) <= 1e-4f * (1.0f + std::fabs(plain)))
                    setNormalised(i, norm);
                else
                    set(i, plain);
                break;
            }
        }
        uint32_t extraLen = 0;
        if (getU32(extraLen) && pos + extraLen <= size && extraLen > 0) loadExtraState(data + pos, extraLen);
        stateLoadPending_.store(true, std::memory_order_release);
        return true;
    }

    int numPrograms() const { return programs_.empty() ? 1 : (int)programs_.size(); }
    int currentProgram() const { return currentProgram_; }
    const char* programName(int i) const
    {
        if (programs_.empty()) return "Default";
        if (i < 0 || i >= (int)programs_.size()) return "";
        return programs_[(size_t)i].name.c_str();
    }
    void setProgram(int i)
    {
        if (programs_.empty() || i < 0 || i >= (int)programs_.size()) return;
        currentProgram_ = i;
        const Program& p = programs_[(size_t)i];
        for (int k = 0; k < numParams() && k < (int)p.plainValues.size(); ++k) set(k, p.plainValues[(size_t)k]);
        stateLoadPending_.store(true, std::memory_order_release);
    }

    std::string displayText(int i)
    {
        std::string s;
        float plain = get(i);
        if (!formatValue(i, plain, s)) s = params_[(size_t)i].display(plain);
        return s;
    }

protected:
    static const int kMaxMidiEvents = 1024;

    Transport fetchTransport()
    {
        Transport t;
        if (host_.getTime && host_.getTime(host_.ctx, t)) t.valid = true;
        return t;
    }

    void flushMidiOut()
    {
        if (numMidiOut_ > 0 && host_.midiOut && info_.sendsMidi) host_.midiOut(host_.ctx, midiOut_, numMidiOut_);
        numMidiOut_ = 0;
    }

    PluginInfo info_;
    std::vector<Param> params_;
    std::vector<std::atomic<float>*> values_;   // heap-allocated so the vector can grow during construction
    std::vector<Program> programs_;
    int currentProgram_ = 0;
    double sampleRate_ = 44100.0;
    int blockSize_ = 128;
    bool prepared_ = false;
    std::atomic<bool> stateLoadPending_{false};
    std::vector<uint8_t> stateBuffer_;
    MidiEvent midiIn_[kMaxMidiEvents];
    int numMidiIn_ = 0;
    MidiEvent midiOut_[kMaxMidiEvents];
    int numMidiOut_ = 0;
};

} // namespace mpc

// Put this at the end of your plugin's .cpp file (the same line as on the MPC).
#define MPC_PLUGIN_ENTRY(PluginClass) \
    mpc::Plugin* mpcDesktopCreate() { return new PluginClass(); }

mpc::Plugin* mpcDesktopCreate();

#endif // MPC_PLUGIN_H
