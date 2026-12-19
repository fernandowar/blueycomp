#pragma once

// Drum Clone: saca las baterías de una canción y las reparte en los 16 pads.
//
//  1) STFT de la mezcla (mono) y separación percusivo / armónico por filtros de mediana (HPSS):
//     lo sostenido (bajo, pads, voces) se va a "armónico", los golpes quedan en "percusivo".
//  2) Detección de golpes sobre el espectro percusivo (+ las frecuencias graves originales, para 808).
//  3) Cada golpe se clasifica por lo que AÑADE al espectro (bombo, caja, clap, hat cerrado/abierto, tom, platillo, perc).
//  4) Se agrupan los que suenan parecido, se elige el mas limpio de cada grupo (menos solapado con otros golpes).
//  5) Se recorta cada golpe, se aisla con la mascara percusiva (opcional) y se asigna a un pad.
//
// Todo corre en local, sin modelos ni internet.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <functional>
#include <memory>
#include <vector>
#include <algorithm>
#include <cmath>
#include "SamplerEngine.h"

namespace dclone
{
enum Family { Kick = 0, Snare, Clap, HatC, HatO, Tom, Cymbal, Perc, NumFam };

inline const char* familyName (int f)
{
    static const char* n[] = { "KICK", "SNARE", "CLAP", "HAT C", "HAT O", "TOM", "CYMBAL", "PERC" };
    return n[juce::jlimit (0, (int) NumFam - 1, f)];
}

struct Hit
{
    int start = 0;          // muestra donde empieza el golpe
    double time = 0.0;      // segundos
    int fam = Perc;
    int cluster = 0;
    float level = 0.0f;     // pico 0..1
    float gapMs = 0.0f;     // hasta el siguiente golpe
    float gapLowMs = 0.0f;  // hasta el siguiente grave (bombo/tom); igual a gapMs en el resto
    float quality = 0.0f;   // limpieza (para elegir el representante)
    int pad = -1;           // pad al que se asigno (-1 = ninguno)
};

struct Params
{
    int isolate = 1;        // 0 = recorte directo, 1 = aislar suave, 2 = aislar fuerte
    float sensitivity = 0.5f;   // 0..1 (mas = mas golpes)
};

struct Result
{
    double sampleRate = 44100.0;
    double duration = 0.0;
    std::vector<float> pkMin, pkMax;                 // vista general de la onda
    std::vector<Hit> hits;
    std::array<std::shared_ptr<dsmp::Sample>, dsmp::kPads> pads;
    std::array<int, dsmp::kPads> padFam {};
    std::array<int, dsmp::kPads> padCount {};
    std::array<int, dsmp::kPads> padCluster {};      // grupo de golpes parecidos de cada pad (-1 = vacio)        // cuantos golpes parecidos habia en la cancion
    juce::String name;
    int counts[NumFam] {};
    std::vector<std::array<float, 10>> dbg;   // depuracion: fr0..4, centroide, planitud, caida ms, pico Hz, pre
};

// --------------------------------------------------------------------------------------------
namespace detail
{
constexpr int kN = 2048, kH = 512, kBins = kN / 2 + 1;

inline float binHz (int b, double sr) { return (float) (b * sr / kN); }
inline int hzBin (float hz, double sr) { return juce::jlimit (0, kBins - 1, (int) std::lround (hz * kN / sr)); }

struct Spec
{
    int frames = 0;
    std::vector<float> mag;       // frames x kBins
    std::vector<uint8_t> mask;    // mascara percusiva 0..255
    float* row (int f) { return mag.data() + (size_t) f * kBins; }
    const float* row (int f) const { return mag.data() + (size_t) f * kBins; }
};

inline float medianOf (float* a, int n)
{
    std::nth_element (a, a + n / 2, a + n);
    return a[n / 2];
}

// Hann periodica
inline const std::vector<float>& hann()
{
    static const std::vector<float> w = []
    {
        std::vector<float> v ((size_t) kN);
        for (int i = 0; i < kN; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) kN);
        return v;
    }();
    return w;
}
}   // namespace detail

// ---- analisis completo ---------------------------------------------------------------------
using Progress = std::function<void (float, const char*)>;

inline std::shared_ptr<Result> analyse (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name,
                                        const Params& prm, const Progress& progress, const std::atomic<bool>& cancel)
{
    using namespace detail;
    auto res = std::make_shared<Result>();
    res->sampleRate = sr;
    res->name = name;
    const int len = audio.getNumSamples();
    if (len < kN * 4) return res;
    res->duration = (double) len / sr;
    const float* L = audio.getReadPointer (0);
    const float* R = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0);
    auto mono = [&] (int i) { return 0.5f * (L[i] + R[i]); };
    auto prog = [&] (float p, const char* s) { if (progress) progress (p, s); };

    // vista general
    {
        const int cols = 1200;
        res->pkMin.assign ((size_t) cols, 0.0f);
        res->pkMax.assign ((size_t) cols, 0.0f);
        for (int c = 0; c < cols; ++c)
        {
            const int i0 = (int) ((int64_t) c * len / cols), i1 = juce::jmax (i0 + 1, (int) ((int64_t) (c + 1) * len / cols));
            const int stride = juce::jmax (1, (i1 - i0) / 24);
            float mn = 0.0f, mx = 0.0f;
            for (int i = i0; i < i1; i += stride) { const float v = mono (i); mn = juce::jmin (mn, v); mx = juce::jmax (mx, v); }
            res->pkMin[(size_t) c] = mn; res->pkMax[(size_t) c] = mx;
        }
    }

    // ---- 1) STFT (magnitud) ----
    prog (0.02f, "STFT");
    Spec sp;
    sp.frames = len / kH + 1;
    sp.mag.assign ((size_t) sp.frames * kBins, 0.0f);
    {
        juce::dsp::FFT fft (11);
        const auto& w = hann();
        std::vector<float> buf ((size_t) kN * 2);
        for (int f = 0; f < sp.frames; ++f)
        {
            if (cancel.load()) return res;
            const int s0 = f * kH - kN / 2;
            for (int i = 0; i < kN; ++i)
            {
                const int k = s0 + i;
                buf[(size_t) i] = (k >= 0 && k < len) ? mono (k) * w[(size_t) i] : 0.0f;
            }
            std::fill (buf.begin() + kN, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            float* m = sp.row (f);
            for (int b = 0; b < kBins; ++b) m[b] = buf[(size_t) b] / 512.0f;
            if ((f & 255) == 0) prog (0.02f + 0.10f * (float) f / (float) sp.frames, "STFT");
        }
    }

    // ---- 2) HPSS: medianas en tiempo (armonico) y en frecuencia (percusivo) ----
    prog (0.12f, "SEPARANDO");
    const int F = sp.frames;
    sp.mask.assign ((size_t) F * kBins, 128);
    {
        constexpr int kT = 21;     // frames (~240 ms)
        constexpr int kF = 17;     // bins
        std::vector<float> harm ((size_t) F * kBins), perc ((size_t) F * kBins);
        float tmp[64];
        for (int f = 0; f < F; ++f)
        {
            if (cancel.load()) return res;
            float* hrow = harm.data() + (size_t) f * kBins;
            for (int b = 0; b < kBins; ++b)
            {
                int n = 0;
                for (int k = -kT / 2; k <= kT / 2; ++k)
                {
                    const int ff = juce::jlimit (0, F - 1, f + k);
                    tmp[n++] = sp.mag[(size_t) ff * kBins + (size_t) b];
                }
                hrow[b] = medianOf (tmp, n);
            }
            const float* m = sp.row (f);
            float* prow = perc.data() + (size_t) f * kBins;
            for (int b = 0; b < kBins; ++b)
            {
                int n = 0;
                for (int k = -kF / 2; k <= kF / 2; ++k) tmp[n++] = m[juce::jlimit (0, kBins - 1, b + k)];
                prow[b] = medianOf (tmp, n);
            }
            if ((f & 127) == 0) prog (0.12f + 0.45f * (float) f / (float) F, "SEPARANDO");
        }
        for (size_t i = 0; i < sp.mag.size(); ++i)
        {
            const float h = harm[i] * harm[i], p = perc[i] * perc[i];
            sp.mask[i] = (uint8_t) juce::jlimit (0, 255, (int) std::lround (255.0f * p / (p + h + 1.0e-12f)));
        }
    }

    // ---- 3) deteccion de golpes ----
    prog (0.60f, "BUSCANDO GOLPES");
    const int b30 = hzBin (30.0f, sr), b200 = hzBin (200.0f, sr), b16k = hzBin (16000.0f, sr);
    auto Q = [&] (int f, int b)     // espectro "de golpes": graves originales (para 808) + resto con mascara percusiva
    {
        const float m = sp.mag[(size_t) f * kBins + (size_t) b];
        return b < b200 ? m : m * ((float) sp.mask[(size_t) f * kBins + (size_t) b] / 255.0f);
    };
    std::vector<float> flux ((size_t) F, 0.0f);
    {
        std::vector<float> prev ((size_t) kBins, 0.0f), cur ((size_t) kBins, 0.0f);
        for (int f = 0; f < F; ++f)
        {
            for (int b = b30; b <= b16k; ++b) cur[(size_t) b] = std::log1p (200.0f * Q (f, b));
            if (f > 0)
            {
                float s = 0.0f;
                for (int b = b30; b <= b16k; ++b)
                {
                    const float ref = juce::jmax (prev[(size_t) juce::jmax (b30, b - 1)], prev[(size_t) b], prev[(size_t) juce::jmin (b16k, b + 1)]);
                    s += juce::jmax (0.0f, cur[(size_t) b] - ref);
                }
                flux[(size_t) f] = s / (float) (b16k - b30 + 1);
            }
            std::swap (prev, cur);
        }
    }
    std::vector<int> onFrames;
    {
        // umbral local: media movil de +-0.5 s mas un margen que depende de la sensibilidad
        const int W = (int) (0.5 * sr / kH);
        std::vector<double> cs ((size_t) F + 1, 0.0);
        for (int f = 0; f < F; ++f) cs[(size_t) f + 1] = cs[(size_t) f] + flux[(size_t) f];
        const float k = 2.2f - 1.4f * prm.sensitivity;   // 0.8 .. 2.2
        const float minFlux = 0.012f;
        int last = -100;
        const int minSep = juce::jmax (2, (int) std::lround (0.030 * sr / kH));
        for (int f = 2; f < F - 2; ++f)
        {
            const float v = flux[(size_t) f];
            if (v < minFlux) continue;
            if (v < flux[(size_t) f - 1] || v < flux[(size_t) f + 1] || v < flux[(size_t) f - 2] || v < flux[(size_t) f + 2]) continue;
            const int a = juce::jmax (0, f - W), b = juce::jmin (F, f + W + 1);
            const float mean = (float) ((cs[(size_t) b] - cs[(size_t) a]) / (double) (b - a));
            if (v < mean * k + 0.006f) continue;
            if (f - last < minSep) { if (! onFrames.empty() && v > flux[(size_t) onFrames.back()]) { onFrames.back() = f; last = f; } continue; }
            onFrames.push_back (f);
            last = f;
        }
    }
    if (onFrames.empty()) { prog (1.0f, "SIN GOLPES"); return res; }

    // ---- 4) caracteristicas de cada golpe ----
    prog (0.68f, "CLASIFICANDO");
    struct Feat { float fr[5]; float centroid; float flat; float decayMs; float peakHz; std::array<float, 24> v; float preRatio; float percRatio; float decayLoMs; };
    std::vector<Feat> feats (onFrames.size());
    const int nb = 24;
    std::vector<int> edge ((size_t) nb + 1);
    for (int i = 0; i <= nb; ++i) edge[(size_t) i] = hzBin (40.0f * std::pow (14000.0f / 40.0f, (float) i / (float) nb), sr);

    // envolvente de los graves (30-200 Hz): para saber cuanto dura un bombo / 808 por encima del bajo que ya sonaba
    std::vector<float> envLo ((size_t) F, 0.0f);
    for (int f = 0; f < F; ++f)
    {
        double e = 0.0;
        for (int b = b30; b < b200; ++b) { const float q = sp.mag[(size_t) f * kBins + (size_t) b]; e += (double) q * q; }
        envLo[(size_t) f] = (float) e;
    }
    // envolvente de energia percusiva (> 200 Hz) por frame, para medir la caida
    std::vector<float> env ((size_t) F, 0.0f);
    for (int f = 0; f < F; ++f)
    {
        double e = 0.0;
        for (int b = b200; b <= b16k; ++b) { const float q = Q (f, b); e += (double) q * q; }   // solo > 200 Hz: el bajo sostenido no cuenta
        env[(size_t) f] = (float) e;
    }

    int nOn = (int) onFrames.size();
    for (int h = 0; h < nOn; ++h)
    {
        const int f = onFrames[(size_t) h];
        const int fNext = h + 1 < nOn ? onFrames[(size_t) h + 1] : F - 1;
        auto& ft = feats[(size_t) h];
        // espectro anadido = (f..f+2) - (f-4..f-2)
        std::vector<float> add ((size_t) kBins, 0.0f);
        for (int b = b30; b <= b16k; ++b)
        {
            float a = 0.0f, p = 0.0f;
            for (int k = 0; k < 3; ++k) a += Q (juce::jmin (F - 1, f + k), b);
            for (int k = 2; k <= 4; ++k) p += Q (juce::jmax (0, f - k), b);
            add[(size_t) b] = juce::jmax (0.0f, (a - p) / 3.0f);
        }
        auto bandE = [&] (float lo, float hi)
        {
            double e = 0.0;
            for (int b = hzBin (lo, sr); b <= hzBin (hi, sr); ++b) e += (double) add[(size_t) b] * add[(size_t) b];
            return e;
        };
        const double e0 = bandE (30, 150), e1 = bandE (150, 450), e2 = bandE (450, 2000), e3 = bandE (2000, 6000), e4 = bandE (6000, 16000);
        const double tot = e0 + e1 + e2 + e3 + e4 + 1.0e-20;
        ft.fr[0] = (float) (e0 / tot); ft.fr[1] = (float) (e1 / tot); ft.fr[2] = (float) (e2 / tot); ft.fr[3] = (float) (e3 / tot); ft.fr[4] = (float) (e4 / tot);
        double cn = 0.0, cd = 1.0e-20, pk = 0.0; int pkB = b30;
        for (int b = b30; b <= b16k; ++b)
        {
            const double p = (double) add[(size_t) b] * add[(size_t) b];
            cn += p * binHz (b, sr); cd += p;
            if (p > pk) { pk = p; pkB = b; }
        }
        ft.centroid = (float) (cn / cd);
        ft.peakHz = binHz (pkB, sr);
        double lg = 0.0, am = 1.0e-20; int cnt = 0;
        for (int b = hzBin (2000, sr); b <= hzBin (10000, sr); ++b) { lg += std::log (add[(size_t) b] + 1.0e-9); am += add[(size_t) b]; ++cnt; }
        ft.flat = (float) (std::exp (lg / cnt) / (am / cnt));
        // vector de timbre en dB relativo
        double mean = 0.0;
        for (int i = 0; i < nb; ++i)
        {
            double s = 0.0; int c = 0;
            for (int b = edge[(size_t) i]; b <= juce::jmax (edge[(size_t) i], edge[(size_t) i + 1] - 1); ++b) { s += add[(size_t) b]; ++c; }
            const float db = 20.0f * std::log10 ((float) (s / juce::jmax (1, c)) + 1.0e-6f);
            ft.v[(size_t) i] = db; mean += db;
        }
        mean /= nb;
        for (auto& x : ft.v) x -= (float) mean;
        // caida: tiempo hasta -35 dB. Si otro golpe llega antes, se extrapola con la pendiente medida hasta ahi.
        float peak = 0.0f;
        for (int k = 0; k < 3; ++k) peak = juce::jmax (peak, env[(size_t) juce::jmin (F - 1, f + k)]);
        {
            const int fMax = juce::jmin (fNext - 1, f + (int) (1.5 * sr / kH));
            int fe = f + 1;
            while (fe <= fMax && env[(size_t) fe] > peak * 3.0e-4f) ++fe;
            float ms = (float) ((fe - f) * kH * 1000.0 / sr);
            if (fe > fMax && fMax - f >= 2)   // llego otro golpe antes de que se apagara: extrapolar
            {
                const float dbDrop = 10.0f * std::log10 (peak / juce::jmax (env[(size_t) fMax], peak * 1.0e-6f) + 1.0e-9f);
                const float perFrame = dbDrop / (float) (fMax - f);
                ms = perFrame > 0.05f ? juce::jmin (1500.0f, 35.0f / perFrame * (float) (kH * 1000.0 / sr)) : 1500.0f;
            }
            ft.decayMs = ms;
        }
        {   // caida del grave sobre el fondo previo (bombo / 808)
            float bg = envLo[(size_t) juce::jmax (0, f - 1)];
            for (int k = 2; k <= 4; ++k) bg = juce::jmin (bg, envLo[(size_t) juce::jmax (0, f - k)]);
            float pkLo = 0.0f;
            for (int k = 0; k < 4; ++k) pkLo = juce::jmax (pkLo, envLo[(size_t) juce::jmin (F - 1, f + k)]);
            const float lim = bg + 0.0008f * juce::jmax (0.0f, pkLo - bg);
            const int fMaxL = juce::jmin (F - 1, f + (int) (1.0 * sr / kH));
            int fe = f + 3;
            while (fe < fMaxL && envLo[(size_t) fe] > lim) ++fe;
            ft.decayLoMs = (float) ((fe - f) * kH * 1000.0 / sr);
        }
        {   // cuanto del espectro (> 200 Hz) es percusivo: las consonantes de una voz o un sinte quedan bajas
            double qm = 0.0, mm = 1.0e-20;
            for (int k = 0; k < 3; ++k)
            {
                const int ff = juce::jmin (F - 1, f + k);
                for (int b = b200; b <= b16k; ++b) { const double q = Q (ff, b), m = sp.mag[(size_t) ff * kBins + (size_t) b]; qm += q * q; mm += m * m; }
            }
            ft.percRatio = (float) (qm / mm);
        }
        // limpieza: energia justo antes del golpe frente a su pico
        float pre = 0.0f;
        for (int k = 1; k <= 3; ++k) pre = juce::jmax (pre, env[(size_t) juce::jmax (0, f - k)]);
        ft.preRatio = pre / (peak + 1.0e-12f);
    }

    res->dbg.resize ((size_t) nOn);
    for (int h = 0; h < nOn; ++h) { auto& d = res->dbg[(size_t) h]; const auto& t = feats[(size_t) h]; d = { t.fr[0], t.fr[1], t.fr[2], t.fr[3], t.fr[4], t.centroid, t.flat, t.decayMs, t.peakHz, t.percRatio }; }
    // ---- 5) clasificacion ----
    res->hits.resize ((size_t) nOn);
    res->padCluster.fill (-1);
    for (int h = 0; h < nOn; ++h)
    {
        auto& ft = feats[(size_t) h];
        auto& hit = res->hits[(size_t) h];
        const float hiAll = ft.fr[3] + ft.fr[4];
        int fam = Perc;
        const bool hatLike = ft.fr[4] >= 0.45f && ft.centroid > 5500.0f;
        if (ft.peakHz <= 95.0f && ft.fr[0] > 0.30f) fam = Kick;
        else if (hatLike) fam = ft.decayMs >= 900.0f ? Cymbal : (ft.decayMs >= 150.0f ? HatO : HatC);
        else if (ft.fr[3] > ft.fr[4] && ft.fr[2] > 0.12f && ft.fr[0] < 0.10f && ft.fr[1] < 0.15f && ft.decayMs < 380.0f && ft.flat > 0.18f) fam = Clap;
        else if ((ft.fr[0] + ft.fr[1]) > 0.55f && hiAll < 0.25f) fam = Tom;
        else if ((ft.fr[1] + ft.fr[2]) > 0.28f && hiAll > 0.15f) fam = Snare;
        else if (hiAll > 0.70f) fam = ft.decayMs >= 150.0f ? HatO : HatC;
        hit.fam = fam;
    }

    // ---- 6) posicion exacta (en muestras) y nivel ----
    prog (0.78f, "AJUSTANDO");
    {
        std::vector<float> e ((size_t) len, 0.0f);   // envolvente rectificada, suavizada ~1 ms
        const int sm = juce::jmax (1, (int) (sr * 0.001));
        float a = 0.0f, prevIn = 0.0f;
        for (int i = 0; i < len; ++i)
        {
            const float x = mono (i);
            const float hp = x - prevIn * 0.995f; prevIn = x;   // quita el continuo y casi todo el grave sostenido
            a += (std::abs (hp) - a) / (float) sm;
            e[(size_t) i] = a;
        }
        for (int h = 0; h < nOn; ++h)
        {
            const int f = onFrames[(size_t) h];
            const int c0 = juce::jmax (0, f * kH - kN / 2 - 256), c1 = juce::jmin (len - 1, f * kH + kN / 2);
            int pkI = c0; float pkV = 0.0f;
            for (int i = c0; i <= c1; ++i) if (e[(size_t) i] > pkV) { pkV = e[(size_t) i]; pkI = i; }
            int s = pkI;
            while (s > c0 && e[(size_t) s] > pkV * 0.12f) --s;
            auto& hit = res->hits[(size_t) h];
            hit.start = juce::jmax (0, s - (int) (sr * 0.0015));
            hit.time = (double) hit.start / sr;
            float lv = 0.0f;
            for (int i = hit.start; i < juce::jmin (len, hit.start + (int) (sr * 0.04)); ++i) lv = juce::jmax (lv, std::abs (mono (i)));
            hit.level = lv;
        }
        for (int h = 0; h < nOn; ++h)
        {
            auto& hit = res->hits[(size_t) h];
            const int nxt = h + 1 < nOn ? res->hits[(size_t) h + 1].start : len;
            hit.gapMs = (float) ((nxt - hit.start) * 1000.0 / sr);
        }
    }

    // ---- 6b) duplicados: el mismo tipo de golpe a menos de 60 ms es el mismo golpe ----
    {
        std::vector<char> keep ((size_t) nOn, 1);
        for (int h = 0; h < nOn; ++h)
            for (int j = h + 1; j < nOn && (res->hits[(size_t) j].start - res->hits[(size_t) h].start) < (int) (0.060 * sr); ++j)
                if (keep[(size_t) j] && keep[(size_t) h] && res->hits[(size_t) j].fam == res->hits[(size_t) h].fam)
                {
                    // se queda el mas fuerte; si empatan, el primero
                    if (res->hits[(size_t) j].level > res->hits[(size_t) h].level * 1.25f) keep[(size_t) h] = 0; else keep[(size_t) j] = 0;
                }
        std::vector<Hit> nh; std::vector<Feat> nf; std::vector<std::array<float, 10>> nd;
        for (int h = 0; h < nOn; ++h) if (keep[(size_t) h]) { nh.push_back (res->hits[(size_t) h]); nf.push_back (feats[(size_t) h]); nd.push_back (res->dbg[(size_t) h]); }
        res->hits = std::move (nh); feats = std::move (nf); res->dbg = std::move (nd);
        nOn = (int) res->hits.size();
        for (int h = 0; h < nOn; ++h)
        {
            auto& hit = res->hits[(size_t) h];
            const int nxt = h + 1 < nOn ? res->hits[(size_t) h + 1].start : len;
            hit.gapMs = (float) ((nxt - hit.start) * 1000.0 / sr);
            // para bombos y toms lo que cuenta es el siguiente grave (un hat encima no corta el 808)
            int nl = len;
            if (hit.fam == Kick || hit.fam == Tom)
                for (int j = h + 1; j < nOn; ++j) if (res->hits[(size_t) j].fam == Kick || res->hits[(size_t) j].fam == Tom) { nl = res->hits[(size_t) j].start; break; }
            hit.gapLowMs = (float) ((nl - hit.start) * 1000.0 / sr);
        }
    }

    // ---- 7) agrupar por parecido dentro de cada familia ----
    prog (0.82f, "AGRUPANDO");
    struct Cluster { int fam; std::array<float, 24> c; int n = 0; std::vector<int> members; float weight = 0.0f; };
    std::vector<Cluster> clusters;
    {
        std::vector<int> order ((size_t) nOn);
        for (int i = 0; i < nOn; ++i) order[(size_t) i] = i;
        std::sort (order.begin(), order.end(), [&] (int a, int b) { return res->hits[(size_t) a].level > res->hits[(size_t) b].level; });
        for (int idx : order)
        {
            auto& hit = res->hits[(size_t) idx];
            const auto& v = feats[(size_t) idx].v;
            int best = -1; float bd = 1.0e9f;
            for (int c = 0; c < (int) clusters.size(); ++c)
            {
                if (clusters[(size_t) c].fam != hit.fam) continue;
                float d = 0.0f;
                for (int i = 0; i < nb; ++i) { const float x = v[(size_t) i] - clusters[(size_t) c].c[(size_t) i]; d += x * x; }
                d = std::sqrt (d / nb);
                if (d < bd) { bd = d; best = c; }
            }
            if (best < 0 || bd > 6.5f)
            {
                Cluster c; c.fam = hit.fam; c.c = v; best = (int) clusters.size(); clusters.push_back (c);
            }
            auto& cl = clusters[(size_t) best];
            cl.members.push_back (idx);
            for (int i = 0; i < nb; ++i) cl.c[(size_t) i] += (v[(size_t) i] - cl.c[(size_t) i]) / (float) (cl.members.size());
            hit.cluster = best;
        }
    }
    float maxLevel = 1.0e-6f;
    for (auto& h : res->hits) maxLevel = juce::jmax (maxLevel, h.level);
    for (int h = 0; h < nOn; ++h)
    {
        auto& hit = res->hits[(size_t) h];
        const auto& ft = feats[(size_t) h];
        hit.quality = juce::jmin ((hit.fam == Kick || hit.fam == Tom) ? hit.gapLowMs : hit.gapMs, 700.0f) / 700.0f * 1.2f - ft.preRatio * 2.0f + hit.level / maxLevel * 0.6f + ft.percRatio * 1.6f;
        ++res->counts[hit.fam];
    }
    for (auto& c : clusters)
    {
        for (int m : c.members) c.weight += res->hits[(size_t) m].level * (0.35f + feats[(size_t) m].percRatio);
    }

    // ---- 8) reparto en los 16 pads ----
    static const int slotPref[dsmp::kPads] = { Kick, Snare, HatC, HatO, Kick, Snare, HatC, Cymbal, Tom, Tom, Tom, Cymbal, Perc, Clap, Perc, Perc };
    std::vector<int> byWeight;
    for (int c = 0; c < (int) clusters.size(); ++c) byWeight.push_back (c);
    std::sort (byWeight.begin(), byWeight.end(), [&] (int a, int b) { return clusters[(size_t) a].weight > clusters[(size_t) b].weight; });
    std::array<int, dsmp::kPads> slotCluster; slotCluster.fill (-1);
    std::vector<bool> used (clusters.size(), false);
    for (int s = 0; s < dsmp::kPads; ++s)
        for (int c : byWeight)
            if (! used[(size_t) c] && clusters[(size_t) c].fam == slotPref[s] && clusters[(size_t) c].members.size() >= (clusters[(size_t) c].fam == Perc ? 3u : 2u))
            { slotCluster[(size_t) s] = c; used[(size_t) c] = true; break; }
    // si queda algun clus fuerte (con varios golpes) sin sitio, usa los pads vacios
    for (int c : byWeight)
    {
        if (used[(size_t) c] || clusters[(size_t) c].members.size() < 3) continue;
        for (int s = 0; s < dsmp::kPads; ++s)
            if (slotCluster[(size_t) s] < 0) { slotCluster[(size_t) s] = c; used[(size_t) c] = true; break; }
    }
    // pads que siguen vacios: aceptar clusters de 1-2 golpes
    for (int c : byWeight)
    {
        if (used[(size_t) c]) continue;
        for (int s = 0; s < dsmp::kPads; ++s)
            if (slotCluster[(size_t) s] < 0 && slotPref[s] == clusters[(size_t) c].fam) { slotCluster[(size_t) s] = c; used[(size_t) c] = true; break; }
    }

    // ---- 9) recorte y aislamiento ----
    prog (0.86f, "EXTRAYENDO");
    static const float maxMs[NumFam] = { 650.0f, 520.0f, 420.0f, 220.0f, 650.0f, 700.0f, 1500.0f, 520.0f };
    juce::dsp::FFT fft (11);
    const auto& w = hann();
    const int bLowKeep = hzBin (170.0f, sr);
    std::array<int, NumFam> famSeen {};
    for (int s = 0; s < dsmp::kPads; ++s)
    {
        if (cancel.load()) return res;
        const int c = slotCluster[(size_t) s];
        if (c < 0) continue;
        int bestM = clusters[(size_t) c].members.front();
        for (int m : clusters[(size_t) c].members)
            if (res->hits[(size_t) m].quality > res->hits[(size_t) bestM].quality) bestM = m;
        auto& hit = res->hits[(size_t) bestM];
        const int fam = hit.fam;

        const int s0 = hit.start;
        const int nxtStart = s0 + (int) (((fam == Kick || fam == Tom) ? hit.gapLowMs : hit.gapMs) * 0.001 * sr);
        int e0 = juce::jmin (len, s0 + (int) (maxMs[fam] * 0.001 * sr));
        const float decaySmp = feats[(size_t) bestM].decayMs * 0.001f * (float) sr * 1.15f;
        if (fam == Kick || fam == Tom) e0 = juce::jmin (e0, s0 + (int) juce::jmax (feats[(size_t) bestM].decayLoMs * 1.15f * 0.001f * (float) sr, (float) (0.12 * sr)));
        if (fam == HatC || fam == Snare || fam == Clap || fam == Perc) e0 = juce::jmin (e0, s0 + (int) juce::jmax (decaySmp, (float) (0.05 * sr)));
        if (nxtStart < len) e0 = juce::jmin (e0, juce::jmax (s0 + (int) (0.045 * sr), nxtStart - (int) (0.002 * sr)));
        const int n = e0 - s0;
        if (n < 64) continue;

        auto smp = std::make_shared<dsmp::Sample>();
        smp->sampleRate = sr;
        smp->data.setSize (2, n);
        smp->data.clear();

        if (prm.isolate == 0)
        {
            smp->data.copyFrom (0, 0, audio, 0, s0, n);
            smp->data.copyFrom (1, 0, audio, audio.getNumChannels() > 1 ? 1 : 0, s0, n);
        }
        else
        {
            // iSTFT de la region con la mascara percusiva (mismas ventanas que el analisis -> mismos frames)
            const int fA = juce::jmax (0, (s0 - kN) / kH), fB = juce::jmin (F - 1, (e0 + kN) / kH + 1);
            const int rs = fA * kH - kN / 2, rl = (fB - fA) * kH + kN;
            std::vector<float> outc[2] = { std::vector<float> ((size_t) rl, 0.0f), std::vector<float> ((size_t) rl, 0.0f) };
            std::vector<float> wsum ((size_t) rl, 0.0f);
            std::vector<std::complex<float>> inb ((size_t) kN), spec ((size_t) kN);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* x = audio.getReadPointer (audio.getNumChannels() > 1 ? ch : 0);
                for (int f = fA; f <= fB; ++f)
                {
                    const int fs = f * kH - kN / 2 - rs;   // inicio de la ventana dentro de la region
                    if (fs < 0 || fs + kN > rl) continue;
                    for (int i = 0; i < kN; ++i)
                    {
                        const int k = rs + fs + i;
                        inb[(size_t) i] = (k >= 0 && k < len) ? x[k] * w[(size_t) i] : 0.0f;
                    }
                    fft.perform (inb.data(), spec.data(), false);
                    const uint8_t* mk = sp.mask.data() + (size_t) f * kBins;
                    for (int b = 0; b < kBins; ++b)
                    {
                        float g = (float) mk[b] / 255.0f;
                        if (prm.isolate == 1) g = std::sqrt (g);
                        if ((fam == Kick || fam == Tom) && b < bLowKeep) g = 1.0f;   // el cuerpo grave del bombo / 808 es tonal: no se toca
                        spec[(size_t) b] *= g;
                        if (b > 0 && b < kN / 2) spec[(size_t) (kN - b)] = std::conj (spec[(size_t) b]);
                    }
                    fft.perform (spec.data(), inb.data(), true);
                    for (int i = 0; i < kN; ++i)
                    {
                        outc[ch][(size_t) (fs + i)] += inb[(size_t) i].real() * w[(size_t) i];
                        if (ch == 0) wsum[(size_t) (fs + i)] += w[(size_t) i] * w[(size_t) i];
                    }
                }
            }
            for (int i = 0; i < n; ++i)
            {
                const int k = s0 - rs + i;
                const float ws = juce::jmax (wsum[(size_t) k], 0.1f);
                smp->data.setSample (0, i, outc[0][(size_t) k] / ws);
                smp->data.setSample (1, i, outc[1][(size_t) k] / ws);
            }
        }

        // fade-in 1 ms, fade-out segun la familia, normalizar a -1 dBFS
        const int fi = juce::jmin (n / 4, (int) (0.001 * sr));
        const int fo = juce::jmin (n / 2, (int) ((fam == HatC ? 0.012 : (fam == Kick || fam == Snare || fam == Clap) ? 0.02 : 0.05) * sr));
        float pk = 1.0e-9f;
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = smp->data.getWritePointer (ch);
            for (int i = 0; i < fi; ++i) d[i] *= (float) i / (float) fi;
            for (int i = 0; i < fo; ++i) { const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) fo); d[n - 1 - i] *= g; }
            for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (d[i]));
        }
        smp->data.applyGain (0.891f / pk);

        const int k = ++famSeen[(size_t) fam];
        const int cnt = (int) std::count_if (slotCluster.begin(), slotCluster.end(), [&] (int cc) { return cc >= 0 && clusters[(size_t) cc].fam == fam; });
        smp->name = juce::String (familyName (fam)) + (cnt > 1 ? " " + juce::String (k) : juce::String());
        res->pads[(size_t) s] = smp;
        res->padFam[(size_t) s] = fam;
        res->padCount[(size_t) s] = (int) clusters[(size_t) c].members.size();
        res->padCluster[(size_t) s] = c;
        hit.pad = s;
    }
    prog (1.0f, "LISTO");
    return res;
}
}   // namespace dclone
