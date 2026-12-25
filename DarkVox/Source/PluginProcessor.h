#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "VoxFx.h"
#include "KeyDetector.h"
#include "Console4K.h"

// Dark Vox: cadena de voz para musica urbana.
// Entrada -> Afinador -> Low Cut -> Saturacion Dark 4K (fija) -> Compresor optico -> Aire -> De-esser -> (+ Delay, + Plate) -> Salida
class DarkVoxAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    DarkVoxAudioProcessor();
    ~DarkVoxAudioProcessor() override { stopTimer(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // el bypass propio mantiene la latencia y evita clics
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dark Vox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    static int scaleMask (int key, int scale);
    static const juce::StringArray& keyNames();
    static const juce::StringArray& scaleNames();

    // para la interfaz
    std::atomic<float> uiIn { -1 }, uiOut { -1 }, uiGr { 0 }, uiEss { 0 }, inPk { 0 }, outPk { 0 };
    std::atomic<bool> keyFromSidechain { false };
    std::atomic<int> foundKey { -1 }; std::atomic<bool> foundMinor { true };
    std::atomic<float> keyConfidence { 0 }, keySeconds { 0 };
    std::atomic<double> uiBpm { 120.0 };
    void runKeyDetection();     // tambien lo llama la prueba sin interfaz

private:
    void timerCallback() override { if (os != nullptr) updateLatency(); runKeyDetection(); }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    enum P { pTune, pLive, pKey, pScale, pAuto, pRetune, pHuman, pComp, pPeak, pGain, pLimit, pAirOn, pAirMid, pAirHigh,
             pDly, pDlyDiv, pDlyFb, pDlyMix, pRev, pRevMix, pOut, pBypass, pLowCut, pDeEss, pCount };
    std::atomic<float>* v[pCount] {};
    void updateLatency();

    double sr = 44100; int maxBlock = 512, osLat = 0; bool wasAuto = false; std::atomic<int> sideHold { 0 };
    vox::Tuner tuner; vox::OptoComp opto; vox::Air air[2]; vox::TopLift top[2]; Console4K console; vox::LowCut lowCut; vox::DeEsser deEss; vox::EchoDelay echo; vox::Plate plate; vox::KeyDetector keyDet;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    std::vector<float> dry[2]; int dryPos = 0; juce::AudioBuffer<float> work;
    juce::SmoothedValue<float> sGain, sAirMid, sAirHigh, sAirGain, sDly, sRev, sDlyIn, sRevIn, sOut, sWet, sComp, sTube;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkVoxAudioProcessor)
};
