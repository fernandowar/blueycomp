#pragma once
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include "Tuner.h"

// Detector de tonalidad: cromagrama por picos espectrales comparado con perfiles de tonalidad mayor/menor.
// El hilo de audio solo deja muestras en una cola; el analisis corre en el hilo de mensajes.
namespace vox
{
    class KeyDetector
    {
    public:
        static constexpr int kOrder = 13, kSize = 1 << kOrder, kHop = 2048;

        void prepare (double sr)
        {
            dec = std::max (1, (int) std::lround (sr / 11025.0)); rate.store (sr / dec);
            a.lowPass (sr, 3200.0, 0.5412); b.lowPass (sr, 3200.0, 1.3066); a.reset(); b.reset(); cnt = 0;
        }
        void push (const float* l, const float* r, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const float y = b.process (a.process (r != nullptr ? 0.5f * (l[i] + r[i]) : l[i]));
                if (++cnt < dec) continue;
                cnt = 0;
                const auto w = fifo.write (1);
                if (w.blockSize1 > 0) store[(size_t) w.startIndex1] = y;
            }
        }
        // modo voz: nota cantada que ya midio el afinador (los armonicos de una voz sola engañan al cromagrama)
        void pushNote (float midi, float seconds)
        {
            const int n = (int) std::lround (midi); const float dev = midi - (float) n;
            auto& x = noteAcc[(size_t) (((n % 12) + 12) % 12)]; x.store (x.load() + seconds * std::exp (-dev * dev / 0.10f));
            noteSecs.store (noteSecs.load() + seconds);
        }
        void setVoiceMode (bool on) { voiceMode.store (on); }
        void restart() { pendingReset.store (true); }

        struct Result { int key = -1; bool minor = true; float confidence = 0, seconds = 0; };

        // hilo de mensajes
        Result update()
        {
            if (pendingReset.exchange (false)) { chroma.fill (0); frames = 0; filled = 0; res = {}; fifo.reset(); for (auto& x : noteAcc) x.store (0); noteSecs.store (0); }
            if (voiceMode.load())
            {
                float s = 0; for (int i = 0; i < 12; ++i) { chroma[(size_t) i] = noteAcc[(size_t) i].load(); s += chroma[(size_t) i]; }
                if (s > 0.5f) classify (noteSecs.load());
                return res;
            }
            for (;;)
            {
                const int need = filled < kSize ? kSize - filled : 0;
                if (fifo.getNumReady() < std::max (1, need)) break;
                if (need > 0)
                {
                    const auto rd = fifo.read (need);
                    for (int i = 0; i < rd.blockSize1; ++i) frame[(size_t) filled++] = store[(size_t) (rd.startIndex1 + i)];
                    for (int i = 0; i < rd.blockSize2; ++i) frame[(size_t) filled++] = store[(size_t) (rd.startIndex2 + i)];
                }
                analyse();
                std::move (frame.begin() + kHop, frame.begin() + kSize, frame.begin()); filled = kSize - kHop;
            }
            return res;
        }
        const std::array<float, 12>& getChroma() const { return chroma; }

    private:
        void analyse()
        {
            float e = 0; for (float v : frame) e += v * v;
            if (e / kSize < 1.0e-7f) return;                                       // silencio: no cuenta
            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
            std::copy (frame.begin(), frame.end(), fftBuf.begin());
            window.multiplyWithWindowingTable (fftBuf.data(), (size_t) kSize);
            fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
            const float hz = (float) (rate.load() / kSize);
            std::array<float, 12> c {}; float mx = 0;
            const int lo = (int) (60.0f / hz), hi = std::min (kSize / 2 - 2, (int) (2100.0f / hz));
            for (int k = lo; k < hi; ++k) mx = std::max (mx, fftBuf[(size_t) k]);
            if (mx <= 0) return;
            for (int k = lo; k < hi; ++k)
            {
                const float y = fftBuf[(size_t) k], p = fftBuf[(size_t) k - 1], q = fftBuf[(size_t) k + 1];
                if (y <= p || y < q || y < 0.02f * mx) continue;
                const float den = p - 2 * y + q, off = std::abs (den) > 1e-9f ? 0.5f * (p - q) / den : 0.0f;
                const float f = ((float) k + off) * hz, m = 69.0f + 12.0f * std::log2 (f / 440.0f);
                const int n = (int) std::lround (m); const float dev = m - (float) n;
                const float w = std::exp (-dev * dev / 0.08f) * (f > 700.0f ? 700.0f / f : 1.0f);   // los armonicos altos pesan menos
                c[(size_t) (((n % 12) + 12) % 12)] += w * std::sqrt (y / mx);
            }
            float s = 0; for (float v : c) s += v; if (s <= 0) return;
            const float keep = std::exp (-(float) kHop / ((float) rate.load() * 25.0f));       // memoria de ~25 s
            for (int i = 0; i < 12; ++i) chroma[(size_t) i] = chroma[(size_t) i] * keep + c[(size_t) i] / s;
            ++frames;
            classify ((float) (frames * kHop / rate.load()));
        }
        void classify (float secs)
        {
            static const float maj[12] { .748f, .060f, .488f, .082f, .670f, .460f, .096f, .715f, .104f, .366f, .057f, .400f };
            static const float mnr[12] { .712f, .084f, .474f, .618f, .049f, .460f, .105f, .747f, .404f, .067f, .330f, .180f };
            float score[24];
            for (int k = 0; k < 24; ++k)
            {
                const float* p = k < 12 ? maj : mnr; float ma = 0, mb = 0;
                for (int i = 0; i < 12; ++i) { ma += chroma[(size_t) i]; mb += p[i]; } ma /= 12; mb /= 12;
                float ab = 0, aa = 1e-9f, bb = 1e-9f;
                for (int i = 0; i < 12; ++i) { const float x = chroma[(size_t) ((i + k) % 12)] - ma, y = p[i] - mb; ab += x * y; aa += x * x; bb += y * y; }
                // energia fuera de las 7 notas de la escala: es lo que mas se nota al afinar
                static const int inMaj = 0xAB5, inMin = 0x5AD; float outE = 0, all = 1e-9f;
                for (int i = 0; i < 12; ++i) { const float x = chroma[(size_t) ((i + k) % 12)]; all += x; if ((((k < 12 ? inMaj : inMin) >> i) & 1) == 0) outE += x; }
                score[k] = ab / std::sqrt (aa * bb) - 1.5f * outE / all;
            }
            int best = 0; for (int k = 1; k < 24; ++k) if (score[k] > score[best]) best = k;
            // relativa mayor/menor (mismas notas): en musica urbana, casi empatadas gana la menor
            if (best < 12 && score[12 + (best + 9) % 12] > score[best] - 0.05f) best = 12 + (best + 9) % 12;
            // la relativa comparte las mismas notas: no resta confianza
            const int rel = best < 12 ? 12 + (best + 9) % 12 : (best - 12 + 3) % 12;
            float second = -1; for (int k = 0; k < 24; ++k) if (k != best && k != rel) second = std::max (second, score[k]);
            res.key = best % 12; res.minor = best >= 12;
            res.seconds = secs;
            const float margin = juce::jlimit (0.0f, 1.0f, (score[best] - second) / 0.16f), fit = juce::jlimit (0.0f, 1.0f, (score[best] - 0.35f) / 0.45f);
            res.confidence = margin * fit * juce::jmin (1.0f, res.seconds / 6.0f);
        }

        std::array<std::atomic<float>, 12> noteAcc {}; std::atomic<float> noteSecs { 0 }; std::atomic<bool> voiceMode { true };
        int dec = 4, cnt = 0, filled = 0, frames = 0; std::atomic<double> rate { 11025.0 };
        Biquad a, b;
        juce::AbstractFifo fifo { 1 << 16 }; std::vector<float> store = std::vector<float> (1 << 16);
        std::array<float, kSize> frame {}; std::array<float, 12> chroma {};
        juce::dsp::FFT fft { kOrder }; std::vector<float> fftBuf = std::vector<float> (2 * kSize);
        juce::dsp::WindowingFunction<float> window { (size_t) kSize, juce::dsp::WindowingFunction<float>::hann };
        std::atomic<bool> pendingReset { false }; Result res;
    };
}
