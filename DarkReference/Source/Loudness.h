#pragma once
// Loudness BS.1770-4 en bloques de 100 ms. Sin dependencias de JUCE.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dab
{
inline float energyToLufs (double e) { return e <= 1.0e-12 ? -200.0f : (float) (-0.691 + 10.0 * std::log10 (e)); }
inline double lufsToEnergy (double l) { return std::pow (10.0, (l + 0.691) / 10.0); }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

// Filtro K estéreo: devuelve la energía ponderada (L^2 + R^2) de cada muestra
struct KWeight
{
    Biquad sh[2], hp[2];
    void prepare (double sr)
    {
        const double pi = 3.14159265358979323846;
        for (int c = 0; c < 2; ++c)
        {
            {
                const double G = 3.99984385397, Q = 0.7071752369554196, fc = 1681.9744509555319;
                const double K = std::tan (pi * fc / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1.0 + K / Q + K * K;
                Biquad f;
                f.b0 = (Vh + Vb * K / Q + K * K) / a0; f.b1 = 2.0 * (K * K - Vh) / a0; f.b2 = (Vh - Vb * K / Q + K * K) / a0;
                f.a1 = 2.0 * (K * K - 1.0) / a0;       f.a2 = (1.0 - K / Q + K * K) / a0;
                sh[c] = f;
            }
            {
                const double Q = 0.5003270373253953, fc = 38.13547087613982, K = std::tan (pi * fc / sr), a0 = 1.0 + K / Q + K * K;
                Biquad f;
                f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0; f.a1 = 2.0 * (K * K - 1.0) / a0; f.a2 = (1.0 - K / Q + K * K) / a0;
                hp[c] = f;
            }
        }
    }
    inline double run (double l, double r)
    {
        const double a = hp[0].run (sh[0].run (l)), b = hp[1].run (sh[1].run (r));
        return a * a + b * b;
    }
};

// Media con gate absoluto (-70 LUFS) y relativo (-10 LU). get(i) entrega la energía del bloque i.
template <typename Get>
double gatedMean (int n, Get get)
{
    static const double absGate = lufsToEnergy (-70.0);
    double s = 0.0; int c = 0;
    for (int i = 0; i < n; ++i) { const double e = get (i); if (e > absGate) { s += e; ++c; } }
    if (c == 0) return 0.0;
    const double rel = 0.1 * s / c;
    s = 0.0; c = 0;
    for (int i = 0; i < n; ++i) { const double e = get (i); if (e > absGate && e >= rel) { s += e; ++c; } }
    return c > 0 ? s / c : 0.0;
}

// Medidor en vivo: short term (3 s) + memoria de los últimos 10 s con señal (para el MATCH)
struct LiveMeter
{
    static constexpr int kShort = 30, kMem = 100;
    void prepare (double sr) { k.prepare (sr); hop = std::max (1, (int) std::lround (sr * 0.1)); clear(); }
    void clear() { ring.fill (0.0); mem.fill (0.0); pos = filled = memPos = memN = cnt = 0; acc = 0.0; }
    void clearShort() { ring.fill (0.0); pos = filled = cnt = 0; acc = 0.0; }

    // true cuando se completó un bloque de 100 ms
    inline bool push (double l, double r)
    {
        acc += k.run (l, r);
        if (++cnt < hop) return false;
        const double e = acc / cnt;
        acc = 0.0; cnt = 0;
        ring[(size_t) pos] = e; pos = (pos + 1) % kShort; filled = std::min (filled + 1, kShort);
        static const double absGate = lufsToEnergy (-70.0);
        if (e > absGate) { mem[(size_t) memPos] = e; memPos = (memPos + 1) % kMem; memN = std::min (memN + 1, kMem); }
        return true;
    }
    float shortTerm() const
    {
        if (filled < 4) return -200.0f;
        double s = 0.0; for (int i = 0; i < kShort; ++i) s += ring[(size_t) i];
        return energyToLufs (s / filled);
    }
    int memoryBlocks() const { return memN; }
    double memoryEnergy() const { return gatedMean (memN, [this] (int i) { return mem[(size_t) i]; }); }

private:
    KWeight k;
    std::array<double, kShort> ring {};
    std::array<double, kMem> mem {};
    int hop = 4800, pos = 0, filled = 0, memPos = 0, memN = 0, cnt = 0;
    double acc = 0.0;
};
}
