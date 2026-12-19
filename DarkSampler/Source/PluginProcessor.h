#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <array>
#include "SamplerEngine.h"
#include "DrumCloner.h"

class DarkSamplerAudioProcessor : public juce::AudioProcessor
{
public:
    DarkSamplerAudioProcessor();
    ~DarkSamplerAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Dark Sampler"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- parámetros ----
    static juce::String pid (int pad, const char* name) { return "p" + juce::String (pad) + "_" + name; }
    juce::AudioProcessorValueTreeState apvts;
    dsmp::PadSettings getPadSettings (int pad) const;

    // ---- samples ----
    bool loadSampleFromFile (int pad, const juce::File& f);
    void setSample (int pad, std::shared_ptr<dsmp::Sample> s);
    void clearSample (int pad);
    std::shared_ptr<const dsmp::Sample> getSample (int pad) const;
    void loadFactoryKit();   // 16 one-shots sintetizados originales (boom bap)
    bool exportSample (int pad, const juce::File& dest, bool printWithSound);
    int exportAllSamples (const juce::File& folder);   // guarda los 16 pads (WAV 24 bit) en una carpeta

    // ---- pasar al sample anterior / siguiente de la carpeta (orden natural de nombres) ----
    bool stepSample (int pad, int dir);
    bool hasFolderFile (int pad) const;

    // ---- Drum Clone: saca las baterias de una cancion ----
    void startClone (const juce::File& song);
    void rerunClone();                                       // misma cancion, con los ajustes actuales
    bool isCloneBusy() const { return cloneBusy.load(); }
    float getCloneProgress() const { return cloneProgress.load(); }
    juce::String getCloneStage() const { const juce::SpinLock::ScopedLockType sl (cloneLock); return cloneStage; }
    std::shared_ptr<const dclone::Result> getCloneResult() const { const juce::SpinLock::ScopedLockType sl (cloneLock); return cloneResult; }
    int getPadFamily (int pad) const { return padFam[(size_t) pad].load(); }   // -1 = sin familia
    std::atomic<int> cloneIsolate { 1 };                     // 0 off, 1 suave, 2 fuerte
    std::atomic<int> uiSize { -1 };                          // -1 = automatico segun pantalla, 0 S, 1 M, 2 L
    std::atomic<bool> autoPlayStep { true };

    // ---- preview / disparo desde la interfaz (seguro entre hilos) ----
    void triggerPad (int pad, float velocity);
    void stopAll();
    bool isPadPlaying (int pad) const { return padPlaying[(size_t) pad].load(); }

    std::atomic<int> selectedPad { 0 };
    std::atomic<int> sampleVersion { 0 };   // sube cada vez que cambia algún sample (la GUI redibuja)

private:
    struct CloneWorker;
    std::unique_ptr<CloneWorker> cloneWorker;
    mutable juce::SpinLock cloneLock;
    std::shared_ptr<dclone::Result> cloneResult;
    juce::String cloneStage, cloneFile;
    std::atomic<bool> cloneBusy { false };
    std::atomic<float> cloneProgress { 0.0f };
    std::array<std::atomic<int>, dsmp::kPads> padFam;
    void applyCloneResult (const std::shared_ptr<dclone::Result>&);

    struct Event { int type = 0; int pad = 0; float vel = 1.0f; };   // 0 = disparar, 1 = parar todo
    juce::AbstractFifo fifo { 256 };
    std::array<Event, 256> fifoStore {};

    mutable juce::SpinLock sampleLock;
    std::array<std::shared_ptr<dsmp::Sample>, dsmp::kPads> samples;

    std::array<dsmp::Voice, dsmp::kPads> voices;
    std::array<dsmp::PadSettings, dsmp::kPads> blockSettings;
    std::array<std::atomic<bool>, dsmp::kPads> padPlaying;
    double sr = 44100.0;

    void startVoice (int pad, float vel);
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkSamplerAudioProcessor)
};
