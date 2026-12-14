#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SharedBus.h"

namespace
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using Attr = juce::AudioParameterFloatAttributes;

    juce::NormalisableRange<float> faderRange()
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
        return juce::NormalisableRange<float> (-80.0f, 12.0f, from01, to01, snap);
    }
    juce::String infText (float x, int dec = 0)
    {
        return x <= -79.5f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e")) : juce::String (x, dec);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout BigSixAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto flt = [&] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> r, float def, const char* unit = "dB")
    { l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, r, def, Attr().withLabel (unit))); };
    auto sw = [&] (const juce::String& id, const juce::String& name, bool def)
    { l.add (std::make_unique<B> (juce::ParameterID { id, 1 }, name, def)); };
    auto lvlKnob = [&] (const juce::String& id, const juce::String& name, float hi, float def)
    { l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (-80.0f, hi, 0.1f, 2.5f), def,
                                  Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return infText (x, 1); }))); };
    auto panKnob = [&] (const juce::String& id, const juce::String& name, float def = 0.0f)
    { l.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), def,
                                  Attr().withStringFromValueFunction ([] (float x, int) { return std::abs (x) < 0.01f ? juce::String ("C") : (x < 0 ? "L" : "R") + juce::String ((int) std::lround (std::abs (x) * 100.0f)); }))); };
    juce::NormalisableRange<float> thr (-20.0f, 20.0f,
        [] (float s, float e, float pr) { return e - pr * (e - s); },
        [] (float s, float e, float v) { return (e - v) / (e - s); },
        [] (float s, float e, float v) { return juce::jlimit (s, e, std::round (v)); });

    for (int c = 0; c < kCh; ++c)
    {
        const juce::String n = "Ch " + juce::String (c + 1) + " ";
        const bool mic = isMic (c);
        if (mic) { flt (cid (c, "gain"), n + "Gain", { -20.0f, 20.0f, 0.1f }, 0.0f); sw (cid (c, "phase"), n + "Phase", false); sw (cid (c, "hpf"), n + "HPF", false); }
        else     { flt (cid (c, "gain"), n + "Trim", { -10.0f, 20.0f, 0.1f }, 0.0f); sw (cid (c, "mono"), n + "Mono", false); panKnob (cid (c, "panl"), n + "Pan L", 0.0f); panKnob (cid (c, "panr"), n + "Pan R", 0.0f); }
        // filtros pasa-altos / pasa-bajos (12 dB/oct). Al tope del recorrido quedan apagados.
        l.add (std::make_unique<F> (juce::ParameterID { cid (c, "hpff"), 1 }, n + "High-Pass", juce::NormalisableRange<float> (20.0f, 500.0f, 1.0f, 0.4f), 20.0f,
                                    Attr().withLabel ("Hz").withStringFromValueFunction ([] (float x, int) { return x <= 21.0f ? juce::String ("OFF") : juce::String ((int) std::lround (x)) + " Hz"; })));
        l.add (std::make_unique<F> (juce::ParameterID { cid (c, "lpff"), 1 }, n + "Low-Pass", juce::NormalisableRange<float> (2000.0f, 20000.0f, 10.0f, 0.4f), 20000.0f,
                                    Attr().withLabel ("Hz").withStringFromValueFunction ([] (float x, int) { return x >= 19900.0f ? juce::String ("OFF") : juce::String (x / 1000.0f, 1) + " k"; })));
        lvlKnob (cid (c, "q1lvl"), n + "Reverb Send", 0.0f, -80.0f);
        lvlKnob (cid (c, "q2lvl"), n + "Delay Send", 0.0f, -80.0f);
        sw (cid (c, "eqin"), n + "EQ In", true);
        flt (cid (c, "hfg"), n + "HF Gain", { -15.0f, 15.0f, 0.1f }, 0.0f);
        flt (cid (c, "mfg"), n + "MF Gain", { -15.0f, 15.0f, 0.1f }, 0.0f);
        flt (cid (c, "lfg"), n + "LF Gain", { -15.0f, 15.0f, 0.1f }, 0.0f);
        sw (cid (c, "hfbell"), n + "HF Bell", false); sw (cid (c, "lfbell"), n + "LF Bell", false); sw (cid (c, "lf200"), n + "LF 200 Hz", false);
        sw (cid (c, "cin"), n + "Comp In", true);
        l.add (std::make_unique<F> (juce::ParameterID { cid (c, "thr"), 1 }, n + "Threshold", thr, 20.0f,
                                    Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return juce::String ((int) std::lround (x)); })));
        sw (cid (c, "fast"), n + "Fast", false);
        l.add (std::make_unique<F> (juce::ParameterID { cid (c, "lvl"), 1 }, n + "Fader", faderRange(), 0.0f,
                                    Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return infText (x, 0); })));
        sw (cid (c, "mute"), n + "Mute", false);
        sw (cid (c, "bb"), n + "Bus B", false);
        sw (cid (c, "pfl"), n + "PFL", false);
        if (mic) panKnob (cid (c, "pan"), n + "Pan");
    }

    // ---- master ----
    l.add (std::make_unique<F> (juce::ParameterID { "g_thr", 1 }, "G Comp Threshold", thr, 20.0f,
                                Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return juce::String ((int) std::lround (x)); })));
    sw ("g_auto", "G Comp Auto Release", false);
    flt ("g_make", "G Comp Make Up", { 0.0f, 20.0f, 0.1f }, 0.0f);
    sw ("g_in", "G Comp In", false);
    l.add (std::make_unique<F> (juce::ParameterID { "m_lvl", 1 }, "Main Fader", faderRange(), 0.0f, Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return infText (x, 0); })));
    l.add (std::make_unique<F> (juce::ParameterID { "vca_lvl", 1 }, "VCA Master", faderRange(), 0.0f, Attr().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return infText (x, 0); })));
    lvlKnob ("bb_lvl", "Bus B Level", 10.0f, 0.0f);
    sw ("bb_mute", "Bus B Mute", false);
    lvlKnob ("ext1_lvl", "Ext 1 Level", 20.0f, 0.0f); lvlKnob ("ext2_lvl", "Ext 2 Level", 20.0f, 0.0f);
    sw ("ext1_main", "Ext 1 To Main", false); sw ("ext2_main", "Ext 2 To Main", false);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "rev_len", 1 }, "Reverb Time", juce::StringArray { "Short 0.7 s", "Medium 2.0 s" }, 1));
    flt ("dly_fb", "Delay Feedback", { 0.0f, 90.0f, 1.0f }, 35.0f);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "dly_div", 1 }, "Delay Time", juce::StringArray { "1/4", "1/8", "1/32" }, 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mon_src", 1 }, "Monitor Source", juce::StringArray { "Main", "Bus B", "Ext 1", "Ext 2" }, 0));
    lvlKnob ("mon_lvl", "Monitor Level", 10.0f, 0.0f);
    sw ("mon_dim", "Dim", false);
    flt ("mon_dimlvl", "Dim Level", { -30.0f, -3.0f, 0.1f }, -20.0f);
    sw ("mon_cut", "Cut", false); sw ("mon_mono", "Mono", false);
    return l;
}

BigSixAudioProcessor::BigSixAudioProcessor()
    : AudioProcessor ([]
      {
          BusesProperties p;
          p = p.withInput ("Ch 1", juce::AudioChannelSet::stereo(), true);
          for (int i = 2; i <= 16; ++i) p = p.withInput ("Ch " + juce::String (i), juce::AudioChannelSet::stereo(), false);
          p = p.withInput ("Ext 1", juce::AudioChannelSet::stereo(), false);
          p = p.withInput ("Ext 2", juce::AudioChannelSet::stereo(), false);
          p = p.withOutput ("Main", juce::AudioChannelSet::stereo(), true);
          const char* out[] = { "Bus B", "Monitor" };
          for (auto* n : out) p = p.withOutput (n, juce::AudioChannelSet::stereo(), false);
          return p;
      }()),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    static const char* cn[cCount] = { "gain", "phase", "hpf", "mono", "panl", "panr", "pan", "hpff", "lpff", "q1lvl", "q2lvl",
                                      "eqin", "hfg", "hfbell", "mfg", "lfg", "lfbell", "lf200", "cin", "thr", "fast", "lvl", "mute", "bb", "pfl" };
    for (int c = 0; c < kCh; ++c)
        for (int p = 0; p < cCount; ++p)
            cprm[c][p] = apvts.getRawParameterValue (cid (c, cn[p]));   // nullptr si ese canal no tiene el parametro
    static const char* mn[mCount] = { "g_thr", "g_auto", "g_make", "g_in", "m_lvl", "bb_lvl", "bb_mute", "ext1_lvl", "ext2_lvl", "ext1_main", "ext2_main",
                                      "rev_len", "dly_fb", "dly_div", "mon_src", "mon_lvl", "mon_dim", "mon_dimlvl", "mon_cut", "mon_mono", "vca_lvl" };
    for (int p = 0; p < mCount; ++p) mprm[p] = apvts.getRawParameterValue (mn[p]);
    vcaApplied = *mprm[vcaLvl];
    apvts.addParameterListener ("vca_lvl", this);
    startTimerHz (30);   // respaldo para cuando el VCA llega por automatizacion (otro hilo)
    for (auto& a : chPeak) { a[0] = 0.0f; a[1] = 0.0f; }
    for (auto& a : chDyn) { a[0] = a[1] = a[2] = 1.0f; }
    for (auto& a : chGr) a = 0.0f;
    for (int i = 0; i < 2; ++i) { mainPeak[i] = 0.0f; monPeak[i] = 0.0f; busBPeak[i] = 0.0f; }
}

bool BigSixAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto okSet = [] (const juce::AudioChannelSet& s, bool allowMono)
    { return s.isDisabled() || s == juce::AudioChannelSet::stereo() || (allowMono && s == juce::AudioChannelSet::mono()); };
    const int nIn = layouts.inputBuses.size(), nOut = layouts.outputBuses.size();
    for (int i = 0; i < nIn; ++i) if (! okSet (layouts.getChannelSet (true, i), true)) return false;
    for (int i = 1; i < nOut; ++i) if (! okSet (layouts.getChannelSet (false, i), false)) return false;
    return layouts.getChannelSet (false, 0) == juce::AudioChannelSet::stereo() || layouts.getChannelSet (false, 0) == juce::AudioChannelSet::mono();
}

void BigSixAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = juce::jmax (1, samplesPerBlock);
    for (int c = 0; c < kCh; ++c)
    {
        const int seed = 1 + c * 7;   // tolerancia fija por canal
        strips[(size_t) c].prepare (sr, seed, isMic (c) ? 1 : 2);
        chGain[c] = {}; chFader[c] = {}; chPan[c] = {}; chQ1[c] = {}; chQ2[c] = {}; chPanL[c] = {}; chPanR[c] = {};
    }
    gcomp.prepare (sr);
    reverb.prepare (sr); delayFx.prepare (sr); loud.prepare (sr);
    for (int c = 0; c < kCh; ++c) { chHp[c].reset(); chLp[c].reset(); lastHp[c] = lastLp[c] = -1.0f; }
    mMainLvl = {}; mBBLvl = {}; mExt1 = {}; mExt2 = {}; mMon = {}; mMakeSm = {}; mDim = {};
    for (auto& b : inCopy) b.setSize (2, maxBlock, false, true, false);
    outScratch.setSize (2, maxBlock, false, true, false);
    recvDelay = juce::jmax (512, 2 * maxBlock);
    setLatencySamples (recvDelay);   // los envios llegan con este retraso fijo (el DAW lo compensa)
    for (auto& pr : primed) pr = false;
}

namespace
{
    inline void panGains (float pan, float& l, float& r)
    {
        const float a = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        l = std::cos (a); r = std::sin (a);   // ley de potencia constante: centro = -3 dB por lado
    }
    inline float dbOrOff (float db) { return db <= -79.5f ? 0.0f : bs::dbToGain (db); }
}

void BigSixAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int N = buffer.getNumSamples();
    if (N == 0) return;
    if (N > inCopy[0].getNumSamples())
    {
        for (auto& b : inCopy) b.setSize (2, N, false, false, true);
        outScratch.setSize (2, N, false, false, true);
    }

    // 1) copiar las entradas: las salidas del host comparten los mismos canales
    const int nIn = juce::jmin (getBusCount (true), bs::kIn);
    for (int b = 0; b < bs::kIn; ++b)
    {
        inChans[(size_t) b] = 0;
        if (b >= nIn || ! getBus (true, b)->isEnabled()) continue;
        auto bb = getBusBuffer (buffer, true, b);
        const int nc = juce::jmin (2, bb.getNumChannels());
        inChans[(size_t) b] = nc;
        for (int c = 0; c < 2; ++c) inCopy[(size_t) b].copyFrom (c, 0, bb, juce::jmin (c, nc - 1), 0, N);
    }

    // 1b) audio que llega de los plugins "Dark Big Six Send" (se suma a la entrada del canal destino)
    {
        auto& bus = dbs::Bus::get();
        if (bus.ok())
        {
            const int64_t now = juce::Time::currentTimeMillis();
            for (int si = 0; si < dbs::kSlots; ++si)
            {
                auto* sl = bus.slot (si);
                const int t = sl->target.load() - 1;
                if (sl->owner.load() == 0 || t < 0 || t >= bs::kIn || now - sl->beatMs.load() > 60000) { primed[(size_t) si] = false; continue; }
                const uint64_t wr = sl->wr.load (std::memory_order_acquire);
                uint64_t rd = sl->rd.load();
                const uint64_t avail = wr - rd;
                const uint64_t D = (uint64_t) recvDelay, n = (uint64_t) N;
                if (! primed[(size_t) si])
                {
                    if (avail < D + n) continue;
                    rd = wr - (D + n); primed[(size_t) si] = true;
                }
                else if (avail < n) { primed[(size_t) si] = false; continue; }
                else if (avail > D + 4 * n + 64) rd = wr - (D + n);
                if (inChans[(size_t) t] == 0) { inCopy[(size_t) t].clear(); inChans[(size_t) t] = 2; }
                for (int c = 0; c < 2; ++c)
                {
                    float* dst = inCopy[(size_t) t].getWritePointer (c);
                    const float* src = sl->data[c];
                    for (int i = 0; i < N; ++i) dst[i] += src[(rd + (uint64_t) i) & (dbs::kRing - 1)];
                }
                sl->rd.store (rd + n, std::memory_order_release);
            }
        }
    }
    if (loudReset.exchange (false)) loud.resetIntegrated();
    buffer.clear();
    float* o[3][2] {};   // main, busB, monitor
    bool oOn[3] {};
    for (int b = 0; b < 3 && b < getBusCount (false); ++b)
        if (getBus (false, b)->isEnabled())
        {
            auto ob = getBusBuffer (buffer, false, b);
            oOn[b] = ob.getNumChannels() >= 1;
            o[b][0] = ob.getWritePointer (0);
            o[b][1] = ob.getNumChannels() > 1 ? ob.getWritePointer (1) : nullptr;
        }

    const float srf = (float) sampleRate;
    const auto coef = [srf] (float sec) { return 1.0f - std::exp (-1.0f / (sec * srf)); };
    const float slopeCh = 1.0f - 1.0f / 3.0f;
    const float slopeG = 1.0f - 1.0f / 2.0f;
    float atkC[kCh], relC[kCh];
    bs::EqParams eqp[kCh];
    for (int c = 0; c < kCh; ++c)
    {
        const bool fast = cv (c, cFast) > 0.5f;
        atkC[c] = coef (0.001f * (fast ? 1.0f : 30.0f) * strips[(size_t) c].atkTol);
        relC[c] = coef (fast ? 0.10f : 0.40f);
        eqp[c] = { cv (c, cHfG), cv (c, cMfG), cv (c, cLfG), cv (c, cHfBell) > 0.5f, cv (c, cLfBell) > 0.5f, cv (c, cLf200) > 0.5f };
        strips[(size_t) c].updateEq (sampleRate, eqp[c]);
    }
    const float gAtk = coef (0.010f), gRel = coef (0.30f), gRelSlow = coef (1.2f);
    const bool gIn = mv (mIn) > 0.5f, gAuto = mv (mAuto) > 0.5f;
    bool pfl[kCh];
    for (int k = 0; k < kCh; ++k) pfl[k] = cv (k, cPfl) > 0.5f;
    bool pflAny = false; for (bool p : pfl) pflAny = pflAny || p;
    pflActive.store (pflAny);
    const int monSel = juce::jlimit (0, 3, (int) std::lround (mv (monSrc)));
    const bool ext1ToMain = mv (ext1Main) > 0.5f, ext2ToMain = mv (ext2Main) > 0.5f;
    // filtros por canal (solo se recalculan cuando cambia la perilla)
    for (int c = 0; c < kCh; ++c)
    {
        const float hf = cv (c, cHpfF), lf = cv (c, cLpfF);
        if (hf != lastHp[c]) { lastHp[c] = hf; if (hf > 21.0f) chHp[c].highPass2 (sampleRate, hf, 0.7071); else chHp[c].setIdentity(); }
        if (lf != lastLp[c]) { lastLp[c] = lf; if (lf < 19900.0f) chLp[c].lowPass2 (sampleRate, lf, 0.7071); else chLp[c].setIdentity(); }
    }
    // efectos: reverb plate (decay en s) y delay a 1/4 de nota segun el tempo del proyecto
    reverb.setDecay (mv (revLen) < 0.5f ? 0.6f : 2.0f);
    delayFx.setFeedback (mv (dlyFb) * 0.01f);
    {
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) if (*b > 20.0) bpm = *b;
        static const double divs[3] = { 1.0, 0.5, 0.125 };   // 1/4, 1/8, 1/32 (en negras)
        delayFx.setTime ((float) (60.0 / bpm * divs[juce::jlimit (0, 2, (int) std::lround (mv (dlyDiv)))]));
    }
    const bool vcaOff = false; const float vcaG = 1.0f;   // el VCA mueve los faders de canal (ver syncVca), no es un nivel aparte
    const bool bbMuted = mv (bbMute) > 0.5f, dimOn = mv (monDim) > 0.5f, cutOn = mv (monCut) > 0.5f, monoOn = mv (monMono) > 0.5f;

    // caracter analogico: cada canal tiene su propia saturacion suave y su propio crosstalk (fijos, por numero de canal)
    float satD[kCh], satInv[kCh], xtLR[kCh], xtAdj[kCh];
    for (int c = 0; c < kCh; ++c)
    {
        auto u = [c] (float k) { const float v = std::sin ((float) (c + 1) * k) * 43758.5453f; return v - std::floor (v); };   // 0..1 fijo por canal
        satD[c] = 0.55f + 0.35f * u (12.9898f);          // empuje del "transformador/amp" distinto en cada canal
        satInv[c] = 1.0f / satD[c];
        xtLR[c]  = 0.0005f + 0.0006f * u (78.233f);      // fuga L<->R del propio canal: ~ -66 a -59 dB
        xtAdj[c] = 0.0002f + 0.0004f * u (39.346f);      // fuga del canal vecino: ~ -74 a -64 dB
    }
    float chPk[kCh][2] {}, mainPk[2] {}, monPk[2] {}, bbPk[2] {}, grPk[kCh] {}, gGrPk = 0.0f;

    for (int i = 0; i < N; ++i)
    {
        float mainL = 0, mainR = 0, bbL = 0, bbR = 0, c1L = 0, c1R = 0, c2L = 0, c2R = 0, pflL = 0, pflR = 0;

        float prevL = 0.0f, prevR = 0.0f;   // pre-fader del canal anterior (crosstalk entre vecinos)
        for (int c = 0; c < kCh; ++c)
        {
            const int bus = c;
            const int nc = inChans[(size_t) bus];
            auto& st = strips[(size_t) c];
            const bool mic = isMic (c);
            // canal sin entrada hace rato: no hay nada que procesar (ahorra CPU)
            if (nc == 0) { if (idleSamp[c] < 1000000) ++idleSamp[c]; } else idleSamp[c] = 0;
            if (nc == 0 && idleSamp[c] > 24000 && ! pfl[c]) { prevL = prevR = 0.0f; continue; }
            // los medidores siguen aunque no haya entrada
            float x[2] { 0, 0 };
            if (nc > 0)
            {
                const float a = inCopy[(size_t) bus].getReadPointer (0)[i], b = inCopy[(size_t) bus].getReadPointer (1)[i];
                if (mic) x[0] = nc > 1 ? 0.5f * (a + b) : a; else { x[0] = a; x[1] = b; }
            }
            else if (chFader[c].cur < 1.0e-5f && ! pfl[c]) { /* sin entrada ni cola: saltar */ }

            const float g = chGain[c].step (trimCache[c].get (cv (c, cGain) + st.trimTol));
            if (mic) { x[0] *= g * (cv (c, cPhase) > 0.5f ? -1.0f : 1.0f); }
            else     { x[0] *= g; x[1] *= g; if (cv (c, cMono) > 0.5f) { const float m = 0.5f * (x[0] + x[1]); x[0] = x[1] = m; } }
            for (int k = 0; k < (mic ? 1 : 2); ++k) x[k] = chLp[c].process (k, chHp[c].process (k, x[k]));

            const float gr = st.process (x, mic && cv (c, cHpf) > 0.5f, cv (c, cEqIn) > 0.5f, cv (c, cCin) > 0.5f, true,
                                         cv (c, cThr), slopeCh, atkC[c], relC[c]);
            grPk[c] = juce::jmax (grPk[c], gr);

            // estereo-izar la senal pre-fader (pre = despues de EQ y compresor)
            float pl, pr;
            if (mic) { float pL, pR; panGains (chPan[c].step (cv (c, cPan)), pL, pR); pl = x[0] * pL; pr = x[0] * pR; }
            else
            {
                // cada lado se panea por separado (como el panner estereo de Pro Tools): L en panl, R en panr
                const float ppl = chPanL[c].step (cv (c, cPanL)), ppr = chPanR[c].step (cv (c, cPanR));
                if (std::abs (ppl - pcPL[c]) > 1.0e-6f) { pcPL[c] = ppl; panGains (ppl, pcAL[c], pcAR[c]); }   // trigonometria solo si el pan se mueve
                if (std::abs (ppr - pcPR[c]) > 1.0e-6f) { pcPR[c] = ppr; panGains (ppr, pcBL[c], pcBR[c]); }
                pl = x[0] * pcAL[c] + x[1] * pcBL[c]; pr = x[0] * pcAR[c] + x[1] * pcBR[c];
            }
            {   // crosstalk: L<->R propio + un poco del canal vecino, y saturacion suave distinta por canal
                const float rawL = pl, rawR = pr;
                pl = rawL + xtLR[c] * rawR + xtAdj[c] * prevL;
                pr = rawR + xtLR[c] * rawL + xtAdj[c] * prevR;
                prevL = rawL; prevR = rawR;
                auto sat = [&] (float v) { float u = juce::jlimit (-3.0f, 3.0f, v * satD[c]); return u * (27.0f + u * u) / (27.0f + 9.0f * u * u) * satInv[c]; };
                pl = sat (pl); pr = sat (pr);
            }
            // SOLO en el lugar: con algun solo activo solo suenan los canales con solo (el solo pasa por encima del mute)
            const bool muted = pflAny ? ! pfl[c] : cv (c, cMute) > 0.5f;
            const float fad = chFader[c].step ((muted || vcaOff || cv (c, cLvl) <= -79.5f) ? 0.0f : vcaG * faderCache[c].get (cv (c, cLvl) + st.outTol));
            const float ql = pl * fad, qr = pr * fad;   // post-fader

            if (pfl[c]) { pflL += pl; pflR += pr; }
            // envios a los efectos (post-fader): 1 = reverb plate, 2 = delay 1/4
            {
                const float rs = chQ1[c].step (dbOrOff (cv (c, cQ1Lvl))), ds = chQ2[c].step (dbOrOff (cv (c, cQ2Lvl)));
                c1L += ql * rs; c1R += qr * rs; c2L += ql * ds; c2R += qr * ds;
            }
            mainL += ql; mainR += qr;
            if (cv (c, cBB) > 0.5f) { bbL += ql; bbR += qr; }
            chPk[c][0] = juce::jmax (chPk[c][0], std::abs (ql));
            chPk[c][1] = juce::jmax (chPk[c][1], std::abs (qr));
        }

        // ---- master ----
        const float e1 = mExt1.step (dbOrOff (mv (ext1Lvl))), e2 = mExt2.step (dbOrOff (mv (ext2Lvl)));
        float x1L = 0, x1R = 0, x2L = 0, x2R = 0;
        if (inChans[kCh] > 0) { x1L = inCopy[kCh].getReadPointer (0)[i] * e1; x1R = inCopy[kCh].getReadPointer (1)[i] * e1; }
        if (inChans[kCh + 1] > 0) { x2L = inCopy[kCh + 1].getReadPointer (0)[i] * e2; x2R = inCopy[kCh + 1].getReadPointer (1)[i] * e2; }
        const float q1m = 1.0f, q2m = 1.0f;   // retornos fijos: todo se controla desde los envios de cada canal
        float rvL, rvR, dlL, dlR;
        reverb.process (c1L, c1R, rvL, rvR);
        delayFx.process (c2L, c2R, dlL, dlR);
        if (ext1ToMain) { mainL += x1L; mainR += x1R; }
        if (ext2ToMain) { mainL += x2L; mainR += x2R; }
        mainL += rvL * q1m + dlL * q2m; mainR += rvR * q1m + dlR * q2m;

        float m2[2] { mainL, mainR };
        if (gIn)
        {
            const float mk = mMakeSm.step (bs::dbToGain (mv (mMake)));
            const float gr = gcomp.process (m2, 2, mv (mThr), slopeG, gAtk, gAuto ? coef (0.12f) : gRel, gAuto ? gRelSlow : -1.0f, mk, 1.0f);
            gGrPk = juce::jmax (gGrPk, gr);
        }
        const float ml = mMainLvl.step (dbOrOff (mv (mLvl)));
        m2[0] *= ml; m2[1] *= ml;
        {
            const int gp = gonioWr;
            gonio[0][gp] = m2[0]; gonio[1][gp] = m2[1];
            gonioWr = (gp + 1) & (kGonio - 1);
            cLR += 0.0004 * ((double) m2[0] * m2[1] - cLR); cLL += 0.0004 * ((double) m2[0] * m2[0] - cLL); cRR += 0.0004 * ((double) m2[1] * m2[1] - cRR);
        }
        mainPk[0] = juce::jmax (mainPk[0], std::abs (m2[0])); mainPk[1] = juce::jmax (mainPk[1], std::abs (m2[1]));

        const float bbl = (bbMuted ? 0.0f : mBBLvl.step (dbOrOff (mv (bbLvl)))) ;
        const float busBL = bbL * bbl, busBR = bbR * bbl;
        bbPk[0] = juce::jmax (bbPk[0], std::abs (busBL)); bbPk[1] = juce::jmax (bbPk[1], std::abs (busBR));

        // monitor
        float mL, mR;
        if (pflAny) { mL = pflL; mR = pflR; }
        else switch (monSel)
        {
            case 0:  mL = m2[0]; mR = m2[1]; break;
            case 1:  mL = busBL; mR = busBR; break;
            case 2:  mL = x1L; mR = x1R; break;
            default: mL = x2L; mR = x2R; break;
        }
        if (monoOn) mL = mR = 0.5f * (mL + mR);
        const float mg = mMon.step (cutOn ? 0.0f : dbOrOff (mv (monLvl))) * mDim.step (dimOn ? bs::dbToGain (mv (monDimLvl)) : 1.0f);
        mL *= mg; mR *= mg;
        monPk[0] = juce::jmax (monPk[0], std::abs (mL)); monPk[1] = juce::jmax (monPk[1], std::abs (mR));

        auto put = [&] (int b, float l, float r)
        {
            if (! oOn[b]) return;
            o[b][0][i] = l;
            if (o[b][1] != nullptr) o[b][1][i] = r; else o[b][0][i] = 0.5f * (l + r);
        };
        put (0, m2[0], m2[1]); put (1, busBL, busBR); put (2, mL, mR);
    }

    auto bump = [] (std::atomic<float>& a, float val) { float c = a.load(); while (val > c && ! a.compare_exchange_weak (c, val)) {} };
    for (int c = 0; c < kCh; ++c)
    {
        bump (chPeak[c][0], chPk[c][0]); bump (chPeak[c][1], chPk[c][1]);
        for (int b = 0; b < 3; ++b) chDyn[c][b].store (strips[(size_t) c].dynScale[b]);
    }
    for (int k = 0; k < 2; ++k) { bump (mainPeak[k], mainPk[k]); bump (monPeak[k], monPk[k]); bump (busBPeak[k], bbPk[k]); }
    for (int c = 0; c < kCh; ++c) chGr[c].store (grPk[c]);
    gGr.store (gGrPk);
    gonioPos.store (gonioWr);
    phaseCorr.store (cLL * cRR > 1.0e-14 ? (float) juce::jlimit (-1.0, 1.0, cLR / std::sqrt (cLL * cRR)) : 0.0f);
    lufsM.store (loud.momentary); lufsS.store (loud.shortTerm); lufsI.store (loud.integrated); tpkMax.store (loud.truePeak);
}

juce::String BigSixAudioProcessor::senderNames (int target) const
{
    juce::StringArray names;
    auto& bus = dbs::Bus::get();
    if (! bus.ok()) return {};
    const int64_t now = juce::Time::currentTimeMillis();
    for (int si = 0; si < dbs::kSlots; ++si)
    {
        auto* sl = bus.slot (si);
        if (sl->owner.load() != 0 && sl->target.load() == target + 1 && now - sl->beatMs.load() < 60000)
        {
            char buf[32]; std::memcpy (buf, sl->name, 31); buf[31] = 0;
            const juce::String n = juce::String::fromUTF8 (buf).trim();
            names.add (n.isEmpty() ? juce::String ("SEND") : n);
        }
    }
    return names.joinIntoString (" + ");
}

juce::AudioProcessorEditor* BigSixAudioProcessor::createEditor() { return new BigSixAudioProcessorEditor (*this); }

void BigSixAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void BigSixAudioProcessor::parameterChanged (const juce::String&, float)
{
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr && juce::MessageManager::getInstance()->isThisTheMessageThread()) syncVca();
    else vcaPending = true;
}

void BigSixAudioProcessor::syncVca()
{
    vcaPending = false;
    if (vcaSuppress) return;
    const float now = *mprm[vcaLvl];
    const float delta = now - vcaApplied;
    if (std::abs (delta) < 1.0e-4f) return;
    vcaApplied = now;
    for (int c = 0; c < kCh; ++c)
        if (auto* p = apvts.getParameter (cid (c, "lvl")))
        {
            const float old = p->convertFrom0to1 (p->getValue());
            if (old <= -79.5f) continue;                       // canal en -inf: queda en -inf
            const float nv = juce::jlimit (-80.0f, 12.0f, old + delta);
            if (std::abs (nv - old) > 1.0e-5f) p->setValueNotifyingHost (p->convertTo0to1 (nv));
        }
}

void BigSixAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        { vcaSuppress = true; if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml)); vcaApplied = *mprm[vcaLvl]; vcaSuppress = false; }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BigSixAudioProcessor(); }
