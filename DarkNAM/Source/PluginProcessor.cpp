#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "json.hpp"

namespace
{
    constexpr int kLine = 8192;     // retardo máximo de la señal limpia (bypass)
    constexpr juce::int64 kMaxFileBytes = 256LL * 1024 * 1024;

    juce::MemoryBlock pack (const std::string& text)
    {
        juce::MemoryBlock out;
        {
            juce::MemoryOutputStream mem (out, false);
            juce::GZIPCompressorOutputStream zip (mem, 6);
            zip.write (text.data(), text.size());
        }
        return out;
    }

    std::string unpack (const juce::MemoryBlock& packed)
    {
        juce::MemoryInputStream mem (packed, false);
        juce::GZIPDecompressorInputStream zip (mem);
        juce::MemoryOutputStream out;
        out.writeFromInputStream (zip, kMaxFileBytes);
        return { static_cast<const char*> (out.getData()), out.getDataSize() };
    }
}

//==============================================================================
DarkNamAudioProcessor::DarkNamAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DarkNAM", createLayout())
{
    inputParam = apvts.getRawParameterValue ("input");
    outputParam = apvts.getRawParameterValue ("output");
    bypassParam = apvts.getRawParameterValue ("bypass");
    startTimer (500);
}

DarkNamAudioProcessor::~DarkNamAudioProcessor()
{
    stopTimer();
    pool.removeAllJobs (true, 20000);
    cancelPendingUpdate();
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
}

juce::AudioProcessorValueTreeState::ParameterLayout DarkNamAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const NormalisableRange<float> range (-24.0f, 24.0f, 0.1f);
    const auto attr = AudioParameterFloatAttributes().withLabel ("dB")
                          .withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input", range, 0.0f, attr));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", range, 0.0f, attr));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}

bool DarkNamAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

//==============================================================================
std::unique_ptr<NamEngine> DarkNamAudioProcessor::build (const Model* m) const
{
    double r; int b, c;
    {
        const juce::ScopedLock sl (stateLock);
        // Antes de prepareToPlay se arma igual, para validar el archivo
        r = rate > 0.0 ? rate : 48000.0;
        b = blockSize > 0 ? blockSize : 512;
        c = numChans;
    }
    return std::make_unique<NamEngine> (m != nullptr ? &m->json : nullptr, r, b, c);
}

void DarkNamAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int chans = juce::jmax (1, getTotalNumOutputChannels());
    ModelPtr current;
    {
        const juce::ScopedLock sl (stateLock);
        rate = sampleRate;
        blockSize = juce::jmax (1, samplesPerBlock);
        numChans = chans;
        current = model;
        // Lo que quedara en camino se toma ahora: el audio está detenido
        if (auto* p = pending.exchange (nullptr))
            active.reset (p);
        outgoing.reset();
        delete retired.exchange (nullptr);
    }

    if (active != nullptr && active->matches (rate, blockSize, chans))
        active->reset();
    else
    {
        try { active = build (current.get()); }
        catch (const std::exception&) { active = build (nullptr); }
    }

    {
        const juce::ScopedLock sl (stateLock);
        modelInfo = active->info();
    }

    fadeLen = juce::jmax (1, (int) (sampleRate * 0.02));
    fadePos = 0;
    fadeBuffer.setSize (chans, blockSize);
    dryBuffer.setSize (chans, blockSize);
    dryLine.setSize (chans, kLine);
    dryLine.clear();
    linePos = 0;

    inGain.reset (sampleRate, 0.02);
    outGain.reset (sampleRate, 0.02);
    activeAmt.reset (sampleRate, 0.02);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inputParam->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    activeAmt.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 0.0f : 1.0f);
    setLatencySamples (active->latency());
}

void DarkNamAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int chans = juce::jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    if (active == nullptr || total == 0 || chans == 0)
        return;

    inGain.setTargetValue (juce::Decibels::decibelsToGain (inputParam->load()));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    activeAmt.setTargetValue (bypassParam->load() > 0.5f ? 0.0f : 1.0f);

    // ¿Hay un modelo nuevo listo? Entra con un fundido de 20 ms
    if (outgoing == nullptr)
        if (auto* next = pending.exchange (nullptr))
        {
            outgoing = std::move (active);
            active.reset (next);
            fadePos = 0;
        }

    float pkIn = 0.0f, pkOut = 0.0f;
    const int maxChunk = dryBuffer.getNumSamples();

    for (int start = 0; start < total; start += maxChunk)
    {
        const int n = juce::jmin (maxChunk, total - start);
        float* audio[2] = {};
        for (int c = 0; c < chans; ++c)
            audio[c] = buffer.getWritePointer (c, start);

        // Señal limpia alineada con la latencia del modelo
        const int delay = juce::jmin (active->latency(), kLine - 1);
        for (int c = 0; c < chans; ++c)
        {
            auto* line = dryLine.getWritePointer (c);
            auto* dry = dryBuffer.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const int w = (linePos + i) & (kLine - 1);
                line[w] = audio[c][i];
                dry[i] = line[(w - delay) & (kLine - 1)];
            }
        }
        linePos = (linePos + n) & (kLine - 1);

        for (int i = 0; i < n; ++i)
        {
            const float g = inGain.getNextValue();
            for (int c = 0; c < chans; ++c)
            {
                audio[c][i] *= g;
                pkIn = juce::jmax (pkIn, std::abs (audio[c][i]));
            }
        }

        if (outgoing != nullptr)
        {
            float* old[2] = {};
            for (int c = 0; c < chans; ++c)
            {
                old[c] = fadeBuffer.getWritePointer (c);
                juce::FloatVectorOperations::copy (old[c], audio[c], n);
            }
            outgoing->process (old, chans, n);
            active->process (audio, chans, n);
            for (int i = 0; i < n; ++i)
            {
                const float a = juce::jmin (1.0f, (float) (fadePos + i) / (float) fadeLen);
                for (int c = 0; c < chans; ++c)
                    audio[c][i] = old[c][i] + a * (audio[c][i] - old[c][i]);
            }
            fadePos = juce::jmin (fadeLen, fadePos + n);
        }
        else
            active->process (audio, chans, n);

        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.getNextValue(), on = activeAmt.getNextValue();
            for (int c = 0; c < chans; ++c)
            {
                float wet = audio[c][i] * g;
                if (! std::isfinite (wet))
                    wet = 0.0f;
                const float dry = dryBuffer.getSample (c, i);
                audio[c][i] = on >= 1.0f ? wet : (on <= 0.0f ? dry : dry + on * (wet - dry));
                pkOut = juce::jmax (pkOut, std::abs (audio[c][i]));
            }
        }
    }

    // El modelo viejo se borra fuera del hilo de audio
    if (outgoing != nullptr && fadePos >= fadeLen)
    {
        NamEngine* expected = nullptr;
        if (retired.compare_exchange_strong (expected, outgoing.get()))
            outgoing.release();
    }

    auto hold = [] (std::atomic<float>& a, float v) { if (v > a.load()) a.store (v); };
    hold (inPeak, pkIn);
    hold (outPeak, pkOut);
}

//==============================================================================
void DarkNamAudioProcessor::collectGarbage()
{
    delete retired.exchange (nullptr);
}

void DarkNamAudioProcessor::publish (std::unique_ptr<NamEngine> e)
{
    collectGarbage();
    const int latency = e->latency();
    delete pending.exchange (e.release());
    setLatencySamples (latency);
}

void DarkNamAudioProcessor::adopt (ModelPtr m, std::unique_ptr<NamEngine> e)
{
    bool stale;
    {
        const juce::ScopedLock sl (stateLock);
        model = m;
        modelInfo = e->info();
        lastError.clear();
        busy = false;
        stale = rate > 0.0 && ! e->matches (rate, blockSize, numChans);
        if (rate <= 0.0)
            return;                 // prepareToPlay arma el motor definitivo
    }
    if (stale)                      // el host cambió de frecuencia mientras cargaba
    {
        try { e = build (m.get()); } catch (const std::exception&) { return; }
    }
    publish (std::move (e));
}

void DarkNamAudioProcessor::loadFile (const juce::File& file)
{
    int id;
    {
        const juce::ScopedLock sl (stateLock);
        id = ++jobId;
        busy = true;
        lastError.clear();
    }

    pool.addJob ([this, file, id]
    {
        auto r = std::make_unique<Result>();
        r->id = id;
        try
        {
            if (! file.existsAsFile())
                throw std::runtime_error ("no se encuentra el archivo");
            if (file.getSize() > kMaxFileBytes)
                throw std::runtime_error ("el archivo es demasiado grande");
            juce::MemoryBlock raw;
            if (! file.loadFileAsData (raw))
                throw std::runtime_error ("no se pudo leer el archivo");

            auto m = std::make_shared<Model>();
            m->json.assign (static_cast<const char*> (raw.getData()), raw.getSize());
            m->file = file;
            m->name = file.getFileNameWithoutExtension();
            r->engine = build (m.get());
            m->packed = pack (m->json);
            r->model = m;
        }
        catch (const nlohmann::json::exception&) { r->error = juce::String::fromUTF8 ("no es un archivo NAM válido"); }
        catch (const std::exception& e)          { r->error = juce::String::fromUTF8 (e.what()); }

        {
            const juce::ScopedLock sl (stateLock);
            if (id != jobId)
                return;             // ya se pidió otro archivo
            finished = std::move (r);
        }
        triggerAsyncUpdate();
    });
}

void DarkNamAudioProcessor::handleAsyncUpdate()
{
    std::unique_ptr<Result> r;
    {
        const juce::ScopedLock sl (stateLock);
        r = std::move (finished);
        if (r == nullptr || r->id != jobId)
            return;
        if (r->engine == nullptr)   // falló: sigue sonando el que estaba
        {
            lastError = r->error;
            busy = false;
            return;
        }
    }
    adopt (r->model, std::move (r->engine));
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void DarkNamAudioProcessor::unload()
{
    {
        const juce::ScopedLock sl (stateLock);
        ++jobId;
    }
    adopt (nullptr, build (nullptr));
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void DarkNamAudioProcessor::stepFile (int delta)
{
    juce::File current;
    {
        const juce::ScopedLock sl (stateLock);
        if (busy)
            return;
        if (model != nullptr)
            current = model->file;
    }
    if (current == juce::File())
        return;

    auto files = current.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.nam");
    struct Natural
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        { return a.getFileName().compareNatural (b.getFileName()); }
    } natural;
    files.sort (natural);
    if (files.isEmpty())
        return;
    const int i = files.indexOf (current);
    const int next = i < 0 ? 0 : (i + delta + files.size()) % files.size();
    if (files[next] != current)
        loadFile (files[next]);
}

DarkNamAudioProcessor::Status DarkNamAudioProcessor::getStatus() const
{
    const juce::ScopedLock sl (stateLock);
    Status s;
    s.loading = busy;
    s.error = lastError;
    if (model != nullptr)
    {
        s.loaded = true;
        s.name = model->name;
        s.file = model->file;
        auto khz = [] (double r) { return juce::String (r / 1000.0, std::abs (std::fmod (r, 1000.0)) > 0.5 ? 1 : 0) + " kHz"; };
        const auto arch = juce::String (modelInfo.architecture);
        s.info = (arch == "SlimmableContainer" ? juce::String ("NAM A2") : arch) + juce::String::fromUTF8 ("  ·  ") + khz (modelInfo.sampleRate);
        if (modelInfo.resampled && rate > 0.0)
            s.info += juce::String::fromUTF8 ("  ·  adaptado a ") + khz (rate);
    }
    return s;
}

//==============================================================================
void DarkNamAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiSize", uiSize.load(), nullptr);
    ModelPtr m;
    {
        const juce::ScopedLock sl (stateLock);
        m = model;
    }
    if (m != nullptr)
    {
        juce::ValueTree node ("NAM");
        node.setProperty ("name", m->name, nullptr);
        node.setProperty ("path", m->file.getFullPathName(), nullptr);
        node.setProperty ("data", m->packed, nullptr);
        state.appendChild (node, nullptr);
    }
    juce::MemoryOutputStream out (dest, false);
    state.writeToStream (out);
}

void DarkNamAudioProcessor::setStateInformation (const void* data, int size)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) size);
    if (! state.isValid() || ! state.hasType (apvts.state.getType()))
        return;

    const auto node = state.getChildWithName ("NAM");
    if (node.isValid())
        state.removeChild (node, nullptr);
    uiSize = juce::jlimit (0, 2, (int) state.getProperty ("uiSize", 1));
    apvts.replaceState (state);

    {
        const juce::ScopedLock sl (stateLock);
        ++jobId;                    // descarta cualquier carga en curso
        busy = false;
    }

    // Se carga aquí mismo, sin segundo plano: así un bounce no parte sin el modelo
    ModelPtr m;
    std::unique_ptr<NamEngine> e;
    try
    {
        if (auto* packed = node.getProperty ("data").getBinaryData())
        {
            auto fresh = std::make_shared<Model>();
            fresh->packed = *packed;
            fresh->json = unpack (*packed);
            fresh->name = node.getProperty ("name").toString();
            const auto path = node.getProperty ("path").toString();
            if (juce::File::isAbsolutePath (path))
                fresh->file = juce::File (path);
            e = build (fresh.get());
            m = fresh;
        }
    }
    catch (const std::exception&) { m = nullptr; e = nullptr; }

    const bool failed = node.isValid() && m == nullptr;
    if (e == nullptr)
        e = build (nullptr);
    adopt (m, std::move (e));
    if (failed)
    {
        const juce::ScopedLock sl (stateLock);
        lastError = "no se pudo abrir el NAM guardado en el proyecto";
    }
}

juce::AudioProcessorEditor* DarkNamAudioProcessor::createEditor() { return new DarkNamAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DarkNamAudioProcessor(); }
