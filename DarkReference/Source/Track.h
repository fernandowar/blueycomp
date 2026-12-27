#pragma once
// Referencia cargada: audio en float a la frecuencia del host + análisis (LUFS, picos, forma de onda).
// El audio vive en un archivo temporal mapeado en memoria: 16 temas no se comen la RAM del proyecto.
#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>
#include <numeric>
#include "Loudness.h"

namespace dab
{
struct Track
{
    static constexpr int kBins = 1600;
    double sr = 0.0;
    juce::int64 length = 0;
    const float* data = nullptr;          // L R L R ...
    std::vector<double> blocks;           // energía K cada 100 ms
    std::vector<float> blockPeak;         // pico de cada bloque
    double loudestSec = 0.0;              // dónde empiezan los 10 s más fuertes
    double integratedE = 0.0;
    float integrated = -200.0f, peak = 0.0f;
    std::vector<float> wave;              // pico por columna, 0..1

    ~Track() { map.reset(); temp.deleteFile(); }

    double seconds() const { return sr > 0.0 ? (double) length / sr : 0.0; }
    double rangeEnergy (double s0, double s1) const
    {
        const int a = juce::jlimit (0, (int) blocks.size(), (int) std::floor (s0 * 10.0));
        const int b = juce::jlimit (a, (int) blocks.size(), (int) std::ceil (s1 * 10.0));
        return gatedMean (b - a, [&] (int i) { return blocks[(size_t) (a + i)]; });
    }

    float rangePeak (double s0, double s1) const
    {
        const int a = juce::jlimit (0, (int) blockPeak.size(), (int) std::floor (s0 * 10.0));
        const int b = juce::jlimit (a, (int) blockPeak.size(), (int) std::ceil (s1 * 10.0));
        return b > a ? *std::max_element (blockPeak.begin() + a, blockPeak.begin() + b) : peak;
    }

    static juce::File tempFolder() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DarkReference"); }

    // Decodifica + remuestrea + analiza. progress 0..1; cancel() -> true aborta. nullptr si falla.
    static std::shared_ptr<Track> load (juce::AudioFormatManager& fm, const juce::File& f, double hostRate,
                                        std::atomic<float>& progress, const std::function<bool()>& cancel)
    {
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr || rd->lengthInSamples <= 0 || rd->sampleRate <= 0.0 || rd->numChannels == 0) return {};

        auto t = std::make_shared<Track>();
        t->sr = hostRate;
        tempFolder().createDirectory();
        t->temp = tempFolder().getChildFile (juce::Uuid().toString() + ".raw");
        {
            juce::FileOutputStream os (t->temp, 1 << 18);
            if (os.failedToOpen() || ! t->decode (*rd, os, progress, cancel)) return {};
            os.flush();
            if (os.getStatus().failed()) return {};
        }
        if (t->length <= 0) return {};
        t->map = std::make_unique<juce::MemoryMappedFile> (t->temp, juce::MemoryMappedFile::readOnly);
        if (t->map->getData() == nullptr || (juce::int64) t->map->getSize() < t->length * 8) return {};
        t->data = static_cast<const float*> (t->map->getData());
       #if ! JUCE_WINDOWS
        t->temp.deleteFile();   // sigue vivo mientras esté mapeado; si el DAW se cae no queda basura
       #endif
        t->analyse();
        if (cancel()) return {};
        progress = 1.0f;
        return t;
    }

private:
    juce::File temp;
    std::unique_ptr<juce::MemoryMappedFile> map;

    bool decode (juce::AudioFormatReader& rd, juce::OutputStream& os, std::atomic<float>& progress, const std::function<bool()>& cancel)
    {
        const int inRate = juce::roundToInt (rd.sampleRate), outRate = juce::roundToInt (sr);
        const juce::int64 inLen = rd.lengthInSamples;
        constexpr int kChunk = 32768;
        juce::AudioBuffer<float> in (2, kChunk);
        std::vector<float> out;

        auto readChunk = [&] (juce::int64 pos, int n)
        {
            in.clear();
            rd.read (&in, 0, n, pos, true, true);   // un archivo mono queda copiado en L y R
        };

        if (inRate == outRate)   // misma frecuencia: copia exacta, sin tocar una muestra
        {
            for (juce::int64 p = 0; p < inLen; p += kChunk)
            {
                if (cancel()) return false;
                const int n = (int) std::min<juce::int64> (kChunk, inLen - p);
                readChunk (p, n);
                out.resize ((size_t) n * 2);
                for (int i = 0; i < n; ++i) { out[(size_t) i * 2] = in.getSample (0, i); out[(size_t) i * 2 + 1] = in.getSample (1, i); }
                if (! os.write (out.data(), out.size() * sizeof (float))) return false;
                progress = 0.9f * (float) (p + n) / (float) inLen;
            }
            length = inLen;
            return true;
        }

        // remuestreo polifásico sinc + Kaiser (rechazo ~100 dB)
        const int g = std::gcd (inRate, outRate), L = outRate / g, M = inRate / g;
        const double cutoff = std::min (1.0, (double) outRate / inRate) * 0.97;
        const int half = (int) std::ceil (64.0 / std::min (1.0, (double) outRate / inRate)), taps = half * 2;
        const double beta = 10.0;
        auto bessel = [] (double x) { double s = 1.0, q = 1.0; for (int k = 1; k < 40; ++k) { q *= (x / (2.0 * k)) * (x / (2.0 * k)); s += q; } return s; };
        const double i0b = bessel (beta);
        std::vector<float> fir ((size_t) L * (size_t) taps);
        for (int ph = 0; ph < L; ++ph)
        {
            double sum = 0.0;
            std::vector<double> h ((size_t) taps);
            for (int k = 0; k < taps; ++k)
            {
                const double x = (double) (k - half + 1) - (double) ph / L, w = x / half;
                const double sinc = std::abs (x) < 1.0e-9 ? cutoff : std::sin (juce::MathConstants<double>::pi * cutoff * x) / (juce::MathConstants<double>::pi * x);
                h[(size_t) k] = std::abs (w) >= 1.0 ? 0.0 : sinc * bessel (beta * std::sqrt (1.0 - w * w)) / i0b;
                sum += h[(size_t) k];
            }
            for (int k = 0; k < taps; ++k) fir[(size_t) ph * (size_t) taps + (size_t) k] = (float) (h[(size_t) k] / sum);
        }

        // hist guarda la entrada desde la muestra absoluta "base"
        std::vector<float> hist[2];
        juce::int64 base = -(juce::int64) half, readPos = 0;
        for (auto& h : hist) h.assign ((size_t) half, 0.0f);
        const juce::int64 outLen = (inLen * L + M - 1) / M;
        juce::int64 o = 0;
        while (o < outLen)
        {
            if (cancel()) return false;
            const int n = (int) std::min<juce::int64> (kChunk, std::max<juce::int64> (0, inLen - readPos));
            const int add = n > 0 ? n : taps;
            if (n > 0) readChunk (readPos, n); else in.clear();
            for (int c = 0; c < 2; ++c) hist[c].insert (hist[c].end(), in.getReadPointer (c), in.getReadPointer (c) + add);
            readPos += add;

            out.clear();
            while (o < outLen)
            {
                const juce::int64 num = o * M, ip = num / L;
                const int ph = (int) (num % L);
                const juce::int64 first = ip - half + 1 - base;
                if (first + taps > (juce::int64) hist[0].size()) break;
                const float* h = fir.data() + (size_t) ph * (size_t) taps;
                for (int c = 0; c < 2; ++c)
                {
                    const float* x = hist[c].data() + first;
                    float lane[8] {};
                    int k = 0;
                    for (; k + 8 <= taps; k += 8) for (int j = 0; j < 8; ++j) lane[j] += h[k + j] * x[k + j];
                    float a = 0.0f; for (float v : lane) a += v;
                    for (; k < taps; ++k) a += h[k] * x[k];
                    out.push_back (a);
                }
                ++o;
            }
            if (! out.empty() && ! os.write (out.data(), out.size() * sizeof (float))) return false;
            const juce::int64 keepFrom = (o * M) / L - half + 1, drop = std::min<juce::int64> (keepFrom - base, (juce::int64) hist[0].size());
            if (drop > 0) { for (auto& h : hist) h.erase (h.begin(), h.begin() + (std::ptrdiff_t) drop); base += drop; }
            progress = 0.9f * (float) o / (float) outLen;
        }
        length = outLen;
        return true;
    }

    void analyse()
    {
        KWeight k; k.prepare (sr);
        const int hop = std::max (1, (int) std::lround (sr * 0.1));
        wave.assign (kBins, 0.0f);
        double acc = 0.0; int c = 0; float bp = 0.0f;
        for (juce::int64 i = 0; i < length; ++i)
        {
            const float l = data[i * 2], r = data[i * 2 + 1], p = std::max (std::abs (l), std::abs (r));
            peak = std::max (peak, p); bp = std::max (bp, p);
            auto& w = wave[(size_t) std::min<juce::int64> (kBins - 1, i * kBins / length)];
            w = std::max (w, p);
            acc += k.run (l, r);
            if (++c == hop) { blocks.push_back (acc / hop); blockPeak.push_back (bp); acc = 0.0; c = 0; bp = 0.0f; }
        }
        if (blocks.empty()) { blocks.push_back (c > 0 ? acc / c : 0.0); blockPeak.push_back (bp); }
        double sum = 0.0, best = 0.0;
        for (int i = 0; i < (int) blocks.size(); ++i)
        {
            sum += blocks[(size_t) i] - (i >= 100 ? blocks[(size_t) i - 100] : 0.0);
            if (i >= 99 && sum > best * 1.0001) { best = sum; loudestSec = (i - 99) * 0.1; }
        }
        // integrado: ventanas de 400 ms con 75 % de solape
        const int n = (int) blocks.size() - 3;
        integratedE = n > 0 ? gatedMean (n, [this] (int i) { const auto j = (size_t) i; return 0.25 * (blocks[j] + blocks[j + 1] + blocks[j + 2] + blocks[j + 3]); })
                            : gatedMean ((int) blocks.size(), [this] (int i) { return blocks[(size_t) i]; });
        integrated = energyToLufs (integratedE);
    }
};
}
