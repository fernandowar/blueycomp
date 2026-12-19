#include "PluginProcessor.h"
#include <cstring>
#include "PluginEditor.h"

constexpr float Dark4kAudioProcessor::kAttackMs[3];

namespace
{
    // Perilla Q estilo SSL: 3 (angosto) a la izquierda ... 0.5 (ancho) a la derecha, repartidos en 5 puntos equidistantes
    juce::NormalisableRange<float> qRange()
    {
        static const float pos[5] { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }, val[5] { 3.0f, 2.0f, 1.5f, 1.0f, 0.5f };
        return juce::NormalisableRange<float> (
            0.5f, 3.0f,
            [] (float, float, float p) { p = juce::jlimit (0.0f, 1.0f, p); for (int i = 0; i < 4; ++i) if (p <= pos[i + 1]) return val[i] + (val[i + 1] - val[i]) * (p - pos[i]) / (pos[i + 1] - pos[i]); return val[4]; },
            [] (float, float, float v) { v = juce::jlimit (0.5f, 3.0f, v); for (int i = 0; i < 4; ++i) if (v >= val[i + 1]) return pos[i] + (pos[i + 1] - pos[i]) * (v - val[i]) / (val[i + 1] - val[i]); return 1.0f; },
            [] (float, float, float v) { return juce::jlimit (0.5f, 3.0f, std::round (v * 100.0f) / 100.0f); });
    }
    // Rango por tramos: las marcas del panel quedan equidistantes (como el SSL)
    juce::NormalisableRange<float> stopRange (std::vector<float> s, float snapTo = 1.0f)
    {
        const int n = (int) s.size() - 1;
        const float lo = s.front(), hi = s.back();
        return juce::NormalisableRange<float> (
            lo, hi,
            [s, n] (float, float, float pr) { pr = juce::jlimit (0.0f, 1.0f, pr) * (float) n; const int i = juce::jmin (n - 1, (int) pr); return s[(size_t) i] + (pr - (float) i) * (s[(size_t) i + 1] - s[(size_t) i]); },
            [s, n, lo, hi] (float, float, float v) { v = juce::jlimit (lo, hi, v); int i = 0; while (i < n - 1 && v > s[(size_t) i + 1]) ++i; return ((float) i + (v - s[(size_t) i]) / (s[(size_t) i + 1] - s[(size_t) i])) / (float) n; },
            [lo, hi, snapTo] (float, float, float v) { return juce::jlimit (lo, hi, std::round (v / snapTo) * snapTo); });
    }
    // Rango logarítmico para frecuencias
    juce::NormalisableRange<float> logRange (float lo, float hi, float step = 0.0f)
    {
        juce::NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout Dark4kAudioProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using C = juce::AudioParameterChoice;
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    auto db = [&] (const char* id, const char* name, float lo, float hi, float def)
    { l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.1f), def, Attr().withLabel ("dB"))); };
    auto hz = [&] (const char* id, const char* name, float lo, float hi, float def)
    { l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, logRange (lo, hi, 1.0f), def, Attr().withLabel ("Hz").withStringFromValueFunction ([] (float x, int) { return juce::String ((int) std::lround (x)); }))); };
    auto hzs = [&] (const char* id, const char* name, std::vector<float> stops, float def, bool outAtEnd = false)
    {
        const float lo = stops.front(), hi = stops.back();
        l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, stopRange (std::vector<float> (stops)), def,
            Attr().withLabel ("Hz").withStringFromValueFunction ([outAtEnd, lo, hi] (float x, int)
            {
                // en la posicion OUT el filtro esta apagado
                if (outAtEnd && ((lo < 100.0f && x <= lo + 0.5f) || (lo > 100.0f && x >= hi - 0.5f))) return juce::String ("OUT");
                return juce::String ((int) std::lround (x));
            })));
    };
    auto sw = [&] (const char* id, const char* name, bool def)
    { l.add (std::make_unique<B> (juce::ParameterID { id, 1 }, name, def)); };

    db ("intrim", "Input Trim", -20.0f, 20.0f, 0.0f);
    sw ("phase", "Phase", false);

    // Fader de salida: -80 (-inf) a +12 dB. Marcas equidistantes como en la referencia:
    // 12, 6, 0, -5, -10, -20, -30, -40, -50, -inf
    {
        static const float kStops[10] = { -80.0f, -50.0f, -40.0f, -30.0f, -20.0f, -10.0f, -5.0f, 0.0f, 6.0f, 12.0f };
        auto from01 = [] (float, float, float p)
        {
            p = juce::jlimit (0.0f, 1.0f, p) * 9.0f;
            const int i = juce::jmin (8, (int) p);
            return kStops[i] + (p - (float) i) * (kStops[i + 1] - kStops[i]);
        };
        auto to01 = [] (float, float, float v)
        {
            v = juce::jlimit (-80.0f, 12.0f, v);
            int i = 0;
            while (i < 8 && v > kStops[i + 1]) ++i;
            return ((float) i + (v - kStops[i]) / (kStops[i + 1] - kStops[i])) / 9.0f;
        };
        auto snap = [] (float, float, float v) { return std::round (v * 10.0f) / 10.0f; };
        juce::NormalisableRange<float> r (-80.0f, 12.0f, from01, to01, snap);
        l.add (std::make_unique<F> (juce::ParameterID { "level", 1 }, "Fader", r, 0.0f, Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int)
        { return x <= -79.5f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e")) : juce::String ((int) std::lround (x)); })));
    }
    sw ("bypass", "Bypass", false);
    sw ("cut", "Cut", false);
    sw ("solo", "Solo", false);

    sw ("eqin", "EQ In", true);
    sw ("eqblack", "EQ Black", false);
    sw ("filtin", "Filters In", false);
    hzs ("hpf", "High Pass", { 16, 20, 70, 120, 200, 300, 350 }, 16.0f, true);
    hzs ("lpf", "Low Pass", { 3000, 3500, 4000, 5000, 8000, 12000, 22000 }, 22000.0f, true);

    db ("hfg", "HF Gain", -15.0f, 15.0f, 0.0f);
    hzs ("hff", "HF Freq", { 1500, 2000, 5000, 8000, 10000, 14000, 16000 }, 8000.0f);
    sw ("hfbell", "HF Bell", false);
    db ("hmfg", "HMF Gain", -15.0f, 15.0f, 0.0f);
    hzs ("hmff", "HMF Freq", { 600, 800, 1500, 3000, 4500, 6000, 7000 }, 3000.0f);
    l.add (std::make_unique<F> (juce::ParameterID { "hmfq", 1 }, "HMF Q", qRange(), 1.5f, Attr().withStringFromValueFunction ([] (float x, int) { return juce::String (x, 1); })));
    db ("lmfg", "LMF Gain", -15.0f, 15.0f, 0.0f);
    hzs ("lmff", "LMF Freq", { 200, 300, 800, 1000, 1500, 2000, 2500 }, 800.0f);
    l.add (std::make_unique<F> (juce::ParameterID { "lmfq", 1 }, "LMF Q", qRange(), 1.5f, Attr().withStringFromValueFunction ([] (float x, int) { return juce::String (x, 1); })));
    db ("lfg", "LF Gain", -15.0f, 15.0f, 0.0f);
    hzs ("lff", "LF Freq", { 30, 50, 100, 200, 300, 400, 450 }, 100.0f);
    sw ("lfbell", "LF Bell", false);

    sw ("dynin", "Dyn In", true);
    sw ("compin", "Comp In", true);
    sw ("gatein", "Gate In", false);
    sw ("autogain", "Comp Auto Gain", false);
    sw ("comppre", "Comp Before EQ", false);

    // Threshold estilo SSL: la perilla va de +10 dB (izquierda) a -20 dB (derecha), con rango extendido a -30
    juce::NormalisableRange<float> thr (
        -30.0f, 10.0f,
        [] (float s, float e, float pr) { return e - pr * (e - s); },
        [] (float s, float e, float v) { return (e - v) / (e - s); },
        [] (float s, float e, float v) { return juce::jlimit (s, e, std::round (v)); });
    l.add (std::make_unique<F> (juce::ParameterID { "threshold", 1 }, "Threshold", thr, 10.0f,
                                Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return juce::String ((int) std::lround (x)); })));
    l.add (std::make_unique<C> (juce::ParameterID { "attack", 1 }, "Attack",
                                juce::StringArray { "1 ms (fast)", "10 ms (mid)", "30 ms (slow)" }, 2));
    l.add (std::make_unique<F> (juce::ParameterID { "release", 1 }, "Release", stopRange ({ 0.1f, 0.2f, 0.4f, 0.8f, 1.2f }, 0.01f), 0.1f,
                                Attr().withLabel ("s").withStringFromValueFunction ([] (float x, int) { return juce::String (x, 2); })));
    {
        // Ratio SSL: 1, 2, 3, 5, 8, 20, inf (marcas equidistantes)
        static const float kR[7] = { 1.0f, 2.0f, 3.0f, 5.0f, 8.0f, 20.0f, 100.0f };
        juce::NormalisableRange<float> r (1.0f, 100.0f,
            [] (float, float, float pr) { pr = juce::jlimit (0.0f, 1.0f, pr) * 6.0f; const int i = juce::jmin (5, (int) pr); return kR[i] + (pr - (float) i) * (kR[i + 1] - kR[i]); },
            [] (float, float, float v) { v = juce::jlimit (1.0f, 100.0f, v); int i = 0; while (i < 5 && v > kR[i + 1]) ++i; return ((float) i + (v - kR[i]) / (kR[i + 1] - kR[i])) / 6.0f; },
            [] (float, float, float v) { return juce::jlimit (1.0f, 100.0f, std::round (v * 10.0f) / 10.0f); });
        l.add (std::make_unique<F> (juce::ParameterID { "ratio", 1 }, "Ratio", r, 3.0f,
                                    Attr().withStringFromValueFunction ([] (float x, int) { return x >= 50.0f ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e")) : juce::String (x, 1) + ":1"; })));
    }
    db ("makeup", "Makeup", 0.0f, 15.0f, 0.0f);
    l.add (std::make_unique<F> (juce::ParameterID { "gatethr", 1 }, "Gate Threshold", juce::NormalisableRange<float> (-70.0f, 0.0f, 1.0f), -70.0f,
                                Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return x <= -69.5f ? juce::String ("OFF") : juce::String ((int) std::lround (x)); })));
    l.add (std::make_unique<F> (juce::ParameterID { "gaterange", 1 }, "Bleed", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f,
                                Attr().withLabel ("%").withStringFromValueFunction ([] (float x, int) { return juce::String ((int) std::lround (x)); })));
    l.add (std::make_unique<F> (juce::ParameterID { "gaterel", 1 }, "Gate Release", stopRange ({ 0.1f, 0.2f, 0.4f, 1.0f, 2.0f, 4.0f }, 0.01f), 0.2f,
                                Attr().withLabel ("s").withStringFromValueFunction ([] (float x, int) { return juce::String (x, 2); })));
    return l;
}

Dark4kAudioProcessor::Dark4kAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    const char* ids[pCount] = { "intrim", "phase", "level", "bypass", "eqin", "eqblack", "filtin", "hpf", "lpf",
                                "hfg", "hff", "hfbell", "hmfg", "hmff", "hmfq", "lmfg", "lmff", "lmfq", "lfg", "lff", "lfbell",
                                "dynin", "threshold", "attack", "release", "makeup", "gatethr", "gaterange", "cut", "solo", "ratio", "gaterel", "compin", "gatein", "autogain", "comppre" };
    for (int i = 0; i < pCount; ++i) prm[i] = apvts.getRawParameterValue (ids[i]);

    // Cada instancia nueva nace como un canal distinto de la consola
    setChannel (1 + juce::Random::getSystemRandom().nextInt (64));
}

void Dark4kAudioProcessor::updateTrackProperties (const TrackProperties& props)
{
    const juce::ScopedLock sl (nameLock);
    hostName = props.name.has_value() ? *props.name : juce::String();
}

namespace
{
    // UIDs de PreSonus (DECLARE_CLASS_IID) en el orden de bytes que usa VST3 (COM en Windows, big-endian en el resto)
    struct Tuid { char b[16]; };
    constexpr Tuid makeTuid (uint32_t l1, uint32_t l2, uint32_t l3, uint32_t l4)
    {
       #if JUCE_WINDOWS
        return { { (char) (l1 & 0xff), (char) ((l1 >> 8) & 0xff), (char) ((l1 >> 16) & 0xff), (char) ((l1 >> 24) & 0xff),
                   (char) ((l2 >> 16) & 0xff), (char) ((l2 >> 24) & 0xff), (char) (l2 & 0xff), (char) ((l2 >> 8) & 0xff),
                   (char) ((l3 >> 24) & 0xff), (char) ((l3 >> 16) & 0xff), (char) ((l3 >> 8) & 0xff), (char) (l3 & 0xff),
                   (char) ((l4 >> 24) & 0xff), (char) ((l4 >> 16) & 0xff), (char) ((l4 >> 8) & 0xff), (char) (l4 & 0xff) } };
       #else
        return { { (char) ((l1 >> 24) & 0xff), (char) ((l1 >> 16) & 0xff), (char) ((l1 >> 8) & 0xff), (char) (l1 & 0xff),
                   (char) ((l2 >> 24) & 0xff), (char) ((l2 >> 16) & 0xff), (char) ((l2 >> 8) & 0xff), (char) (l2 & 0xff),
                   (char) ((l3 >> 24) & 0xff), (char) ((l3 >> 16) & 0xff), (char) ((l3 >> 8) & 0xff), (char) (l3 & 0xff),
                   (char) ((l4 >> 24) & 0xff), (char) ((l4 >> 16) & 0xff), (char) ((l4 >> 8) & 0xff), (char) (l4 & 0xff) } };
       #endif
    }
    constexpr Tuid kIdProvider = makeTuid (0x483e61ea, 0x17994494, 0x8199a35a, 0xebb35e3c);   // IContextInfoProvider
    constexpr Tuid kIdHandler  = makeTuid (0xc3b17bc0, 0x2c174494, 0x80293402, 0xfbc4bbf8);   // IContextInfoHandler
    constexpr Tuid kIdUnknown  = makeTuid (0x00000000, 0x00000000, 0xC0000000, 0x00000046);   // FUnknown
    bool sameId (const char* a, const Tuid& t) { return std::memcmp (a, t.b, 16) == 0; }
}

int32_t Dark4kAudioProcessor::PslContextInfoHandler::queryInterface (const char* iid, void** obj)
{
    if (sameId (iid, kIdHandler) || sameId (iid, kIdUnknown)) { *obj = this; return 0; }   // kResultOk
    *obj = nullptr;
    return -1;
}

int32_t Dark4kAudioProcessor::queryIEditController (const Steinberg::TUID iid, void** obj)
{
    if (sameId (reinterpret_cast<const char*> (iid), kIdHandler)) { *obj = static_cast<PslUnknown*> (&pslHandler); return 0; }
    *obj = nullptr;
    return -1;
}

void Dark4kAudioProcessor::setIComponentHandler (Steinberg::FUnknown* handler)
{
    if (pslProvider != nullptr) { pslProvider->release(); pslProvider = nullptr; }
    if (handler == nullptr) return;
    void* p = nullptr;
    if (reinterpret_cast<PslUnknown*> (handler)->queryInterface (kIdProvider.b, &p) == 0 && p != nullptr)
    {
        pslProvider = static_cast<PslContextInfoProvider*> (p);
        hostNameDirty.store (true);
    }
}

void Dark4kAudioProcessor::refreshHostName()
{
    if (pslProvider == nullptr) return;
    char16_t buf[128] = {};
    if (pslProvider->getContextInfoString (buf, 127, "name") != 0) return;
    juce::String n (juce::CharPointer_UTF16 (reinterpret_cast<const juce::CharPointer_UTF16::CharType*> (buf)));
    const juce::ScopedLock sl (nameLock);
    hostName = n.trim();
}

Dark4kAudioProcessor::~Dark4kAudioProcessor()
{
    if (pslProvider != nullptr) { pslProvider->release(); pslProvider = nullptr; }
    if (soloRegistered) soloCount().fetch_sub (1);
}

void Dark4kAudioProcessor::setChannel (int ch)
{
    ch = juce::jlimit (1, 64, ch);
    channel.store (ch);
    apvts.state.setProperty ("channel", ch, nullptr);

    // Tolerancias del canal (pequeñas, como componentes reales de una consola)
    juce::Random r ((juce::int64) ch * 7919 + 13);
    auto u = [&r] (float amt) { return (r.nextFloat() * 2.0f - 1.0f) * amt; };
    for (int i = 0; i < 4; ++i) { var.eqGain[i] = u (0.20f); var.eqFreq[i] = 1.0f + u (0.025f); }
    var.hpf = 1.0f + u (0.035f);
    var.lpf = 1.0f + u (0.035f);
    var.thrDb = u (0.5f);
    var.atk = 1.0f + u (0.08f);
    var.makeupDb = u (0.15f);
    var.satBias = u (0.003f);
    var.trimDb = u (0.12f);
    var.lrGain = u (0.004f);
    var.outDb = u (0.1f);
    var.ironDrift = u (1.0f);
    varDirty.store (true);
}

void Dark4kAudioProcessor::rerollChannel()
{
    int n;
    do { n = 1 + juce::Random::getSystemRandom().nextInt (64); } while (n == channel.load());
    setChannel (n);
}

bool Dark4kAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void Dark4kAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    const auto coeffFor = [sr] (float ms) { return 1.0f - std::exp (-1.0f / (0.001f * ms * (float) sr)); };
    relFixedCoeff = coeffFor (kRelFixedMs);
    relFastCoeff  = coeffFor (kRelFastMs);
    relSlowCoeff  = coeffFor (kRelSlowMs);
    atkSlowCoeff  = coeffFor (kAtkSlowMs);
    envFast = envSlow = 0.0f;
    for (auto& x : dynEnv) x = 0.0f;
    for (auto& b : dynBp) b.reset();
    dynAtkCoeff = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));
    dynRelCoeff = 1.0f - std::exp (-1.0f / (0.20f * (float) sr));
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f;
    dcCoeff = 1.0f - juce::MathConstants<float>::twoPi * 15.0f / (float) sr;

    const auto onePole = [sr] (float f) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * f / (float) sr); };
    exCoeff = onePole (2500.0f);
    sideLoCoeff = onePole (150.0f);
    sideHiCoeff = onePole (1500.0f);
    exLp[0] = exLp[1] = sideLo = sideHi = 0.0f;
    gateLevel = 0.0f; gateGainDb = 0.0f; gateHold = 0.0f;
    gateOpenState = true; gLoEnv = gHiEnv = 1.0f; hiEnvL = hiRefL = redSm = lowEnvB = lowRefB = lowSlowB = 0.0f; tSinceHit = 1.0e6f;
    gateHp1.highPass (sr, 4000.0, 0.7071); gateHp2.highPass (sr, 4000.0, 0.7071);
    gateLp1.lowPass2 (sr, 4000.0, 0.7071); gateLp2.lowPass2 (sr, 4000.0, 0.7071);
    gateDt1.lowPass2 (sr, 1500.0, 0.7071); gateDt2.lowPass2 (sr, 1500.0, 0.7071);
    gateHp1.reset(); gateHp2.reset(); gateLp1.reset(); gateLp2.reset(); gateDt1.reset(); gateDt2.reset();
    for (auto* b : { &hpf1, &hpf2, &lpf, &hf, &hmf, &lmf, &lf }) b->reset();

    const double ramp = 0.02;
    thresholdDb.reset (sr, ramp);  thresholdDb.setCurrentAndTargetValue (prm[pThr]->load());
    makeupGain.reset (sr, 0.03);   makeupGain.setCurrentAndTargetValue (1.0f);
    inGain.reset (sr, ramp);       inGain.setCurrentAndTargetValue (1.0f);
    outGain.reset (sr, ramp);      outGain.setCurrentAndTargetValue (1.0f);
    wetMix.reset (sr, ramp);       wetMix.setCurrentAndTargetValue (prm[pBypass]->load() > 0.5f ? 0.0f : 1.0f);
    gateThrDb.reset (sr, ramp);    gateThrDb.setCurrentAndTargetValue (prm[pGateThr]->load());
    gateRangeDb.reset (sr, ramp);  gateRangeDb.setCurrentAndTargetValue (prm[pGateRange]->load());
    eqMix.reset (sr, 0.01);        eqMix.setCurrentAndTargetValue (prm[pEqIn]->load() > 0.5f ? 1.0f : 0.0f);
    dynMix.reset (sr, 0.01);       dynMix.setCurrentAndTargetValue (prm[pDynIn]->load() > 0.5f ? 1.0f : 0.0f);
    compMix.reset (sr, 0.01);      compMix.setCurrentAndTargetValue (prm[pCompIn]->load() > 0.5f ? 1.0f : 0.0f);
    autoMix.reset (sr, 0.03);      autoMix.setCurrentAndTargetValue (prm[pAutoGain]->load() > 0.5f ? 1.0f : 0.0f);
    swapGain.reset (sr, 0.006);    swapGain.setCurrentAndTargetValue (1.0f);
    compPreApplied = prm[pCompPre]->load() > 0.5f;  agDb = 0.0f; agInMS = agOutMS = agIronIn = agIronOut = 0.0f;
    soloMute.reset (sr, 0.02);     soloMute.setCurrentAndTargetValue (1.0f);

    // Transformador "detras de camara" (mismo motor de Dark Transformer)
    maxBlock = juce::jmax (1, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        2, kIronOrder, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing ((size_t) maxBlock);
    ironLatency = (int) std::lround (oversampling->getLatencyInSamples());
    setLatencySamples (ironLatency);
    const double osRate = sr * (double) (1 << kIronOrder);
    for (int ch = 0; ch < 2; ++ch) { ironCh[ch].prepare (sr, osRate, ch); ironDryLine[(size_t) ch].assign ((size_t) ironLatency + 1, 0.0f); }
    ironPos = 0;
    dryBuf.setSize (2, maxBlock, false, true, false);
    varDirty.store (true);
}

void Dark4kAudioProcessor::updateFilters()
{
    const double sr = sampleRate;
    const Variation v = var;
    d4k::EqVoicing vo;
    vo.black = true; // solo EQ Black

    // Filtros (18 dB/oct pasa-altos, 12 dB/oct pasa-bajos). Fuera de rango = apagados.
    const float hpfHz = prm[pHpf]->load() * v.hpf;
    hpfOn = prm[pHpf]->load() > 16.5f;
    if (hpfOn) { hpf1.highPass1 (sr, hpfHz); hpf2.highPass2 (sr, hpfHz, 1.0); }
    const float lpfHz = prm[pLpf]->load() * v.lpf;
    lpfOn = prm[pLpf]->load() < 21900.0f;
    if (lpfOn) lpf.lowPass2 (sr, lpfHz, 0.707);

    // EQ dinamico: nivel de cada banda -> factor sobre la ganancia (sube la ganancia suave con poco nivel, la relaja con mucho)
    float dsc[4];
    const float gSet[4] = { prm[pHfG]->load(), prm[pHmfG]->load(), prm[pLmfG]->load(), prm[pLfG]->load() };
    for (int b = 0; b < 4; ++b)
    {
        const float lvDb = juce::Decibels::gainToDecibels (dynEnv[b], -120.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, (lvDb + 38.0f) / 24.0f);
        dsc[b] = gSet[b] > 0.0f ? 1.0f - kDynAmount * norm : 1.0f + kDynAmount * norm;   // boost se relaja / corte se profundiza
        dynScale[b].store (dsc[b]);
    }
    const float gHf = prm[pHfG]->load() * dsc[0] + (prm[pHfG]->load() != 0.0f ? v.eqGain[0] : 0.0f);
    const float gHm = prm[pHmfG]->load() * dsc[1] + (prm[pHmfG]->load() != 0.0f ? v.eqGain[1] : 0.0f);
    const float gLm = prm[pLmfG]->load() * dsc[2] + (prm[pLmfG]->load() != 0.0f ? v.eqGain[2] : 0.0f);
    float gLf = prm[pLfG]->load() * dsc[3] + (prm[pLfG]->load() != 0.0f ? v.eqGain[3] : 0.0f);
    // detectores (pasa-banda en la frecuencia de cada banda)
    dynBp[0].bandPass (sr, prm[pHfF]->load() * v.eqFreq[0], 0.7);
    dynBp[1].bandPass (sr, d4k::EqVoicing::hmfFreq (prm[pHmfF]->load() * v.eqFreq[1]), 1.0);
    dynBp[2].bandPass (sr, d4k::EqVoicing::lmfFreq (prm[pLmfF]->load() * v.eqFreq[2]), 1.0);
    dynBp[3].bandPass (sr, prm[pLfF]->load() * v.eqFreq[3], 0.7);

    hfOn = std::abs (prm[pHfG]->load()) > 0.05f;
    hmfOn = std::abs (prm[pHmfG]->load()) > 0.05f;
    lmfOn = std::abs (prm[pLmfG]->load()) > 0.05f;
    lfOn = std::abs (prm[pLfG]->load()) > 0.05f;

    if (hfOn)
    {
        const double f = prm[pHfF]->load() * v.eqFreq[0];
        if (prm[pHfBell]->load() > 0.5f) hf.peak (sr, f, vo.bellGain (gHf), vo.bellQFixed());
        else                              hf.highShelf (sr, vo.hfShelfFreq (f), vo.shelfGain (gHf), vo.shelfQHf (gHf));
    }
    if (hmfOn) { const double q = prm[pHmfQ]->load(); hmf.peak (sr, vo.hmfFreq (prm[pHmfF]->load() * v.eqFreq[1]), vo.midGain (gHm, q), vo.bellQ (q)); }
    if (lmfOn) { const double q = prm[pLmfQ]->load(); lmf.peak (sr, vo.lmfFreq (prm[pLmfF]->load() * v.eqFreq[2]), vo.midGain (gLm, q), vo.bellQ (q, true)); }
    if (lfOn)
    {
        const double f = prm[pLfF]->load() * v.eqFreq[3];
        if (prm[pLfBell]->load() > 0.5f) lf.peak (sr, f, vo.bellGain (gLf), vo.bellQFixed());
        else                              lf.lowShelf (sr, vo.lfShelfFreq (f), vo.shelfGain (gLf), vo.shelfQLf());
    }
}

void Dark4kAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    if (numCh == 0 || numSamples == 0) return;

    updateFilters();
    varDirty.store (false);
    const Variation v = var;

    // ---- Transformador "detras de camara" (motor de Dark Transformer, 4x) ----
    // Deja en buffer la senal con color y en dryBuf la senal original alineada (misma latencia)
    if (dryBuf.getNumSamples() < numSamples) dryBuf.setSize (2, numSamples, false, false, true);
    if (oversampling != nullptr)
    {
        const float g = juce::Decibels::decibelsToGain (kIronDriveDb), invG = 1.0f / g;
        const int lineLen = ironLatency + 1;
        for (int start = 0; start < numSamples; start += maxBlock)
        {
            const int n = juce::jmin (maxBlock, numSamples - start);
            float* io[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (numCh > 1 ? 1 : 0, start) };
            float* dr[2] = { dryBuf.getWritePointer (0, start), dryBuf.getWritePointer (1, start) };
            const int pos0 = ironPos;
            // 1) guardar seco (con retardo), drive y corte de graves del trafo de entrada
            for (int i = 0; i < n; ++i)
            {
                const int lp = (pos0 + i) % lineLen, rp = (lp + 1) % lineLen;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    auto& line = ironDryLine[(size_t) ch];
                    line[(size_t) lp] = io[ch][i];
                    dr[ch][i] = line[(size_t) rp];
                    io[ch][i] = ironCh[ch].processPre (io[ch][i] * g);
                }
            }
            // 2) nucleo y etapas a 4x
            {
                juce::dsp::AudioBlock<float> block (io, (size_t) numCh, (size_t) n);
                auto up = oversampling->processSamplesUp (block);
                for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
                {
                    auto* d = up.getChannelPointer (ch);
                    for (size_t i = 0; i < up.getNumSamples(); ++i) d[i] = ironCh[ch].processOversampled (d[i]);
                }
                oversampling->processSamplesDown (block);
            }
            // 3) curva de profundidad, compensacion de ganancia y mezcla alineada
            for (int i = 0; i < n; ++i)
                for (int ch = 0; ch < numCh; ++ch)
                {
                    float w = ironCh[ch].processPost (io[ch][i]) * invG;
                    w = std::isfinite (w) ? w : 0.0f;
                    io[ch][i] = dr[ch][i] + kIronMix * (w - dr[ch][i]);
                }
            ironPos = (pos0 + n) % lineLen;
        }
    }
    else
        for (int ch = 0; ch < numCh; ++ch) dryBuf.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    const int atkIdx = juce::jlimit (0, 2, (int) std::round (prm[pAtk]->load()));
    const float relCoeff = 1.0f - std::exp (-1.0f / (juce::jmax (0.05f, prm[pRel]->load()) * (float) sampleRate));
    const float attackCoeff = 1.0f - std::exp (-1.0f / (0.001f * kAttackMs[atkIdx] * (float) sampleRate));
    const bool filtersOn = prm[pFiltIn]->load() > 0.5f;
    const bool black = true; // solo EQ Black
    const bool soloOn = prm[pSolo]->load() > 0.5f;
    if (soloOn != soloRegistered)
    {
        soloRegistered = soloOn;
        if (soloOn) soloCount().fetch_add (1); else soloCount().fetch_sub (1);
    }
    // solo en sitio: si hay un solo activo y este canal no lo tiene, se silencia
    soloMute.setTargetValue ((soloCount().load() > 0 && ! soloOn) ? 0.0f : 1.0f);
    const bool gateOn = prm[pGateIn]->load() > 0.5f;
    const float phaseSign = prm[pPhase]->load() > 0.5f ? -1.0f : 1.0f;

    inGain.setTargetValue (juce::Decibels::decibelsToGain (prm[pInTrim]->load() + v.trimDb));
    const float lvl = prm[pLevel]->load();
    outGain.setTargetValue ((lvl <= -79.5f || prm[pCut]->load() > 0.5f) ? 0.0f : juce::Decibels::decibelsToGain (lvl + v.outDb));
    thresholdDb.setTargetValue (prm[pThr]->load() - kThrOffsetDb);
    makeupGain.setTargetValue (juce::Decibels::decibelsToGain (prm[pMakeup]->load()));
    wetMix.setTargetValue (prm[pBypass]->load() > 0.5f ? 0.0f : 1.0f);
    gateThrDb.setTargetValue (prm[pGateThr]->load());
    gateRangeDb.setTargetValue (prm[pGateRange]->load());
    eqMix.setTargetValue (prm[pEqIn]->load() > 0.5f ? 1.0f : 0.0f);
    dynMix.setTargetValue (prm[pDynIn]->load() > 0.5f ? 1.0f : 0.0f);
    compMix.setTargetValue (prm[pCompIn]->load() > 0.5f ? 1.0f : 0.0f);
    autoMix.setTargetValue (prm[pAutoGain]->load() > 0.5f ? 1.0f : 0.0f);

    const float slope = 1.0f - 1.0f / juce::jmax (1.0f, prm[pRatio]->load());
    const float srF = (float) sampleRate;
    const auto coefMs = [srF] (float sec) { return 1.0f - std::exp (-1.0f / (sec * srF)); };
    const float bleedBlk = juce::jlimit (0.0f, 1.0f, prm[pGateRange]->load() * 0.01f);
    const float gateRelSec = juce::jmax (0.05f, prm[pGateRel]->load());
    const float gateAtk = coefMs (0.0002f);
    const float gateRel = coefMs (gateRelSec);
    const float gateRelHi = coefMs (juce::jmax (0.03f, gateRelSec * (1.0f - 0.85f * bleedBlk)));   // los platos se cierran mas rapido
    const float hiAtk = coefMs (0.001f), hiRelC = coefMs (0.040f), redAtk = coefMs (0.005f), redRel = coefMs (0.060f);
    const float hiRefDecay = std::exp (-1.0f / (0.300f * srF));
    const float lowAtk = coefMs (0.0003f), lowRelC = coefMs (0.012f), lowRefDecay = std::exp (-1.0f / (0.350f * srF));
    const float redClose = coefMs (0.003f), redOpen = coefMs (0.0004f), lowSlowC = coefMs (0.040f);
    float gateGrPk = 0.0f;
    const float lvlDecay = std::exp (-1.0f / (0.005f * (float) sampleRate));
    const float agCoef = coefMs (0.3f), agGainCoef = coefMs (0.12f);
    const bool wantPre = prm[pCompPre]->load() > 0.5f;
    if (wantPre != compPreApplied) swapGain.setTargetValue (0.0f);   // fundido corto antes de cambiar el orden
    const float holdSamples = 0.02f * (float) sampleRate;

    float peakGr = 0.0f, inPk[2] { 0, 0 }, outPk[2] { 0, 0 };
    float* data[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };

    for (int i = 0; i < numSamples; ++i)
    {
        if (i > 0 && (i & 63) == 0) updateFilters();   // el EQ dinamico se actualiza cada 64 muestras
        const float thr = thresholdDb.getNextValue();
        const float mk = makeupGain.getNextValue();
        const float ig = inGain.getNextValue();
        const float og = outGain.getNextValue();
        const float m = wetMix.getNextValue();
        const float gThr = gateThrDb.getNextValue();
        const float gRng = gateRangeDb.getNextValue();
        const float eqM = eqMix.getNextValue();
        const float dynM = dynMix.getNextValue();
        const float cM = compMix.getNextValue();
        const float sMute = soloMute.getNextValue();
        const float agM = autoMix.getNextValue();
        const float swG = swapGain.getNextValue();
        if (compPreApplied != wantPre && swG <= 0.0005f) { compPreApplied = wantPre; swapGain.setTargetValue (1.0f); }

        float dry[2] { 0, 0 }, w[2] { 0, 0 };
        for (int ch = 0; ch < numCh; ++ch)
        {
            dry[ch] = dryBuf.getReadPointer (ch)[i];
            w[ch] = data[ch][i] * ig * phaseSign;
            inPk[ch] = juce::jmax (inPk[ch], std::abs (w[ch]));
        }
        {   // AUTO: cuanto cambia el color Iron el nivel (entrada original vs. despues del Iron), para devolverlo al nivel del input
            float a = 0.0f, b = 0.0f;
            for (int ch = 0; ch < numCh; ++ch) { a += dry[ch] * dry[ch]; b += data[ch][i] * data[ch][i]; }
            agIronIn += agCoef * (a - agIronIn); agIronOut += agCoef * (b - agIronOut);
        }

        // ---- Puerta (primera en la cadena: antes de filtros, EQ y compresor) ----
        if (dynM > 0.0f)
        {
            float dyn[2] { w[0], w[1] };

            // Puerta para baterias (estilo Silencer): THRESHOLD, BLEED y RELEASE.
            // La banda alta (> 4 kHz: platos) se procesa aparte; el detector de la puerta solo escucha la banda baja.
            float hiS[2] { 0.0f, 0.0f }, loS[2] { 0.0f, 0.0f };
            float pk = 0.0f, hiPk = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
            {
                hiS[ch] = gateHp2.process (ch, gateHp1.process (ch, dyn[ch]));
                loS[ch] = gateLp2.process (ch, gateLp1.process (ch, dyn[ch]));      // Linkwitz-Riley 4: sin fuga de agudos en la banda baja
                pk = juce::jmax (pk, std::abs (gateDt2.process (ch, gateDt1.process (ch, dyn[ch]))));   // detector: solo cuerpo (< 1.5 kHz), ignora platos
                hiPk = juce::jmax (hiPk, std::abs (hiS[ch]));
            }
            gateLevel = juce::jmax (pk, gateLevel * lvlDecay);
            const bool gateActive = gateOn || gLoEnv < 0.9995f || gHiEnv < 0.9995f || redSm > 0.02f;
            if (gateActive)
            {
                // ---- puerta ----
                const float lvDb = juce::Decibels::gainToDecibels (gateLevel, -120.0f);
                if (lvDb > gThr) gateOpenState = true; else if (lvDb < gThr - 3.0f) gateOpenState = false;   // histeresis 3 dB
                if (gateOpenState) gateHold = holdSamples; else if (gateHold > 0.0f) gateHold -= 1.0f;
                const bool keep = ! gateOn || gThr <= -69.5f || gateOpenState || gateHold > 0.0f;
                const float tgt = keep ? 1.0f : 0.0f;
                gLoEnv += (tgt > gLoEnv ? gateAtk : gateRel)   * (tgt - gLoEnv);
                gHiEnv += (tgt > gHiEnv ? gateAtk : gateRelHi) * (tgt - gHiEnv);

                // ---- BLEED: multibanda solo en agudos (como el Dynamics del Saturn 2) ----
                // (a) los agudos solo "viven" mientras el cuerpo del golpe (banda baja) sigue sonando:
                //     cuando el cuerpo cae por debajo de su pico reciente, los agudos se cierran
                //     -> platos que suenan entre golpes y colas largas se apagan, el ataque pasa entero.
                // (b) compresion/expansion descendente propia de la banda alta contra su pico reciente.
                lowEnvB += (pk > lowEnvB ? lowAtk : lowRelC) * (pk - lowEnvB);
                lowRefB = juce::jmax (lowEnvB, lowRefB * lowRefDecay);
                const bool onset = lowEnvB > 2.5f * lowSlowB && lowEnvB > 0.25f * lowRefB;           // golpe nuevo: la envolvente salta frente a su promedio lento
                lowSlowB += lowSlowC * (lowEnvB - lowSlowB);
                hiEnvL += (hiPk > hiEnvL ? hiAtk : hiRelC) * (hiPk - hiEnvL);
                hiRefL = juce::jmax (hiEnvL, hiRefL * hiRefDecay);

                float redTarget = 0.0f;
                tSinceHit += 1.0f;
                const float bleed = juce::jlimit (0.0f, 1.0f, gRng * 0.01f);
                if (gateOn && bleed > 0.001f)
                {
                    const float refFloor = juce::Decibels::decibelsToGain (gThr > -69.5f ? gThr : -40.0f);
                    const float refEff = juce::jmax (lowRefB, refFloor);
                    const float dropLow = juce::Decibels::gainToDecibels (refEff, -120.0f) - juce::Decibels::gainToDecibels (juce::jmax (lowEnvB, 1.0e-6f), -120.0f);
                    const float red1 = bleed * 45.0f * juce::jlimit (0.0f, 1.0f, (dropLow - 0.7f) / 4.5f);
                    const float dropHi = juce::Decibels::gainToDecibels (juce::jmax (hiRefL, 1.0e-6f), -120.0f) - juce::Decibels::gainToDecibels (juce::jmax (hiEnvL, 1.0e-6f), -120.0f);
                    const float red2 = juce::jmin (30.0f, bleed * 1.2f * juce::jmax (0.0f, dropHi - 2.0f));
                    // (c) ventana de transiente: los agudos del golpe pasan solo unos ms (mas corta con mas Bleed);
                    //     pasada la ventana se cierran aunque siga el cuerpo -> el sustain de los platos se corta casi de inmediato.
                    const float holdHf = (0.012f + 0.050f * (1.0f - bleed)) * srF;
                    const float red3 = bleed * 45.0f * juce::jlimit (0.0f, 1.0f, (tSinceHit - holdHf) / (0.008f * srF));
                    redTarget = juce::jmin (45.0f, juce::jmax (red1, juce::jmax (red2, red3)));
                    if (onset && lowEnvB > refFloor) { redSm = 0.0f; tSinceHit = 0.0f; }   // inicio de un golpe: agudos abiertos al instante
                }
                redSm += (redTarget > redSm ? redClose : redOpen) * (redTarget - redSm);

                constexpr float floorG = 0.004f;   // -48 dB con la puerta cerrada
                const float gLo = floorG + (1.0f - floorG) * gLoEnv;
                if (gateOn) gateGrPk = juce::jmax (gateGrPk, juce::jmax (0.6f * redSm, -juce::Decibels::gainToDecibels (gLo, -60.0f)));   // lo que la puerta quita (dB), para el medidor
                const float gHi = (floorG + (1.0f - floorG) * gHiEnv) * juce::Decibels::decibelsToGain (-redSm);
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const float o = loS[ch] * gLo + hiS[ch] * gHi;
                    dyn[ch] = o;
                }
            }

            for (int ch = 0; ch < numCh; ++ch)
                w[ch] = w[ch] + dynM * (dyn[ch] - w[ch]);
        }

        // ---- Filtros (siempre al inicio de la cadena, despues de la puerta) ----
        const auto filterStage = [&]
        {
            for (int ch = 0; ch < numCh; ++ch)
            {
                float x = w[ch];
                if (filtersOn)
                {
                    if (hpfOn) x = hpf2.process (ch, hpf1.process (ch, x));
                    if (lpfOn) x = lpf.process (ch, x);
                }
                w[ch] = x;
            }
        };
        // ---- EQ ----
        const auto eqStage = [&]
        {
            float preEq[2] { 0, 0 };
            for (int ch = 0; ch < numCh; ++ch)
            {
                float x = w[ch];
                preEq[ch] = x;
                if (eqM > 0.0f)
                {
                    float y = x;
                    if (lfOn)  y = lf.process (ch, y);
                    if (lmfOn) y = lmf.process (ch, y);
                    if (hmfOn) y = hmf.process (ch, y);
                    if (hfOn)  y = hf.process (ch, y);
                    // Brown: un poco de "grit" (tanh muy suave) en el EQ; Black más limpio
                    if (! black)
                    {
                        const float k = 0.35f;
                        y = std::tanh (k * y) / k;
                    }
                    x = x + eqM * (y - x);
                }
                w[ch] = x;
            }

            // nivel por banda (detector del EQ dinamico)
            {
                const float mono = numCh > 1 ? 0.5f * (preEq[0] + preEq[1]) : preEq[0];
                const bool on[4] = { hfOn, hmfOn, lmfOn, lfOn };
                for (int b = 0; b < 4; ++b)
                    if (on[b])
                    {
                        const float a = std::abs (dynBp[b].process (0, mono));
                        dynEnv[b] += (a > dynEnv[b] ? dynAtkCoeff : dynRelCoeff) * (a - dynEnv[b]);
                    }
            }
        };
        // ---- Dinamica: Dark VCA ----
        const auto compStage = [&]
        {
            if (dynM > 0.0f)
            {
                float dyn[2] { w[0], w[1] };

                // Detector enlazado (stereo link)
                float peak = 0.0f;
                for (int ch = 0; ch < numCh; ++ch) peak = juce::jmax (peak, std::abs (dyn[ch]));
                const float over = juce::Decibels::gainToDecibels (peak, -120.0f) - thr;

                float targetGr = 0.0f;
                if (2.0f * over > kKneeDb)       targetGr = slope * over;
                else if (2.0f * over > -kKneeDb) { const float x = over + kKneeDb * 0.5f; targetGr = slope * x * x / (2.0f * kKneeDb); }

                float gr;
                envFast += (targetGr > envFast ? attackCoeff : relCoeff) * (targetGr - envFast);
                envSlow = envFast;
                gr = envFast;
                peakGr = juce::jmax (peakGr, gr * cM);

                // Compresor + saturación: copia exacta del algoritmo del Dark VCA (solo cambian los 3 ataques).
                const float grEff = gr * cM;                       // COMP fuera: sin reduccion, pero el color del VCA queda
                const float gain = juce::Decibels::decibelsToGain (-grEff) * (1.0f + cM * (mk - 1.0f));
                const float drive = kSatDrive;   // igual que el Dark VCA (drive fijo)
                const float biasCh[2] = { 0.004f, 0.006f };   // igual que el Dark VCA
                const float gainCh[2] = { 1.0f, 0.994f };

                float wet[2] { 0, 0 };
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const float ww = dyn[ch] * gain * gainCh[ch];
                    const float bias = biasCh[ch], tb = std::tanh (bias);
                    const float shaped = (std::tanh (drive * ww + bias) - tb) / (drive * (1.0f - tb * tb));
                    const float y = shaped - dcX[ch] + dcCoeff * dcY[ch];
                    dcX[ch] = shaped; dcY[ch] = y;
                    wet[ch] = y;
                }

                // DEPTH fijo: frontalidad + tridimensionalidad
                for (int ch = 0; ch < numCh; ++ch)
                {
                    exLp[ch] += exCoeff * (wet[ch] - exLp[ch]);
                    const float hp = wet[ch] - exLp[ch];
                    const float harm = std::tanh (4.0f * hp) * 0.25f - hp;
                    wet[ch] += kDepth * (0.3f * hp + 0.6f * harm);
                }
                if (numCh == 2)
                {
                    const float mid = 0.5f * (wet[0] + wet[1]);
                    float side = 0.5f * (wet[0] - wet[1]);
                    sideLo += sideLoCoeff * (side - sideLo);
                    sideHi += sideHiCoeff * (side - sideHi);
                    side += kDepth * (0.45f * (side - sideHi) - 0.6f * sideLo);
                    wet[0] = mid + side; wet[1] = mid - side;
                }
                // AUTO GAIN (apagado por defecto): iguala el nivel de salida del compresor al de su entrada.
                // Mide solo alrededor del compresor (entrada vs salida), asi que no depende del EQ.
                {
                    float pi = 0.0f, po = 0.0f;
                    for (int ch = 0; ch < numCh; ++ch) { pi += dyn[ch] * dyn[ch]; po += wet[ch] * wet[ch]; }   // referencia = lo que entra al compresor
                    if (agIronOut > 1.0e-9f) pi *= juce::jlimit (0.25f, 4.0f, agIronIn / agIronOut);   // compensa tambien el Iron
                    agInMS  += agCoef * (pi - agInMS);
                    agOutMS += agCoef * (po - agOutMS);
                    if (agM > 0.0f)
                    {
                        if (agInMS > 1.0e-7f && agOutMS > 1.0e-9f)   // con silencio la ganancia se congela
                        {
                            const float tgt = juce::jlimit (-18.0f, 18.0f, 3.0103f * std::log2 (agInMS / agOutMS));
                            agDb += agGainCoef * (tgt - agDb);
                        }
                        const float ag = std::exp2 (agDb * agM * 0.16609640474f);
                        wet[0] *= ag; wet[1] *= ag;
                    }
                }
                for (int ch = 0; ch < numCh; ++ch)
                {
                    w[ch] = w[ch] + dynM * (wet[ch] - w[ch]);
                }
            }
        };

        filterStage();
        if (compPreApplied) { compStage(); eqStage(); }   // COMP PRE-EQ: compresor antes del EQ
        else                { eqStage(); compStage(); }    // orden original: EQ y despues compresor

        for (int ch = 0; ch < numCh; ++ch)
        {
            float o = w[ch] * og * sMute;
            if (swG != 1.0f) o *= swG;
            outPk[ch] = juce::jmax (outPk[ch], std::abs (o));
            data[ch][i] = dry[ch] + m * (o - dry[ch]);
        }
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        auto bump = [] (std::atomic<float>& a, float val) { float c = a.load(); while (val > c && ! a.compare_exchange_weak (c, val)) {} };
        bump (inPeak[ch], inPk[ch]);
        bump (outPeak[ch], outPk[ch]);
    }
    // Medidor: reduccion del compresor o de la puerta (lo que sea mayor). La de la puerta es la
    // reduccion real de energia del bloque (incluye la banda de agudos del Bleed).
    const float gateGr = juce::jlimit (0.0f, 40.0f, gateGrPk);
    const bool meterOn = wetMix.getCurrentValue() > 0.5f && dynMix.getCurrentValue() > 0.5f;
    gainReductionDb.store (meterOn ? peakGr : 0.0f);
    gateReductionDb.store (gateGr);
}

juce::AudioProcessorEditor* Dark4kAudioProcessor::createEditor()
{
    return new Dark4kAudioProcessorEditor (*this);
}

void Dark4kAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void Dark4kAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            const int ch = (int) apvts.state.getProperty ("channel", channel.load());
            setChannel (ch);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Dark4kAudioProcessor();
}
