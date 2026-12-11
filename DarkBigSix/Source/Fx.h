#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

// Efectos de la consola Dark Big Six: reverb plate (Dattorro) y delay ping-pong sincronizado al tempo.
namespace bsfx
{
    struct Line
    {
        std::vector<float> buf; size_t mask = 0, w = 0;
        void init (int maxLen) { size_t n = 1; while ((int) n < maxLen + 4) n <<= 1; buf.assign (n, 0.0f); mask = n - 1; w = 0; }
        inline void push (float v) { buf[w & mask] = v; ++w; }
        inline float tap (int d) const { return buf[(w - (size_t) d) & mask]; }           // d >= 1: muestra escrita hace d pasos
        inline float tapF (float d) const
        {
            const int i = (int) d; const float f = d - (float) i;
            return tap (i) * (1.0f - f) + tap (i + 1) * f;
        }
    };

    struct Allpass
    {
        Line l; int len = 1; float g = 0.5f;
        void init (int n, float gain) { len = std::max (1, n); g = gain; l.init (len + 40); }
        inline float process (float x, float modSamples = 0.0f)
        {
            const float d = modSamples == 0.0f ? l.tap (len) : l.tapF ((float) len + modSamples);
            const float v = x - g * d;
            l.push (v);
            return d + g * v;
        }
    };

    class PlateReverb
    {
    public:
        void prepare (double sr)
        {
            fs = (float) sr; const float k = fs / 29761.0f;
            auto S = [k] (int n) { return std::max (1, (int) std::lround ((float) n * k)); };
            kk = k;
            ap[0].init (S (142), 0.75f); ap[1].init (S (107), 0.75f); ap[2].init (S (379), 0.625f); ap[3].init (S (277), 0.625f);
            mapL.init (S (672), -0.7f); mapR.init (S (908), -0.7f);
            d1L.init (S (4453)); d1R.init (S (4217)); d2L.init (S (3720)); d2R.init (S (3163));
            dapL.init (S (1800), 0.5f); dapR.init (S (2656), 0.5f);
            lenD1L = S (4453); lenD1R = S (4217); lenD2L = S (3720); lenD2R = S (3163);
            damp = 0.0f; dL = dR = 0; bw = 0; tL = tR = 0; phase = 0;
            setDecay (2.0f);
        }
        // tiempo de caida RT60 en segundos
        void setDecay (float rt60)
        {
            rt60 = std::max (0.2f, rt60);
            const float loop = 0.716f;   // recorrido completo del tanque (s)
            decay = std::min (0.985f, std::pow (10.0f, -0.75f * loop / rt60));
        }
        inline void process (float inL, float inR, float& outL, float& outR)
        {
            float x = 0.5f * (inL + inR);
            bw += 0.85f * (x - bw); x = bw;
            for (auto& a : ap) x = a.process (x);
            phase += 1.0f * 6.2831853f / fs; if (phase > 6.2831853f) phase -= 6.2831853f;
            const float mod = 6.0f * kk / 1.0f * 0.5f * std::sin (phase);
            // tanque izquierdo
            float a = mapL.process (x + decay * tR, mod);
            d1L.push (a);
            float b = d1L.tap (lenD1L);
            dL += 0.35f * (b - dL);      // amortiguacion de agudos
            float c = dapL.process (dL * decay);
            d2L.push (c);
            tL = d2L.tap (lenD2L);
            // tanque derecho
            float a2 = mapR.process (x + decay * tL, -mod);
            d1R.push (a2);
            float b2 = d1R.tap (lenD1R);
            dR += 0.35f * (b2 - dR);
            float c2 = dapR.process (dR * decay);
            d2R.push (c2);
            tR = d2R.tap (lenD2R);
            auto T = [this] (int n) { return std::max (1, (int) std::lround ((float) n * kk)); };
            outL = 0.6f * (d1R.tap (T (266)) + d1R.tap (T (2974)) - dapR.l.tap (T (1913)) + d2R.tap (T (1996)) - d1L.tap (T (1990)) - dapL.l.tap (T (187)) - d2L.tap (T (1066)));
            outR = 0.6f * (d1L.tap (T (353)) + d1L.tap (T (3627)) - dapL.l.tap (T (1228)) + d2L.tap (T (2111)) - d1R.tap (T (335)) - dapR.l.tap (T (121)) - d2R.tap (T (1990)));
        }
    private:
        float fs = 44100.0f, kk = 1.0f, decay = 0.3f, damp = 0, dL = 0, dR = 0, bw = 0, tL = 0, tR = 0, phase = 0;
        Allpass ap[4], mapL, mapR, dapL, dapR;
        Line d1L, d1R, d2L, d2R;
        int lenD1L = 1, lenD1R = 1, lenD2L = 1, lenD2R = 1;
    };

    class PingPongDelay
    {
    public:
        void prepare (double sr) { fs = (float) sr; lL.init ((int) (fs * 2.5f)); lR.init ((int) (fs * 2.5f)); cur = tgt = 0.5f * fs; fbL = fbR = 0; hpL = hpR = 0; }
        void setTime (float sec) { tgt = std::clamp (sec, 0.02f, 2.4f) * fs; }
        void setFeedback (float f) { fb = std::clamp (f, 0.0f, 0.92f); }
        inline void process (float inL, float inR, float& outL, float& outR)
        {
            cur += 0.0005f * (tgt - cur);   // el cambio de tempo se desliza
            const float eL = lL.tapF (cur), eR = lR.tapF (cur);
            // realimentacion con filtro de agudos (suena mas natural) y corte de graves
            fbL += 0.45f * (eR - fbL); fbR += 0.45f * (eL - fbR);
            hpL += 0.02f * (fbL - hpL);
            const float rL = fbL - hpL;
            lL.push (0.5f * (inL + inR) + fb * rL);
            lR.push (fb * fbR);
            outL = eL; outR = eR;
        }
    private:
        float fs = 44100.0f, cur = 0, tgt = 0, fb = 0.35f, fbL = 0, fbR = 0, hpL = 0, hpR = 0;
        Line lL, lR;
    };
}
