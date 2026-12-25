#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray& DarkVoxAudioProcessor::keyNames()   { static const juce::StringArray s { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return s; }
const juce::StringArray& DarkVoxAudioProcessor::scaleNames() { static const juce::StringArray s { "Minor", "Major", "Harmonic Minor", "Phrygian", "Minor Pentatonic", "Chromatic" }; return s; }

int DarkVoxAudioProcessor::scaleMask (int key, int scale)
{
    static const std::vector<int> steps[6] { { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 11 },
                                             { 0, 1, 3, 5, 7, 8, 10 }, { 0, 3, 5, 7, 10 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } };
    int m = 0; for (int s : steps[juce::jlimit (0, 5, scale)]) m |= 1 << ((s + key) % 12);
    return m;
}

juce::AudioProcessorValueTreeState::ParameterLayout DarkVoxAudioProcessor::layout()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using C = juce::AudioParameterChoice; using A = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    auto sw = [&] (const char* i, const char* n, bool d) { l.add (std::make_unique<B> (id (i), n, d)); };
    auto fl = [&] (const char* i, const char* n, juce::NormalisableRange<float> r, float d, const char* unit, int decs)
    { l.add (std::make_unique<F> (id (i), n, r, d, A().withLabel (unit).withStringFromValueFunction ([decs] (float x, int) { return decs == 0 ? juce::String ((int) std::lround (x)) : juce::String (x, decs); }))); };
    const juce::NormalisableRange<float> pct (0, 100, 1);

    sw ("tune", "Tune On", true); sw ("live", "Live (Low Latency)", false);
    l.add (std::make_unique<C> (id ("key"), "Key", keyNames(), 0));
    l.add (std::make_unique<C> (id ("scale"), "Scale", scaleNames(), 5));      // parte en cromatica hasta detectar la escala
    sw ("autokey", "Auto Key", true);
    juce::NormalisableRange<float> rt (0, 400, 1); rt.setSkewForCentre (50);
    fl ("retune", "Retune Speed", rt, 10, "ms", 0); fl ("human", "Humanize", pct, 30, "%", 0);
    sw ("comp", "Comp On", true); fl ("peak", "Peak Reduction", pct, 0, "", 0); fl ("gain", "Comp Gain", { 0, 24, 0.1f }, 0, "dB", 1); sw ("limit", "Comp Limit", false);
    sw ("airon", "Air On", true); fl ("airmid", "Mid Air", pct, 0, "", 0); fl ("airhigh", "High Air", pct, 0, "", 0);
    sw ("dly", "Delay On", true);
    l.add (std::make_unique<C> (id ("dlydiv"), "Delay Time", juce::StringArray { "1/4", "1/8" }, 0));
    fl ("dlyfb", "Delay Feedback", { 0, 90, 1 }, 30, "%", 0); fl ("dlymix", "Delay Mix", pct, 0, "%", 0);
    sw ("rev", "Plate On", true); fl ("revmix", "Plate Mix", pct, 0, "%", 0);
    {
        juce::NormalisableRange<float> lc (20, 400, 1); lc.setSkewForCentre (110);
        l.add (std::make_unique<F> (id ("lowcut"), "Low Cut", lc, 20, A().withLabel ("Hz").withStringFromValueFunction ([] (float x, int) { return x <= 20.5f ? juce::String ("OFF") : juce::String ((int) std::lround (x)); })));
    }
    fl ("deess", "De-Ess", pct, 0, "", 0);
    fl ("out", "Output", { -24, 12, 0.1f }, 0, "dB", 1); sw ("bypass", "Bypass", false);
    return l;
}

DarkVoxAudioProcessor::DarkVoxAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Beat (Sidechain)", juce::AudioChannelSet::stereo(), false)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", layout())
{
    static const char* ids[pCount] = { "tune", "live", "key", "scale", "autokey", "retune", "human", "comp", "peak", "gain", "limit", "airon", "airmid", "airhigh",
                                       "dly", "dlydiv", "dlyfb", "dlymix", "rev", "revmix", "out", "bypass", "lowcut", "deess" };
    for (int i = 0; i < pCount; ++i) v[i] = apvts.getRawParameterValue (ids[i]);
    startTimerHz (10);
}

bool DarkVoxAudioProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto mono = juce::AudioChannelSet::mono(), st = juce::AudioChannelSet::stereo();
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    if (! (in == mono || in == st) || ! (out == mono || out == st) || (in == st && out == mono)) return false;   // mono -> estereo permitido
    if (b.inputBuses.size() > 1) { const auto s = b.getChannelSet (true, 1); if (! (s.isDisabled() || s == mono || s == st)) return false; }
    return true;
}

void DarkVoxAudioProcessor::updateLatency()
{
    const int l = tuner.latency() + osLat;
    if (l != getLatencySamples()) setLatencySamples (l);
}

void DarkVoxAudioProcessor::prepareToPlay (double s, int block)
{
    sr = s; maxBlock = juce::jmax (1, block);
    tuner.setLive (v[pLive]->load() > 0.5f); tuner.prepare (sr);
    opto.prepare (sr); opto.finishPrepare();
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os->initProcessing ((size_t) maxBlock); osLat = (int) std::lround (os->getLatencyInSamples()) + vox::Air::latencyFor (sr);
    console.prepare (sr, maxBlock); osLat += console.latency(); lowCut.prepare (sr); deEss.prepare (sr);
    for (auto& a : air) a.prepare (sr);
    for (auto& t : top) t.prepare (sr * 2);
    echo.prepare (sr); plate.prepare (sr); plate.setDecayGain (0.748f);        // medido: RT60 = 4.0 s
    keyDet.prepare (sr);
    for (auto& d : dry) d.assign ((size_t) (0.1 * sr) + 64, 0.0f);
    dryPos = 0; work.setSize (4, maxBlock);
    auto on = [this] (P p) { return v[p]->load() > 0.5f ? 1.0f : 0.0f; };
    auto init = [this] (juce::SmoothedValue<float>& x, float val, double t = 0.02) { x.reset (sr, t); x.setCurrentAndTargetValue (val); };
    init (sGain, vox::dbToLin (v[pGain]->load())); init (sAirMid, 0); init (sAirHigh, 0); init (sAirGain, 1); init (sDly, 0); init (sRev, 0); init (sDlyIn, on (pDly)); init (sRevIn, on (pRev));
    init (sOut, vox::dbToLin (v[pOut]->load())); init (sWet, 1 - on (pBypass)); init (sComp, on (pComp)); init (sTube, on (pComp));
    updateLatency();
}

void DarkVoxAudioProcessor::reset() { tuner.reset(); console.reset(); lowCut.reset(); deEss.reset(); opto.reset(); for (auto& a : air) a.reset(); echo.reset(); plate.reset(); if (os) os->reset(); for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f); }

void DarkVoxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int total = buffer.getNumSamples(); if (total == 0 || os == nullptr) return;
    auto in = getBusBuffer (buffer, true, 0); auto out = getBusBuffer (buffer, false, 0);
    const int nIn = juce::jmin (2, in.getNumChannels()), nOut = juce::jmin (2, out.getNumChannels()); if (nIn == 0 || nOut == 0) return;

    // --- deteccion de escala: usa el beat del sidechain si llega senal; si no, la propia voz ---
    if (v[pAuto]->load() > 0.5f)
    {
        bool side = false;
        if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            if (sc.getNumChannels() > 0)
            {
                if (sc.getMagnitude (0, total) > 0.0005f) sideHold.store ((int) (sr * 4)); else sideHold.store (juce::jmax (0, sideHold.load() - total));
                if (sideHold.load() > 0) { side = true; keyDet.push (sc.getReadPointer (0), sc.getNumChannels() > 1 ? sc.getReadPointer (1) : nullptr, total); }
            }
        }
        if (side != keyFromSidechain.load()) { keyFromSidechain.store (side); keyDet.setVoiceMode (! side); keyDet.restart(); }
        const float sung = tuner.detectedMidi();
        if (! side && sung > 0) keyDet.pushNote (sung, (float) (total / sr));
    }

    // --- parametros ---
    tuner.setLive (v[pLive]->load() > 0.5f);
    tuner.setEnabled (v[pTune]->load() > 0.5f);
    tuner.setScaleMask (scaleMask ((int) v[pKey]->load(), (int) v[pScale]->load()));
    tuner.setRetune (v[pRetune]->load()); tuner.setHumanize (v[pHuman]->load() * 0.01f);
    opto.set (v[pPeak]->load(), v[pLimit]->load() > 0.5f);
    const bool compOn = v[pComp]->load() > 0.5f;
    sComp.setTargetValue (compOn ? 1.0f : 0.0f); sGain.setTargetValue (vox::dbToLin (v[pGain]->load()));
    const auto as = v[pAirOn]->load() > 0.5f ? vox::Air::settings (v[pAirMid]->load(), v[pAirHigh]->load()) : vox::Air::Settings();
    for (auto& a : air) a.setHighKnob (v[pAirHigh]->load());
    sAirMid.setTargetValue (as.mid); sAirHigh.setTargetValue (as.high); sAirGain.setTargetValue (as.gain);
    auto send = [] (float p) { p *= 0.01f; return p * p; };
    sDly.setTargetValue (send (v[pDlyMix]->load())); sRev.setTargetValue (send (v[pRevMix]->load()) * 1.6f);
    sDlyIn.setTargetValue (v[pDly]->load() > 0.5f ? 1.0f : 0.0f); sRevIn.setTargetValue (v[pRev]->load() > 0.5f ? 1.0f : 0.0f);   // al apagar, la cola termina sola
    sOut.setTargetValue (vox::dbToLin (v[pOut]->load())); sWet.setTargetValue (v[pBypass]->load() > 0.5f ? 0.0f : 1.0f);
    double bpm = 120.0; if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) if (*b > 1.0) bpm = *b;
    uiBpm.store (bpm);
    echo.setTime (60.0 / bpm * ((int) v[pDlyDiv]->load() == 0 ? 1.0 : 0.5)); echo.setFeedback (v[pDlyFb]->load() * 0.01f);

    lowCut.set (v[pLowCut]->load()); deEss.set (v[pDeEss]->load());

    float pi = 0, po = 0, grMax = 0, esMax = 0;
    const int lat = tuner.latency() + osLat, dl = (int) dry[0].size();
    for (int st = 0; st < total; st += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - st);
        float* w[2] = { work.getWritePointer (0), work.getWritePointer (1) }; float* dd[2] = { work.getWritePointer (2), work.getWritePointer (3) };
        for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::copy (w[c], in.getReadPointer (juce::jmin (c, nIn - 1), st), n);
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) { if (! std::isfinite (w[c][i])) w[c][i] = 0; dry[c][(size_t) dryPos] = w[c][i]; dd[c][i] = dry[c][(size_t) ((dryPos + dl - lat) % dl)]; pi = juce::jmax (pi, std::abs (w[c][i])); }
            dryPos = (dryPos + 1) % dl;
        }
        // 1) afinador
        tuner.process (w[0], nIn > 1 ? w[1] : nullptr, n);
        // 1b) filtro de graves y saturacion del Dark 4K (siempre activa)
        lowCut.process (w, nIn, n); console.process (w, nIn, n);
        if (nIn == 1) juce::FloatVectorOperations::copy (w[1], w[0], n);
        // 2) compresor optico: reduccion a frecuencia base
        for (int i = 0; i < n; ++i)
        {
            const float m = sComp.getNextValue(), g = opto.process (w[0][i], w[1][i]), k = 1.0f + m * (g * sGain.getNextValue() - 1.0f);
            grMax = juce::jmax (grMax, opto.gr * m); w[0][i] *= k; w[1][i] *= k;
        }
        // 3) valvulas a 2x
        {
            juce::dsp::AudioBlock<float> bl (w, 2, (size_t) n); auto up = os->processSamplesUp (bl);
            sTube.setTargetValue (compOn ? 1.0f : 0.0f);
            float* u0 = up.getChannelPointer (0); float* u1 = up.getChannelPointer (1);
            for (int i = 0; i < n; ++i)
            {
                const float t = sTube.getNextValue();
                for (int k = 0; k < 2; ++k)
                    for (int c = 0; c < 2; ++c)
                    {
                        float& x = (c == 0 ? u0 : u1)[2 * i + k];
                        x += t * (vox::tube (top[c].b.process (x)) - x);
                    }
            }
            os->processSamplesDown (bl);
        }
        // 4) aire, de-esser, delay y plate en paralelo, salida y bypass
        for (int i = 0; i < n; ++i)
        {
            const float dI = sDlyIn.getNextValue(), rI = sRevIn.getNextValue(), dM = sDly.getNextValue(), rM = sRev.getNextValue(), o = sOut.getNextValue(), wet = sWet.getNextValue();
            const vox::Air::Settings aset { sAirMid.getNextValue(), sAirHigh.getNextValue(), sAirGain.getNextValue() };
            for (int c = 0; c < 2; ++c) w[c][i] = air[c].process (w[c][i], aset);
            deEss.process (w[0][i], w[1][i]); esMax = juce::jmax (esMax, deEss.gr);
            const float ein[2] = { w[0][i] * dI, w[1][i] * dI }; float e[2], r0, r1;
            echo.process (ein, e); plate.process (w[0][i] * rI, w[1][i] * rI, r0, r1);
            const float y[2] = { (w[0][i] + dM * e[0] + rM * r0) * o, (w[1][i] + dM * e[1] + rM * r1) * o };
            if (nOut == 1) { const float s = dd[0][i] + wet * (0.5f * (y[0] + y[1]) - dd[0][i]); out.setSample (0, st + i, s); po = juce::jmax (po, std::abs (s)); }
            else for (int c = 0; c < 2; ++c) { const float s = dd[c][i] + wet * (y[c] - dd[c][i]); out.setSample (c, st + i, s); po = juce::jmax (po, std::abs (s)); }
        }
    }
    uiIn.store (tuner.detectedMidi()); uiOut.store (tuner.targetNote()); uiGr.store (juce::jmax (grMax, uiGr.load() * 0.8f));
    uiEss.store (juce::jmax (esMax, uiEss.load() * 0.8f));
    inPk.store (juce::jmax (pi, inPk.load())); outPk.store (juce::jmax (po, outPk.load()));
}

// Hilo de mensajes: con AUTO encendido escucha, va aplicando la mejor escala y, cuando esta seguro, la fija y se apaga.
void DarkVoxAudioProcessor::runKeyDetection()
{
    const bool on = v[pAuto]->load() > 0.5f;
    if (on && ! wasAuto) { keyDet.restart(); foundKey.store (-1); }
    wasAuto = on;
    if (! on) return;
    const auto r = keyDet.update();
    keyConfidence.store (r.confidence); keySeconds.store (r.seconds);
    if (r.key < 0) return;
    foundKey.store (r.key); foundMinor.store (r.minor);
    auto set = [this] (const char* id, float val) { auto* p = apvts.getParameter (id); const float n = p->convertTo0to1 (val); if (std::abs (n - p->getValue()) > 1e-4f) p->setValueNotifyingHost (n); };
    if (r.seconds > 3.0f && r.confidence > 0.35f) { set ("key", (float) r.key); set ("scale", r.minor ? 0.0f : 1.0f); }
    if (r.seconds > 12.0f && r.confidence > 0.55f) set ("autokey", 0.0f);
}

void DarkVoxAudioProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
void DarkVoxAudioProcessor::setStateInformation (const void* d, int n) { if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*x)); }
juce::AudioProcessorEditor* DarkVoxAudioProcessor::createEditor() { return new DarkVoxAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DarkVoxAudioProcessor(); }
