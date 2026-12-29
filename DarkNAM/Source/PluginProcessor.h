#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "NamEngine.h"

//==============================================================================
// Dark NAM: carga un archivo .nam y lo pone en el canal. INPUT decide cuánto se
// empuja el equipo capturado y OUTPUT el volumen final. A 0 / 0 la salida es
// exactamente la del modelo.
//
// El archivo se guarda dentro del proyecto: si se mueve o se borra del disco,
// la sesión abre y suena igual.
//==============================================================================
class DarkNamAudioProcessor : public juce::AudioProcessor,
                              private juce::AsyncUpdater,
                              private juce::Timer
{
public:
    DarkNamAudioProcessor();
    ~DarkNamAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Dark NAM"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    void loadFile (const juce::File&);      // en segundo plano, sin cortar el audio
    void stepFile (int delta);              // anterior / siguiente de la carpeta
    void unload();

    struct Status
    {
        juce::String name, info, error;
        juce::File file;
        bool loaded = false, loading = false;
    };
    Status getStatus() const;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };
    std::atomic<int> uiSize { 1 };          // 0 = S, 1 = M, 2 = L

private:
    struct Model                            // un .nam leído del disco o del proyecto
    {
        std::string json;
        juce::MemoryBlock packed;           // el mismo json en gzip, para el proyecto
        juce::String name;
        juce::File file;
    };
    using ModelPtr = std::shared_ptr<const Model>;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::unique_ptr<NamEngine> build (const Model*) const;
    void publish (std::unique_ptr<NamEngine>);
    void adopt (ModelPtr, std::unique_ptr<NamEngine>);
    void collectGarbage();
    void handleAsyncUpdate() override;
    void timerCallback() override { collectGarbage(); }

    // --- estado fuera del audio (protegido por stateLock)
    juce::CriticalSection stateLock;
    ModelPtr model;
    NamEngine::Info modelInfo;
    juce::String lastError;
    int jobId = 0;
    bool busy = false;
    double rate = 0.0;
    int blockSize = 0, numChans = 2;

    struct Result { int id = 0; ModelPtr model; std::unique_ptr<NamEngine> engine; juce::String error; };
    std::unique_ptr<Result> finished;

    // --- traspaso sin bloqueos entre hilos
    std::atomic<NamEngine*> pending { nullptr }, retired { nullptr };

    // --- solo hilo de audio
    std::unique_ptr<NamEngine> active, outgoing;
    int fadePos = 0, fadeLen = 1;
    juce::AudioBuffer<float> fadeBuffer, dryBuffer, dryLine;
    int linePos = 0;
    juce::SmoothedValue<float> inGain, outGain, activeAmt;

    std::atomic<float>* inputParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;

    juce::ThreadPool pool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkNamAudioProcessor)
};
