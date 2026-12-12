#pragma once
// Medidor de loudness estilo mastering (ITU-R BS.1770-4 / EBU R128): momentary (400 ms), short-term (3 s),
// integrated (con gates -70 LUFS y -10 LU) y true peak (4x oversampling). Sin dependencias de JUCE.
#include <cmath>
#include <algorithm>
#include <vector>

namespace bsl
{
struct Bq
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

struct LoudMeter
{
    // resultados (LUFS / dBTP); -200 = sin dato
    float momentary = -200.0f, shortTerm = -200.0f, integrated = -200.0f, truePeak = -200.0f;

    void prepare (double sr)
    {
        sampleRate = sr;
        const double pi = 3.14159265358979323846;
        // etapa 1: shelf agudo (pre-filtro K)
        {
            const double G = 3.99984385397, Q = 0.7071752369554196, fc = 1681.9744509555319;
            const double K = std::tan (pi * fc / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& f : sh) { f.b0 = (Vh + Vb * K / Q + K * K) / a0; f.b1 = 2.0 * (K * K - Vh) / a0; f.b2 = (Vh - Vb * K / Q + K * K) / a0;
                                 f.a1 = 2.0 * (K * K - 1.0) / a0; f.a2 = (1.0 - K / Q + K * K) / a0; }
        }
        // etapa 2: pasa-altos RLB
        {
            const double Q = 0.5003270373253953, fc = 38.13547087613982;
            const double K = std::tan (pi * fc / sr), a0 = 1.0 + K / Q + K * K;
            for (auto& f : hp) { f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0; f.a1 = 2.0 * (K * K - 1.0) / a0; f.a2 = (1.0 - K / Q + K * K) / a0; }
        }
        // interpolador true-peak 4x: FIR sinc con ventana de Kaiser-ish (Hann), 16 taps por fase
        for (int ph = 0; ph < 4; ++ph)
            for (int t = 0; t < kTaps; ++t)
            {
                const double pos = (double) (t - kTaps / 2 + 1) - (double) ph / 4.0;   // distancia al punto interpolado
                const double sinc = std::abs (pos) < 1.0e-9 ? 1.0 : std::sin (pi * pos) / (pi * pos);
                const double w = 0.5 + 0.5 * std::cos (pi * pos / (double) (kTaps / 2 + 1));
                fir[ph][t] = (float) (sinc * w);
            }
        hop = std::max (1, (int) std::lround (0.1 * sr));
        resetAll();
    }

    void resetAll()
    {
        for (auto& f : sh) f.reset();
        for (auto& f : hp) f.reset();
        for (auto& v : hist) v = 0.0f;
        std::fill (std::begin (ring), std::end (ring), 0.0);
        std::fill (std::begin (th), std::end (th), 0.0f);
        sumE = 0.0; cnt = 0; ringPos = 0; filled = 0; thPos = 0;
        momentary = shortTerm = integrated = truePeak = -200.0f;
        tpMax = 0.0f;
        binsTotal = 0;
    }
    void resetIntegrated() { for (auto& v : hist) v = 0.0f; integrated = -200.0f; binsTotal = 0; tpMax = 0.0f; truePeak = -200.0f; }

    inline void process (float l, float r)
    {
        // true peak
        for (int c = 0; c < 2; ++c)
        {
            float* h = thist[c];
            h[thPos] = c == 0 ? l : r;
            for (int ph = 0; ph < 4; ++ph)
            {
                float acc = 0.0f;
                for (int t = 0; t < kTaps; ++t) acc += fir[ph][t] * h[(thPos - (kTaps - 1) + t + kHist) % kHist];
                tpMax = std::max (tpMax, std::abs (acc));
            }
        }
        thPos = (thPos + 1) % kHist;
        // ponderacion K y energia
        const double zl = hp[0].run (sh[0].run ((double) l)), zr = hp[1].run (sh[1].run ((double) r));
        sumE += zl * zl + zr * zr;
        if (++cnt >= hop)
        {
            ring[ringPos] = sumE / (double) cnt; sumE = 0.0; cnt = 0;
            ringPos = (ringPos + 1) % kRing; filled = std::min (filled + 1, kRing);
            auto meanLast = [&] (int n)
            {
                double s = 0.0;
                for (int i = 0; i < n; ++i) s += ring[(ringPos - 1 - i + kRing * 2) % kRing];
                return s / (double) n;
            };
            auto toL = [] (double e) { return e <= 1.0e-12 ? -200.0f : (float) (-0.691 + 10.0 * std::log10 (e)); };
            momentary = toL (meanLast (4));
            shortTerm = filled >= 4 ? toL (meanLast (std::min (filled, 30))) : -200.0f;
            if (filled >= 4)
            {
                const float lb = toL (meanLast (4));
                if (lb > -70.0f) { const int bin = std::min (kBins - 1, (int) ((lb + 70.0f) * 10.0f)); hist[bin] += 1.0f; ++binsTotal; }
                computeIntegrated();
            }
            truePeak = tpMax > 1.0e-6f ? 20.0f * std::log10 (tpMax) : -200.0f;
        }
    }

private:
    static constexpr int kTaps = 16, kHist = 32, kRing = 30, kBins = 800;
    void computeIntegrated()
    {
        auto binE = [] (int i) { return std::pow (10.0, ((double) i / 10.0 - 70.0 + 0.05 + 0.691) / 10.0); };
        double s = 0.0, n = 0.0;
        for (int i = 0; i < kBins; ++i) if (hist[i] > 0.0f) { s += hist[i] * binE (i); n += hist[i]; }
        if (n < 1.0) { integrated = -200.0f; return; }
        const double relGate = -0.691 + 10.0 * std::log10 (s / n) - 10.0;
        double s2 = 0.0, n2 = 0.0;
        for (int i = 0; i < kBins; ++i)
            if (hist[i] > 0.0f && (double) i / 10.0 - 70.0 + 0.05 >= relGate) { s2 += hist[i] * binE (i); n2 += hist[i]; }
        integrated = n2 < 1.0 ? -200.0f : (float) (-0.691 + 10.0 * std::log10 (s2 / n2));
    }

    double sampleRate = 48000.0;
    Bq sh[2], hp[2];
    float fir[4][kTaps] {};
    float thist[2][kHist] {};
    int thPos = 0;
    float tpMax = 0.0f;
    int hop = 4800, cnt = 0, ringPos = 0, filled = 0;
    double sumE = 0.0, ring[kRing] {};
    float th[1] {};
    float hist[kBins] {};
    int binsTotal = 0;
};
}
