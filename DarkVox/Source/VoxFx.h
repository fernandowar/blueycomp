#pragma once
#include "Tuner.h"

// Efectos de Dark Vox: compresor optico (referencia LA-2A), aire (realce dinamico limpio de agudos),
// delay 1/4-1/8 sincronizado y plate de 4 s con modulacion tipo vintage.
namespace vox
{
    inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }
    inline float linToDb (float x) { return 20.0f * std::log10 (std::max (x, 1.0e-7f)); }
    constexpr float kT2 = 0.0061f, kT3 = -0.0552f, kT4 = 0.0042f, kT5 = 0.0075f;
    inline float coef (float sec, double sr) { return 1.0f - std::exp (-1.0f / (sec * (float) sr)); }

    //==========================================================================
    // Celula optica: ataque ~10 ms; la mitad de la reduccion se suelta en ~60 ms y el resto en 0.5-5 s,
    // mas lento cuanto mas tiempo estuvo comprimiendo (memoria de la celula).
    class OptoComp
    {
    public:
        void prepare (double s)
        {
            sr = s; reset();
            cDet = coef (0.004f, sr); cAtk = coef (0.010f, sr); cFast = coef (0.060f, sr); cSlowAtk = coef (0.180f, sr);
            cMemUp = coef (2.0f, sr); cMemDn = coef (4.0f, sr);
        }
        void reset() { env = fast = slow = mem = 0; }
        void set (float peakReduction, bool limit)
        {
            thr = 2.0f - 0.52f * peakReduction;                 // 0 = no comprime, 100 = -50 dBFS
            slope = limit ? 0.92f : 0.68f; knee = limit ? 8.0f : 14.0f; on = peakReduction > 0.05f;
        }
        // devuelve la ganancia lineal (<= 1)
        inline float process (float l, float r)
        {
            const float p = std::max (l * l, r * r);
            env += cDet * (p - env);
            const float over = 10.0f * std::log10 (env + 1.0e-12f) + 3.0f - thr;
            float t = 0;
            if (on) { if (over >= knee * 0.5f) t = slope * over; else if (over > -knee * 0.5f) { const float k = over + knee * 0.5f; t = slope * k * k / (2 * knee); } }
            const float half = 0.5f * t;
            fast += (half > fast ? cAtk : cFast) * (half - fast);
            // la parte lenta alcanza rapido la mitad que le toca y se suelta segun la memoria
            if (half > slow) slow += (cAtk * 0.6f + cSlowAtk) * (half - slow);
            else             slow += (cSlowBase / (0.5f + 4.5f * mem)) * (half - slow);
            const float m = std::min (1.0f, t / 12.0f);
            mem += (m > mem ? cMemUp : cMemDn) * (m - mem);
            gr = fast + slow;
            return std::exp (-0.11512925f * gr);
        }
        float gr = 0;
    private:
        double sr = 44100; bool on = false;
        float env = 0, fast = 0, slow = 0, mem = 0, thr = 0, slope = 0.68f, knee = 14;
        float cDet = 0, cAtk = 0, cFast = 0, cSlowAtk = 0, cMemUp = 0, cMemDn = 0;
    public:
        float cSlowBase = 0;   // coeficiente para tau = 1 s
        void finishPrepare() { cSlowBase = coef (1.0f, sr); }
    };

    // Etapa de valvulas, ajustada a la medicion del LA-2A (1 kHz a 0 dBFS): H2 -48, H3 -40, H4 -70, H5 -71 dB
    inline float tube (float x)
    {
        const float c = std::clamp (x, -1.8f, 1.8f), c2 = c * c;
        const float y = c + c2 * (kT2 + c * (kT3 + c * (kT4 + c * kT5)));
        return y + 0.75f * (x - c);
    }

    // Agudos del LA-2A: suben suave, +0.35 dB en 10 kHz y +1.15 dB en 20 kHz
    struct TopLift
    {
        Biquad b;
        void prepare (double sr)
        {
            const double A = std::pow (10.0, 1.90 / 40), w = 2 * kPi * 17000.0 / sr, c = std::cos (w), q = 2 * std::sqrt (A) * std::sin (w) / (2 * 0.538);
            b.set (A * ((A + 1) + (A - 1) * c + q), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - q), (A + 1) - (A - 1) * c + q, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - q);
            b.reset();
        }
    };

    //==========================================================================
    // Aire: dos pasa-altos de 2o orden sumados en paralelo, sin saturacion. Curva digitalizada cuadro a cuadro del
    // Fresh Air: HIGH = 8.97 kHz (Q 0.70), MID = 2.94 kHz (Q 0.64), mas la leve subida general que agrega cada perilla.
    // MID es muy dinamico (levanta lo suave y casi no toca los golpes); HIGH casi no depende del nivel.
    // Encima, cada banda respira con la voz: compara su nivel del momento con su propio promedio y sube hasta +3 dB en lo
    // suave o baja hasta -4.5 dB en lo fuerte. Con senal pareja (o un impulso) queda en la curva medida.
    class Air
    {
    public:
        struct Settings { float mid = 0, high = 0, gain = 1; };

        // perillas 0..100. Entre 0 y 49, y en 100, la ley de HIGH esta medida; el tramo 50-99 se interpola.
        static Settings settings (float midKnob, float highKnob)
        {
            static const float a[9] { 0, 5, 10, 20, 30, 40, 49, 72, 100 };
            static const float k[9] { 0, 0.485f, 0.79f, 1.47f, 2.15f, 2.88f, 3.56f, 5.65f, 8.80f };
            static const float g[9] { 0, 0.43f, 0.62f, 0.95f, 1.14f, 1.32f, 1.43f, 1.66f, 1.79f };
            auto at = [] (const float* t, float x) { x = std::clamp (x, 0.0f, 100.0f); int i = 0; while (i < 7 && x > a[i + 1]) ++i; return t[i] + (t[i + 1] - t[i]) * (x - a[i]) / (a[i + 1] - a[i]); };
            Settings s;
            s.high = 1.08f * at (k, highKnob);
            s.mid  = 1.20f * at (k, midKnob) / 3.92f;
            s.gain = dbToLin (at (g, highKnob) + 0.66f * at (g, midKnob));
            return s;
        }

        void prepare (double s)
        {
            sr = s; mid.highPass (sr, 2937.0, 0.643); high.highPass (sr, 8974.0, 0.70); fHigh = 8974.0f;
            hold = (int) (0.012 * sr); rel = coef (0.050f, sr);
            cFastUp = coef (0.006f, sr); cFastDn = coef (0.060f, sr); cSlowUp = coef (0.35f, sr); cSlowDn = coef (0.70f, sr); cDyn = coef (0.012f, sr);
            look = latencyFor (sr); avg = look / 2; reset();
        }
        // sobre ~60, el corte de HIGH baja un poco (medido: 8.97 -> 8.65 kHz). Se llama una vez por bloque.
        void setHighKnob (float a)
        {
            const float f = a <= 62 ? 8974.0f : a <= 84 ? 8974.0f - (a - 62) * 13.3f : 8681.0f - (a - 84) * 2.1f;
            if (std::abs (f - fHigh) > 1.0f) { fHigh = f; high.highPass (sr, f, f > 8900 ? 0.70 : 0.715); }
        }
        static int latencyFor (double s) { return 2 * (int) std::lround (0.00055 * s); }      // ~1 ms de anticipacion
        void reset()
        {
            mid.reset(); high.reset(); eM = eH = 0; hM = hH = 0; w = 0;
            for (auto* l : { dx, dm, dh }) std::fill (l, l + kLen, 0.0f);
            for (int b = 0; b < 2; ++b) { fast[b] = slow[b] = 0; dyn[b] = 1; }
            std::fill (gm, gm + kLen, 1.0f); std::fill (gh, gh + kLen, 1.0f); sM = sH = (double) avg;
        }
        inline float process (float x, const Settings& s)
        {
            const float m = mid.process (x), h = high.process (x);
            follow (eM, hM, std::abs (m)); follow (eH, hH, std::abs (h));
            const int i = w & (kLen - 1), o = (w - look) & (kLen - 1), q = (w - avg) & (kLen - 1); ++w;
            dx[i] = x; dm[i] = m; dh[i] = h;
            gm[i] = 1.0f / (1.0f + eM * kMidDyn); gh[i] = 1.0f / (1.0f + eH * kHighDyn);
            sM += gm[i] - gm[q]; sH += gh[i] - gh[q];
            const float bM = breathe (0, m), bH = breathe (1, h);
            return s.gain * (dx[o] + (float) (s.mid * bM * dm[o] * sM + s.high * bH * dh[o] * sH) / (float) avg);
        }
        float dynamicDb (int band) const { return linToDb (dyn[band]); }
    private:
        inline float breathe (int b, float x)
        {
            const float a = std::abs (x);
            fast[b] += (a > fast[b] ? cFastUp : cFastDn) * (a - fast[b]);
            slow[b] += (a > slow[b] ? cSlowUp : cSlowDn) * (a - slow[b]);
            // en silencio (bajo ~ -66 dBFS) vuelve a 1 para no levantar ruido
            const float t = fast[b] > 0.0005f ? std::clamp (std::sqrt (slow[b] / fast[b]), 0.60f, 1.41f) : 1.0f;
            dyn[b] += cDyn * (t - dyn[b]);
            return dyn[b];
        }
        float fast[2] {}, slow[2] {}, dyn[2] { 1, 1 }, cFastUp = 0, cFastDn = 0, cSlowUp = 0, cSlowDn = 0, cDyn = 0;
        // pico con retencion: en tonos sostenidos la ganancia queda quieta y no agrega distorsion
        inline void follow (float& e, int& c, float a) const { if (a >= e) { e = a; c = hold; } else if (c > 0) --c; else e += rel * (a - e); }
        double sr = 44100; static constexpr int kLen = 512; static constexpr float kMidDyn = 22.0f, kHighDyn = 0.45f;
        float dx[kLen] {}, dm[kLen] {}, dh[kLen] {}, gm[kLen] {}, gh[kLen] {}; double sM = 0, sH = 0; int w = 0, look = 48, avg = 24; float fHigh = 8974.0f;
        Biquad mid, high; float eM = 0, eH = 0, rel = 0; int hM = 0, hH = 0, hold = 500;
    };

    //==========================================================================
    // Filtro de graves: 18 dB/oct (mismo formato que el Dark 4K)
    class LowCut
    {
    public:
        void prepare (double s) { sr = s; f = tgt = 0; reset(); }
        void reset() { for (int c = 0; c < 2; ++c) { x1[c] = y1[c] = 0; b[c].reset(); } }
        void set (float hz) { tgt = hz; }                    // <= 20 Hz: apagado
        void process (float* const* w, int numCh, int n)
        {
            const float goal = tgt > 20.5f ? tgt : 5.0f;
            if (f <= 0) f = goal;
            for (int i = 0; i < n; ++i)
            {
                if ((i & 15) == 0 && std::abs (f - goal) > 0.01f)
                {
                    f += 0.03f * (goal - f); if (std::abs (f - goal) < 0.02f) f = goal;
                    dirty = true;
                }
                if (dirty) { for (auto& q : b) q.highPass (sr, f, 1.0); const double k = std::tan (kPi * f / sr); a1 = (float) ((1 - k) / (1 + k)); b0 = (float) (1 / (1 + k)); dirty = false; }
                const float on = tgt > 20.5f ? 1.0f : 0.0f; mix += mixC * (on - mix);
                for (int c = 0; c < numCh; ++c)
                {
                    const float x = w[c][i], y = b0 * (x - x1[c]) + a1 * y1[c]; x1[c] = x; y1[c] = y;
                    w[c][i] = x + mix * (b[c].process (y) - x);
                }
            }
            if (mix < 1.0e-5f) mix = 0;
        }
    private:
        double sr = 44100; Biquad b[2]; float x1[2] {}, y1[2] {}, a1 = 0, b0 = 1, f = 0, tgt = 0, mix = 0, mixC = 0.002f; bool dirty = true;
    };

    //==========================================================================
    // De-esser: solo actua cuando el sonido ES una S (los agudos dominan sobre el cuerpo de la voz) y la baja hasta
    // un nivel relativo al de la propia voz, asi no depende de que tan fuerte venga la pista.
    class DeEsser
    {
    public:
        void prepare (double s)
        {
            sr = s;
            for (int c = 0; c < 2; ++c) { h1[c].highPass (sr, 5200.0, 0.5412); h2[c].highPass (sr, 5200.0, 1.3066); l1[c].highPass (sr, 150.0); l2[c].lowPass (sr, 3000.0); }
            up = coef (0.0008f, sr); dn = coef (0.012f, sr); voUp = coef (0.10f, sr); voDn = coef (2.5f, sr); att = coef (0.0008f, sr); rel = coef (0.035f, sr);
            const double k = std::tan (kPi * std::min (4300.0, sr * 0.4) / sr); a = (float) ((1 - k) / (1 + k)); b = (float) (1 / (1 + k));
            reset();
        }
        void reset() { for (int c = 0; c < 2; ++c) { h1[c].reset(); h2[c].reset(); l1[c].reset(); l2[c].reset(); for (int q = 0; q < 2; ++q) x1[q][c] = y1[q][c] = 0; } eS = eB = 0; voice = 0.02f; gr = 0; }
        void set (float amount) { on = amount > 0.5f; margin = -1.0f + 0.23f * amount; most = std::min (18.0f, 4.0f + 0.18f * amount); }
        inline void process (float& l, float& r)
        {
            float* x[2] { &l, &r }; float s = 0, bd = 0;
            for (int c = 0; c < 2; ++c) { s = std::max (s, std::abs (h2[c].process (h1[c].process (*x[c])))); bd = std::max (bd, std::abs (l2[c].process (l1[c].process (*x[c])))); }
            eS += (s > eS ? up : dn) * (s - eS); eB += (bd > eB ? up : dn) * (bd - eB);
            if (eB > 0.002f && eB > eS) voice += (eB > voice ? voUp : voDn) * (eB - voice);     // nivel de la voz, medido solo en vocales
            float t = 0;
            if (on && eS > 0.0015f)
            {
                const float ratio = linToDb (eS / (eB + 1.0e-6f)), is = std::clamp ((ratio + 3.0f) / 6.0f, 0.0f, 1.0f);
                t = std::clamp (0.85f * (linToDb (eS / voice) + margin + 6.0f), 0.0f, most) * is;
            }
            gr += (t > gr ? att : rel) * (t - gr);
            const float g = std::exp (-0.05756463f * gr);                                       // mitad de los dB en cada polo
            for (int q = 0; q < 2; ++q) for (int c = 0; c < 2; ++c) { const float in = *x[c], y = b * (in - x1[q][c]) + a * y1[q][c]; x1[q][c] = in; y1[q][c] = y; *x[c] = in - (1.0f - g) * y; }
        }
        float gr = 0;
    private:
        double sr = 44100; Biquad h1[2], h2[2], l1[2], l2[2]; bool on = false;
        float x1[2][2] {}, y1[2][2] {}, a = 0, b = 1, eS = 0, eB = 0, voice = 0.02f, margin = 0, most = 0, up = 0, dn = 0, voUp = 0, voDn = 0, att = 0, rel = 0;
    };

    //==========================================================================
    struct Line
    {
        std::vector<float> buf; size_t mask = 0, w = 0;
        void init (int maxLen) { size_t n = 1; while ((int) n < maxLen + 8) n <<= 1; buf.assign (n, 0.0f); mask = n - 1; w = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        inline void push (float v) { buf[w & mask] = v; ++w; }
        inline float tap (int d) const { return buf[(w - (size_t) d) & mask]; }
        inline float tapF (float d) const { const int i = (int) d; const float f = d - (float) i; return tap (i) * (1 - f) + tap (i + 1) * f; }
    };

    class EchoDelay
    {
    public:
        void prepare (double s)
        {
            sr = s; for (auto& l : line) l.init ((int) (3.1 * sr));
            for (int c = 0; c < 2; ++c) { hp[c].highPass (sr, 260.0); lp[c].lowPass (sr, 4800.0); }
            fade = 1; cur = tgt = (int) (0.5 * sr); inc = 1.0f / (0.030f * (float) sr); fbS = 0.35f;
        }
        void reset() { for (auto& l : line) l.clear(); for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); } }
        void setTime (double sec) { want = std::clamp ((int) std::lround (sec * sr), 32, (int) (3.0 * sr)); }
        void setFeedback (float f) { fb = f; }
        inline void process (const float* in, float* out)
        {
            // el cambio 1/4 <-> 1/8 se hace con un fundido, sin barrido de tono
            if (fade >= 1.0f && want != cur) { tgt = want; fade = 0; }
            fbS += 0.0005f * (fb - fbS); float y2[2];
            for (int c = 0; c < 2; ++c)
            {
                float y = line[c].tap (cur);
                if (fade < 1.0f) y += fade * (line[c].tap (tgt) - y);
                y = lp[c].process (hp[c].process (y));
                y2[c] = y;
            }
            // estereo ping-pong: la primera repeticion sale por la izquierda, la segunda por la derecha
            line[0].push (0.5f * (in[0] + in[1]) + fbS * std::tanh (1.4f * y2[1]) / 1.4f);
            line[1].push (y2[0] * 0.9f);
            out[0] = 1.1f * y2[0] + 0.12f * y2[1]; out[1] = 1.1f * y2[1] + 0.12f * y2[0];
            if (fade < 1.0f) { fade += inc; if (fade >= 1.0f) { cur = tgt; fade = 1; } }
        }
    private:
        double sr = 44100; Line line[2]; Biquad hp[2], lp[2];
        int cur = 0, tgt = 0, want = 22050; float fade = 1, inc = 0, fb = 0.35f, fbS = 0.35f;
    };

    //==========================================================================
    // Plate: tanque en ocho (Dattorro, 1997) con cuatro moduladores lentos a distinta velocidad, caida fija de 4 s.
    class Plate
    {
    public:
        void prepare (double s)
        {
            sr = s; k = (float) (sr / 29761.0);
            auto S = [this] (int n) { return std::max (1, (int) std::lround ((float) n * k)); };
            pre.init ((int) (0.05 * sr)); preLen = (int) (0.018 * sr);
            const int inL[4] { 142, 107, 379, 277 }; const float inG[4] { 0.75f, 0.75f, 0.625f, 0.625f };
            for (int i = 0; i < 4; ++i) in[i].init (S (inL[i]), inG[i], 4);
            exc = 14.0f * k;
            m[0].init (S (672), -0.7f, (int) exc + 4); m[1].init (S (908), -0.7f, (int) exc + 4);
            a[0].init (S (1800), 0.5f, (int) exc + 4); a[1].init (S (2656), 0.5f, (int) exc + 4);
            len1[0] = S (4453); len1[1] = S (4217); len2[0] = S (3720); len2[1] = S (3163);
            for (int i = 0; i < 2; ++i) { d1[i].init (len1[i]); d2[i].init (len2[i]); hp[i].highPass (sr, 220.0); lp[i].lowPass (sr, 9000.0); }
            bwC = 1.0f - std::exp (-2.0f * (float) kPi * 9500.0f / (float) sr);
            dampC = 1.0f - std::exp (-2.0f * (float) kPi * 7200.0f / (float) sr);
            const int tl[7] { 266, 2974, 1913, 1996, 1990, 187, 1066 }, tr[7] { 353, 3627, 1228, 2673, 2111, 335, 121 };
            for (int i = 0; i < 7; ++i) { tL[i] = S (tl[i]); tR[i] = S (tr[i]); }
            const float hz[4] { 0.47f, 0.61f, 0.83f, 1.07f };
            for (int i = 0; i < 4; ++i) { ph[i] = 1.57f * (float) i; dph[i] = 2.0f * (float) kPi * hz[i] / (float) sr; }
            reset();
        }
        void reset()
        {
            pre.clear(); for (auto& x : in) x.l.clear();
            for (int i = 0; i < 2; ++i) { m[i].l.clear(); a[i].l.clear(); d1[i].clear(); d2[i].clear(); hp[i].reset(); lp[i].reset(); dz[i] = t[i] = 0; }
            bw = 0;
        }
        void setDecayGain (float g) { decay = g; }
        inline void process (float l, float r, float& oL, float& oR)
        {
            pre.push (0.5f * (l + r));
            bw += bwC * (pre.tap (preLen) - bw);
            float x = bw; for (auto& ap : in) x = ap.process (x, 0);
            if ((cnt++ & 7) == 0)
                for (int i = 0; i < 4; ++i) { ph[i] += 8 * dph[i]; if (ph[i] > 6.2831853f) ph[i] -= 6.2831853f; modT[i] = 0.5f * exc * (1.0f + std::sin (ph[i])); }
            for (int i = 0; i < 4; ++i) mod[i] += 0.02f * (modT[i] - mod[i]);
            const float t0 = t[0], t1 = t[1];
            for (int i = 0; i < 2; ++i)
            {
                float v = m[i].process (x + decay * (i == 0 ? t1 : t0), mod[i]);
                d1[i].push (v);
                dz[i] += dampC * (d1[i].tap (len1[i]) - dz[i]);
                v = a[i].process (dz[i] * decay, mod[2 + i]);
                d2[i].push (v);
                t[i] = d2[i].tap (len2[i]);
            }
            const float yl = d1[1].tap (tL[0]) + d1[1].tap (tL[1]) - a[1].l.tap (tL[2]) + d2[1].tap (tL[3]) - d1[0].tap (tL[4]) - a[0].l.tap (tL[5]) - d2[0].tap (tL[6]);
            const float yr = d1[0].tap (tR[0]) + d1[0].tap (tR[1]) - a[0].l.tap (tR[2]) + d2[0].tap (tR[3]) - d1[1].tap (tR[4]) - a[1].l.tap (tR[5]) - d2[1].tap (tR[6]);
            oL = lp[0].process (hp[0].process (0.6f * yl)); oR = lp[1].process (hp[1].process (0.6f * yr));
        }
    private:
        struct AP
        {
            Line l; int len = 1; float g = 0;
            void init (int n, float gain, int extra) { len = n; g = gain; l.init (n + extra + 4); }
            inline float process (float x, float md) { const float d = md <= 0.0f ? l.tap (len) : l.tapF ((float) len + md); const float v = x - g * d; l.push (v); return d + g * v; }
        };
        double sr = 44100; float k = 1, exc = 8, decay = 0.7f, bw = 0, bwC = 1, dampC = 1; unsigned cnt = 0;
        Line pre, d1[2], d2[2]; AP in[4], m[2], a[2]; int preLen = 1, len1[2] {}, len2[2] {}, tL[7] {}, tR[7] {};
        float dz[2] {}, t[2] {}, ph[4] {}, dph[4] {}, mod[4] {}, modT[4] {}; Biquad hp[2], lp[2];
    };
}
