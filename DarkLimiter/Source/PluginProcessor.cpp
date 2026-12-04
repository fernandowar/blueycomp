#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout DarkLimiterAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Threshold (entrada): bajarlo sube la ganancia que entra al limitador
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "threshold", 1 }, "Threshold",
        juce::NormalisableRange<float> (-20.0f, 0.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    // Output = nivel de salida (el clipper va fijo a 0 dBFS; esto solo baja el resultado)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ceiling", 1 }, "Output",
        juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "truepeak", 1 }, "True Peak", true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 1 }, "Bypass", false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "unlink", 1 }, "Unlink", false));

    // Dureza del clipper: 1 Suave (rodilla amplia), 2 Medio, 3 Duro (casi recorte recto)
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Modo", juce::StringArray { "1", "2", "3" }, 0));

    return layout;
}

DarkLimiterAudioProcessor::DarkLimiterAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    thresholdParam = apvts.getRawParameterValue ("threshold");
    ceilingParam   = apvts.getRawParameterValue ("ceiling");
    truePeakParam  = apvts.getRawParameterValue ("truepeak");
    bypassParam    = apvts.getRawParameterValue ("bypass");
    unlinkParam    = apvts.getRawParameterValue ("unlink");
    modeParam      = apvts.getRawParameterValue ("mode");
}

bool DarkLimiterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void DarkLimiterAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;

    // v1.6: sin limitador dinámico. El umbral solo sube la ganancia y un clipper suave con sobremuestreo 4x
    // recorta en el techo (output). Latencia fija de 16 muestras.
    clipper.prepare (sr);
    clipper.reset();
    appliedMode = -1;
    applyMode (juce::roundToInt (modeParam->load()));
    lufs.prepare (sr);

    latencySamples = limdsp::SoftClipper4x::kLatency;
    setLatencySamples (latencySamples);

    dryLen = latencySamples + 2;
    for (auto& r : dryRing) r.assign ((size_t) dryLen, 0.0f);
    dryPos = 0;

    inGain.reset (sr, 0.02);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (-thresholdParam->load()));
    ceilGain.reset (sr, 0.02);
    ceilGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (ceilingParam->load()));
    wetMix.reset (sr, 0.02);
    wetMix.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 0.0f : 1.0f);
}

void DarkLimiterAudioProcessor::applyMode (int mode)
{
    mode = juce::jlimit (0, 2, mode);
    if (mode == appliedMode) return;
    appliedMode = mode;
    // Solo cambia la rodilla del clipper (el clipper no toca nada por debajo de ella).
    // Modos 1 y 2: con color analógico (tolerancias L/R). Modo 3: transparente, sin tolerancias ni asimetría.
    clipKnee = mode == 0 ? 0.70f : (mode == 1 ? 0.92f : 0.985f);   // modo 3: rodilla lo más alta posible = no toca nada hasta casi 0 dBFS
    clipper.setClean (mode == 2);
}

int DarkLimiterAudioProcessor::readPeakRecords (PeakRec* dest, int maxCount)
{
    const int n = juce::jmin (maxCount, peakFifo.getNumReady());
    int s1, z1, s2, z2;
    peakFifo.prepareToRead (n, s1, z1, s2, z2);
    for (int i = 0; i < z1; ++i) dest[i] = peakStore[(size_t) (s1 + i)];
    for (int i = 0; i < z2; ++i) dest[z1 + i] = peakStore[(size_t) (s2 + i)];
    peakFifo.finishedRead (z1 + z2);
    return n;
}

void DarkLimiterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    if (numCh == 0 || numSamples == 0) return;

    inGain.setTargetValue (juce::Decibels::decibelsToGain (-thresholdParam->load()));
    ceilGain.setTargetValue (juce::Decibels::decibelsToGain (ceilingParam->load()));
    wetMix.setTargetValue (bypassParam->load() > 0.5f ? 0.0f : 1.0f);
    applyMode (juce::roundToInt (modeParam->load()));

    float* chL = buffer.getWritePointer (0);
    float* chR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    float maxGr = 0.0f, maxPeak = 0.0f;

    for (int start = 0; start < numSamples; start += kChunk)
    {
        const int n = juce::jmin (kChunk, numSamples - start);

        for (int i = 0; i < n; ++i)
        {
            const float g = inGain.getNextValue();
            const float c = ceilGain.getNextValue();
            const float m = wetMix.getNextValue();

            const float dryL = chL[start + i];
            const float dryR = chR != nullptr ? chR[start + i] : dryL;

            const float s[2] = { dryL, dryR };

            // copia seca retrasada por la latencia total
            const int rp = (dryPos + dryLen - latencySamples) % dryLen;
            const float dl = dryRing[0][(size_t) rp];
            const float dr = dryRing[1][(size_t) rp];
            dryRing[0][(size_t) dryPos] = dryL;
            dryRing[1][(size_t) dryPos] = dryR;
            dryPos = (dryPos + 1) % dryLen;

            // ganancia + clipper suave (sin ataque ni release)
            float wl, wr;
            // orden: 1) ganancia limpia (solo multiplicar, como un mixtool)  2) clipper a 0 dBFS  3) output
            clipper.process (s[0] * g, s[1] * g, 1.0f, clipKnee, wl, wr);

            // seguro final: nunca por encima del techo
            wl = juce::jlimit (-1.0f, 1.0f, wl) * c;   // seguro a 0 dBFS a la salida del clipper, luego el output (solo baja)
            wr = juce::jlimit (-1.0f, 1.0f, wr) * c;

            // recorte aproximado para el medidor: cuánto sobraba por encima del techo
            maxGr = juce::jmax (maxGr, juce::Decibels::gainToDecibels (juce::jmax (std::abs (s[0]), std::abs (s[1])) * g, -60.0f));

            const float outL = dl + m * (wl - dl);
            const float outR = dr + m * (wr - dr);
            chL[start + i] = outL;
            if (chR != nullptr) chR[start + i] = outR;

            maxPeak = juce::jmax (maxPeak, std::abs (outL), std::abs (outR));
            lufs.process (outL, outR);

            // registro para el gráfico en tiempo real
            recIn  = juce::jmax (recIn,  juce::jmax (std::abs (s[0]), std::abs (s[1])) * g);
            recOut = juce::jmax (recOut, juce::jmax (std::abs (outL), std::abs (outR)));
            if (++recCount >= recChunk)
            {
                if (peakFifo.getFreeSpace() > 0)
                {
                    int s1, z1, s2, z2;
                    peakFifo.prepareToWrite (1, s1, z1, s2, z2);
                    const float inDb  = juce::Decibels::gainToDecibels (recIn,  -90.0f);
                    const float outDb = juce::Decibels::gainToDecibels (recOut, -90.0f);
                    peakStore[(size_t) s1] = { inDb, outDb, juce::jmax (0.0f, inDb) };
                    peakFifo.finishedWrite (1);
                }
                recCount = 0; recIn = recOut = 0.0f;
            }
        }
    }

    gainReductionDb.store (wetMix.getCurrentValue() > 0.5f ? maxGr : 0.0f);
    outputPeakDb.store (juce::Decibels::gainToDecibels (maxPeak, -100.0f));
    lufsShortTerm.store (lufs.value());
}

juce::AudioProcessorEditor* DarkLimiterAudioProcessor::createEditor()
{
    return new DarkLimiterAudioProcessorEditor (*this);
}

void DarkLimiterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DarkLimiterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DarkLimiterAudioProcessor();
}
