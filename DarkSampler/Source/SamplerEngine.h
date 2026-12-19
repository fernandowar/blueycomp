#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <memory>

// Motor del sampler de baterías: 16 pads, una voz por pad (como un sampler clásico),
// con la cadena: sample -> convertidor (bits / sample rate) -> filtro de 4 polos -> drive -> envolvente.
namespace dsmp
{
constexpr int kPads = 16;
constexpr int kFirstNote = 36;   // C1 = pad 1 (igual que una MPC)

struct Sample
{
    juce::AudioBuffer<float> data;   // siempre 2 canales
    double sampleRate = 44100.0;
    juce::String name;
    juce::String path;       // archivo de origen (para pasar al anterior / siguiente de la carpeta)
    int length() const noexcept { return data.getNumSamples(); }
};

struct PadSettings
{
    float tuneSemis = 0.0f;   // -12..+12
    float levelDb   = 0.0f;   // -60..+6
    float pan       = 0.0f;   // -1..+1
    float start     = 0.0f;   // 0..0.95 (fracción del sample)
    float decay     = 1.0f;   // 1 = sin decay (suena todo el sample)
    float cutoff    = 1.0f;   // 1 = filtro abierto (bypass)
    float res       = 0.0f;
    float drive     = 0.0f;
    int   bits      = 0;      // 0 = 16 bit, 1 = 12 bit, 2 = 8 bit
    int   rate      = 0;      // 0 = sin reducción, 1 = 32k, 2 = 26k, 3 = 22k, 4 = 16k
    int   choke     = 0;      // 0 = ninguno, 1..4 = grupo de mute (hi-hats)
};

inline float fastTanh (float x) noexcept
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float rateHz (int r) noexcept
{
    static const float tab[5] = { 0.0f, 32000.0f, 26040.0f, 22050.0f, 16000.0f };
    return tab[juce::jlimit (0, 4, r)];
}

struct Ladder4
{
    float s[4] { 0, 0, 0, 0 };
    void reset() noexcept { s[0] = s[1] = s[2] = s[3] = 0.0f; }
    float process (float in, float g, float k) noexcept
    {
        const float y0 = fastTanh (in - k * s[3]);
        s[0] += g * (y0 - fastTanh (s[0]));
        s[1] += g * (fastTanh (s[0]) - fastTanh (s[1]));
        s[2] += g * (fastTanh (s[1]) - fastTanh (s[2]));
        s[3] += g * (fastTanh (s[2]) - fastTanh (s[3]));
        return s[3];
    }
};

struct Voice
{
    std::shared_ptr<const Sample> smp;
    bool active = false;
    int pad = 0;
    double pos = 0.0;
    float vel = 1.0f;
    int age = 0;              // muestras desde el inicio (para el fade-in anti click)
    float decayEnv = 1.0f;
    float chokeGain = 1.0f;
    bool choking = false;
    Ladder4 lp[2];
    float holdL = 0.0f, holdR = 0.0f;
    double holdPhase = 1.0;

    void start (std::shared_ptr<const Sample> s, int padIndex, float velocity, float startFrac)
    {
        smp = std::move (s);
        pad = padIndex;
        vel = velocity;
        pos = smp ? std::floor ((double) smp->length() * (double) startFrac) : 0.0;
        age = 0; decayEnv = 1.0f; chokeGain = 1.0f; choking = false;
        lp[0].reset(); lp[1].reset();
        holdL = holdR = 0.0f; holdPhase = 1.0;
        active = smp != nullptr && smp->length() > 1;
    }

    static float hermite (const float* d, int n, double p) noexcept
    {
        const int i = (int) p;
        const float f = (float) (p - (double) i);
        auto at = [&] (int k) { return d[juce::jlimit (0, n - 1, k)]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c0 = y1, c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    // Suma n muestras estéreo en (l, r). Devuelve false cuando la voz terminó.
    void render (const PadSettings& ps, double hostRate, float* l, float* r, int n) noexcept
    {
        if (! active || ! smp) return;
        const int len = smp->length();
        const float* dl = smp->data.getReadPointer (0);
        const float* dr = smp->data.getReadPointer (1);

        const double inc = std::pow (2.0, (double) ps.tuneSemis / 12.0) * smp->sampleRate / hostRate;
        const float lvl = juce::Decibels::decibelsToGain (ps.levelDb, -60.0f) * vel;
        const float angle = (ps.pan * 0.5f + 0.5f) * juce::MathConstants<float>::halfPi;
        const float gl = std::cos (angle), gr = std::sin (angle);

        const bool filterOn = ps.cutoff < 0.999f || ps.res > 0.001f;
        const float fc = 40.0f * std::pow (18000.0f / 40.0f, ps.cutoff);
        const float g = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * juce::jmin (fc, 0.45f * (float) hostRate) / (float) hostRate);
        const float k = ps.res * 3.8f;
        const float resMakeup = 1.0f + 0.45f * ps.res;

        const float drv = 1.0f + ps.drive * 5.0f;
        const float drvNorm = ps.drive > 0.001f ? 1.0f / fastTanh (drv) : 1.0f;

        const float levels = std::pow (2.0f, (ps.bits == 0 ? 15.0f : (ps.bits == 1 ? 11.0f : 7.0f)));
        const bool crush = ps.bits > 0;
        const float holdRate = rateHz (ps.rate);
        const double holdInc = holdRate > 0.0f ? (double) holdRate / hostRate : 1.0;

        float decayCoef = 1.0f;
        if (ps.decay < 0.999f)
        {
            const float tau = 0.008f * std::pow (750.0f, ps.decay);
            decayCoef = std::exp (-1.0f / (tau * (float) hostRate));
        }
        const float chokeCoef = std::exp (-1.0f / (0.005f * (float) hostRate));

        for (int i = 0; i < n; ++i)
        {
            if (pos >= (double) (len - 1)) { active = false; break; }

            float sl = hermite (dl, len, pos);
            float sr = hermite (dr, len, pos);
            pos += inc;

            // convertidor: reducción de sample rate (zero-order hold) y de profundidad de bits
            if (holdInc < 1.0)
            {
                holdPhase += holdInc;
                if (holdPhase >= 1.0) { holdPhase -= 1.0; holdL = sl; holdR = sr; }
                sl = holdL; sr = holdR;
            }
            if (crush)
            {
                sl = std::round (sl * levels) / levels;
                sr = std::round (sr * levels) / levels;
            }

            if (filterOn)
            {
                sl = lp[0].process (sl, g, k) * resMakeup;
                sr = lp[1].process (sr, g, k) * resMakeup;
            }
            if (ps.drive > 0.001f)
            {
                sl = fastTanh (sl * drv) * drvNorm;
                sr = fastTanh (sr * drv) * drvNorm;
            }

            float env = decayEnv;
            decayEnv *= decayCoef;
            if (age < 64) env *= (float) age / 64.0f;                 // fade-in anti click
            const int remaining = (int) ((double) (len - 1) - pos);
            if (remaining < 96) env *= (float) juce::jmax (0, remaining) / 96.0f;   // fade-out final
            if (choking) { chokeGain *= chokeCoef; env *= chokeGain; if (chokeGain < 1.0e-3f) { active = false; break; } }
            ++age;

            const float a = lvl * env;
            // mono -> los dos canales iguales; el pan es de potencia constante
            l[i] += sl * a * gl * 1.41421356f;
            r[i] += sr * a * gr * 1.41421356f;

            if (decayEnv < 1.0e-5f) { active = false; break; }
        }
    }
};

// Renderiza un pad completo fuera de línea (para exportar con el sonido aplicado).
inline juce::AudioBuffer<float> renderPadOffline (std::shared_ptr<const Sample> smp, const PadSettings& ps, double rate)
{
    juce::AudioBuffer<float> out (2, 0);
    if (! smp) return out;
    const double inc = std::pow (2.0, (double) ps.tuneSemis / 12.0) * smp->sampleRate / rate;
    const int maxLen = (int) ((double) smp->length() / juce::jmax (0.05, inc)) + (int) (rate * 0.05);
    out.setSize (2, juce::jmin (maxLen, (int) (rate * 30.0)), false, true, false);
    Voice v;
    v.start (smp, 0, 1.0f, ps.start);
    int done = 0;
    while (v.active && done < out.getNumSamples())
    {
        const int n = juce::jmin (512, out.getNumSamples() - done);
        v.render (ps, rate, out.getWritePointer (0) + done, out.getWritePointer (1) + done, n);
        done += n;
    }
    // recorta el silencio final
    int last = out.getNumSamples() - 1;
    while (last > 0 && std::abs (out.getSample (0, last)) < 1.0e-5f && std::abs (out.getSample (1, last)) < 1.0e-5f) --last;
    out.setSize (2, juce::jmax (1, last + 1), true, true, false);
    return out;
}
} // namespace dsmp
