#pragma once
// DSP de la consola Dark Big Six (sin dependencias de JUCE): tira de canal (HPF + EQ + compresor Dark VCA),
// compresor de bus estilo G y utilidades. Usa los biquads y el voicing de EQ del Dark 4K.
#include "BigSixDsp.h"
#include <cmath>
#include <algorithm>

namespace bs
{
constexpr int kMic = 0, kStereo = 16, kCh = 16, kIn = kCh + 2;   // 16 canales estereo iguales + EXT 1/2

// mismas funciones de siempre (10^(dB/20) y 20*log10), calculadas con exp2/log2 que son bastante mas baratas; resultado identico a precision de float
inline float dbToGain (float db) { return std::exp2 (db * 0.16609640474f); }
inline float gainToDb (float g) { return 6.0205999133f * std::log2 (std::max (g, 1.0e-6f)); }
inline float fastTanh (float x)   // tanh exacto a ~1e-7, sin pasar por expm1f
{
    const float a = std::abs (x);
    if (a > 9.0f) return x < 0.0f ? -1.0f : 1.0f;
    const float t = std::exp2 (-2.88539008f * a);
    const float r = (1.0f - t) / (1.0f + t);
    return x < 0.0f ? -r : r;
}

struct Smooth
{
    float cur = 0.0f; bool init = false;
    inline float step (float tgt, float k = 0.002f) { if (! init) { cur = tgt; init = true; } cur += k * (tgt - cur); return cur; }
};

// Compresor Dark VCA (mismo algoritmo del Dark VCA / Dark 4K): rodilla suave, saturacion tanh con bias, DEPTH fijo.
struct VcaComp
{
    float env = 0.0f, envSlow = 0.0f, dcX[2] {}, dcY[2] {}, exLp[2] {}, sideLo = 0.0f, sideHi = 0.0f;
    float dcCoeff = 0.999f, exCoeff = 0.3f, sideLoCoeff = 0.02f, sideHiCoeff = 0.2f;
    static constexpr float kKnee = 3.0f, kDrive = 1.25f, kDepth = 0.4f;

    void prepare (double sr)
    {
        env = envSlow = 0.0f; sideLo = sideHi = 0.0f;
        for (int c = 0; c < 2; ++c) dcX[c] = dcY[c] = exLp[c] = 0.0f;
        const float s = (float) sr, tp = 6.2831853f;
        dcCoeff = 1.0f - tp * 15.0f / s;
        exCoeff = 1.0f - std::exp (-tp * 2500.0f / s);
        sideLoCoeff = 1.0f - std::exp (-tp * 150.0f / s);
        sideHiCoeff = 1.0f - std::exp (-tp * 1500.0f / s);
    }
    // x: n canales (1 o 2) in place. relSlowC > 0: liberacion automatica (mezcla de dos constantes)
    // devuelve la reduccion de ganancia en dB (ya multiplicada por mix)
    inline float process (float* x, int n, float thrDb, float slope, float atkC, float relC, float relSlowC, float makeupGain, float mix)
    {
        float pk = 0.0f;
        for (int c = 0; c < n; ++c) pk = std::max (pk, std::abs (x[c]));
        const float over = gainToDb (pk) - thrDb;
        float tg = 0.0f;
        if (2.0f * over > kKnee) tg = slope * over;
        else if (2.0f * over > -kKnee) { const float q = over + kKnee * 0.5f; tg = slope * q * q / (2.0f * kKnee); }
        env += (tg > env ? atkC : relC) * (tg - env);
        float gr = env;
        if (relSlowC > 0.0f) { envSlow += (tg > envSlow ? atkC : relSlowC) * (tg - envSlow); gr = 0.5f * (env + envSlow); }
        const float grEff = gr * mix;
        const float gain = dbToGain (-grEff) * (1.0f + mix * (makeupGain - 1.0f));
        static const float biasCh[2] = { 0.004f, 0.006f }, gainCh[2] = { 1.0f, 0.994f };
        float w[2] { 0, 0 };
        for (int c = 0; c < n; ++c)
        {
            const float ww = x[c] * gain * gainCh[c];
            static const float tbCh[2] = { std::tanh (0.004f), std::tanh (0.006f) };
            const float bias = biasCh[c], tb = tbCh[c];
            const float sh = (fastTanh (kDrive * ww + bias) - tb) / (kDrive * (1.0f - tb * tb));
            const float y = sh - dcX[c] + dcCoeff * dcY[c];
            dcX[c] = sh; dcY[c] = y; w[c] = y;
            exLp[c] += exCoeff * (w[c] - exLp[c]);
            const float hp = w[c] - exLp[c];
            const float harm = fastTanh (4.0f * hp) * 0.25f - hp;
            w[c] += kDepth * (0.3f * hp + 0.6f * harm);
        }
        if (n == 2)
        {
            const float mid = 0.5f * (w[0] + w[1]);
            float side = 0.5f * (w[0] - w[1]);
            sideLo += sideLoCoeff * (side - sideLo);
            sideHi += sideHiCoeff * (side - sideHi);
            side += kDepth * (0.45f * (side - sideHi) - 0.6f * sideLo);
            w[0] = mid + side; w[1] = mid - side;
        }
        for (int c = 0; c < n; ++c) x[c] = w[c];
        return grEff;
    }
};

struct EqParams { float hf = 0, mf = 0, lf = 0; bool hfBell = false, lfBell = false, lf200 = false; };

struct Strip
{
    int n = 1;                       // canales de la tira (1 mic, 2 estereo)
    d4k::Biquad hpf, hf, mf, lf, dynBp[3];
    bool hfOn = false, mfOn = false, lfOn = false;
    float dynEnv[3] {}, dynScale[3] { 1, 1, 1 }, dynAtk = 0.01f, dynRel = 0.0005f;
    float eqGain[3] {}, eqFreq[3] { 1, 1, 1 }, thrTol = 0.0f, atkTol = 1.0f, trimTol = 0.0f, outTol = 0.0f;
    VcaComp comp;
    Smooth eqMix, compMix, thr;
    int tick = 0;
    static constexpr float kDyn = 0.25f;

    void prepare (double sr, int seed, int channels)
    {
        n = channels;
        const float s = (float) sr;
        dynAtk = 1.0f - std::exp (-1.0f / (0.02f * s)); dynRel = 1.0f - std::exp (-1.0f / (0.20f * s));
        for (auto* b : { &hpf, &hf, &mf, &lf, &dynBp[0], &dynBp[1], &dynBp[2] }) b->reset();
        for (auto& e : dynEnv) e = 0.0f;
        comp.prepare (sr);
        eqMix = {}; compMix = {}; thr = {};
        // tolerancias de componentes (pequenas), derivadas del numero de canal
        unsigned st = (unsigned) seed * 2654435761u + 12345u;
        auto u = [&st] (float a) { st = st * 1664525u + 1013904223u; return ((float) (st >> 8) / 16777216.0f * 2.0f - 1.0f) * a; };
        for (int i = 0; i < 3; ++i) { eqGain[i] = u (0.20f); eqFreq[i] = 1.0f + u (0.025f); }
        thrTol = u (0.5f); atkTol = 1.0f + u (0.08f); trimTol = u (0.12f); outTol = u (0.1f);
        updateHpf (sr, 75.0 * (1.0 + u (0.035f)));
    }
    void updateHpf (double sr, double f) { hpf.highPass2 (sr, f, 0.707); }

    void updateEq (double sr, const EqParams& p)
    {
        d4k::EqVoicing vo; vo.black = true;
        const float gset[3] = { p.hf, p.mf, p.lf };
        for (int b = 0; b < 3; ++b)
        {
            const float lv = gainToDb (dynEnv[b]);
            const float nrm = std::min (1.0f, std::max (0.0f, (lv + 38.0f) / 24.0f));
            dynScale[b] = gset[b] > 0.0f ? 1.0f - kDyn * nrm : 1.0f + kDyn * nrm;
        }
        const float gHf = p.hf * dynScale[0] + (p.hf != 0.0f ? eqGain[0] : 0.0f);
        const float gMf = p.mf * dynScale[1] + (p.mf != 0.0f ? eqGain[1] : 0.0f);
        const float gLf = p.lf * dynScale[2] + (p.lf != 0.0f ? eqGain[2] : 0.0f);
        const double fHf = 8000.0 * eqFreq[0], fMf = 800.0 * eqFreq[1], fLf = (p.lf200 ? 200.0 : 60.0) * eqFreq[2];
        dynBp[0].bandPass (sr, fHf, 0.7); dynBp[1].bandPass (sr, d4k::EqVoicing::lmfFreq (fMf), 1.0); dynBp[2].bandPass (sr, fLf, 0.7);
        hfOn = std::abs (p.hf) > 0.05f; mfOn = std::abs (p.mf) > 0.05f; lfOn = std::abs (p.lf) > 0.05f;
        if (hfOn) { if (p.hfBell) hf.peak (sr, fHf, vo.bellGain (gHf), vo.bellQFixed()); else hf.highShelf (sr, vo.hfShelfFreq (fHf), vo.shelfGain (gHf), vo.shelfQHf (gHf)); }
        if (mfOn) mf.peak (sr, vo.lmfFreq (fMf), vo.midGain (gMf, 1.5), vo.bellQ (1.5, true));
        if (lfOn) { if (p.lfBell) lf.peak (sr, fLf, vo.bellGain (gLf), vo.bellQFixed()); else lf.lowShelf (sr, vo.lfShelfFreq (fLf), vo.shelfGain (gLf), vo.shelfQLf()); }
    }

    // x in place. hasHpf/hasComp: solo canales mic. Devuelve GR (dB)
    inline float process (float* x, bool hpfOn, bool eqIn, bool compIn, bool hasComp, float thrDb, float slope, float atkC, float relC)
    {
        const float eqM = eqMix.step (eqIn ? 1.0f : 0.0f, 0.01f);
        float pre = 0.0f;
        for (int c = 0; c < n; ++c)
        {
            float v = x[c];
            if (hpfOn) v = hpf.process (c, v);
            pre += v;
            if (eqM > 0.0f)
            {
                float y = v;
                if (lfOn) y = lf.process (c, y);
                if (mfOn) y = mf.process (c, y);
                if (hfOn) y = hf.process (c, y);
                v += eqM * (y - v);
            }
            x[c] = v;
        }
        const float mono = pre / (float) n;
        const bool on[3] = { hfOn, mfOn, lfOn };
        for (int b = 0; b < 3; ++b)
            if (on[b]) { const float a = std::abs (dynBp[b].process (0, mono)); dynEnv[b] += (a > dynEnv[b] ? dynAtk : dynRel) * (a - dynEnv[b]); }
        float gr = 0.0f;
        if (hasComp)
        {
            const float cM = compMix.step (compIn ? 1.0f : 0.0f, 0.01f);
            gr = comp.process (x, n, thr.step (thrDb + thrTol, 0.01f), slope, atkC, relC, -1.0f, 1.0f, cM);
        }
        return gr;
    }
};
} // namespace bs
