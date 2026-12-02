#include "PluginEditor.h"
#include "DarkVcaFonts.h"
#include <map>
#include <vector>
#include <algorithm>

using namespace SslColours;

namespace
{
    constexpr int kW = 780, kH = 540;

    juce::Typeface::Ptr loadTypeface (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    // Michroma: títulos anchos tipo Eurostile. Barlow: números y botones.
    juce::Font titleFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (DarkVcaFontData::Michroma_ttf, DarkVcaFontData::Michroma_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }

    juce::Font numberFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (DarkVcaFontData::BarlowSemiBold_ttf, DarkVcaFontData::BarlowSemiBold_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }

    juce::Font labelFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (DarkVcaFontData::BarlowMedium_ttf, DarkVcaFontData::BarlowMedium_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }

    juce::Point<float> polar (juce::Point<float> c, float angle, float r)
    {
        return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r };
    }
}

//==============================================================================
//==============================================================================
// Perilla "cromo": tapa negra mate plana, aro biselado, faldon troncoconico con
// facetas suaves y brillo cepillado. El cuerpo (sin indicador) se dibuja una vez en
// una imagen (cache por tamano) y en cada repintado solo se agrega el indicador.
namespace
{
    constexpr float kLight = -2.35619449f;   // luz desde arriba a la izquierda (-135 grados, coordenadas de pantalla)

    float sstep (float e0, float e1, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }

    struct KnobGeo
    {
        float R, rt, cr, rb, h, ryt, ryb;
        juce::Point<float> cc, cb;
        explicit KnobGeo (float radius)
            : R (radius), rt (radius * 0.855f), cr (radius * 0.78f), rb (radius), h (radius * 0.48f),
              ryt (radius * 0.855f * 0.98f), ryb (radius * 0.93f)
        {
            cc = { 0.0f, -radius * 0.26f };
            cb = { cc.x, cc.y + h };
        }
    };

    constexpr int kFlutes = 18;
    constexpr float kLobe = 0.006f, kTilt = 0.30f, kGroove = 0.12f, kSpec = 0.14f, kAniso = 0.90f;
    constexpr float kBase = 150.0f, kAmp = 88.0f, kRim = 176.0f, kRimAmp = 80.0f;

    juce::Point<float> ringPt (const KnobGeo& k, float u, float ph)
    {
        float t = std::fmod (ph * (float) kFlutes / juce::MathConstants<float>::twoPi, 1.0f);
        if (t < 0.0f) t += 1.0f;
        const float mod = kLobe * sstep (0.15f, 1.0f, u) * (-(0.5f + 0.5f * std::cos (juce::MathConstants<float>::twoPi * t)));
        const float r  = (k.rt + (k.rb - k.rt) * u) * (1.0f + mod);
        const float ry = (k.ryt + (k.ryb - k.ryt) * u) * (1.0f + mod);
        return { k.cc.x + std::cos (ph) * r, k.cc.y + k.h * u + std::sin (ph) * ry };
    }

    void addQuad (juce::Path& p, const KnobGeo& k, float ph0, float ph1, float u0, float u1, int m, float S, juce::Point<float> o)
    {
        auto tr = [&] (juce::Point<float> q) { return juce::Point<float> ((q.x + o.x) * S, (q.y + o.y) * S); };
        for (int i = 0; i <= m; ++i)
        {
            const auto q = tr (ringPt (k, u0, ph0 + (ph1 - ph0) * (float) i / (float) m));
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        for (int i = 0; i <= m; ++i) p.lineTo (tr (ringPt (k, u1, ph1 - (ph1 - ph0) * (float) i / (float) m)));
        p.closeSubPath();
    }

    juce::Image buildKnobBase (float R, int S)
    {
        const KnobGeo k (R);
        const int side = (int) std::ceil (R * 3.2f) * S;
        juce::Image img (juce::Image::ARGB, side, side, true);
        juce::Graphics g (img);
        const float Sf = (float) S;
        const juce::Point<float> o ((float) side / Sf * 0.5f, (float) side / Sf * 0.5f);   // origen (centro de la perilla) en unidades de diseno
        auto X = [&] (float x) { return (x + o.x) * Sf; };
        auto Y = [&] (float y) { return (y + o.y) * Sf; };
        auto ell = [&] (juce::Point<float> c, float rx, float ry)
        {
            juce::Path p; p.addEllipse (X (c.x - rx), Y (c.y - ry), rx * 2.0f * Sf, ry * 2.0f * Sf); return p;
        };

        // ---- sombras proyectadas
        {
            auto p = ell ({ k.cb.x, k.cb.y }, k.rb * 1.02f, k.ryb * 0.98f);
            juce::DropShadow (juce::Colours::black.withAlpha (0.90f), (int) (R * 0.40f * Sf), { (int) (R * 0.04f * Sf), (int) (R * 0.11f * Sf) }).drawForPath (g, p);
            juce::DropShadow (juce::Colours::black, (int) (R * 0.07f * Sf), { 0, (int) (R * 0.03f * Sf) }).drawForPath (g, ell ({ k.cb.x, k.cb.y }, k.rb, k.ryb * 0.99f));
        }

        // ---- faldon con facetas (de atras hacia adelante)
        juce::Random rng (11);
        float fj[kFlutes];
        for (auto& v : fj) v = (rng.nextFloat() - 0.5f) * 10.0f;
        constexpr int NC = 10, NB = 40;
        struct Col { int f, c; float key; };
        std::vector<Col> cols;
        for (int f = 0; f < kFlutes; ++f)
            for (int c = 0; c < NC; ++c)
                cols.push_back ({ f, c, std::sin ((((float) f + ((float) c + 0.5f) / (float) NC) * juce::MathConstants<float>::twoPi / (float) kFlutes)) });
        std::sort (cols.begin(), cols.end(), [] (const Col& a, const Col& b) { return a.key < b.key; });
        const float tp = juce::MathConstants<float>::twoPi;
        for (auto& cl : cols)
        {
            const float t0 = (float) cl.c / NC, t1 = (float) (cl.c + 1) / NC, tm = (t0 + t1) * 0.5f;
            const float ph0 = ((float) cl.f + t0) * tp / (float) kFlutes, ph1 = ((float) cl.f + t1) * tp / (float) kFlutes, mid = (ph0 + ph1) * 0.5f;
            for (int j = 0; j < NB; ++j)
            {
                const float u0 = (float) j / NB, u1 = (float) (j + 1) / NB, um = (u0 + u1) * 0.5f;
                const float fw = sstep (0.06f, 0.26f, um);
                const float tilt = kTilt * fw * std::sin (tp * tm);
                const float lam = std::cos (mid + tilt - kLight);
                const float base = kBase + kAmp * lam + fj[cl.f] * fw;
                const float groove = 1.0f - kGroove * fw * std::exp (-std::pow (std::min (tm, 1.0f - tm) / 0.13f, 2.0f));
                float prof = 1.14f - 0.30f * um + 0.15f * std::exp (-std::pow ((um - 0.10f) / 0.08f, 2.0f)) - 0.07f * std::exp (-std::pow ((um - 0.88f) / 0.12f, 2.0f));
                const float an = 0.5f + 0.5f * std::cos (2.0f * (mid - kLight));
                prof *= 1.0f + kAniso * (an - 0.5f) * 2.0f * (1.0f - 0.4f * um);
                const float spec = 1.0f + kSpec * fw * std::pow (std::max (0.0f, std::sin (tp * tm + 0.7f)), 2.0f) * std::max (0.0f, lam);
                const float v = juce::jlimit (30.0f, 244.0f, base * prof * groove * spec - 8.0f * std::max (0.0f, std::sin (mid)));
                juce::Path q;
                addQuad (q, k, ph0, ph1, u0, std::min (1.0f, u1 + 0.012f), 2, Sf, o);
                g.setColour (juce::Colour ((juce::uint8) v, (juce::uint8) v, (juce::uint8) std::min (255.0f, v + 1.0f)));
                g.fillPath (q);
            }
        }

        // ---- sombreado hacia la base (recortado al faldon) y contorno inferior
        {
            juce::Path clip;
            for (int i = 0; i < 2 * kFlutes; ++i)
                addQuad (clip, k, (float) i * tp * 0.5f / (float) kFlutes, (float) (i + 1) * tp * 0.5f / (float) kFlutes, 0.0f, 1.0f, 6, Sf, o);
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (juce::Rectangle<int> (0, 0, side, side));
            g.getInternalContext().clipToPath (clip, {});
            const float y0 = Y (k.cc.y + k.ryt * 0.6f), y1 = Y (k.cb.y + k.ryb);
            juce::ColourGradient cg (juce::Colours::transparentBlack, 0.0f, y0, juce::Colours::black.withAlpha (55.0f / 255.0f), 0.0f, y1, false);
            for (int i = 1; i < 12; ++i) { const float t = (float) i / 12.0f; cg.addColour (t, juce::Colours::black.withAlpha (std::pow (t, 1.8f) * 55.0f / 255.0f)); }
            g.setGradientFill (cg);
            g.fillRect (0.0f, y0, (float) side, y1 - y0);
        }
        {
            juce::Path edge;
            for (int a = 0; a <= 180; ++a)
            {
                const auto q = ringPt (k, 1.0f, juce::degreesToRadians ((float) a));
                if (a == 0) edge.startNewSubPath (X (q.x), Y (q.y)); else edge.lineTo (X (q.x), Y (q.y));
            }
            g.setColour (juce::Colours::black.withAlpha (0.47f));
            g.strokePath (edge, juce::PathStrokeType (1.3f * Sf));
        }

        // ---- aro biselado superior
        {
            constexpr int segs = 120;
            for (int s = 0; s < segs; ++s)
            {
                const float ph0 = (float) s * tp / segs, ph1 = (float) (s + 1) * tp / segs, mid = (ph0 + ph1) * 0.5f;
                const float lam = 0.5f + 0.5f * std::cos (mid - kLight);
                const float v = kRim + kRimAmp * lam;
                const float ci = k.cr * 1.012f;
                juce::Path q;
                q.startNewSubPath (X (k.cc.x + std::cos (ph0) * ci), Y (k.cc.y + std::sin (ph0) * ci));
                q.lineTo (X (k.cc.x + std::cos (ph1) * ci), Y (k.cc.y + std::sin (ph1) * ci));
                q.lineTo (X (k.cc.x + std::cos (ph1) * k.rt), Y (k.cc.y + std::sin (ph1) * k.ryt));
                q.lineTo (X (k.cc.x + std::cos (ph0) * k.rt), Y (k.cc.y + std::sin (ph0) * k.ryt));
                q.closeSubPath();
                const auto c8 = (juce::uint8) juce::jlimit (0.0f, 255.0f, v);
                g.setColour (juce::Colour (c8, c8, (juce::uint8) juce::jmin (255, c8 + 2)));
                g.fillPath (q);
            }
            g.setColour (juce::Colour (30, 30, 32).withAlpha (0.35f));
            g.strokePath (ell (k.cc, k.rt, k.ryt), juce::PathStrokeType (0.8f * Sf));
            g.setColour (juce::Colour (40, 40, 42));
            g.fillPath (ell (k.cc, k.cr, k.cr));
        }

        // ---- tapa negra mate plana
        {
            const float cr2 = k.cr * 0.975f;
            juce::ColourGradient cg (juce::Colour (51, 51, 53), 0.0f, Y (k.cc.y - cr2), juce::Colour (40, 40, 43), 0.0f, Y (k.cc.y + cr2), false);
            g.setGradientFill (cg);
            g.fillPath (ell (k.cc, cr2, cr2));
            g.setColour (juce::Colours::black.withAlpha (0.27f));
            g.strokePath (ell (k.cc, cr2, cr2), juce::PathStrokeType (0.7f * Sf));
        }

        // suavizado leve (bordes y facetas menos duros)
        juce::ImageConvolutionKernel blur (7);
        blur.createGaussianBlur (0.55f * Sf);
        const juce::Image src = img.createCopy();
        blur.applyToImage (img, src, img.getBounds());
        return img;
    }
}

void SslLookAndFeel::paintKnob (juce::Graphics& g, juce::Point<float> c, float R, float proportion)
{
    constexpr int S = 3;
    static std::map<int, juce::Image> cache;
    const int key = (int) std::lround (R * 4.0f);
    auto it = cache.find (key);
    if (it == cache.end()) it = cache.emplace (key, buildKnobBase (R, S)).first;
    const auto& img = it->second;

    const float sideUnits = (float) img.getWidth() / (float) S;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (img, juce::Rectangle<float> (c.x - sideUnits * 0.5f, c.y - sideUnits * 0.5f, sideUnits, sideUnits));

    // indicador: barra gris clara plana con muesca negra en la punta
    const KnobGeo k (R);
    const juce::Point<float> cc (c.x + k.cc.x, c.y + k.cc.y);
    const float a = startAngle + proportion * (endAngle - startAngle);
    const float cr2 = k.cr * 0.975f, pw = k.cr * 0.105f;
    const auto xf = juce::AffineTransform::rotation (a, cc.x, cc.y);
    juce::Path bar;
    bar.addRectangle (cc.x - pw * 0.5f, cc.y - cr2 * 0.985f, pw, cr2 * 0.985f);
    g.setColour (juce::Colour (206, 206, 208));
    g.fillPath (bar, xf);
    juce::Path notch;
    notch.addRectangle (cc.x - pw * 0.3f, cc.y - cr2 * 1.03f, pw * 0.6f, cr2 * 0.045f);
    g.setColour (juce::Colour (8, 8, 9));
    g.fillPath (notch, xf);
}

void SslLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, float, float, juce::Slider& s)
{
    const float size = (float) juce::jmin (width, height);
    const juce::Point<float> c ((float) x + (float) width * 0.5f, (float) y + (float) height * 0.5f);
    const float R = (float) s.getProperties().getWithDefault ("knobR", size * 0.5f);
    paintKnob (g, c, R, sliderPos);
}

//==============================================================================
void SslButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    const bool on = getToggleState();

    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 6, { 0, 2 }).drawForRectangle (g, b.toNearestInt());

    juce::Colour top, bottom;
    if (glow && on) { top = juce::Colour (0xfffdc88f); bottom = juce::Colour (0xffe98a38); }
    else if (on)    { top = juce::Colour (0xff8d9097); bottom = juce::Colour (0xffb6b9c0); }
    else            { top = juce::Colour (0xffc7cad1); bottom = juce::Colour (0xff80838a); }
    if (over && !on) { top = top.brighter (0.08f); bottom = bottom.brighter (0.08f); }

    g.setGradientFill (juce::ColourGradient (top, b.getX(), b.getY(), bottom, b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 3.0f);
    g.setColour (juce::Colour (0xff0d0e10));
    g.drawRoundedRectangle (b, 3.0f, 1.3f);

    if (glow && on)
    {
        g.setColour (juce::Colour (0xffff9a3a).withAlpha (0.25f));
        g.drawRoundedRectangle (b.expanded (2.0f), 5.0f, 3.0f);
    }

    auto textArea = b;
    if (! glow)
    {
        const auto ledC = juce::Point<float> (b.getX() + 12.0f, b.getCentreY());
        if (on)
        {
            g.setColour (ledColour.withAlpha (0.3f));
            g.fillEllipse (ledC.x - 6.0f, ledC.y - 6.0f, 12.0f, 12.0f);
        }
        g.setColour (on ? ledColour : juce::Colour (0xff2c2e33));
        g.fillEllipse (ledC.x - 3.5f, ledC.y - 3.5f, 7.0f, 7.0f);
        textArea = textArea.withTrimmedLeft (16.0f);
    }
    g.setColour (juce::Colour (0xff15171b));
    g.setFont (numberFont (16.0f).withExtraKerningFactor (0.04f));
    g.drawText (getButtonText(), textArea, juce::Justification::centred, false);
}

//==============================================================================
DarkVcaAudioProcessorEditor::DarkVcaAudioProcessorEditor (DarkVcaAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      thresholdAttachment (p.apvts, "threshold", thresholdKnob),
      attackAttachment (p.apvts, "attack", attackKnob),
      makeupAttachment (p.apvts, "makeup", makeupKnob),
      releaseAttachment (*p.apvts.getParameter ("release"),
                         [this] (float v)
                         {
                             const bool autoOn = v > 0.5f;
                             btn100.setToggleState (! autoOn, juce::dontSendNotification);
                             btnAuto.setToggleState (autoOn, juce::dontSendNotification);
                         }),
      bypassAttachment (*p.apvts.getParameter ("bypass"),
                        [this] (float v)
                        {
                            btnIn.setToggleState (v < 0.5f, juce::dontSendNotification);
                        })
{
    auto setupKnob = [this] (juce::Slider& s, double resetValue)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (SslLookAndFeel::startAngle, SslLookAndFeel::endAngle, true);
        s.setDoubleClickReturnValue (true, resetValue);
        s.setLookAndFeel (&laf);
        s.setPopupDisplayEnabled (true, true, this);
        // maximo 3 digitos: -10, 0.3, 12.5 (nunca -10.0000000435)
        s.textFromValueFunction = [] (double v)
        {
            const double a = std::abs (v);
            const int dec = a >= 100.0 ? 0 : (a >= 10.0 ? 1 : 2);
            auto t = juce::String (v, dec);
            if (t.containsChar ('.')) t = t.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            return t == "-0" ? juce::String ("0") : t;
        };
        s.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        addAndMakeVisible (s);
    };
    setupKnob (thresholdKnob, -10.0);
    thresholdKnob.getProperties().set ("knobR", 82.0f);
    setupKnob (attackKnob, 3.0);
    attackKnob.getProperties().set ("knobR", 50.0f);
    setupKnob (makeupKnob, 0.0);
    makeupKnob.getProperties().set ("knobR", 50.0f);

    btn100.setRadioGroupId (1);
    btnAuto.setRadioGroupId (1);
    btn100.onClick  = [this] { releaseAttachment.setValueAsCompleteGesture (0.0f); };
    btnAuto.onClick = [this] { releaseAttachment.setValueAsCompleteGesture (1.0f); };
    btnIn.onClick   = [this] { bypassAttachment.setValueAsCompleteGesture (btnIn.getToggleState() ? 0.0f : 1.0f); };
    addAndMakeVisible (btn100);
    addAndMakeVisible (btnAuto);
    addAndMakeVisible (btnIn);

    releaseAttachment.sendInitialUpdate();
    bypassAttachment.sendInitialUpdate();

    buildTexture();
    setSize (kW, kH);
    startTimerHz (30);
}

DarkVcaAudioProcessorEditor::~DarkVcaAudioProcessorEditor()
{
    thresholdKnob.setLookAndFeel (nullptr);
    attackKnob.setLookAndFeel (nullptr);
    makeupKnob.setLookAndFeel (nullptr);
}

void DarkVcaAudioProcessorEditor::buildTexture()
{
    const int w = kW, h = kH;
    texture = juce::Image (juce::Image::ARGB, w, h, false);
    juce::Random rng (4000);

    // Frontal negro con cepillado horizontal (igual que Bluey)
    float rowOffset = 0.0f;
    for (int y = 0; y < h; ++y)
    {
        rowOffset = rowOffset * 0.6f + (rng.nextFloat() - 0.5f) * 5.0f;
        const float vignette = 1.0f - 0.25f * std::abs ((float) y / (float) h - 0.5f);
        for (int x = 0; x < w; ++x)
        {
            const float n = (rng.nextFloat() - 0.5f) * 5.0f;
            const int v = juce::jlimit (0, 255, (int) ((24.0f + rowOffset + n) * vignette));
            texture.setPixelAt (x, y, juce::Colour ((juce::uint8) v, (juce::uint8) v, (juce::uint8) (v + 1), (juce::uint8) 255));
        }
    }

    juce::Graphics g (texture);
    for (int i = 0; i < 180; ++i) // vetas del cepillado
    {
        const float x = rng.nextFloat() * (float) w, y = rng.nextFloat() * (float) h;
        const float len = 80.0f + rng.nextFloat() * 320.0f;
        g.setColour (juce::Colours::white.withAlpha (0.015f + rng.nextFloat() * 0.035f));
        g.drawLine (x, y, x + len, y + (rng.nextFloat() - 0.5f) * 1.5f, 0.8f);
    }
}

void DarkVcaAudioProcessorEditor::resized()
{
    thrC = { 390.0f, 290.0f };
    atkC = { 140.0f, 290.0f };
    mkC  = { 640.0f, 290.0f };
    ladderBox = { 300.0f, 46.0f, 268.0f, 72.0f };

    thresholdKnob.setBounds (juce::Rectangle<float> (0, 0, 262, 262).withCentre (thrC).toNearestInt());
    attackKnob.setBounds (juce::Rectangle<float> (0, 0, 160, 160).withCentre (atkC).toNearestInt());
    makeupKnob.setBounds (juce::Rectangle<float> (0, 0, 160, 160).withCentre (mkC).toNearestInt());

    btn100.setBounds (302, 458, 84, 32);
    btnAuto.setBounds (394, 458, 84, 32);
    btnIn.setBounds (kW - 150, 28, 96, 36);
}

void DarkVcaAudioProcessorEditor::timerCallback()
{
    const float target = processor.gainReductionDb.load();
    grSmoothed += (target > grSmoothed ? 0.6f : 0.15f) * (target - grSmoothed);
    repaint (ladderBox.expanded (130.0f, 8.0f).toNearestInt());
}

void DarkVcaAudioProcessorEditor::drawScale (juce::Graphics& g, juce::Point<float> c, float dotR, float labelR,
                                             const juce::StringArray& labels, float fontSize)
{
    const int n = labels.size();
    g.setFont (numberFont (fontSize));
    for (int i = 0; i < n; ++i)
    {
        const float prop = n > 1 ? (float) i / (float) (n - 1) : 0.0f;
        const float a = SslLookAndFeel::startAngle + prop * (SslLookAndFeel::endAngle - SslLookAndFeel::startAngle);
        const auto dp = polar (c, a, dotR);
        g.setColour (dot);
        g.fillEllipse (dp.x - 2.4f, dp.y - 2.4f, 4.8f, 4.8f);

        g.setColour (number);
        g.drawText (labels[i], juce::Rectangle<float> (44.0f, fontSize + 8.0f).withCentre (polar (c, a, labelR)),
                    juce::Justification::centred, false);
    }
}

void DarkVcaAudioProcessorEditor::drawKnobTitle (juce::Graphics& g, float cx, float y,
                                                 const juce::String& name, const juce::String& unit)
{
    g.setColour (title);
    g.setFont (titleFont (14.0f).withExtraKerningFactor (0.1f));
    g.drawText (name, juce::Rectangle<float> (200.0f, 22.0f).withCentre ({ cx, y }), juce::Justification::centred, false);
    if (unit.isNotEmpty())
    {
        g.setColour (grey);
        g.setFont (labelFont (13.0f).withExtraKerningFactor (0.1f));
        g.drawText (unit, juce::Rectangle<float> (80.0f, 16.0f).withCentre ({ cx, y + 17.0f }), juce::Justification::centred, false);
    }
}

void DarkVcaAudioProcessorEditor::drawScrew (juce::Graphics& g, juce::Point<float> c)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6d72), c.x - 3.0f, c.y - 3.0f,
                                             juce::Colour (0xff1c1d20), c.x + 8.0f, c.y + 8.0f, false));
    g.fillEllipse (c.x - 8.0f, c.y - 8.0f, 16.0f, 16.0f);
    g.setColour (juce::Colour (0xff0b0b0c));
    g.drawLine (c.x - 5.0f, c.y + 2.0f, c.x + 5.0f, c.y - 2.0f, 2.0f);
}

void DarkVcaAudioProcessorEditor::drawLadder (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff070708));
    g.fillRoundedRectangle (ladderBox, 5.0f);
    g.setColour (juce::Colour (0xff34373c));
    g.drawRoundedRectangle (ladderBox.reduced (0.5f), 5.0f, 1.2f);

    struct Row { int db; juce::uint32 colour; };
    const Row rows[] = { { 1, 0xffffe45a }, { 3, 0xffffd23a }, { 6, 0xffffb02e }, { 10, 0xffff9a2e }, { 14, 0xffff3a3a }, { 20, 0xffd62020 } };
    const bool active = btnIn.getToggleState();

    for (int i = 0; i < 6; ++i)
    {
        const float cx = ladderBox.getX() + 24.0f + 44.0f * (float) i;
        const float ly = ladderBox.getY() + 26.0f;

        // LED de reducción
        const bool lit = grSmoothed >= (float) rows[i].db - 0.5f;
        const auto col = juce::Colour (rows[i].colour);
        if (lit)
        {
            g.setColour (col.withAlpha (0.3f));
            g.fillEllipse (cx - 11.0f, ly - 11.0f, 22.0f, 22.0f);
        }
        g.setColour (lit ? col : juce::Colour (0xff3b1a1e));
        g.fillEllipse (cx - 7.0f, ly - 7.0f, 14.0f, 14.0f);

        // Número
        g.setColour (number);
        g.setFont (numberFont (14.0f));
        g.drawText (juce::String (rows[i].db), juce::Rectangle<float> (40.0f, 16.0f).withCentre ({ cx, ladderBox.getBottom() - 15.0f }),
                    juce::Justification::centred, false);
    }

    // LED verde: plugin activo (a la izquierda de la caja)
    const float gx = ladderBox.getX() - 24.0f, gy = ladderBox.getCentreY();
    g.setColour (active ? juce::Colour (0xff3ddc6a).withAlpha (0.28f) : juce::Colours::transparentBlack);
    g.fillEllipse (gx - 10.0f, gy - 10.0f, 20.0f, 20.0f);
    g.setColour (active ? juce::Colour (0xff3ddc6a) : juce::Colour (0xff10301b));
    g.fillEllipse (gx - 6.5f, gy - 6.5f, 13.0f, 13.0f);

    // Lectura digital
    g.setColour (grSmoothed > 0.05f ? amber : juce::Colour (0xff7a6038));
    g.setFont (numberFont (22.0f));
    g.drawText (juce::String (grSmoothed, 1) + " dB",
                juce::Rectangle<float> (ladderBox.getRight() + 12.0f, ladderBox.getY(), 100.0f, ladderBox.getHeight()),
                juce::Justification::centredLeft, false);
}

void DarkVcaAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();

    g.drawImageAt (texture, 0, 0);

    // Bisel del frontal y tornillos
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (8.0f, 8.0f, w - 16.0f, h - 16.0f, 6.0f, 1.2f);
    drawScrew (g, { 24.0f, 24.0f });
    drawScrew (g, { w - 24.0f, 24.0f });
    drawScrew (g, { 24.0f, h - 24.0f });
    drawScrew (g, { w - 24.0f, h - 24.0f });

    // Título grabado
    g.setFont (titleFont (26.0f).withExtraKerningFactor (0.08f));
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawText ("DARK VCA", 51, 29, 300, 36, juce::Justification::centredLeft);
    g.setColour (title);
    g.drawText ("DARK VCA", 50, 28, 300, 36, juce::Justification::centredLeft);
    g.setColour (grey);
    g.setFont (labelFont (12.0f).withExtraKerningFactor (0.2f));
    g.drawText ("VCA BUS COMPRESSOR", 52, 66, 300, 16, juce::Justification::centredLeft);

    drawLadder (g);

    // Perillas y escalas
    drawScale (g, thrC, 100.0f, 120.0f, { "+10", "0", "-10", "-20", "-30" }, 17.0f);
    drawScale (g, atkC, 66.0f, 83.0f, { "0.1", "0.3", "1", "3", "10", "30" }, 15.0f);
    drawScale (g, mkC,  66.0f, 83.0f, { "0", "3", "6", "9", "12", "15" }, 15.0f);

    drawKnobTitle (g, thrC.x, 402.0f, "THRESHOLD", "dB");
    drawKnobTitle (g, atkC.x, 402.0f, "ATTACK", "ms");
    drawKnobTitle (g, mkC.x,  402.0f, "MAKEUP", "dB");

    g.setColour (title);
    g.setFont (titleFont (12.0f).withExtraKerningFactor (0.12f));
    g.drawText ("RELEASE", juce::Rectangle<float> (302.0f, 434.0f, 176.0f, 18.0f), juce::Justification::centred, false);

    g.setColour (juce::Colour (0xff6c7078));
    g.setFont (labelFont (11.0f).withExtraKerningFactor (0.25f));
    g.drawText ("DARK SHAPE STUDIOS", juce::Rectangle<float> (50.0f, h - 36.0f, 260.0f, 16.0f),
                juce::Justification::centredLeft, false);
}
