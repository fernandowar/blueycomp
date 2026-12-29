// Pruebas de Dark NAM: fidelidad contra el motor oficial, latencia, cambio de archivo,
// proyecto guardado, archivos malos, CPU y previews de la interfaz.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "NAM/get_dsp.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "OK    " : "FALLA ") << what << std::endl; if (! ok) ++fails; }

static juce::File models() { return juce::File (NAM_MODELS_DIR); }

static std::vector<float> music (int n, double sr, unsigned seed = 1)
{
    juce::Random r ((juce::int64) seed); std::vector<float> v ((size_t) n); float lp = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        lp += 0.2f * ((r.nextFloat() * 2 - 1) - lp);
        v[(size_t) i] = 0.18f * (float) std::sin (2 * juce::MathConstants<double>::pi * 110 * t) + 0.08f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1870 * t) + 0.1f * lp;
    }
    return v;
}

static bool waitLoad (DarkNamAudioProcessor& p)
{
    for (int i = 0; i < 500; ++i)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        if (! p.getStatus().loading) return true;
    }
    return false;
}

static std::vector<std::vector<float>> run (DarkNamAudioProcessor& p, std::vector<std::vector<float>> x, int block, bool vary = false)
{
    const int n = (int) x[0].size(); juce::MidiBuffer midi; juce::Random r (3);
    for (int s = 0; s < n;)
    {
        const int b = juce::jmin (n - s, vary ? 1 + r.nextInt (block) : block);
        std::vector<float*> ptr; for (auto& c : x) ptr.push_back (c.data() + s);
        juce::AudioBuffer<float> buf (ptr.data(), (int) ptr.size(), b);
        p.processBlock (buf, midi); s += b;
    }
    return x;
}

static void setP (DarkNamAudioProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const int n = 48000;

    // 1) Cada arquitectura: la salida debe ser exactamente la del motor oficial, por canal
    for (auto name : { "A2", "wavenet_a1_standard", "lstm", "wavenet", "wavenet_condition_dsp", "slimmable_container", "slimmable_wavenet" })
    {
        const auto file = models().getChildFile (juce::String (name) + ".nam");
        DarkNamAudioProcessor p; p.prepareToPlay (48000, 256);
        p.loadFile (file); waitLoad (p);
        if (! p.getStatus().loaded) { check (false, juce::String (name) + ": " + p.getStatus().error); continue; }
        p.prepareToPlay (48000, 256);
        auto L = music (n, 48000, 1), Rr = music (n, 48000, 2);
        auto y = run (p, { L, Rr }, 256);
        double worst = 0, energy = 0;
        for (int c = 0; c < 2; ++c)
        {
            auto ref = nam::get_dsp (std::filesystem::path (file.getFullPathName().toStdString()));
            ref->Reset (48000, 256);
            auto x = c == 0 ? L : Rr; std::vector<float> o (x.size());
            for (int s = 0; s < n; s += 256) { float* i = x.data() + s; float* q = o.data() + s; ref->process (&i, &q, juce::jmin (256, n - s)); }
            for (int i = 0; i < n; ++i) { worst = juce::jmax (worst, (double) std::abs (o[(size_t) i] - y[(size_t) c][(size_t) i])); energy += o[(size_t) i] * o[(size_t) i]; }
        }
        check (worst == 0.0 && energy > 0, juce::String (name) + ": identico al motor oficial (dif " + juce::String (worst) + ", rms " + juce::String (std::sqrt (energy / (2 * n)), 4) + "), latencia " + juce::String (p.getLatencySamples()));
    }

    // 2) Otras frecuencias: comparar contra 48k usando senos (misma señal, distinto reloj)
    for (double sr : { 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        std::string json; { auto f = models().getChildFile ("A2.nam"); json = f.loadFileAsString().toStdString(); }
        auto tone = [] (double rate, int len) { std::vector<float> v ((size_t) len); for (int i = 0; i < len; ++i) { double t = i / rate; v[(size_t) i] = (float) (0.1 * std::sin (2 * M_PI * 220 * t) + 0.05 * std::sin (2 * M_PI * 3000 * t)); } return v; };
        const int len = (int) sr;
        NamEngine a (&json, sr, 512, 1), b (&json, 48000, 512, 1);
        auto x = tone (sr, len), z = tone (48000, 48000);
        juce::Random r (5);
        for (int s = 0; s < len;) { int k = juce::jmin (len - s, 1 + r.nextInt (700)); float* q = x.data() + s; a.process (&q, 1, k); s += k; }
        for (int s = 0; s < 48000; s += 512) { float* q = z.data() + s; b.process (&q, 1, juce::jmin (512, 48000 - s)); }
        // muestras que coinciden en el tiempo: cada 1/300 s
        double err = 0, sig = 0;
        for (int k = 60; k < 290; ++k) { const auto i = (size_t) (k * len / 300 + a.latency()), j = (size_t) (k * 160); if (i >= x.size()) break; err += std::pow (x[i] - z[j], 2); sig += z[j] * z[j]; }
        const double db = 10 * std::log10 (err / sig);
        check (a.underruns == 0 && db < -60, juce::String (sr) + " Hz: error vs 48k " + juce::String (db, 1) + " dB, latencia " + juce::String (a.latency()) + ", cortes " + juce::String (a.underruns));
    }

    // Respuesta y alias del conversor 44.1 <-> 48 solo
    {
        for (double f : { 100.0, 10000.0, 18000.0, 20000.0 })
        {
            Resampler u, d; u.prepare (44100, 48000, 44100); d.prepare (48000, 44100, 48100);
            std::vector<float> x (44100), m, y; for (int i = 0; i < 44100; ++i) x[(size_t) i] = (float) std::sin (2 * M_PI * f * i / 44100);
            u.push (x.data(), 44100); while (u.canPull()) m.push_back (u.pull());
            d.push (m.data(), (int) m.size()); while (d.canPull()) y.push_back (d.pull());
            double e = 0, s = 0; for (size_t i = 5000; i < 40000; ++i) { e += std::pow (y[i] - x[i], 2); s += x[i] * x[i]; }
            const double db = 10 * std::log10 (e / s);
            check (db < -60, "conversor ida y vuelta a " + juce::String (f) + " Hz: residuo " + juce::String (db, 1) + " dB");
        }
    }

    // 3) Passthrough sin archivo y bypass alineado
    {
        DarkNamAudioProcessor p; p.prepareToPlay (44100, 512);
        auto x = music (44100, 44100);
        check (run (p, { x, x }, 512, true)[0] == x, "sin archivo: pasa identico");
        p.loadFile (models().getChildFile ("A2.nam")); waitLoad (p);
        setP (p, "bypass", 1); p.prepareToPlay (44100, 512);
        auto y = run (p, { x, x }, 512, true)[0]; const int lat = p.getLatencySamples(); bool same = lat > 0;
        for (size_t i = (size_t) lat; i < x.size(); ++i) same = same && y[i] == x[i - (size_t) lat];
        check (same, "bypass: identico y alineado con la latencia (" + juce::String (lat) + ")");
    }

    // 4) Proyecto: guardar, borrar el archivo, abrir
    {
        auto tmp = juce::File::createTempFile (".nam"); models().getChildFile ("A2.nam").copyFileTo (tmp);
        juce::MemoryBlock st; auto x = music (24000, 48000); std::vector<float> a;
        { DarkNamAudioProcessor p; p.prepareToPlay (48000, 128); p.loadFile (tmp); waitLoad (p); setP (p, "input", 6); setP (p, "output", -3); p.uiSize = 2; p.getStateInformation (st); p.prepareToPlay (48000, 128); a = run (p, { x, x }, 128)[0]; }
        tmp.deleteFile();
        for (bool before : { true, false })
        {
            DarkNamAudioProcessor p;
            if (! before) p.prepareToPlay (48000, 128);
            p.setStateInformation (st.getData(), (int) st.getSize());
            p.prepareToPlay (48000, 128);
            check (run (p, { x, x }, 128)[0] == a && p.uiSize == 2, juce::String ("proyecto reabre identico sin el archivo en disco, estado ") + (before ? "antes" : "despues") + " de prepare (" + juce::String ((int) st.getSize() / 1024) + " KB)");
        }
        DarkNamAudioProcessor p; p.setStateInformation ("basura", 6);
        check (! p.getStatus().loaded, "estado corrupto no rompe");
    }

    // 5) Archivos malos: avisa y sigue el anterior
    {
        DarkNamAudioProcessor p; p.prepareToPlay (48000, 256); p.loadFile (models().getChildFile ("lstm.nam")); waitLoad (p);
        for (auto text : { "hola", "{}", "{\"version\":\"0.5.0\",\"architecture\":\"Nada\",\"config\":{},\"weights\":[]}", "" })
        {
            auto tmp = juce::File::createTempFile (".nam"); tmp.replaceWithText (text); p.loadFile (tmp); waitLoad (p);
            const auto s = p.getStatus(); check (s.loaded && s.name == "lstm" && s.error.isNotEmpty(), "archivo malo -> " + s.error); tmp.deleteFile();
        }
        auto dir = juce::File::createTempFile (""); dir.createDirectory();
        for (auto f : { "1.nam", "2.nam", "10.nam" }) models().getChildFile ("lstm.nam").copyFileTo (dir.getChildFile (f));
        p.loadFile (dir.getChildFile ("2.nam")); waitLoad (p); p.stepFile (1); waitLoad (p); const auto a = p.getStatus().name; p.stepFile (1); waitLoad (p); const auto b = p.getStatus().name;
        check (a == "10" && b == "1", "flechas en orden natural: 2 -> " + a + " -> " + b); dir.deleteRecursively();
    }

    // 6) Cambiar de archivo con audio corriendo en otro hilo
    {
        DarkNamAudioProcessor p; p.prepareToPlay (44100, 256);
        std::atomic<bool> stop { false }, bad { false };
        std::thread audio ([&] { auto x = music (256, 44100); while (! stop) { juce::AudioBuffer<float> b (2, 256); b.copyFrom (0, 0, x.data(), 256); b.copyFrom (1, 0, x.data(), 256); juce::MidiBuffer m; p.processBlock (b, m); for (int i = 0; i < 256; ++i) if (! std::isfinite (b.getSample (0, i)) || std::abs (b.getSample (0, i)) > 4) bad = true; } });
        for (int k = 0; k < 40; ++k) { p.loadFile (models().getChildFile (k % 3 == 0 ? "lstm.nam" : k % 3 == 1 ? "A2.nam" : "wavenet.nam")); juce::MessageManager::getInstance()->runDispatchLoopUntil (k % 5 * 30); if (k % 7 == 0) p.unload(); }
        p.loadFile (models().getChildFile ("A2.nam")); waitLoad (p); juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        stop = true; audio.join(); check (! bad && p.getStatus().name == "A2", "40 cambios de archivo con el audio corriendo");
    }

    // 7) CPU estéreo
    for (auto name : { "A2", "wavenet_a1_standard" })
        for (double sr : { 48000.0, 44100.0 })
        {
            auto json = models().getChildFile (juce::String (name) + ".nam").loadFileAsString().toStdString();
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); NamEngine e (&json, sr, 128, 2); const auto load = juce::Time::getMillisecondCounterHiRes() - t0;
            auto x = music ((int) sr * 5, sr), z = x; juce::ScopedNoDenormals nd; const auto t = juce::Time::getMillisecondCounterHiRes();
            for (int s = 0; s + 128 <= (int) x.size(); s += 128) { float* q[2] = { x.data() + s, z.data() + s }; e.process (q, 2, 128); }
            std::cout << "CPU   " << name << " @" << sr << " estereo: " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 50.0, 1) << " % de un nucleo, carga " << juce::String (load, 0) << " ms\n";
        }

    // 8) Previews
    if (argc > 1)
    {
        const juce::File out (argv[1]); out.createDirectory();
        auto shot = [&] (DarkNamAudioProcessor& p, const char* name)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            auto f = out.getChildFile (name); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        };
        DarkNamAudioProcessor p; p.prepareToPlay (44100, 512); shot (p, "vacio.png");
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Preamp Neve 1073 +20 dB.nam"); models().getChildFile ("A2.nam").copyFileTo (f);
        p.loadFile (f); waitLoad (p); setP (p, "input", 4.5f); setP (p, "output", -2.0f); auto x = music (44100, 44100); run (p, { x, x }, 512); shot (p, "cargado.png");
        f.replaceWithText ("x"); p.loadFile (f); waitLoad (p); shot (p, "error.png"); f.deleteFile();
        p.uiSize = 0; shot (p, "S.png");
    }
    std::cout << (fails == 0 ? "TODO OK" : "FALLAS: " + std::to_string (fails)) << std::endl;
    return fails;
}
