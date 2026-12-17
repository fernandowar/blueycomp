#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <vector>

// Dark Magic: saturador de cinta digital con un solo ajuste fijo (Input -2.0 / Drive 1.6 / HF 1.0 / Output 1.2 / 15 ips).
// Controles para el usuario: MIX, OUTPUT y BYPASS. Medidores: entrada, nivel de grabacion (drive) y salida.
class DarkMagicAudioProcessor : public juce::AudioProcessor
{
public:
    DarkMagicAudioProcessor();
    ~DarkMagicAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dark Magic"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // valores fijos del ajuste
    static constexpr float kInDb = -2.0f, kDrive = 1.6f, kHf = 1.0f, kOutDb = 1.2f;
    // medidores: picos del bloque (lineal) y nivel de grabacion de la "cinta" (dB, -10..+21)
    std::atomic<float> inPeak[2] { { 0.0f }, { 0.0f } }, outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> recLevelDb { -100.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    double sr = 44100.0;
    juce::dsp::Oversampling<float> os { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    using Filt = juce::dsp::IIR::Filter<float>;
    Filt preEmph[2], deEmph[2], bump[2], hfAdj[2], hfLoss[2], dcBlock[2];
    float env[2] { 0.0f, 0.0f };
    juce::SmoothedValue<float> outG, mix;
    std::vector<float> dry[2]; int dryLen = 1, dryPos = 0;
    std::atomic<float>* pMix = nullptr; std::atomic<float>* pOut = nullptr; std::atomic<float>* pBypass = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkMagicAudioProcessor)
};
