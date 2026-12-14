#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <array>
#include "ConsoleDsp.h"
#include "Fx.h"
#include "Loudness.h"
#include "SharedBus.h"

// Dark Big Six: consola completa estilo SSL Big Six (SuperAnalogue). 4 canales mic/linea (mono) + 4 canales estereo,
// cada uno con EQ de 3 bandas (voicing Dark 4K), compresor Dark VCA (mic), 2 envios ST CUE, fader, mute, bus B y PFL.
// Seccion master: compresor de bus tipo G, ST CUE 1/2, phones 1/2, entradas EXT, monitor (dim/cut/mono) y fader MAIN.
// El audio se rutea dentro de la consola: cada entrada es un bus de entrada del plugin y las salidas son
// Main, Bus B, Cue 1, Cue 2, Monitor, Phones 1 y Phones 2.
class BigSixAudioProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::Timer
{
public:
    static constexpr int kCh = bs::kCh, kMic = bs::kMic;
    enum CP { cGain, cPhase, cHpf, cMono, cPanL, cPanR, cPan, cHpfF, cLpfF, cQ1Lvl, cQ2Lvl,
              cEqIn, cHfG, cHfBell, cMfG, cLfG, cLfBell, cLf200, cCin, cThr, cFast, cLvl, cMute, cBB, cPfl, cCount };
    enum MP { mThr, mAuto, mMake, mIn, mLvl, bbLvl, bbMute, ext1Lvl, ext2Lvl, ext1Main, ext2Main,
              revLen, dlyFb, dlyDiv, monSrc, monLvl, monDim, monDimLvl, monCut, monMono, vcaLvl, mCount };

    BigSixAudioProcessor();
    ~BigSixAudioProcessor() override { stopTimer(); apvts.removeParameterListener ("vca_lvl", this); }

    // VCA general: al moverlo, TODOS los faders de canal se mueven los mismos dB (relativo). Public para pruebas.
    void syncVca();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dark Big Six"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override { syncVca(); }
    float vcaApplied = 0.0f; std::atomic<bool> vcaPending { false }, vcaSuppress { false };

    static juce::String cid (int ch, const char* name) { return "c" + juce::String (ch + 1) + "_" + name; }
    static bool isMic (int ch) { return ch < kMic; }
    // nombres de las pistas que estan enviando audio a esta entrada (0..15 canales, 16/17 EXT)
    juce::String senderNames (int target) const;

    // medidores: pico lineal acumulado desde la ultima lectura de la interfaz
    std::atomic<float> chPeak[kCh][2], mainPeak[2], monPeak[2], busBPeak[2];
    std::atomic<float> chGr[kCh], gGr { 0.0f };
    std::atomic<bool> pflActive { false };
    // loudness del bus Main (LUFS / dBTP); loudReset lo pone en cero la interfaz
    std::atomic<float> lufsM { -200.0f }, lufsS { -200.0f }, lufsI { -200.0f }, tpkMax { -200.0f };
    std::atomic<bool> loudReset { false };
    // goniometro / correlacion de fase del bus Main
    static constexpr int kGonio = 4096;
    float gonio[2][kGonio] {};
    std::atomic<int> gonioPos { 0 };
    std::atomic<float> phaseCorr { 0.0f };
    std::atomic<float> chDyn[kCh][3];

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float cv (int ch, CP p) const { auto* a = cprm[ch][p]; return a != nullptr ? a->load() : 0.0f; }
    float mv (MP p) const { return mprm[p]->load(); }

    double sampleRate = 48000.0;
    int maxBlock = 512;
    std::atomic<float>* cprm[kCh][cCount] {};
    std::atomic<float>* mprm[mCount] {};

    std::array<bs::Strip, kCh> strips;
    bs::VcaComp gcomp;
    // suavizados
    bsfx::PlateReverb reverb;
    bsfx::PingPongDelay delayFx;
    bsl::LoudMeter loud;
    int idleSamp[bs::kCh] {};
    struct GCache { float k = 1.0e9f, g = 1.0f; float get (float db) { if (db != k) { k = db; g = bs::dbToGain (db); } return g; } };
    GCache trimCache[bs::kCh], faderCache[bs::kCh];
    float pcPL[bs::kCh], pcPR[bs::kCh]; float pcAL[bs::kCh] {}, pcAR[bs::kCh] {}, pcBL[bs::kCh] {}, pcBR[bs::kCh] {};
    struct PanInit { PanInit (float* a, float* b) { for (int i = 0; i < bs::kCh; ++i) a[i] = b[i] = 99.0f; } } panInit { pcPL, pcPR };
    int gonioWr = 0;
    double cLR = 0.0, cLL = 0.0, cRR = 0.0;
    d4k::Biquad chHp[kCh], chLp[kCh];
    float lastHp[kCh] {}, lastLp[kCh] {};
    bs::Smooth chGain[kCh], chFader[kCh], chPan[kCh], chQ1[kCh], chQ2[kCh], chPanL[kCh], chPanR[kCh];
    bs::Smooth mMainLvl, mBBLvl, mExt1, mExt2, mMon, mMakeSm, mDim;
    // copia privada de las entradas (las salidas del host se solapan con ellas)
    std::array<juce::AudioBuffer<float>, bs::kIn> inCopy;
    std::array<int, bs::kIn> inChans {};
    int blockTick = 0;
    int recvDelay = 1024;
    std::array<bool, 32> primed {};
    juce::AudioBuffer<float> outScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BigSixAudioProcessor)
};
