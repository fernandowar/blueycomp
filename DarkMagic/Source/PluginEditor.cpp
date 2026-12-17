#include "PluginEditor.h"
#include "DarkMagicFonts.h"

namespace
{
    constexpr int W = 760, H = 420;
    const juce::Colour gold (0xfff2c94c), goldD (0xffb8862b), goldL (0xfffff3b0), navy (0xff0b1352), plum (0xff1a1030), indigo (0xff1d1650), cyan (0xff5fe3ff), pink (0xffff9de0), violet (0xff7d4fd6), cream (0xffefe4d8);
    juce::Font fontOf (const char* d, int n, float h) { static std::map<const char*, juce::Typeface::Ptr> c; auto it = c.find (d); if (it == c.end()) it = c.emplace (d, juce::Typeface::createSystemTypefaceFor (d, (size_t) n)).first; return juce::Font (juce::FontOptions (it->second)).withHeight (h); }
    juce::Font px (float h) { return fontOf (DarkMagicFontData::PressStart2P_ttf, DarkMagicFontData::PressStart2P_ttfSize, h); }
    juce::Font vt (float h) { return fontOf (DarkMagicFontData::VT323_ttf, DarkMagicFontData::VT323_ttfSize, h); }
    float dbOf (float lin) { return juce::Decibels::gainToDecibels (lin, -100.0f); }
    // esquina decorativa en pixeles (escalones dorados)
    void corner (juce::Graphics& g, float x, float y, int sx, int sy)
    {
        const float u = 4.0f; const int pat[5][5] = { { 1, 1, 1, 1, 1 }, { 1, 2, 2, 2, 0 }, { 1, 2, 1, 0, 0 }, { 1, 2, 0, 0, 0 }, { 1, 0, 0, 0, 0 } };
        for (int j = 0; j < 5; ++j) for (int i = 0; i < 5; ++i) if (pat[j][i]) { g.setColour (pat[j][i] == 1 ? gold : goldD); g.fillRect (x + (float) (sx * i) * u - (sx < 0 ? u : 0.0f), y + (float) (sy * j) * u - (sy < 0 ? u : 0.0f), u, u); }
    }
}

namespace
{
    constexpr float kStart = juce::MathConstants<float>::pi * 1.25f, kEnd = juce::MathConstants<float>::pi * 2.75f;
    // perilla identica a la del Dark 4K: cuerpo de aluminio estriado, aro plateado, tapa mate e indicador plano
void paintKnob (juce::Graphics& g, juce::Point<float> c, float R, float proportion, juce::Colour capCol)
{
    // Cilindro visto desde arriba/adelante: tapa mate de color con aro plateado,
    // cuerpo de aluminio estriado debajo, base negra. Indicador blanco grueso y plano.
    const float angle = kStart + proportion * (kEnd - kStart);
    const bool coloured = true;

    const float cr = R * 0.80f;                       // radio de la tapa
    const float h  = R * 0.26f;                       // altura visible del cuerpo
    const juce::Point<float> cc (c.x, c.y - R * 0.12f);   // centro de la tapa
    const float botY = cc.y + h;

    // sombra proyectada sobre la chapa
    juce::Path shadowP;
    shadowP.addEllipse (cc.x - cr, botY - cr, cr * 2.0f, cr * 2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.65f), (int) (R * 0.45f), { (int) (R * 0.10f), (int) (R * 0.18f) }).drawForPath (g, shadowP);

    // base negra
    g.setColour (juce::Colour (0xff050506));
    g.fillEllipse (cc.x - cr * 1.0f, botY - cr * 0.98f + R * 0.05f, cr * 2.0f, cr * 2.0f);

    // cuerpo: rectangulo + elipse inferior, relleno cilindrico
    juce::Path body;
    body.addEllipse (cc.x - cr, botY - cr, cr * 2.0f, cr * 2.0f);
    body.addRectangle (cc.x - cr, cc.y, cr * 2.0f, h);
    {
        juce::ColourGradient cg (juce::Colour (0xff3a3c40), cc.x - cr, 0.0f, juce::Colour (0xff3a3c40), cc.x + cr, 0.0f, false);
        cg.addColour (0.18, juce::Colour (0xffd0d2d4));
        cg.addColour (0.42, juce::Colour (0xff9a9c9e));
        cg.addColour (0.75, juce::Colour (0xff6c6e72));
        g.setGradientFill (cg);
        g.fillPath (body);
    }
    // estrias verticales (solo en la franja visible del cuerpo)
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path vis;
        vis.addRectangle (cc.x - cr, cc.y, cr * 2.0f, h + cr);
        juce::Path clipP;
        clipP.addEllipse (cc.x - cr, botY - cr, cr * 2.0f, cr * 2.0f);
        clipP.addRectangle (cc.x - cr, cc.y, cr * 2.0f, h);
        g.reduceClipRegion (juce::Rectangle<int> ((int) (cc.x - cr), (int) cc.y, (int) (cr * 2.0f) + 1, (int) h + 2));
        for (int i = -5; i <= 5; ++i)
        {
            const float x = cc.x + std::sin ((float) i * 0.30f) * cr;
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            g.drawLine (x, cc.y, x, cc.y + h + R * 0.2f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.drawLine (x + 1.2f, cc.y, x + 1.2f, cc.y + h + R * 0.2f, 1.0f);
        }
        // linea negra de referencia (visible cuando el indicador apunta hacia el frente)
        const float front = -std::cos (angle);
        if (front > 0.05f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.85f * front));
            const float x = cc.x + std::sin (angle) * cr;
            g.drawLine (x, cc.y, x, cc.y + h + R * 0.3f, juce::jmax (1.4f, R * 0.07f));
        }
    }
    // oscurecer el borde inferior del cuerpo
    {
        juce::ColourGradient dg (juce::Colours::transparentBlack, 0.0f, botY - R * 0.1f,
                                 juce::Colours::black.withAlpha (0.55f), 0.0f, botY + cr * 0.55f, false);
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path lower;
        lower.addEllipse (cc.x - cr, botY - cr, cr * 2.0f, cr * 2.0f);
        g.reduceClipRegion (juce::Rectangle<int> ((int) (cc.x - cr) - 1, (int) botY, (int) (cr * 2.0f) + 2, (int) (cr + 2.0f)));
        g.setGradientFill (dg);
        g.fillPath (lower);
    }

    // aro plateado de la tapa
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2f3f4), cc.x - cr, cc.y - cr,
                                             juce::Colour (0xff8d9094), cc.x + cr, cc.y + cr, false));
    g.fillEllipse (cc.x - cr, cc.y - cr, cr * 2.0f, cr * 2.0f);

    // tapa mate plana
    const float fr = cr * 0.92f;
    const juce::Colour top = capCol.interpolatedWith (juce::Colours::white, coloured ? 0.08f : 0.10f);
    const juce::Colour bot = capCol.interpolatedWith (juce::Colours::black, coloured ? 0.20f : 0.12f);
    g.setGradientFill (juce::ColourGradient (top, cc.x, cc.y - fr, bot, cc.x, cc.y + fr, false));
    g.fillEllipse (cc.x - fr, cc.y - fr, fr * 2.0f, fr * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawEllipse (cc.x - fr, cc.y - fr, fr * 2.0f, fr * 2.0f, 0.8f);

    // indicador: barra plana gruesa, del centro al borde
    const float pw = juce::jmax (2.6f, R * 0.13f);
    juce::Path ptr;
    ptr.addRectangle (-pw * 0.5f, -fr * 0.97f, pw, fr * 0.97f - fr * 0.10f);
    const auto xf = juce::AffineTransform::rotation (angle).translated (cc);
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillPath (ptr, xf.translated (0.0f, R * 0.03f));
    g.setColour (coloured ? juce::Colour (0xfff2f2f2) : juce::Colour (0xff111214));
    g.fillPath (ptr, xf);
}
}

DarkMagicAudioProcessorEditor::DarkMagicAudioProcessorEditor (DarkMagicAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), aMix (p.apvts, "mix", kMix), aOut (p.apvts, "out", kOut), aBypass (p.apvts, "bypass", bypass)
{
    addAndMakeVisible (kMix); addAndMakeVisible (kOut); addAndMakeVisible (bypass);
    kMix.setDoubleClickReturnValue (true, 100.0); kOut.setDoubleClickReturnValue (true, 0.0);
    kMix.onValueChange = [this] { repaint (kMix.getBounds().expanded (30, 40)); };
    kOut.onValueChange = [this] { repaint (kOut.getBounds().expanded (30, 40)); };
    bypass.onClick = [this] { repaint (bypass.getBounds().expanded (30, 40)); };
    setSize (W, H);
    startTimerHz (30);
}

DarkMagicAudioProcessorEditor::~DarkMagicAudioProcessorEditor() { stopTimer(); }

void DarkMagicAudioProcessorEditor::resized()
{
    kMix.setBounds (100, 150, 110, 110); kOut.setBounds (550, 150, 110, 110);
    bypass.setBounds (330, 274, 100, 84);
    bgCache = {};
}

void DarkMagicAudioProcessorEditor::timerCallback()
{
    auto upd = [] (Tube& m, float a, float b, float lo, float hi)
    {
        const float t[2] = { juce::jlimit (0.0f, 1.0f, (dbOf (a) - lo) / (hi - lo)), juce::jlimit (0.0f, 1.0f, (dbOf (b) - lo) / (hi - lo)) };
        for (int i = 0; i < 2; ++i) { m.v[i] = t[i] > m.v[i] ? t[i] : juce::jmax (t[i], m.v[i] - 0.04f); m.hold[i] = juce::jmax (m.v[i], m.hold[i] - 0.012f); }
    };
    upd (tIn, proc.inPeak[0].exchange (0.0f), proc.inPeak[1].exchange (0.0f), -42.0f, 0.0f);
    upd (tOut, proc.outPeak[0].exchange (0.0f), proc.outPeak[1].exchange (0.0f), -42.0f, 0.0f);
    {   // nivel de grabacion -10..+21 dB (se pasa a lineal para reutilizar upd)
        const float r = proc.recLevelDb.exchange (-100.0f), lin = juce::Decibels::decibelsToGain (r, -100.0f);
        upd (tDrive, lin, lin, -10.0f, 21.0f);
    }
    repaint (juce::Rectangle<int> (270, 92, 220, 170));
}

void DarkMagicAudioProcessorEditor::drawFrame (juce::Graphics& g) const
{
    juce::ColourGradient bg (navy, 0, 0, plum, 0, (float) H, false); g.setGradientFill (bg); g.fillAll();
    juce::Random r (11);
    for (int i = 0; i < 70; ++i) { const int x = r.nextInt (W - 40) + 20, y = r.nextInt (H - 40) + 20; const int s = r.nextInt (4) == 0 ? 3 : 2; g.setColour ((r.nextBool() ? cyan : cream).withAlpha (0.25f + 0.5f * r.nextFloat())); g.fillRect (x, y, s, s); }
    // luna creciente pixelada
    g.setColour (goldL.withAlpha (0.18f)); g.fillEllipse (640.0f, 40.0f, 54.0f, 54.0f); g.setColour (navy); g.fillEllipse (656.0f, 34.0f, 54.0f, 54.0f);
    // marco dorado doble
    g.setColour (goldD); g.drawRect (6, 6, W - 12, H - 12, 4);
    g.setColour (gold); g.drawRect (10, 10, W - 20, H - 20, 2);
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.drawRect (14, 14, W - 28, H - 28, 2);
    corner (g, 6.0f, 6.0f, 1, 1); corner (g, (float) W - 6.0f, 6.0f, -1, 1); corner (g, 6.0f, (float) H - 6.0f, 1, -1); corner (g, (float) W - 6.0f, (float) H - 6.0f, -1, -1);
    // titulo
    g.setFont (px (30.0f)); g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawText ("DARK MAGIC", juce::Rectangle<float> (0.0f, 34.0f, (float) W, 44.0f), juce::Justification::centred, false);
    g.setColour (gold); g.drawText ("DARK MAGIC", juce::Rectangle<float> (0.0f, 31.0f, (float) W, 44.0f), juce::Justification::centred, false);
    g.setFont (vt (22.0f)); g.setColour (cyan); g.drawText (juce::String::fromUTF8 ("~ hechizo de cinta ~"), juce::Rectangle<float> (0.0f, 70.0f, (float) W, 22.0f), juce::Justification::centred, false);
    g.setFont (px (9.0f)); g.setColour (goldD); g.drawText ("DARK SHAPE STUDIOS", juce::Rectangle<float> (0.0f, 384.0f, (float) W, 14.0f), juce::Justification::centred, false);
}

void DarkMagicAudioProcessorEditor::drawKnob (juce::Graphics& g, const Knob& k, const juce::String& label, const juce::String& value) const
{
    const auto b = k.getBounds().toFloat(); const auto c = b.getCentre(); const float R = b.getWidth() * 0.5f;
    const float a0 = juce::degreesToRadians (225.0f), a1 = juce::degreesToRadians (495.0f);
    g.setFont (px (11.0f)); g.setColour (gold); g.drawText (label, juce::Rectangle<float> (c.x - 70.0f, b.getY() - 34.0f, 140.0f, 16.0f), juce::Justification::centred, false);
    for (int i = 0; i <= 10; ++i) { const float a = a0 + (a1 - a0) * (float) i / 10.0f - juce::MathConstants<float>::halfPi; const float r1 = R + 3.0f, r2 = R + (i % 5 == 0 ? 11.0f : 8.0f);
        g.setColour ((i % 5 == 0 ? goldL : goldD)); g.drawLine (c.x + std::cos (a) * r1, c.y + std::sin (a) * r1, c.x + std::cos (a) * r2, c.y + std::sin (a) * r2, i % 5 == 0 ? 3.0f : 2.0f); }
    paintKnob (g, c, R, (float) k.getNormalisableRange().convertTo0to1 (k.getValue()), violet);
    g.setFont (vt (26.0f)); g.setColour (cyan); g.drawText (value, juce::Rectangle<float> (c.x - 60.0f, b.getBottom() + 14.0f, 120.0f, 24.0f), juce::Justification::centred, false);
}

// mode 0: PPM (verde->violeta), 1: nivel de grabacion (cobre/dorado), se pinta por segmentos cuadrados
void DarkMagicAudioProcessorEditor::drawTube (juce::Graphics& g, juce::Rectangle<float> r, const Tube& m, const juce::String& label, int mode) const
{
    g.setFont (px (8.0f)); g.setColour (gold); g.drawText (label, juce::Rectangle<float> (r.getX() - 14.0f, r.getY() - 18.0f, r.getWidth() + 28.0f, 12.0f), juce::Justification::centred, false);
    g.setColour (juce::Colour (0xff070516)); g.fillRect (r.expanded (4.0f)); g.setColour (goldD); g.drawRect (r.expanded (4.0f), 2.0f);
    constexpr int N = 18; const float gap = 2.0f, bw = (r.getWidth() - gap) * 0.5f, sh = (r.getHeight() - gap * (float) (N - 1)) / (float) N;
    for (int b = 0; b < 2; ++b)
        for (int s = 0; s < N; ++s)
        {
            const float f = (float) (s + 1) / (float) N; const bool on = m.v[b] >= f - 0.5f / (float) N; const bool hd = std::abs (m.hold[b] - f) < 0.5f / (float) N;
            juce::Colour c = s >= N - 2 ? juce::Colour (0xffff4a5a) : (mode == 1 ? (s >= N - 6 ? gold : violet) : (s >= N - 6 ? pink : s >= N - 11 ? violet.brighter (0.3f) : cyan));
            g.setColour (on || hd ? c : c.withMultipliedBrightness (0.2f).withAlpha (0.9f));
            g.fillRect (r.getX() + (float) b * (bw + gap), r.getBottom() - (float) (s + 1) * sh - (float) s * gap, bw, sh);
        }
}

void DarkMagicAudioProcessorEditor::drawOrb (juce::Graphics& g) const
{
    const auto b = bypass.getBounds().toFloat(); const auto c = juce::Point<float> (b.getCentreX(), b.getY() + 24.0f); const bool on = ! bypass.getToggleState();
    g.setFont (px (9.0f)); g.setColour (on ? gold : goldD.darker (0.3f)); g.drawText ("BYPASS", juce::Rectangle<float> (b.getX() - 10.0f, b.getBottom() - 14.0f, b.getWidth() + 20.0f, 12.0f), juce::Justification::centred, false);
    g.setColour (goldD); g.fillEllipse (c.x - 33.0f, c.y - 33.0f, 66.0f, 66.0f); g.setColour (gold); g.fillEllipse (c.x - 30.0f, c.y - 30.0f, 60.0f, 60.0f);
    if (on) { for (int i = 3; i >= 1; --i) { g.setColour (cyan.withAlpha (0.10f * (float) (4 - i))); g.fillEllipse (c.x - 30.0f - 7.0f * (float) i, c.y - 30.0f - 7.0f * (float) i, 60.0f + 14.0f * (float) i, 60.0f + 14.0f * (float) i); } }
    juce::ColourGradient og (on ? juce::Colour (0xffd8faff) : juce::Colour (0xff3a3556), c.x - 10.0f, c.y - 14.0f, on ? juce::Colour (0xff2c9ed0) : juce::Colour (0xff15122a), c.x + 14.0f, c.y + 20.0f, true);
    g.setGradientFill (og); g.fillEllipse (c.x - 25.0f, c.y - 25.0f, 50.0f, 50.0f);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.7f : 0.2f)); g.fillEllipse (c.x - 14.0f, c.y - 17.0f, 10.0f, 7.0f);
}

void DarkMagicAudioProcessorEditor::paint (juce::Graphics& g)
{
    if (bgCache.isNull()) { bgCache = juce::Image (juce::Image::RGB, W, H, false); juce::Graphics bg (bgCache); drawFrame (bg); }
    g.drawImageAt (bgCache, 0, 0);
    drawKnob (g, kMix, "MIX", juce::String ((int) std::lround (kMix.getValue())) + "%");
    drawKnob (g, kOut, "OUTPUT", juce::String (kOut.getValue(), 1) + " dB");
    drawTube (g, { 290.0f, 120.0f, 30.0f, 124.0f }, tIn, "INPUT", 0);
    drawTube (g, { 365.0f, 120.0f, 30.0f, 124.0f }, tDrive, "DRIVE", 1);
    drawTube (g, { 440.0f, 120.0f, 30.0f, 124.0f }, tOut, "OUTPUT", 0);
    drawOrb (g);
}
