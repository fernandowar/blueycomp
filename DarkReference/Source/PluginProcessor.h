#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "Track.h"

// Dark Reference: compara tu mezcla (A) contra hasta 16 referencias (B).
// Regla de oro: A pasa siempre intacta, bit a bit, y al exportar (render offline) siempre sale A.
class DarkReferenceAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int kSlots = 16, kFft = 8192;
    enum MatchState { matchOff, matchOk, matchWaiting, matchCapped };

    DarkReferenceAudioProcessor();
    ~DarkReferenceAudioProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dark Reference"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    //==== referencias (hilo de mensajes) ====
    enum SlotState { slotEmpty, slotLoading, slotReady, slotError };
    juce::String wildcard() const { return formats.getWildcardForAllFormats(); }
    bool canLoad (const juce::String& path) const;
    int  loadFiles (const juce::StringArray&, int firstSlot);   // devuelve cuántas no cupieron
    void clearSlot (int);
    void selectSlot (int);
    int  selected() const { return sel.load(); }
    SlotState slotState (int i) const { return (SlotState) slots[(size_t) i].state.load(); }
    float slotProgress (int i) const { return slots[(size_t) i].progress.load(); }
    juce::String slotName (int i) const { const juce::ScopedLock sl (metaLock); return slots[(size_t) i].file.getFileNameWithoutExtension(); }
    std::shared_ptr<const dab::Track> track (int i) const { const juce::SpinLock::ScopedLockType sl (trackLock); return slots[(size_t) i].track; }

    //==== transporte de B ====
    std::atomic<bool> playing { true }, sync { false };
    void seek (double seconds);
    double position() const { return slots[(size_t) sel.load()].pos.load(); }
    void setLoop (double s0, double s1);
    void setLoopOn (bool);
    bool loopOn() const { return slots[(size_t) sel.load()].loop.load(); }
    juce::Range<double> loopRange() const { const auto& s = slots[(size_t) sel.load()]; return { s.l0.load(), s.l1.load() }; }

    //==== medición para la GUI ====
    struct Meter { std::atomic<float> st { -200.0f }; std::atomic<float> peak[2]; };
    Meter mA, mB;
    std::atomic<float> matchDb { 0.0f }, matchMissing { 0.0f }, errShort { 0.0f };   // err: lo que queda de diferencia, en LU
    std::atomic<int> matchState { matchOff };
    std::atomic<bool> bRunning { false };
    struct Scope { std::array<std::atomic<float>, kFft> l {}, r {}; std::atomic<int> w { 0 }; };
    Scope scA, scB;
    std::atomic<int> uiWidth { 0 };

    //==== solo de bandas: filtra lo que escuchas (A o B); los medidores siguen midiendo todo ====
    static constexpr float kLowHz = 200.0f, kHighHz = 4000.0f;
    std::atomic<bool> solo[3] { { false }, { false }, { false } };

   #if DREF_TEST
    dab::Loud lmTest() const { return lmA.loudness(); }
   #endif

private:
    struct Slot
    {
        juce::File file;                              // metaLock
        std::shared_ptr<dab::Track> track;            // trackLock
        std::atomic<int> state { slotEmpty }, gen { 0 };
        std::atomic<float> progress { 0.0f };
        std::atomic<double> pos { 0.0 }, l0 { 0.0 }, l1 { 0.0 }, offset { 0.0 };   // segundos
        std::atomic<bool> loop { false }, fresh { false };   // fresh: recién cargada, parte en su zona más fuerte
    };
    std::array<Slot, kSlots> slots;
    std::atomic<int> sel { 0 };
    juce::CriticalSection metaLock;
    mutable juce::SpinLock trackLock;
    std::vector<std::shared_ptr<dab::Track>> retired;   // trackLock: se liberan fuera del hilo de audio
    juce::AudioFormatManager formats;
    std::atomic<double> hostRate { 0.0 };

    void startLoad (int);
    void swapTrack (int, std::shared_ptr<dab::Track>);
    void timerCallback() override;

    //==== hilo de audio ====
    struct Voice
    {
        std::shared_ptr<dab::Track> t; juce::int64 pos = 0; float g = 0.0f, target = 0.0f;
    };
    Voice cur, old;
    int curSlot = -1;
    float fadeStep = 0.01f, mix = 0.0f, gain = 1.0f, gainTarget = 1.0f, gainCoef = 0.001f;
    bool lastWantB = false, lastMatch = false, matchPending = false;
    std::atomic<double> seekReq { -1.0 };
    std::atomic<bool> rematch { false };
    std::atomic<double> hostSec { 0.0 };
    dab::LiveMeter lmA, lmB;
    std::vector<float> bufB[2];
    std::atomic<float> *pAB, *pMatch, *pTrim;

    void jump (std::shared_ptr<dab::Track>, juce::int64);
    void computeMatch();
    void processAB (juce::AudioBuffer<float>&, bool offline);
    void processSolo (juce::AudioBuffer<float>&, bool offline);
    juce::dsp::LinkwitzRileyFilter<float> xLow, xHigh, xAlign;
    float soloMix = 0.0f, bandGain[3] { 1.0f, 1.0f, 1.0f };
    bool hostWasPlaying = false;
    void renderB (float*, float*, int, bool run);
    static void pushScope (Scope&, const float*, const float*, int);
    static void raise (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); }

    juce::ThreadPool pool { 1 };   // último miembro: se destruye primero
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkReferenceAudioProcessor)
};
