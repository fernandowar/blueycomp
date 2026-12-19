#pragma once

#include <juce_dsp/juce_dsp.h>
#include "IronEngine.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "Dark4kDsp.h"

// Dark 4K: canal estilo SSL 4000 E. Filtros + EQ de 4 bandas (Brown/Black) + Dark VCA (compresor con
// saturación y profundidad) + puerta básica + trim de entrada y fader de salida.
// Cada instancia es un "canal" distinto: pequeñas tolerancias analógicas (ganancias, frecuencias,
// umbral, ataque, saturación) derivadas de un número de canal que se guarda con el proyecto.
class Dark4kAudioProcessor : public juce::AudioProcessor,
                             private juce::VST3ClientExtensions
{
public:
    Dark4kAudioProcessor();
    ~Dark4kAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Dark 4K"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // Medidores (pico lineal acumulado desde la última lectura de la interfaz) y GR
    std::atomic<float> inPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> gainReductionDb { 0.0f };   // solo compresor
    std::atomic<float> gateReductionDb { 0.0f };   // solo gate (medidor verde)

    // Número de canal (1..64): define las tolerancias de este "canal de consola"
    int getChannel() const { return channel.load(); }
    // factor (aprox. 0.75..1.25) que el EQ dinamico aplica hoy a la ganancia de cada banda: HF, HMF, LMF, LF
    std::atomic<float> dynScale[4] { 1.0f, 1.0f, 1.0f, 1.0f };
    void rerollChannel();

    // Nombre del canal: el que escribe el usuario en la pantalla (se guarda en la sesion) o, si no hay,
    // el que informa el host (si lo informa)
    juce::String getTrackName() const
    {
        const juce::String own = apvts.state.getProperty ("trackname", "").toString();
        if (own.isNotEmpty()) return own;
        const juce::ScopedLock sl (nameLock);
        return hostName;
    }
    void setCustomName (const juce::String& n) { apvts.state.setProperty ("trackname", n.trim().substring (0, 24), nullptr); }
    void updateTrackProperties (const TrackProperties&) override;
    // Studio One (extension PreSonus "ContextInfo" del VST3): pregunta el nombre del canal al host
    void refreshHostName();
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }

    static constexpr float kAttackMs[3] = { 1.0f, 10.0f, 30.0f };   // rapido / medio / lento

private:
    // --- VST3ClientExtensions ---
    int32_t queryIEditController (const Steinberg::TUID iid, void** obj) override;
    void setIComponentHandler (Steinberg::FUnknown* handler) override;

    // Copia minima de las interfaces COM de PreSonus (mismo layout de vtable) para no depender de los headers del SDK
    struct PslUnknown { virtual int32_t queryInterface (const char* iid, void** obj) = 0; virtual uint32_t addRef() = 0; virtual uint32_t release() = 0; };
    struct PslContextInfoProvider : PslUnknown
    {
        virtual int32_t getContextInfoValue (int32_t& value, const char* id) = 0;
        virtual int32_t getContextInfoString (char16_t* str, int32_t maxCharCount, const char* id) = 0;
    };
    struct PslContextInfoHandler : PslUnknown
    {
        explicit PslContextInfoHandler (Dark4kAudioProcessor& o) : owner (o) {}
        int32_t queryInterface (const char* iid, void** obj) override;
        uint32_t addRef() override { return 1; }
        uint32_t release() override { return 1; }
        virtual void notifyContextInfoChange() { owner.hostNameDirty.store (true); }
        Dark4kAudioProcessor& owner;
    };
    PslContextInfoHandler pslHandler { *this };
    PslContextInfoProvider* pslProvider = nullptr;
    std::atomic<bool> hostNameDirty { true };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setChannel (int ch);
    void updateFilters();

    // Variación de canal
    struct Variation
    {
        float eqGain[4] {}, eqFreq[4] {}, hpf = 1, lpf = 1, thrDb = 0, atk = 1, makeupDb = 0,
              satBias = 0, trimDb = 0, lrGain = 0, outDb = 0,
              ironDrift = 0;
    } var;
    std::atomic<int> channel { 1 };
    mutable juce::CriticalSection nameLock;
    juce::String hostName;
    std::atomic<bool> varDirty { true };

    // Ajustes fijos del VCA (los mismos del Dark VCA)
    // el threshold del panel (+10..-20) actua 12 dB mas abajo: comprime antes
    static constexpr float kThrOffsetDb = 0.0f;   // sin offset: mismo threshold que el Dark VCA
    static constexpr float kRatio = 3.0f, kKneeDb = 3.0f, kSatDrive = 1.25f, kDepth = 0.4f;
    static constexpr float kRelFixedMs = 100.0f, kRelFastMs = 100.0f, kRelSlowMs = 1200.0f, kAtkSlowMs = 300.0f;

    double sampleRate = 44100.0;

    // Filtros y EQ
    d4k::Biquad hpf1, hpf2, lpf, hf, hmf, lmf, lf;
    // EQ dinamico (sutil): cada banda mide su nivel y mueve un poco su ganancia, como en un equipo analogico
    d4k::Biquad dynBp[4];
    float dynEnv[4] {}, dynAtkCoeff = 0.01f, dynRelCoeff = 0.0005f;
    static constexpr float kDynAmount = 0.25f;   // maximo 25 % de cambio sobre la ganancia puesta
    bool hpfOn = false, lpfOn = false, hfOn = false, hmfOn = false, lmfOn = false, lfOn = false;

    // Dinámica
    float relFixedCoeff = 0, relFastCoeff = 0, relSlowCoeff = 0, atkSlowCoeff = 0;
    float envFast = 0, envSlow = 0;
    float dcX[2] {}, dcY[2] {}, dcCoeff = 0.999f;
    float exLp[2] {}, sideLo = 0, sideHi = 0, exCoeff = 0.3f, sideLoCoeff = 0.02f, sideHiCoeff = 0.2f;
    float eqGritLp[2] {};
    // Puerta para baterias (estilo Silencer): umbral + Bleed (platos) + release
    float gateLevel = 0, gateGainDb = 0, gateHold = 0;
    bool gateOpenState = true;
    float gLoEnv = 1.0f, gHiEnv = 1.0f, hiEnvL = 0.0f, hiRefL = 0.0f, redSm = 0.0f, lowEnvB = 0.0f, lowRefB = 0.0f, lowSlowB = 0.0f, tSinceHit = 1.0e6f;
    d4k::Biquad gateHp1, gateHp2, gateLp1, gateLp2, gateDt1, gateDt2;   // separa la banda alta (> 4 kHz): platos / bleed

    juce::SmoothedValue<float> thresholdDb, makeupGain, inGain, outGain, wetMix, gateThrDb, gateRangeDb;
    juce::SmoothedValue<float> eqMix, dynMix, compMix, soloMute;
    // AUTO GAIN del compresor: compensa la reduccion de ganancia MEDIA (constante de ~0.5 s) para que el volumen no baje al comprimir
    juce::SmoothedValue<float> autoMix;
    float agDb = 0.0f, agInMS = 0.0f, agOutMS = 0.0f, agIronIn = 0.0f, agIronOut = 0.0f;
    // COMP PRE-EQ: el compresor va antes del EQ; la conmutacion pasa por un fundido corto para evitar clics
    juce::SmoothedValue<float> swapGain;
    bool compPreApplied = false;
    // Color "detras de camara": transformador de Dark Transformer (4x oversampling) + saturacion Dark VCA
    static constexpr int kIronOrder = 2;
    static constexpr float kIronDriveDb = 3.0f, kIronMix = 0.5f;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    iron::Channel ironCh[2];
    std::array<std::vector<float>, 2> ironDryLine;
    juce::AudioBuffer<float> dryBuf;
    int ironLatency = 0, ironPos = 0, maxBlock = 512;
    // SOLO en sitio: compartido entre todas las instancias del mismo proceso (como el solo de una consola)
    bool soloRegistered = false;

    std::atomic<float>* prm[40] {};
    enum P { pInTrim, pPhase, pLevel, pBypass, pEqIn, pEqBlack, pFiltIn, pHpf, pLpf,
             pHfG, pHfF, pHfBell, pHmfG, pHmfF, pHmfQ, pLmfG, pLmfF, pLmfQ, pLfG, pLfF, pLfBell,
             pDynIn, pThr, pAtk, pRel, pMakeup, pGateThr, pGateRange, pCut, pSolo, pRatio, pGateRel, pCompIn, pGateIn, pAutoGain, pCompPre, pCount };

    static std::atomic<int>& soloCount() { static std::atomic<int> c { 0 }; return c; }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Dark4kAudioProcessor)
};
