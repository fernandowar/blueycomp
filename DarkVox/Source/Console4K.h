#pragma once
#include <juce_dsp/juce_dsp.h>
#include "IronEngine.h"

// Saturacion del Dark 4K, mismo algoritmo, siempre activa y sin controles, pero sutil: se mezcla en paralelo (kAmount)
// y lo que agrega se suaviza sobre 5 kHz para que el AIR no levante aspereza. Con kAmount = 1 y sin suavizar es identica:
//   1) transformador (IronEngine, 4x): drive +3 dB, mezcla 50 %
//   2) etapa del Dark VCA: tanh con drive 1.25, tolerancias L/R, bloqueo de DC y DEPTH 0.4
// Si se ajusta en el Dark 4K, hay que copiar el cambio aca.
class Console4K
{
public:
    void prepare (double sr, int block)
    {
        maxBlock = block;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, kIronOrder, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        os->initProcessing ((size_t) maxBlock); lat = (int) std::lround (os->getLatencyInSamples());
        for (int c = 0; c < 2; ++c) { iron[c].prepare (sr, sr * (double) (1 << kIronOrder), c); line[c].assign ((size_t) lat + 1, 0.0f); }
        pos = 0;
        dcCoeff = 1.0f - juce::MathConstants<float>::twoPi * 15.0f / (float) sr;
        const auto onePole = [sr] (float f) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * f / (float) sr); };
        softC = onePole (kSoftHz); exCoeff = onePole (2500.0f); sideLoCoeff = onePole (150.0f); sideHiCoeff = onePole (1500.0f);
        clearState();
    }
    void reset() { if (os != nullptr) os->reset(); for (auto& i : iron) i.reset(); for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f); clearState(); }
    int latency() const { return lat; }

    // n <= maxBlock. numCh = 1 procesa solo io[0] (igual que el Dark 4K en una pista mono)
    void process (float* const* io, int numCh, int n)
    {
        const float g = juce::Decibels::decibelsToGain (kIronDriveDb), invG = 1.0f / g;
        const int lineLen = lat + 1, pos0 = pos;
        float* chans[2] = { io[0], numCh > 1 ? io[1] : scratch() };
        jassert (n <= maxBlock);
        for (int i = 0; i < n; ++i)
        {
            const int lp = (pos0 + i) % lineLen;
            for (int c = 0; c < numCh; ++c) { auto& l = line[c]; l[(size_t) lp] = io[c][i]; dryAt (c, i) = l[(size_t) ((lp + 1) % lineLen)]; io[c][i] = iron[c].processPre (io[c][i] * g); }
        }
        {
            juce::dsp::AudioBlock<float> block (chans, (size_t) numCh, (size_t) n);
            auto up = os->processSamplesUp (block);
            for (size_t c = 0; c < up.getNumChannels(); ++c) { auto* d = up.getChannelPointer (c); for (size_t i = 0; i < up.getNumSamples(); ++i) d[i] = iron[c].processOversampled (d[i]); }
            os->processSamplesDown (block);
        }
        pos = (pos0 + n) % lineLen;

        for (int i = 0; i < n; ++i)
        {
            float wet[2] { 0, 0 };
            for (int c = 0; c < numCh; ++c)
            {
                float w = iron[c].processPost (io[c][i]) * invG; w = std::isfinite (w) ? w : 0.0f;
                w = dryAt (c, i) + kIronMix * (w - dryAt (c, i));
                // Dark VCA
                static constexpr float biasCh[2] { 0.004f, 0.006f }, gainCh[2] { 1.0f, 0.994f };
                const float ww = w * gainCh[c], bias = biasCh[c], tb = std::tanh (bias);
                const float shaped = (std::tanh (kSatDrive * ww + bias) - tb) / (kSatDrive * (1.0f - tb * tb));
                const float y = shaped - dcX[c] + dcCoeff * dcY[c]; dcX[c] = shaped; dcY[c] = y; wet[c] = y;
                // DEPTH
                exLp[c] += exCoeff * (wet[c] - exLp[c]);
                const float hp = wet[c] - exLp[c], harm = std::tanh (4.0f * hp) * 0.25f - hp;
                wet[c] += kDepth * (0.3f * hp + 0.6f * harm);
            }
            if (numCh == 2)
            {
                const float mid = 0.5f * (wet[0] + wet[1]); float side = 0.5f * (wet[0] - wet[1]);
                sideLo += sideLoCoeff * (side - sideLo); sideHi += sideHiCoeff * (side - sideHi);
                side += kDepth * (0.45f * (side - sideHi) - 0.6f * sideLo);
                wet[0] = mid + side; wet[1] = mid - side;
            }
            for (int c = 0; c < numCh; ++c)
            {
                const float dry = dryAt (c, i); float add = wet[c] - dry;
                soft1[c] += softC * (add - soft1[c]); soft2[c] += softC * (soft1[c] - soft2[c]); add = soft2[c];
                io[c][i] = dry + kAmount * add;
            }
        }
    }

private:
    static constexpr int kIronOrder = 2;
    static constexpr float kIronDriveDb = 3.0f, kIronMix = 0.5f, kSatDrive = 1.25f, kDepth = 0.4f, kAmount = 0.40f, kSoftHz = 5000.0f;
    void clearState()
    {
        for (int c = 0; c < 2; ++c) { dcX[c] = dcY[c] = exLp[c] = soft1[c] = soft2[c] = 0; dryB[c].assign ((size_t) maxBlock, 0.0f); }
        sideLo = sideHi = 0; tmp.assign ((size_t) maxBlock, 0.0f);
    }
    float& dryAt (int c, int i) { return dryB[c][(size_t) i]; }
    float* scratch() { return tmp.data(); }

    std::unique_ptr<juce::dsp::Oversampling<float>> os; iron::Channel iron[2];
    std::vector<float> line[2], dryB[2], tmp; int lat = 0, pos = 0, maxBlock = 512;
    float dcX[2] {}, dcY[2] {}, dcCoeff = 0.999f, soft1[2] {}, soft2[2] {}, softC = 1, exLp[2] {}, exCoeff = 0.3f, sideLo = 0, sideHi = 0, sideLoCoeff = 0.02f, sideHiCoeff = 0.2f;
};
