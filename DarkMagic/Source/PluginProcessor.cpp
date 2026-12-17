#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout DarkMagicAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return { p.begin(), p.end() };
}

DarkMagicAudioProcessor::DarkMagicAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pMix = apvts.getRawParameterValue ("mix"); pOut = apvts.getRawParameterValue ("out"); pBypass = apvts.getRawParameterValue ("bypass");
}

bool DarkMagicAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == l.getMainOutputChannelSet() && (l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono());
}

void DarkMagicAudioProcessor::prepareToPlay (double rate, int block)
{
    sr = rate;
    using C = juce::dsp::IIR::Coefficients<float>;
    juce::dsp::ProcessSpec spec { rate, (juce::uint32) block, 1 };
    const float emphGain = juce::Decibels::decibelsToGain (6.0f * (0.5f + 0.5f * juce::jmin (1.0f, kDrive / 4.0f)));   // pre-enfasis 15 ips
    const float nyq = (float) rate * 0.45f;
    for (int c = 0; c < 2; ++c)
    {
        preEmph[c].coefficients = C::makeHighShelf (rate, 3200.0, 0.6, emphGain);
        deEmph[c].coefficients = C::makeHighShelf (rate, 3200.0, 0.6, 1.0f / emphGain);
        bump[c].coefficients = C::makePeakFilter (rate, 82.0, 0.85, juce::Decibels::decibelsToGain (1.0f + 0.15f * kDrive));   // head bump
        hfAdj[c].coefficients = C::makeHighShelf (rate, 5000.0, 0.55, juce::Decibels::decibelsToGain (kHf * 3.2f));             // HF-ADJUST 1.0
        hfLoss[c].coefficients = C::makeLowPass (rate, (double) juce::jmin (17500.0f, nyq), 0.6);
        dcBlock[c].coefficients = C::makeHighPass (rate, 6.0, 0.7071);
        for (auto* f : { &preEmph[c], &deEmph[c], &bump[c], &hfAdj[c], &hfLoss[c], &dcBlock[c] }) { f->prepare (spec); f->reset(); }
        env[c] = 0.0f;
    }
    os.initProcessing ((size_t) block); os.reset();
    const int lat = (int) std::ceil (os.getLatencyInSamples());
    setLatencySamples (lat);
    dryLen = lat + 1; dryPos = 0;
    for (auto& d : dry) d.assign ((size_t) dryLen, 0.0f);
    outG.reset (rate, 0.03); mix.reset (rate, 0.02);
    outG.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((float) *pOut + kOutDb));
    mix.setCurrentAndTargetValue (*pBypass > 0.5f ? 0.0f : *pMix * 0.01f);
}

void DarkMagicAudioProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
    outG.setTargetValue (juce::Decibels::decibelsToGain ((float) *pOut + kOutDb));
    mix.setTargetValue (*pBypass > 0.5f ? 0.0f : *pMix * 0.01f);
    const float inG = juce::Decibels::decibelsToGain (kInDb);

    // copia seca retrasada por la latencia (para MIX y BYPASS alineados y sin saltos)
    std::vector<float> dryOut[2]; for (auto& v : dryOut) v.resize ((size_t) n);
    float pkIn[2] { 0, 0 };
    for (int c = 0; c < nch; ++c)
    {
        auto* x = buf.getWritePointer (c); int pos = dryPos;
        for (int i = 0; i < n; ++i) { pkIn[c] = juce::jmax (pkIn[c], std::abs (x[i] * inG)); dryOut[c][(size_t) i] = dry[c][(size_t) pos]; dry[c][(size_t) pos] = x[i]; if (++pos >= dryLen) pos = 0; }
    }
    dryPos = (dryPos + n) % dryLen;

    for (int c = 0; c < nch; ++c) { auto* x = buf.getWritePointer (c); for (int i = 0; i < n; ++i) x[i] = preEmph[c].processSample (x[i] * inG); }

    // compresion de cinta + saturacion asimetrica a 4x
    juce::dsp::AudioBlock<float> blk (buf.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
    auto up = os.processSamplesUp (blk);
    const int un = (int) up.getNumSamples();
    const float osr = (float) sr * 4.0f;
    const float atk = std::exp (-1.0f / (0.0008f * osr)), rel = std::exp (-1.0f / (0.11f * osr));
    const float k = 1.0f + kDrive * 0.85f, bias = 0.035f + 0.012f * kDrive, tb = std::tanh (bias);
    const float comp = 0.07f * kDrive, satScale = 1.0f / (k * (1.0f - tb * tb));
    for (int c = 0; c < nch; ++c)
    {
        auto* x = up.getChannelPointer ((size_t) c); float e = env[c];
        for (int i = 0; i < un; ++i)
        {
            const float a = std::abs (x[i]);
            e = a > e ? atk * e + (1.0f - atk) * a : rel * e + (1.0f - rel) * a;
            const float v = x[i] / (1.0f + comp * e * 2.0f);
            x[i] = (std::tanh (k * v + bias) - tb) * satScale;
        }
        env[c] = e;
    }
    os.processSamplesDown (blk);

    float pkOut[2] { 0, 0 };
    for (int i = 0; i < n; ++i)
    {
        const float g = outG.getNextValue(), m = mix.getNextValue();
        for (int c = 0; c < nch; ++c)
        {
            auto* x = buf.getWritePointer (c);
            const float y = dcBlock[c].processSample (hfLoss[c].processSample (hfAdj[c].processSample (bump[c].processSample (deEmph[c].processSample (x[i]))))) * g;
            const float d = dryOut[c][(size_t) i];
            const float o = m * y + (1.0f - m) * d;
            x[i] = o; pkOut[c] = juce::jmax (pkOut[c], std::abs (o));
        }
    }
    for (int c = 0; c < nch; ++c) { inPeak[c].store (pkIn[c]); outPeak[c].store (pkOut[c]); }
    // nivel de grabacion de la cinta: pico de entrada (tras INPUT GAIN) + DRIVE + 7 dB (0 de drive = +7 dB de nivel de grabacion)
    recLevelDb.store (juce::Decibels::gainToDecibels (juce::jmax (pkIn[0], pkIn[nch - 1]), -100.0f) + kDrive + 7.0f);
}

juce::AudioProcessorEditor* DarkMagicAudioProcessor::createEditor() { return new DarkMagicAudioProcessorEditor (*this); }
void DarkMagicAudioProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d); }
void DarkMagicAudioProcessor::setStateInformation (const void* data, int size)
{ if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml)); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DarkMagicAudioProcessor(); }
