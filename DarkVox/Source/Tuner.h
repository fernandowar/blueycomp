#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>

// Afinador de Dark Vox. Algoritmo propio en el dominio del tiempo, con dos motores:
//  - Normal (mezcla): sintesis sincronica al periodo. Cada ciclo de la voz se copia tal cual y solo cambia la
//    distancia entre ciclos, que queda clavada en la nota: los formantes (el timbre) no se mueven.
//  - LIVE (grabar): lectura a otra velocidad con saltos de un ciclo exacto; latencia minima.
namespace vox
{
    constexpr double kPi = 3.14159265358979323846;

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() { z1 = z2 = 0; }
        void set (double B0, double B1, double B2, double A0, double A1, double A2)
        { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
        void lowPass (double sr, double f, double q = 0.70710678)
        {
            const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void highPass (double sr, double f, double q = 0.70710678)
        {
            const double w = 2 * kPi * std::min (f, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        }
        inline float process (float xf)
        {
            const double x = xf, y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y;
            return (float) y;
        }
    };

    //==========================================================================
    // Detector de periodo: autocorrelacion normalizada (NSDF) a baja frecuencia de muestreo con ventana
    // proporcional al periodo, y refinado a frecuencia completa.
    class PitchDetector
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            dec = std::max (1, (int) std::lround (sr / 11025.0));
            fsd = sr / dec;
            lagMin = std::max (4, (int) std::floor (fsd / 1000.0));
            lagMax = (int) std::ceil (fsd / 70.0);
            const int needD = 3 * lagMax + 16;
            dBuf.assign ((size_t) needD, 0.0f); lin.assign ((size_t) needD, 0.0f); sq.assign ((size_t) needD + 1, 0.0);
            nsdf.assign ((size_t) lagMax + 2, 0.0f);
            fullMask = 1; while (fullMask < (3 * lagMax + 16) * dec) fullMask <<= 1;
            full.assign ((size_t) fullMask, 0.0f); --fullMask;
            lp1.lowPass (sr, 2200.0, 0.5412); lp2.lowPass (sr, 2200.0, 1.3066);
            hp.highPass (sr, 55.0);
            hop = 16;
            reset();
        }
        void reset()
        {
            lp1.reset(); lp2.reset(); hp.reset();
            std::fill (dBuf.begin(), dBuf.end(), 0.0f); std::fill (full.begin(), full.end(), 0.0f);
            w = 0; dw = 0; decCount = hopCount = 0; period = 0; voiced = false; conf = 0;
        }
        int hopSamples() const { return hop * dec; }

        // devuelve true cuando hay un analisis nuevo
        bool push (float x)
        {
            const float f = lp2.process (lp1.process (hp.process (x)));
            full[(size_t) (w & fullMask)] = f; ++w;
            if (++decCount < dec) return false;
            decCount = 0;
            dBuf[(size_t) dw] = f; dw = (dw + 1) % (int) dBuf.size();
            if (++hopCount < hop) return false;
            hopCount = 0;
            analyse();
            return true;
        }

        bool  voiced = false;
        float period = 0.0f;   // en muestras (frecuencia completa)
        float conf = 0.0f;

    private:
        static float parabolic (float a, float b, float c)
        {
            const float d = a - 2 * b + c;
            return std::abs (d) < 1e-9f ? 0.0f : std::clamp (0.5f * (a - c) / d, -0.5f, 0.5f);
        }
        float nsdfFull (int lag, int win) const
        {
            double r = 0, m = 1e-12;
            for (int j = 1; j <= win; ++j)
            {
                const float a = full[(size_t) ((w - j) & fullMask)], b = full[(size_t) ((w - j - lag) & fullMask)];
                r += a * b; m += a * a + b * b;
            }
            return (float) (2 * r / m);
        }
        void analyse()
        {
            const int N = (int) dBuf.size();
            // lin[0] = muestra mas reciente
            for (int i = 0; i < N; ++i) { int k = dw - 1 - i; if (k < 0) k += N; lin[(size_t) i] = dBuf[(size_t) k]; }
            sq[0] = 0; for (int i = 0; i < N; ++i) sq[(size_t) i + 1] = sq[(size_t) i] + (double) lin[(size_t) i] * lin[(size_t) i];

            const int minWin = (int) (0.010 * fsd);
            const double rms = std::sqrt (sq[(size_t) (2 * minWin)] / (2 * minWin));
            if (rms < 0.0006) { voiced = false; conf = 0; return; }     // ~ -64 dBFS

            for (int lag = lagMin - 1; lag <= lagMax + 1; ++lag)
            {
                const int win = std::min (std::max (minWin, 2 * lag), N - lag - 1);
                float r = 0;
                const float* a = lin.data(); const float* b = lin.data() + lag;
                for (int j = 0; j < win; ++j) r += a[j] * b[j];
                const double m = sq[(size_t) win] + sq[(size_t) (win + lag)] - sq[(size_t) lag] + 1e-12;
                nsdf[(size_t) std::min (lag, lagMax + 1)] = (float) (2.0 * r / m);
            }
            float best = 0;
            for (int l = lagMin; l <= lagMax; ++l)
                if (nsdf[(size_t) l] > nsdf[(size_t) l - 1] && nsdf[(size_t) l] >= nsdf[(size_t) l + 1]) best = std::max (best, nsdf[(size_t) l]);
            const float need = voiced ? 0.65f : 0.80f;
            if (best < need) { voiced = false; conf = best; return; }

            int pick = 0;
            for (int l = lagMin; l <= lagMax; ++l)
                if (nsdf[(size_t) l] > nsdf[(size_t) l - 1] && nsdf[(size_t) l] >= nsdf[(size_t) l + 1] && nsdf[(size_t) l] >= 0.90f * best) { pick = l; break; }
            // continuidad: evita saltos de octava si el periodo anterior sigue siendo casi igual de bueno
            if (voiced && period > 0)
            {
                const float ratio = (float) (pick * dec) / period;
                if (ratio > 1.7f || ratio < 0.6f)
                {
                    const int c = (int) std::lround (period / dec); int bl = 0; float bv = 0;
                    for (int l = std::max (lagMin, c - 3); l <= std::min (lagMax, c + 3); ++l) if (nsdf[(size_t) l] > bv) { bv = nsdf[(size_t) l]; bl = l; }
                    if (bv > 0.85f * best) pick = bl;
                }
            }
            if (pick == 0) { voiced = false; return; }

            // refinado
            const int c = pick * dec, span = dec + 1, win = std::max ((int) (0.010 * sr), 2 * c);
            float bv = -2; int bl = c;
            float vals[64];
            const int lo = c - span - 1, n = std::min (63, 2 * span + 3);
            for (int i = 0; i < n; ++i) { vals[i] = nsdfFull (lo + i, win); if (i > 0 && i < n - 1 && vals[i] > bv) { bv = vals[i]; bl = i; } }
            period = (float) (lo + bl) + parabolic (vals[bl - 1], vals[bl], vals[bl + 1]);
            conf = bv; voiced = true;
        }

        double sr = 44100, fsd = 11025;
        int dec = 4, lagMin = 10, lagMax = 157, hop = 16, decCount = 0, hopCount = 0, dw = 0;
        int64_t w = 0; int64_t fullMask = 0;
        std::vector<float> dBuf, lin, nsdf, full; std::vector<double> sq;
        Biquad lp1, lp2, hp;
    };

    //==========================================================================
    class Tuner
    {
    public:
        static constexpr int kTaps = 16, kPhases = 512;

        void prepare (double sampleRate)
        {
            sr = sampleRate; det.prepare (sr);
            size = 1; while (size < (int) (0.25 * sr)) size <<= 1; mask = size - 1;
            for (auto& b : buf) b.assign ((size_t) size, 0.0f);
            // tabla sinc con ventana (Kaiser)
            sinc.assign ((size_t) ((kPhases + 1) * kTaps), 0.0f);
            auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 24; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
            const double beta = 7.0;
            for (int p = 0; p <= kPhases; ++p)
            {
                double sum = 0;
                for (int t = 0; t < kTaps; ++t)
                {
                    const double x = (double) (t - kTaps / 2 + 1) - (double) p / kPhases;
                    const double s = std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x);
                    const double u = x / (kTaps / 2);
                    const double v = s * (std::abs (u) < 1 ? i0 (beta * std::sqrt (1 - u * u)) / i0 (beta) : 0.0);
                    sinc[(size_t) (p * kTaps + t)] = (float) v; sum += v;
                }
                for (int t = 0; t < kTaps; ++t) sinc[(size_t) (p * kTaps + t)] /= (float) sum;
            }
            setLive (live, true);
            reset();
        }
        void reset()
        {
            det.reset(); for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
            w = 0; resetSynth(); d = (float) latency(); xfPos = xfLen = 0; corr = 0; note = -1; ratioNow = 1; held = 0;
            std::fill (std::begin (hist), std::end (hist), 0.0f); std::fill (std::begin (histP), std::end (histP), 0.0f); histW = 0; sinceHop = 0; wasVoiced = false;
        }
        int latency() const { return live ? (int) std::lround (0.003 * sr) : (int) std::lround (0.030 * sr); }
        void setLive (bool l, bool force = false) { if (l == live && ! force) return; live = l; resetSynth(); d = (float) latency(); xfPos = xfLen = 0; }

        // mascara de 12 bits con las notas permitidas (bit 0 = Do)
        void setScaleMask (int m) { scale = (m & 0xfff) == 0 ? 0xfff : (m & 0xfff); }
        // Constante de tiempo de la correccion, en ms. 0 = escalera dura. Medido en voces de reggaeton moderno
        // (Feid, W Sound): equivalen a 9-13 ms, con entrada resbalada y un leve sobrepaso antes de asentarse.
        // El timbre sigue a la nota (sonido clasico) hasta 20 y se conserva desde 40.
        void setRetune (float ms)
        {
            retuneMs = ms;
            follow = std::clamp ((40.0f - ms) / 20.0f, 0.0f, 1.0f); hard = std::clamp (1.0f - ms / 6.0f, 0.0f, 1.0f);
        }
        void setHumanize (float h01) { humanize = h01; }
        void setEnabled (bool e) { enabled = e; }

        void process (float* L, float* R, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const float mono = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
                buf[0][(size_t) (w & mask)] = L[i];
                if (R != nullptr) buf[1][(size_t) (w & mask)] = R[i];
                ++w; ++sinceHop;
                if (det.push (mono)) { updateNote(); sinceHop = 0; }

                if (! live)
                {
                    updateMarks();
                    synth (L[i], R != nullptr ? &R[i] : nullptr);
                    continue;
                }

                // la correccion se aplica cuando la lectura llega al centro de la ventana de deteccion
                float c = 0.0f;
                if (enabled)
                {
                    const float centre = 1.5f * std::max (det.period, 0.005f * (float) sr);
                    const float back = std::max (0.0f, (d - centre) / (float) det.hopSamples());
                    const int bi = std::min (62, (int) back);
                    c = hist[(histW - 1 - bi) & 63];
                }
                const float target = std::exp2 (c / 12.0f);
                ratioNow += 0.08f * (target - ratioNow);     // evita clics (menos de 1 ms)
                if (! enabled && std::abs (ratioNow - 1.0f) < 1e-5f) ratioNow = 1.0f;

                d -= ratioNow - 1.0f;
                float outL = read (0, d), outR = R != nullptr ? read (1, d) : 0.0f;
                if (xfLen > 0)
                {
                    dNew -= ratioNow - 1.0f;
                    const float t = (float) xfPos / (float) xfLen, g = 0.5f - 0.5f * std::cos ((float) kPi * t);
                    outL += g * (read (0, dNew) - outL);
                    if (R != nullptr) outR += g * (read (1, dNew) - outR);
                    if (++xfPos >= xfLen) { d = dNew; xfLen = 0; }
                }
                else manageJump();
                L[i] = outL; if (R != nullptr) R[i] = outR;
            }
        }

        // para la interfaz
        float detectedMidi() const { return det.voiced ? midi : -1.0f; }
        float targetNote() const { return det.voiced ? (float) note : -1.0f; }
        float correction() const { return corr; }

    private:
        inline float read (int ch, float delay) const
        {
            delay = std::clamp (delay, (float) (kTaps / 2 + 1), (float) (size - kTaps - 2));
            const float ip = std::floor (delay); const float frac = delay - ip;    // retardo = ip + frac
            // posicion = (w-1) - ip - frac  ->  base = (w-1)-ip-1, fase = 1-frac
            const float ph = (1.0f - frac) * (float) kPhases;
            const int p = std::min (kPhases - 1, (int) ph); const float pf = ph - (float) p;
            const float* t0 = &sinc[(size_t) (p * kTaps)]; const float* t1 = t0 + kTaps;
            const int64_t base = w - 2 - (int64_t) ip - kTaps / 2 + 1;
            const float* b = buf[ch].data();
            float s = 0;
            for (int k = 0; k < kTaps; ++k) s += b[(size_t) ((base + k) & mask)] * (t0[k] + pf * (t1[k] - t0[k]));
            return s;
        }
        void manageJump()
        {
            const float nominal = (float) latency();
            if (! enabled)
            {
                if (std::abs (d - nominal) > 0.001f && std::abs (ratioNow - 1.0f) < 1e-7f) startXf (nominal, (int) (0.006 * sr));
                return;
            }
            const float T = std::clamp (det.period > 0 ? det.period : 0.005f * (float) sr, 0.001f * (float) sr, 0.0145f * (float) sr);
            const float lo = live ? (float) (kTaps / 2 + 4) : nominal - 0.5f * T, hi = lo + T * 1.02f;
            float jump = 0;
            if (d < lo) jump = T; else if (d > hi) jump = -T; else return;
            const int len = (int) std::clamp (0.6f * T, 0.0012f * (float) sr, 0.005f * (float) sr);
            startXf (d + refineJump (jump, len), len);
        }
        // ajusta el salto al ciclo real buscando el maximo parecido alrededor de la lectura
        float refineJump (float jump, int len)
        {
            const float T = std::abs (jump), sgn = jump > 0 ? 1.0f : -1.0f;
            const int span = std::max (2, (int) (0.05f * T)), c = (int) std::lround (T), n = std::max (len, (int) (0.8f * T));
            const int64_t p0 = w - 1 - (int64_t) std::lround (d);
            const float* b = buf[0].data();
            float best = -2; int bi = 0; std::vector<float>& v = tmp; if ((int) v.size() < 2 * span + 1) return jump;
            for (int k = -span; k <= span; ++k)
            {
                const int64_t off = (int64_t) (sgn * (float) (c + k));
                double r = 0, m = 1e-12;
                for (int j = 0; j < n; j += 2)
                {
                    const float a = b[(size_t) ((p0 - j) & mask)], e = b[(size_t) ((p0 - off - j) & mask)];
                    r += a * e; m += a * a + e * e;
                }
                v[(size_t) (k + span)] = (float) (2 * r / m);
                if (v[(size_t) (k + span)] > best) { best = v[(size_t) (k + span)]; bi = k; }
            }
            float frac = 0;
            if (bi > -span && bi < span)
            {
                const float a = v[(size_t) (bi + span - 1)], bb = v[(size_t) (bi + span)], cc = v[(size_t) (bi + span + 1)], den = a - 2 * bb + cc;
                if (std::abs (den) > 1e-9f) frac = std::clamp (0.5f * (a - cc) / den, -0.5f, 0.5f);
            }
            return sgn * ((float) (c + bi) + frac);
        }
        //---------------------------------------------------------------- motor normal
        struct Mark { double pos; float period; bool voiced; };         // period = distancia a la marca siguiente (estimada)
        struct Grain { double s, m; float lL, lR; bool on; float k; };         // k = velocidad de lectura del ciclo (timbre)
        static constexpr int kMarks = 64;

        void resetSynth()
        {
            nMarks = 1; marks[0] = { (double) w, 0.004f * (float) sr, false };
            for (auto& g : grains) g.on = false;
            nextS = (double) w - latency(); lastMk = 0;
        }
        const Mark& mk (int64_t i) const { return marks[(size_t) (i % kMarks)]; }

        // Coloca marcas de analisis, una por ciclo. En lo sonoro cada marca cae en la misma fase del ciclo anterior.
        void updateMarks()
        {
            const Mark last = mk (nMarks - 1);
            const bool v = det.voiced && det.period > 1;
            const float T = v ? det.period : 0.004f * (float) sr;
            const int span = v ? (int) (0.12f * T) + 1 : 0;
            if ((double) (w - 1) < last.pos + 1.5 * T + span + 2) return;
            double pos = last.pos + T;
            if (v)
            {
                const float* b = buf[0].data();
                if (! last.voiced)
                {
                    // arranque: la marca va al pico de energia del ciclo (asi el corte cae donde la voz es debil)
                    const int c = (int) std::lround (last.pos), n = (int) T; float best = -1; int bi = n;
                    for (int k = n / 2; k < n / 2 + n; ++k) { const float a = std::abs (b[(size_t) ((c + k) & mask)] + b[(size_t) ((c + k - 1) & mask)] + b[(size_t) ((c + k + 1) & mask)]); if (a > best) { best = a; bi = k; } }
                    pos = (double) last.pos + bi;
                }
                else
                {
                    const int64_t p0 = (int64_t) std::llround (last.pos); const double fr = last.pos - (double) p0;
                    const int half = (int) (0.5f * T), c = (int) std::lround (T); float v0 = -2, vm[3] {}; int bi = 0;
                    auto ncc = [&] (int k) { double r = 0, m = 1e-12; for (int j = -half; j <= half; j += 2) { const float a = b[(size_t) ((p0 + j) & mask)], e = b[(size_t) ((p0 + c + k + j) & mask)]; r += a * e; m += a * a + e * e; } return (float) (2 * r / m) - 0.15f * std::abs ((float) k) / T; };
                    for (int k = -span; k <= span; ++k) { const float q = ncc (k); if (q > v0) { v0 = q; bi = k; } }
                    vm[0] = ncc (bi - 1); vm[1] = v0; vm[2] = ncc (bi + 1);
                    const float den = vm[0] - 2 * vm[1] + vm[2];
                    const double frac = std::abs (den) > 1e-9f ? (double) std::clamp (0.5f * (vm[0] - vm[2]) / den, -0.5f, 0.5f) : 0.0;
                    pos = v0 > 0.3f ? (double) (p0 + c + bi) + frac + fr : last.pos + T;
                }
            }
            marks[(size_t) ((nMarks - 1) % kMarks)].period = (float) (pos - last.pos);
            marks[(size_t) (nMarks % kMarks)] = { pos, T, v }; ++nMarks;
        }

        void synth (float& l, float* r)
        {
            const double p = (double) (w - 1) - latency();           // tiempo de entrada que se esta sacando
            for (int guard = 0; guard < 4; ++guard)
            {
                const float reach = std::max (0.016f * (float) sr, 1.0f);
                if (p < nextS - reach) break;
                // marca mas cercana que ya tenga su ciclo completo disponible
                int64_t bi = std::max<int64_t> (lastMk, nMarks - kMarks + 2); 
                while (bi + 1 < nMarks && std::abs (mk (bi + 1).pos - nextS) <= std::abs (mk (bi).pos - nextS)) ++bi;
                const Mark a = mk (bi); const float left = bi > 0 && bi - 1 > nMarks - kMarks ? mk (bi - 1).period : a.period;
                if (p < nextS - left - 1.0 && guard == 0) break;     // todavia no hace falta: esperar informacion mas fresca
                if (p < nextS - left - 1.0) break;
                lastMk = bi;
                // distancia al ciclo siguiente
                const float centre = 1.5f * a.period; const double age = (double) (w - 1) - nextS;
                const int back = (int) std::clamp ((float) (age - centre) / (float) det.hopSamples(), 0.0f, 62.0f);
                const float per = histP[(histW - 1 - back) & 63], c = hist[(histW - 1 - back) & 63];
                double step = a.period; float k = 1;
                if (enabled && a.voiced && per > 1) { step = (double) per * std::exp2 (-(double) c / 12.0); k = std::exp2 (follow * std::clamp (c, -3.0f, 3.0f) / 12.0f); }
                else step += std::clamp (a.pos - nextS, -0.15 * step, 0.15 * step);   // consonantes y apagado: vuelve al tiempo original
                for (auto& g : grains) if (! g.on) { g = { nextS, a.pos, left, a.period, true, k }; break; }
                nextS += std::max (step, 8.0);
            }
            float yl = 0, yr = 0, sum = 0;
            for (auto& g : grains)
            {
                if (! g.on) continue;
                const double t = p - g.s;
                if (t >= g.lR) { g.on = false; continue; }
                if (t <= -g.lL) continue;
                const float q = 0.5f + 0.5f * std::cos ((float) (kPi * t) / (t < 0 ? g.lL : g.lR));
                const float dl = (float) ((double) (w - 1) - (g.m + t * g.k));
                yl += q * read (0, dl); if (r != nullptr) yr += q * read (1, dl); sum += q;
            }
            const float n = 1.0f / std::max (sum, 0.5f);
            l = yl * n; if (r != nullptr) *r = yr * n;
        }
        Mark marks[kMarks] {}; int64_t nMarks = 1, lastMk = 0; double nextS = 0; Grain grains[12] {};

        void startXf (float target, int len) { dNew = target; xfLen = std::max (8, len); xfPos = 0; }

        void updateNote()
        {
            const float hopMs = 1000.0f * (float) det.hopSamples() / (float) sr;
            if (det.voiced && det.period > 1)
            {
                midi = 69.0f + 12.0f * std::log2 ((float) sr / det.period / 440.0f);
                int best = (int) std::lround (midi); float bd = 99;
                for (int k = (int) std::floor (midi) - 6; k <= (int) std::floor (midi) + 7; ++k)
                    if (allowed (k) && std::abs (midi - (float) k) < bd) { bd = std::abs (midi - (float) k); best = k; }
                if (! wasVoiced) { note = best; held = 0; }
                else if (best != note && (! allowed (note) || bd + (0.12f - 0.07f * hard) < std::abs (midi - (float) note))) { note = best; held = 0; }   // histeresis
                held += hopMs;
                float tau = retuneMs;
                if (humanize > 0 && held > 90.0f) tau += (1.0f - hard) * humanize * 260.0f * std::min (1.0f, (held - 90.0f) / 150.0f);
                // LIVE no puede esperar a la deteccion: adelanta la curva de afinacion con su propia pendiente
                float ahead = 0;
                if (live)
                {
                    const float jump = midi - prevMidi;
                    slope = wasVoiced && std::abs (jump) < 0.8f ? slope + 0.35f * (jump - slope) : 0.0f;
                    ahead = std::clamp (slope * std::max (0.0f, (1.5f * det.period - d) / (float) det.hopSamples()), -1.2f, 1.2f);
                }
                prevMidi = midi;
                const float want = (float) note - (midi + ahead);
                if (! wasVoiced) corr = 0;
                corr += (want - corr) * (tau < 0.5f ? 1.0f : 1.0f - std::exp (-hopMs / tau));
                wasVoiced = true;
            }
            else { wasVoiced = false; corr *= std::exp (-hopMs / 6.0f); }
            histP[histW & 63] = wasVoiced ? det.period : 0.0f; hist[histW & 63] = corr; histW = (histW + 1) & 63;
        }
        bool allowed (int n) const { return ((scale >> (((n % 12) + 12) % 12)) & 1) != 0; }

        PitchDetector det;
        double sr = 44100;
        int size = 0; int64_t mask = 0, w = 0;
        std::vector<float> buf[2], sinc, tmp = std::vector<float> (512, 0.0f);
        float d = 0, dNew = 0; int xfPos = 0, xfLen = 0;
        float ratioNow = 1, corr = 0, midi = 0, held = 0, retuneMs = 10, humanize = 0;
        float prevMidi = 0, slope = 0, follow = 0, hard = 0; float hist[64] {}, histP[64] {}; int histW = 0, sinceHop = 0, note = -1, scale = 0xfff;
        bool live = false, enabled = true, wasVoiced = false;
    };
}
