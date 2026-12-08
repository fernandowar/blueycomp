#include "PluginEditor.h"
#include "DarkBigSixFonts.h"

using namespace D4kColours;

namespace
{
    constexpr int kW = 1500, kH = 1400;
    constexpr float K = 1.5f;

    juce::Typeface::Ptr loadTypeface (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    juce::Font titleFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (BigSixFontData::Michroma_ttf, BigSixFontData::Michroma_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }
    juce::Font logoFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (BigSixFontData::TomorrowSemiBold_ttf, BigSixFontData::TomorrowSemiBold_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }
    juce::Font sectionFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (BigSixFontData::BarlowSemiBold_ttf, BigSixFontData::BarlowSemiBold_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }
    juce::Font headFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (BigSixFontData::LiberationSansRegular_ttf, BigSixFontData::LiberationSansRegular_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }
    juce::Font numberFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (BigSixFontData::LiberationSansBold_ttf, BigSixFontData::LiberationSansBold_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }
    juce::Font labelFont (float size)
    {
        static juce::Typeface::Ptr tf = loadTypeface (BigSixFontData::LiberationSansRegular_ttf, BigSixFontData::LiberationSansRegular_ttfSize);
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    }
    juce::Point<float> polar (juce::Point<float> c, float angle, float r)
    {
        return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r };
    }
    const juce::Colour kCenterLight { 0xffb9bbc0 };
}

//==============================================================================
void D4kLookAndFeel::paintKnob (juce::Graphics& g, juce::Point<float> c, float R, float proportion, juce::Colour capCol)
{
    // Cilindro visto desde arriba/adelante: tapa mate de color con aro plateado,
    // cuerpo de aluminio estriado debajo, base negra. Indicador blanco grueso y plano.
    const float angle = startAngle + proportion * (endAngle - startAngle);
    const bool coloured = capCol != silver && capCol != white;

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

void D4kLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, float, float, juce::Slider& s)
{
    const float size = (float) juce::jmin (width, height);
    const juce::Point<float> c ((float) x + (float) width * 0.5f, (float) y + (float) height * 0.5f);
    const auto cap = juce::Colour ((juce::uint32) (int) s.getProperties().getWithDefault ("cap", (int) silver.getARGB()));
    paintKnob (g, c, size * 0.5f, sliderPos, cap);
}

void D4kLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    if (s.isHorizontal())
    {
        const float cy = (float) y + (float) height * 0.5f;
        const float x0 = (float) x + 6.0f, x1 = (float) (x + width) - 6.0f;
        const juce::Rectangle<float> slot (x0 - 4.0f, cy - 2.5f, x1 - x0 + 8.0f, 5.0f);
        g.setColour (juce::Colour (0xff050506)); g.fillRoundedRectangle (slot.expanded (1.5f, 1.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff000000), 0.0f, slot.getY(), juce::Colour (0xff2a2c31), 0.0f, slot.getBottom(), false));
        g.fillRoundedRectangle (slot, 2.0f);
        const float w = 11.0f, hh = 5.5f;
        const juce::Rectangle<float> capR (sliderPos - w * 0.5f, cy - hh, w, hh * 2.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 3, { 0, 2 }).drawForRectangle (g, capR.toNearestInt());
        g.setColour (juce::Colour (0xff0b0c0e)); g.fillRoundedRectangle (capR.expanded (1.0f), 3.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff80838a), 0.0f, capR.getY(), juce::Colour (0xff1b1c20), 0.0f, capR.getBottom(), false));
        g.fillRoundedRectangle (capR, 3.0f);
        const auto face = capR.reduced (1.2f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4d54), 0.0f, face.getY(), juce::Colour (0xff22242a), 0.0f, face.getBottom(), false));
        g.fillRoundedRectangle (face, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.42f), 2.0f);
        g.setColour (juce::Colour (0xfff4f4f6));
        g.fillRoundedRectangle (sliderPos - 0.6f, face.getY() + 1.5f, 1.2f, face.getHeight() - 3.0f, 0.6f);
        return;
    }
    const float cx = (float) x + (float) width * 0.5f;
    const float top = (float) y + (float) faderThumbHalf, bottom = (float) (y + height - faderThumbHalf);

    // ranura
    const juce::Rectangle<float> slot (cx - 3.4f, top - 8.0f, 6.8f, bottom - top + 16.0f);
    g.setColour (juce::Colour (0xff050506));
    g.fillRoundedRectangle (slot.expanded (2.0f, 1.0f), 3.5f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff000000), slot.getX(), 0.0f, juce::Colour (0xff2a2c31), slot.getRight(), 0.0f, false));
    g.fillRoundedRectangle (slot, 3.0f);

    // tapa copiada de la referencia (Waves SSL): bloque blanco rectangular, 45:91 de proporcion, con estrias suaves,
    // una linea negra fina al centro y un labio gris inferior
    const float hh = (float) faderThumbHalf;                 // media altura (72 px de alto)
    const float cw = 36.0f, ch = hh * 2.0f;
    const juce::Rectangle<float> capR (cx - cw * 0.5f, sliderPos - hh, cw, ch);
    juce::Path rr; rr.addRoundedRectangle (capR, 4.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.42f), 10, { 0, 4 }).drawForPath (g, rr);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (rr);
        const float y0 = capR.getY();
        auto Y = [&] (float f) { return y0 + ch * f; };
        // cuerpo blanco
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffffff), 0.0f, Y (0.0f), juce::Colour (0xffe6e7e9), 0.0f, Y (0.19f), false));
        g.fillRect (capR.getX(), Y (0.0f), cw, Y (0.19f) - Y (0.0f));
        static const float cuts[] = { 0.19f, 0.285f, 0.375f, 0.505f, 0.588f, 0.67f, 0.76f, 0.888f };
        for (int i = 0; i < 7; ++i)
        {
            const float ya = Y (cuts[i]), yb = (i == 6 ? Y (cuts[7]) : Y (cuts[i + 1]));
            const bool center = (i == 2);
            const float yTop = ya + 1.6f, yBot = center ? Y (0.488f) : yb;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffdfdfd), 0.0f, yTop, juce::Colour (0xffeaebed), 0.0f, yBot, false));
            g.fillRect (capR.getX(), yTop, cw, yBot - yTop);
        }
        // surcos: linea gris suave + brillo
        for (float f : { 0.19f, 0.285f, 0.375f, 0.588f, 0.67f, 0.76f })
        {
            g.setColour (juce::Colour (0xffb4b6ba).withAlpha (0.95f)); g.fillRect (capR.getX(), Y (f), cw, 1.5f);
            g.setColour (juce::Colours::white.withAlpha (0.9f));        g.fillRect (capR.getX(), Y (f) + 1.5f, cw, 1.0f);
        }
        // linea negra central
        g.setColour (juce::Colour (0xff0d0d0f)); g.fillRect (capR.getX(), Y (0.488f), cw, 2.0f);
        g.setColour (juce::Colour (0xff9a9ca0)); g.fillRect (capR.getX(), Y (0.488f) + 2.0f, cw, 1.0f);
        // labio inferior gris
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffadaeb1), 0.0f, Y (0.888f), juce::Colour (0xff8d8e91), 0.0f, capR.getBottom(), false));
        g.fillRect (capR.getX(), Y (0.888f), cw, capR.getBottom() - Y (0.888f));
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillRect (capR.getX(), Y (0.888f), cw, 1.0f);
        // bordes laterales suaves
        g.setColour (juce::Colour (0xff9fa1a5).withAlpha (0.6f));
        g.fillRect (capR.getX(), y0, 1.0f, ch); g.fillRect (capR.getRight() - 1.0f, y0, 1.0f, ch);
    }
    g.setColour (juce::Colour (0xff8d8f93).withAlpha (0.7f));
    g.strokePath (rr, juce::PathStrokeType (0.8f));
}

//==============================================================================
void D4kButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    // estilo "cristal": vidrio oscuro retroiluminado, el texto brilla ambar al prenderse
    // (tambien lo usa el boton de ataque FAST/MED/SLOW, que siempre se ve en reposo)
    const bool isCycle = (bool) getProperties().getWithDefault ("ssl", false);
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    const bool on = getToggleState() && ! isCycle;

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff08090b), b.getX(), b.getY(), juce::Colour (0xff1e1f23), b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (juce::Colour (down ? 0xff5a5d66 : over ? 0xff52555d : 0xff464850));
    g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (b.reduced (3.0f), 3.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine ((int) (b.getY() + 1.0f), b.getX() + 6.0f, b.getRight() - 6.0f);

    if (on)
        for (int i = 0; i < 5; ++i)   // resplandor interior ambar
        {
            g.setColour (juce::Colour (0xffff8c1e).withAlpha (0.045f));
            g.fillRoundedRectangle (b.reduced (8.0f - (float) i * 1.6f, 5.0f - (float) i * 0.8f), 5.0f);
        }

    const float size = (float) (double) getProperties().getWithDefault ("fs", b.getHeight() >= 26.0f ? 15.0 : 13.5);
    g.setFont (sectionFont (size));
    const auto text = getButtonText();
    if (on)
    {
        g.setColour (juce::Colour (0xffff8214).withAlpha (0.16f));
        for (float dx : { -2.0f, -1.0f, 0.0f, 1.0f, 2.0f })
            for (float dy : { -2.0f, -1.0f, 0.0f, 1.0f, 2.0f })
                g.drawText (text, b.translated (dx, dy), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffffb046));
    }
    else
        g.setColour (juce::Colour (isCycle ? 0xffa4a7ae : 0xff5c5e64));
    g.drawText (text, b, juce::Justification::centred, false);
}

//==============================================================================
namespace Lay
{
    constexpr int stripX0 = 14, micW = 140, stW = 120, masterX = 14 + 4 * 140 + 4 * 120, masterW = 276, mainX = masterX + masterW, mainW = 156;
    constexpr int topH = 140, faderY = 950, faderH = 330, btnY = 1290, nameY = 1338, barY = 1372;
    inline int stripXOf (int c) { return c < 4 ? stripX0 + c * micW : stripX0 + 4 * micW + (c - 4) * stW; }
    inline int stripWOf (int c) { return c < 4 ? micW : stW; }
}

void BigSixAudioProcessorEditor::addKnob (const juce::String& id, const juce::String& title, const juce::String& unit, juce::Colour cap, double reset,
                                          std::vector<std::pair<double, juce::String>> marks, float cx, float cy, float R)
{
    auto k = std::make_unique<Knob>();
    k->title = title; k->unit = unit; k->marks = std::move (marks);
    auto& s = k->slider;
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (D4kLookAndFeel::startAngle, D4kLookAndFeel::endAngle, true);
    s.setDoubleClickReturnValue (true, reset);
    s.getProperties().set ("cap", (int) cap.getARGB());
    s.setLookAndFeel (&laf);
    s.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (s);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, s);
    s.setName (id);
    s.setBounds (juce::Rectangle<float> (R * 2.0f, R * 2.0f).withCentre ({ cx, cy }).toNearestInt());
    k->scaleR = R * 1.22f; k->labelR = R * 1.58f; k->fontSize = R >= 20.0f ? 10.0f : 8.5f;
    knobs.push_back (std::move (k));
}

D4kButton& BigSixAudioProcessorEditor::addToggle (const juce::String& id, const juce::String& text, int x, int y, int w, int h, float fontSize)
{
    auto t = std::make_unique<Toggle>();
    t->button = std::make_unique<D4kButton> (text, juce::Colours::transparentBlack, true);
    auto* b = t->button.get();
    auto* param = processor.apvts.getParameter (id);
    t->att = std::make_unique<juce::ParameterAttachment> (*param, [b] (float v) { b->setToggleState (v > 0.5f, juce::dontSendNotification); });
    auto* att = t->att.get();
    b->onClick = [b, att] { att->setValueAsCompleteGesture (b->getToggleState() ? 1.0f : 0.0f); };
    b->setName (id);
    b->setBounds (x, y, w, h);
    if (fontSize > 0.0f) b->getProperties().set ("fs", (double) fontSize);
    addAndMakeVisible (*b);
    att->sendInitialUpdate();
    toggles.push_back (std::move (t));
    return *b;
}

void BigSixAudioProcessorEditor::addRadio (int value, const juce::String& text, int x, int y, int w, int h)
{
    auto t = std::make_unique<Toggle>();
    t->button = std::make_unique<D4kButton> (text, juce::Colours::transparentBlack, true);
    auto* b = t->button.get();
    b->setClickingTogglesState (false);
    b->setBounds (x, y, w, h);
    b->getProperties().set ("fs", 10.5);
    b->onClick = [this, value]
    {
        auto* p = processor.apvts.getParameter ("mon_src");
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) value)); p->endChangeGesture();
    };
    addAndMakeVisible (*b);
    radioButtons.push_back (b);
    radios.push_back ({ text, value });
    toggles.push_back (std::move (t));
}

void BigSixAudioProcessorEditor::addFader (const juce::String& id, int x, int y, int w, int h)
{
    auto f = std::make_unique<FaderCtl>();
    auto& s = f->slider;
    s.setSliderStyle (juce::Slider::LinearVertical);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setDoubleClickReturnValue (true, 0.0);
    s.setLookAndFeel (&laf);
    s.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (s);
    f->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, s);
    s.setBounds (x, y, w, h);
    faders.push_back (std::move (f));
}

void BigSixAudioProcessorEditor::layoutStrip (int c, int x, int w)
{
    using namespace Lay;
    using M = std::vector<std::pair<double, juce::String>>;
    const bool mic = c < 4;
    const juce::String p = "c" + juce::String (c + 1) + "_";
    const M eqMarks { { -15, "-15" }, { -10, "" }, { -5, "" }, { 0, "0" }, { 5, "" }, { 10, "" }, { 15, "+15" } };
    const M panMarks { { -1, "L" }, { 0, "C" }, { 1, "R" } };
    const M cueMarks { { -80, juce::String::fromUTF8 ("\xe2\x88\x9e") }, { -40, "" }, { -20, "" }, { 0, "0" } };
    const juce::Colour pink (0xffe0509a), orange (0xfff08a2e);

    // fila A: fase / HPF / ganancia (mic) o MONO / TRIM (estereo)
    if (mic)
    {
        addToggle (p + "phase", juce::String::fromUTF8 ("\xc3\x98"), x + 8, 160, 34, 28, 13.0f);
        addToggle (p + "hpf", "HPF", x + 8, 196, 34, 26, 10.0f);
        addKnob (p + "gain", "GAIN", "dB", juce::Colour (0xffd8343f), 0.0, { { -20, "-20" }, { 0, "0" }, { 20, "+20" } }, (float) x + 96, 205, 17.0f);
    }
    else
    {
        addToggle (p + "mono", "MONO", x + 8, 178, 44, 28, 11.0f);
        addKnob (p + "gain", "TRIM", "dB", juce::Colour (0xffd8343f), 0.0, { { -10, "-10" }, { 0, "0" }, { 20, "+20" } }, (float) x + 84, 205, 17.0f);
    }
    // filas B y C: ST CUE 1 / 2
    for (int q = 1; q <= 2; ++q)
    {
        const int y = q == 1 ? 305 : 435;
        const juce::String k = p + "q" + juce::String (q);
        if (mic)
        {
            addKnob (k + "pan", "PAN", "", juce::Colour (0xff3f7fd0), 0.0, panMarks, (float) x + 30, (float) y, 14.0f);
            addToggle (k + "post", "POST", x + 58, y - 24, 38, 22, 9.5f);
            addToggle (k + "on", "ON", x + 58, y + 2, 38, 22, 10.0f);
            addKnob (k + "lvl", "", "", white, -80.0, cueMarks, (float) x + 118, (float) y, 14.0f);
        }
        else
        {
            addToggle (k + "post", "POST", x + 8, y - 24, 38, 22, 9.5f);
            addToggle (k + "on", "ON", x + 8, y + 2, 38, 22, 10.0f);
            addKnob (k + "lvl", "", "", white, -80.0, cueMarks, (float) x + 88, (float) y, 15.0f);
        }
    }
    // fila D: EQ
    if (mic)
    {
        addKnob (p + "hfg", "", "", pink, 0.0, eqMarks, (float) x + 40, 590, 16.0f);
        addToggle (p + "hfbell", "BELL", x + 84, 576, 44, 24, 10.0f);
        addKnob (p + "mfg", "", "", orange, 0.0, eqMarks, (float) x + 40, 690, 16.0f);
        addToggle (p + "eqin", "IN", x + 84, 676, 44, 24, 10.5f);
        addKnob (p + "lfg", "", "", brown, 0.0, eqMarks, (float) x + 40, 790, 16.0f);
        addToggle (p + "lf200", "200", x + 84, 764, 44, 22, 10.0f);
        addToggle (p + "lfbell", "BELL", x + 84, 790, 44, 22, 10.0f);
    }
    else
    {
        addKnob (p + "hfg", "", "", pink, 0.0, eqMarks, (float) x + 44, 590, 16.0f);
        addKnob (p + "mfg", "", "", orange, 0.0, eqMarks, (float) x + 44, 690, 16.0f);
        addToggle (p + "eqin", "IN", x + 76, 676, 38, 24, 10.5f);
        addKnob (p + "lfg", "", "", brown, 0.0, eqMarks, (float) x + 44, 790, 16.0f);
    }
    // fila E: pan / compresor (mic) o balance (estereo)
    if (mic)
    {
        addKnob (p + "pan", "PAN", "", juce::Colour (0xff3f7fd0), 0.0, panMarks, (float) x + 30, 862, 14.0f);
        addKnob (p + "thr", "THRESHOLD", "", juce::Colour (0xff2faa7c), 20.0, { { 20, "+20" }, { 0, "0" }, { -20, "-20" } }, (float) x + 106, 862, 15.0f);
        addToggle (p + "fast", "FAST", x + 8, 904, 44, 22, 9.5f);
        addToggle (p + "cin", "IN", x + 56, 904, 28, 22, 10.0f);
    }
    else
        addKnob (p + "bal", "BALANCE", "", juce::Colour (0xff3f7fd0), 0.0, panMarks, (float) x + 60, 862, 15.0f);

    // fader y botones
    addFader (p + "lvl", x + (mic ? 26 : 16), faderY, 80, faderH);
    const int bw = mic ? 38 : 34, gap = 3, bx = x + 6;
    addToggle (p + "bb", "B", bx, btnY, bw - 6, 30, 11.0f);
    addToggle (p + "mute", "MUTE", bx + bw - 3 + gap, btnY, bw + 6, 30, 10.0f);
    addToggle (p + "pfl", "PFL", bx + 2 * (bw - 3 + gap) + 9, btnY, bw - 2, 30, 10.0f);
    (void) w;
}

BigSixAudioProcessorEditor::BigSixAudioProcessorEditor (BigSixAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    using M = std::vector<std::pair<double, juce::String>>;
    using namespace Lay;
    const juce::String inf = juce::String::fromUTF8 ("\xe2\x88\x9e");
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c) layoutStrip (c, stripXOf (c), stripWOf (c));

    // ---- master: compresor de bus tipo G ----
    const int mx = masterX;
    addKnob ("g_thr", "THRESHOLD", "dB", juce::Colour (0xff2faa7c), 20.0, { { 20, "+20" }, { 10, "" }, { 0, "0" }, { -10, "" }, { -20, "-20" } }, (float) mx + 70, 235, 22.0f);
    addToggle ("g_auto", "AUTO RELEASE", mx + 150, 168, 110, 24, 10.5f);
    addKnob ("g_make", "MAKE UP", "dB", juce::Colour (0xff2faa7c), 0.0, { { 0, "0" }, { 10, "" }, { 20, "+20" } }, (float) mx + 206, 285, 20.0f);
    addToggle ("g_in", "IN", mx + 20, 330, 52, 28, 11.0f);
    // ST CUE masters
    addKnob ("q1_master", "ST CUE 1 MASTER", "", white, 0.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 10, "+10" } }, (float) mx + 70, 520, 19.0f);
    addKnob ("q2_master", "ST CUE 2 MASTER", "", white, 0.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 10, "+10" } }, (float) mx + 206, 520, 19.0f);
    // phones
    addToggle ("ph1_c1", "CUE 1", mx + 14, 668, 52, 22, 9.5f);
    addToggle ("ph1_c2", "CUE 2", mx + 14, 696, 52, 22, 9.5f);
    addKnob ("ph1_lvl", "PHONES 1", "", juce::Colour (0xff3f7fd0), -80.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 10, "+10" } }, (float) mx + 108, 695, 17.0f);
    addToggle ("ph2_c1", "CUE 1", mx + 150, 668, 52, 22, 9.5f);
    addToggle ("ph2_c2", "CUE 2", mx + 150, 696, 52, 22, 9.5f);
    addKnob ("ph2_lvl", "PHONES 2", "", juce::Colour (0xff3f7fd0), -80.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 10, "+10" } }, (float) mx + 244, 695, 17.0f);
    // EXT
    addKnob ("ext1_lvl", "EXT 1 LEVEL", "", white, 0.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 20, "+20" } }, (float) mx + 70, 840, 17.0f);
    addKnob ("ext2_lvl", "EXT 2 LEVEL", "", white, 0.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 20, "+20" } }, (float) mx + 206, 840, 17.0f);
    // monitor
    addRadio (2, "EXT 1", mx + 12, 925, 58, 24); addRadio (3, "EXT 2", mx + 76, 925, 58, 24);
    addRadio (0, "MAIN", mx + 142, 925, 58, 24); addRadio (1, "BUS B", mx + 206, 925, 58, 24);
    addKnob ("mon_dimlvl", "DIM", "dB", juce::Colour (0xff1b1c20), -20.0, { { -30, "-30" }, { -3, "-3" } }, (float) mx + 62, 1040, 15.0f);
    addToggle ("mon_dim", "DIM", mx + 28, 1085, 64, 34, 12.0f);
    addToggle ("mon_mono", "MONO", mx + 184, 1000, 64, 34, 12.0f);
    addKnob ("mon_lvl", "MONITOR LEVEL", "", juce::Colour (0xff3f7fd0), 0.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 10, "+10" } }, (float) mx + 138, 1205, 32.0f);
    addToggle ("mon_cut", "CUT", mx + 200, 1255, 64, 34, 12.0f);

    // ---- columna MAIN ----
    const int rx = mainX;
    addKnob ("bb_lvl", "BUS B MASTER", "", white, 0.0, M { { -80, inf }, { -40, "" }, { 0, "0" }, { 10, "+10" } }, (float) rx + 58, 520, 18.0f);
    addToggle ("bb_mute", "MUTE", rx + 98, 505, 54, 30, 10.5f);
    addToggle ("ext1_main", "EXT 1", rx + 18, 625, 120, 26, 10.5f);
    addToggle ("ext2_main", "EXT 2", rx + 18, 659, 120, 26, 10.5f);
    addToggle ("cue1_main", "CUE 1 > G COMP", rx + 18, 693, 120, 26, 10.0f);
    addToggle ("cue2_main", "CUE 2 > MAIN", rx + 18, 727, 120, 26, 10.0f);
    addFader ("m_lvl", rx + 18, faderY, 80, faderH);

    // sincroniza los botones del monitor con el parametro
    {
        auto* param = processor.apvts.getParameter ("mon_src");
        monAtt = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            const int sel = (int) std::lround (v);
            for (size_t i = 0; i < radioButtons.size(); ++i) radioButtons[i]->setToggleState (radios[i].second == sel, juce::dontSendNotification);
        });
        monAtt->sendInitialUpdate();
    }

    for (auto& a : lvl) a[0] = a[1] = -100.0f;
    for (auto& a : hold) a[0] = a[1] = -100.0f;
    for (int k = 0; k < 2; ++k) mainLvl[k] = mainHold[k] = monLvl[k] = monHold[k] = bbLvl[k] = -100.0f;
    buildTexture();
    setSize (kW, kH);
    sizeIdx = juce::jlimit (0, 2, (int) processor.apvts.state.getProperty ("uiSize", 1));
    applySize (sizeIdx);
    startTimerHz (30);
}

BigSixAudioProcessorEditor::~BigSixAudioProcessorEditor()
{
    for (auto& k : knobs) k->slider.setLookAndFeel (nullptr);
    for (auto& f : faders) f->slider.setLookAndFeel (nullptr);
}

namespace { juce::Rectangle<int> sizeBtn (int i) { return { kW - 262 + i * 42, 8, 38, 24 }; } }

void BigSixAudioProcessorEditor::applySize (int idx)
{
    static const float sc[3] = { 0.5f, 0.7f, 1.0f };
    sizeIdx = idx;
    processor.apvts.state.setProperty ("uiSize", idx, nullptr);
    setScaleFactor (sc[idx]);
    repaint();
}

void BigSixAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < 3; ++i)
        if (sizeBtn (i).contains (e.getPosition())) { applySize (i); return; }
}

void BigSixAudioProcessorEditor::buildTexture()
{
    using namespace Lay;
    texture = juce::Image (juce::Image::RGB, kW, kH, false);
    juce::Graphics g (texture);
    juce::Random rng (6006);
    auto brushed = [&] (juce::Rectangle<int> r, juce::Colour top, juce::Colour bottom, float grain, bool light)
    {
        g.setGradientFill (juce::ColourGradient (top, 0.0f, (float) r.getY(), bottom, 0.0f, (float) r.getBottom(), false));
        g.fillRect (r);
        for (int y = r.getY(); y < r.getBottom(); ++y)
        {
            const float a = rng.nextFloat();
            g.setColour ((a > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (std::abs (a - 0.5f) * grain));
            g.drawHorizontalLine (y, (float) r.getX(), (float) r.getRight());
        }
        for (int i = 0; i < r.getWidth() * r.getHeight() / 1400; ++i)
        {
            const float x = (float) r.getX() + rng.nextFloat() * (float) r.getWidth(), yy = (float) r.getY() + rng.nextFloat() * (float) r.getHeight();
            const float len = 10.0f + rng.nextFloat() * 60.0f;
            g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (0.012f + rng.nextFloat() * 0.03f));
            g.drawLine (x, yy, juce::jmin (x + len, (float) r.getRight()), yy, 1.0f);
        }
    };
    brushed ({ 0, 0, kW, kH }, juce::Colour (0xff1e2026), juce::Colour (0xff121419), 0.05f, false);
    brushed ({ 0, 0, kW, topH }, juce::Colour (0xff23262d), juce::Colour (0xff17191e), 0.07f, false);
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c)
    {
        const int x = stripXOf (c), w = stripWOf (c);
        brushed ({ x, topH, w, faderY - 20 - topH }, juce::Colour (0xff343841), juce::Colour (0xff272a31), 0.10f, false);
        brushed ({ x, faderY - 20, w, barY - faderY + 20 }, juce::Colour (0xffcbcdd1), juce::Colour (0xffadafb4), 0.10f, true);
        g.setColour (juce::Colour (0xff07080a)); g.fillRect (x - 2, topH, 3, barY - topH);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (x + 1, topH, 1, barY - topH);
    }
    brushed ({ masterX, topH, masterW, barY - topH }, juce::Colour (0xff343841), juce::Colour (0xff272a31), 0.10f, false);
    brushed ({ mainX, topH, mainW, faderY - 20 - topH }, juce::Colour (0xff343841), juce::Colour (0xff272a31), 0.10f, false);
    brushed ({ mainX, faderY - 20, mainW, barY - faderY + 20 }, juce::Colour (0xffcbcdd1), juce::Colour (0xffadafb4), 0.10f, true);
    for (int x : { masterX, mainX, mainX + mainW })
    {
        g.setColour (juce::Colour (0xff07080a)); g.fillRect (x - 2, topH, 3, barY - topH);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (x + 1, topH, 1, barY - topH);
    }
    brushed ({ 0, barY, kW, kH - barY }, juce::Colour (0xff1e2026), juce::Colour (0xff121419), 0.05f, false);
    g.setColour (juce::Colour (0xff07080a)); g.fillRect (0, barY - 2, kW, 3);
    g.setColour (juce::Colour (0xff07080a)); g.fillRect (0, topH - 2, kW, 3);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (0, topH + 1, kW, 1);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRect (0, 0, kW, kH, 1);
}

void BigSixAudioProcessorEditor::drawScrew (juce::Graphics& g, juce::Point<float> c)
{
    juce::Path p; p.addEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 4, { 0, 1 }).drawForPath (g, p);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a9da5), c.x - 4, c.y - 4, juce::Colour (0xff2a2c31), c.x + 5, c.y + 5, true));
    g.fillEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
    g.setColour (juce::Colour (0xff0e0f12));
    g.drawLine (c.x - 4.0f, c.y - 1.8f, c.x + 4.0f, c.y + 1.8f, 1.7f);
}

void BigSixAudioProcessorEditor::drawKnobScale (juce::Graphics& g, Knob& k)
{
    const auto c = k.slider.getBounds().toFloat().getCentre();
    for (auto& m : k.marks)
    {
        const float prop = (float) k.slider.valueToProportionOfLength (m.first);
        const float a = D4kLookAndFeel::startAngle + prop * (D4kLookAndFeel::endAngle - D4kLookAndFeel::startAngle);
        const auto pt = polar (c, a, k.scaleR);
        g.setColour (juce::Colour (0xffe9eaee));
        g.fillEllipse (pt.x - 1.3f, pt.y - 1.3f, 2.6f, 2.6f);
        if (m.second.isNotEmpty())
        {
            const auto q = polar (c, a, k.labelR);
            g.setColour (juce::Colour (0xffc3c6cd));
            g.setFont (headFont (k.fontSize));
            g.drawText (m.second, juce::Rectangle<float> (34.0f, 12.0f).withCentre (q), juce::Justification::centred, false);
        }
    }
    if (k.title.isNotEmpty())
    {
        g.setColour (juce::Colour (0xfff2f3f5));
        g.setFont (headFont (k.fontSize + 1.5f).withExtraKerningFactor (0.03f));
        g.drawText (k.title, juce::Rectangle<float> (130.0f, 14.0f).withCentre ({ c.x, c.y + k.labelR * 0.95f + 8.0f }), juce::Justification::centred, false);
    }
}

void BigSixAudioProcessorEditor::drawBars (juce::Graphics& g, juce::Rectangle<float> r, int nBars, const float* levels, const float* holds)
{
    constexpr float lo = -42.0f, hi = 3.0f;
    const float gap = 3.0f, bw = (r.getWidth() - gap * (float) (nBars - 1)) / (float) nBars;
    g.setColour (juce::Colour (0xff050608)); g.fillRoundedRectangle (r.expanded (4.0f, 5.0f), 3.0f);
    g.setColour (juce::Colour (0xff3a3d45)); g.drawRoundedRectangle (r.expanded (4.0f, 5.0f).reduced (0.5f), 3.0f, 1.0f);
    const int segs = 22;
    const float segH = r.getHeight() / (float) segs;
    for (int b = 0; b < nBars; ++b)
    {
        const float x = r.getX() + (float) b * (bw + gap);
        for (int i = 0; i < segs; ++i)
        {
            const float db = lo + ((float) i + 0.5f) / (float) segs * (hi - lo);
            const juce::Colour base = db > -1.0f ? juce::Colour (0xffe03a3a) : db > -12.0f ? juce::Colour (0xffe8a32e) : juce::Colour (0xff3ddc6a);
            const bool lit = db < levels[b];
            g.setColour (lit ? base : base.withMultipliedBrightness (0.13f));
            g.fillRect (x, r.getBottom() - segH * (float) (i + 1) + 0.7f, bw, segH - 1.4f);
        }
        if (holds[b] > lo)
        {
            const float y = r.getBottom() - (juce::jlimit (lo, hi, holds[b]) - lo) / (hi - lo) * r.getHeight();
            g.setColour (juce::Colour (0xffffe2bd)); g.fillRect (x, y - 1.0f, bw, 2.0f);
        }
    }
}

void BigSixAudioProcessorEditor::drawLeds (juce::Graphics& g, juce::Rectangle<float> r, int n, const float* th, const juce::Colour* cols, float v)
{
    g.setColour (juce::Colour (0xff07080a)); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colour (0xff4a4e58)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const float x = r.getX() + r.getWidth() * (((float) i + 0.5f) / (float) n), y = r.getCentreY();
        const float lo = i == 0 ? 0.0f : th[i - 1];
        const float fr = juce::jlimit (0.0f, 1.0f, (v - lo) / (th[i] - lo));
        const bool lit = v >= th[i];
        if (lit) { g.setColour (cols[i].withAlpha (0.35f)); g.fillEllipse (x - 8.0f, y - 8.0f, 16.0f, 16.0f); }
        g.setColour (cols[i].withMultipliedBrightness (lit ? 1.0f : 0.18f + 0.6f * fr));
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
    }
}

void BigSixAudioProcessorEditor::drawFaderScale (juce::Graphics& g, juce::Slider& f)
{
    const auto b = f.getBounds().toFloat();
    const float top = b.getY() + (float) D4kLookAndFeel::faderThumbHalf, bottom = b.getBottom() - (float) D4kLookAndFeel::faderThumbHalf;
    const float cx = b.getCentreX();
    struct T { double v; const char* t; };
    g.setFont (headFont (13.0f));
    for (auto t : { T { 12, "12" }, T { 6, "6" }, T { 0, "0" }, T { -5, "5" }, T { -10, "10" }, T { -20, "20" }, T { -30, "30" },
                    T { -40, "40" }, T { -50, "50" }, T { -80, "\xe2\x88\x9e" } })
    {
        const float y = bottom - (float) f.valueToProportionOfLength (t.v) * (bottom - top);
        g.setColour (juce::Colour (0xff3a3c42));
        g.drawLine (cx - 30.0f, y, cx - 22.0f, y, 1.2f);
        g.drawLine (cx + 22.0f, y, cx + 30.0f, y, 1.2f);
        g.setColour (juce::Colour (0xff34363c));
        g.drawText (juce::CharPointer_UTF8 (t.t), juce::Rectangle<float> (cx - 56.0f, y - 8.0f, 24.0f, 16.0f), juce::Justification::centredRight, false);
    }
}

void BigSixAudioProcessorEditor::drawTop (juce::Graphics& g)
{
    using namespace Lay;
    auto socketXlr = [&] (float cx, float cy)
    {
        g.setColour (juce::Colour (0xff050608)); g.fillEllipse (cx - 26.0f, cy - 26.0f, 52.0f, 52.0f);
        g.setColour (juce::Colour (0xff3a3d45)); g.drawEllipse (cx - 26.0f, cy - 26.0f, 52.0f, 52.0f, 2.0f);
        g.setColour (juce::Colour (0xff15171b)); g.fillEllipse (cx - 18.0f, cy - 18.0f, 36.0f, 36.0f);
        g.setColour (juce::Colour (0xff6b6e75));
        for (auto d : { juce::Point<float> (-7, 5), juce::Point<float> (7, 5), juce::Point<float> (0, -8) }) g.fillEllipse (cx + d.x - 2.5f, cy + d.y - 2.5f, 5.0f, 5.0f);
    };
    auto socketJack = [&] (float cx, float cy, float r)
    {
        g.setColour (juce::Colour (0xff050608)); g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb4b7be), cx - r, cy - r, juce::Colour (0xff4a4d54), cx + r, cy + r, false));
        g.drawEllipse (cx - r, cy - r, r * 2, r * 2, 2.0f);
        g.setColour (juce::Colour (0xff15171b)); g.fillEllipse (cx - r * 0.55f, cy - r * 0.55f, r * 1.1f, r * 1.1f);
    };
    g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
    for (int c = 0; c < 4; ++c)
    {
        const float x = (float) stripXOf (c);
        socketXlr (x + 40.0f, 52.0f);
        socketJack (x + 102.0f, 40.0f, 17.0f);
        g.setColour (juce::Colour (0xffd9dce2));
        g.drawText ("IN " + juce::String (c + 1), juce::Rectangle<float> (x + 6.0f, 100.0f, (float) micW - 12.0f, 18.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (9.5f));
        g.drawText ("MIC / LINE", juce::Rectangle<float> (x + 6.0f, 100.0f, (float) micW - 12.0f, 18.0f), juce::Justification::centredRight, false);
        g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
    }
    // logo
    {
        const juce::Rectangle<float> pl ((float) stripXOf (4) + 20.0f, 22.0f, 320.0f, 90.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (pl.translated (0.0f, 1.5f).expanded (1.0f), 7.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff111317), 0.0f, pl.getY(), juce::Colour (0xff1c1f25), 0.0f, pl.getBottom(), false));
        g.fillRoundedRectangle (pl, 6.0f);
        g.setColour (juce::Colour (0xff050608)); g.drawRoundedRectangle (pl.reduced (0.5f), 6.0f, 1.2f);
        g.setFont (logoFont (40.0f).withExtraKerningFactor (0.09f));
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawText ("DARK BIG SIX", pl.withHeight (56.0f).translated (0.0f, 6.0f), juce::Justification::centred, false);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f5f7), 0.0f, pl.getY() + 10.0f, juce::Colour (0xff9fa3ac), 0.0f, pl.getY() + 56.0f, false));
        g.drawText ("DARK BIG SIX", pl.withHeight (56.0f).translated (0.0f, 4.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xff4fe08a).withAlpha (0.55f));
        g.fillRect (pl.getCentreX() - 70.0f, pl.getY() + 62.0f, 140.0f, 1.0f);
        g.setColour (juce::Colour (0xff8d919a));
        g.setFont (sectionFont (11.5f).withExtraKerningFactor (0.30f));
        g.drawText ("SUPERANALOGUE MIXER", pl.withTrimmedTop (64.0f), juce::Justification::centred, false);
    }
    // entradas EXT y salidas de auriculares (solo grafica)
    {
        const float x0 = (float) masterX + 40.0f;
        g.setColour (juce::Colour (0xffd9dce2)); g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
        g.drawText ("EXT INPUTS", juce::Rectangle<float> (x0 - 10.0f, 12.0f, 150.0f, 16.0f), juce::Justification::centred, false);
        for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) socketJack (x0 + 20.0f + (float) i * 66.0f, 52.0f + (float) j * 46.0f, 15.0f);
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (9.5f));
        g.drawText ("1L  1R", juce::Rectangle<float> (x0 - 20.0f, 120.0f, 80.0f, 14.0f), juce::Justification::centred, false);
        g.drawText ("2L  2R", juce::Rectangle<float> (x0 + 46.0f, 120.0f, 80.0f, 14.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffd9dce2)); g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
        g.drawText ("PHONES", juce::Rectangle<float> ((float) mainX + 40.0f, 12.0f, 80.0f, 16.0f), juce::Justification::centred, false);
        socketJack ((float) mainX + 80.0f, 52.0f, 15.0f); socketJack ((float) mainX + 80.0f, 98.0f, 15.0f);
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (9.5f));
        g.drawText ("1", juce::Rectangle<float> ((float) mainX + 100.0f, 44.0f, 14.0f, 14.0f), juce::Justification::centred, false);
        g.drawText ("2", juce::Rectangle<float> ((float) mainX + 100.0f, 90.0f, 14.0f, 14.0f), juce::Justification::centred, false);
    }
}

void BigSixAudioProcessorEditor::timerCallback()
{
    using namespace Lay;
    auto upd = [] (float& shown, float& hld, int& age, float linv)
    {
        const float db = juce::Decibels::gainToDecibels (linv, -100.0f);
        shown += (db > shown ? 0.9f : 0.18f) * (db - shown);
        if (db >= hld) { hld = db; age = 0; }
        else if (++age > 45) hld = juce::jmax (db, hld - 0.6f);
    };
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c)
        for (int k = 0; k < 2; ++k) upd (lvl[c][k], hold[c][k], holdAge[c][k], processor.chPeak[c][k].exchange (0.0f));
    for (int k = 0; k < 2; ++k)
    {
        upd (mainLvl[k], mainHold[k], holdAge[BigSixAudioProcessor::kCh][k], processor.mainPeak[k].exchange (0.0f));
        upd (monLvl[k], monHold[k], holdAge[BigSixAudioProcessor::kCh + 1][k], processor.monPeak[k].exchange (0.0f));
        float dummyHold = -100.0f; int dummyAge = 0;
        upd (bbLvl[k], dummyHold, dummyAge, processor.busBPeak[k].exchange (0.0f));
    }
    for (int c = 0; c < BigSixAudioProcessor::kMic; ++c) { const float gr = processor.chGr[c].load(); grS[c] += (gr > grS[c] ? 0.5f : 0.12f) * (gr - grS[c]); }
    { const float gr = processor.gGr.load(); gGrS += (gr > gGrS ? 0.5f : 0.12f) * (gr - gGrS); }

    {
        bool changed = false;
        for (int c = 0; c < BigSixAudioProcessor::kCh; ++c) { const auto n = processor.senderNames (c); if (n != senderNames[c]) { senderNames[c] = n; changed = true; } }
        if (changed) repaint (0, nameY, kW, 28);
    }
    for (const auto& r : meterRects) repaint (r);
}

void BigSixAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace Lay;
    g.drawImageAt (texture, 0, 0);
    meterRects.clear();

    for (float y : { 14.0f, (float) kH - 14.0f }) { drawScrew (g, { 12.0f, y }); drawScrew (g, { (float) kW - 12.0f, y }); }
    drawTop (g);
    {
        static const char* lab[3] = { "S", "M", "L" };
        for (int i = 0; i < 3; ++i)
        {
            auto r = sizeBtn (i).toFloat();
            g.setColour (i == sizeIdx ? juce::Colour (0xffd9dbe0) : juce::Colour (0xff15171b)); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colour (0xff4a4e57)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            g.setColour (i == sizeIdx ? juce::Colour (0xff15171b) : juce::Colour (0xffb9bbc0)); g.setFont (numberFont (15.0f));
            g.drawText (lab[i], r, juce::Justification::centred, false);
        }
    }

    auto groove = [&] (float y, float x0, float x1)
    {
        g.setColour (juce::Colour (0xff0a0b0d)); g.drawLine (x0, y, x1, y, 1.4f);
        g.setColour (juce::Colours::white.withAlpha (0.18f)); g.drawLine (x0, y + 1.5f, x1, y + 1.5f, 1.0f);
    };
    auto label = [&] (const juce::String& t, float x, float y, float size, juce::Justification j = juce::Justification::centredLeft, float w = 150.0f)
    {
        g.setColour (size >= 14.0f ? juce::Colour (0xfff2f3f5) : juce::Colour (0xffd9dce2));
        g.setFont (sectionFont (size + 1.0f).withExtraKerningFactor (0.06f));
        g.drawText (t, juce::Rectangle<float> (x, y - 10.0f, w, 20.0f), j, false);
    };

    // ---- canales ----
    const char* stNames[4] = { "ST 5/6", "ST 7/8", "ST 9/10", "ST 11/12" };
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c)
    {
        const int x = stripXOf (c), w = stripWOf (c);
        const bool mic = c < 4;
        g.setColour (juce::Colour (0xffe4e6ec)); g.setFont (numberFont (15.0f));
        g.drawText (mic ? juce::String (c + 1) : juce::String (stNames[c - 4]), juce::Rectangle<float> ((float) x + 8.0f, 142.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
        label ("ST CUE 1", (float) x + 8.0f, 346.0f, 10.0f); label ("ST CUE 2", (float) x + 8.0f, 476.0f, 10.0f);
        groove (356.0f, (float) x + 4.0f, (float) (x + w) - 6.0f); groove (486.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        label ("EQ", (float) x + 8.0f, 542.0f, 12.0f);
        groove (556.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        label ("HF", (float) x + 8.0f, 568.0f, 10.0f); label ("MF", (float) x + 8.0f, 668.0f, 10.0f); label ("LF", (float) x + 8.0f, 768.0f, 10.0f);
        g.setColour (juce::Colour (0xff6b6e75)); g.setFont (labelFont (9.0f));
        g.drawText ("8K", juce::Rectangle<float> ((float) x + 8.0f, 580.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
        g.drawText ("800", juce::Rectangle<float> ((float) x + 8.0f, 680.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
        g.drawText ("60", juce::Rectangle<float> ((float) x + 8.0f, 780.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
        groove (822.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        if (mic) label ("COMP", (float) x + 8.0f, 834.0f, 10.0f);
        // LEDs de reduccion (mic)
        if (mic)
        {
            const float th[3] = { 1.0f, 5.0f, 10.0f };
            const juce::Colour cols[3] = { juce::Colour (0xff3ddc6a), juce::Colour (0xffffd23a), juce::Colour (0xffff3a3a) };
            const juce::Rectangle<float> lr ((float) x + 92.0f, 902.0f, 40.0f, 24.0f);
            drawLeds (g, lr, 3, th, cols, grS[c]);
            meterRects.push_back (lr.expanded (3.0f).getSmallestIntegerContainer());
        }
        // fader + medidor
        auto& fs = faders[(size_t) c]->slider;
        drawFaderScale (g, fs);
        const int nb = mic ? 1 : 2;
        const juce::Rectangle<float> mr ((float) (x + w - (mic ? 22 : 34)), (float) faderY + 10.0f, mic ? 10.0f : 20.0f, (float) faderH - 20.0f);
        drawBars (g, mr, nb, lvl[c], hold[c]);
        meterRects.push_back (mr.expanded (6.0f, 8.0f).getSmallestIntegerContainer());
        g.setColour (juce::Colour (0xff3a3c42)); g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.12f));
        {
            const juce::String sn = senderNames[c];
            const juce::String def = mic ? "SUPERANALOGUE IN " + juce::String (c + 1) : "STEREO IN " + juce::String (stNames[c - 4]).fromFirstOccurrenceOf ("ST ", false, false);
            if (sn.isNotEmpty()) { g.setColour (juce::Colour (0xff1f7a4d)); g.setFont (sectionFont (12.5f).withExtraKerningFactor (0.08f)); }
            g.drawText (sn.isNotEmpty() ? sn.toUpperCase() : def, juce::Rectangle<float> ((float) x + 2.0f, (float) nameY, (float) w - 4.0f, 24.0f), juce::Justification::centred, true);
        }
    }

    // ---- master (centro) ----
    const float mx = (float) masterX;
    label ("G-SERIES BUS COMPRESSOR", mx + 8.0f, 392.0f, 12.0f, juce::Justification::centredLeft, 260.0f);
    {
        const float th[5] = { 1.0f, 3.0f, 6.0f, 9.0f, 15.0f };
        const juce::Colour cols[5] = { juce::Colour (0xff3ddc6a), juce::Colour (0xff3ddc6a), juce::Colour (0xffffd23a), juce::Colour (0xffff9a2e), juce::Colour (0xffff3a3a) };
        const juce::Rectangle<float> lr (mx + 92.0f, 333.0f, 172.0f, 24.0f);
        drawLeds (g, lr, 5, th, cols, gGrS);
        meterRects.push_back (lr.expanded (3.0f).getSmallestIntegerContainer());
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (9.0f));
        const char* nums[5] = { "1", "3", "6", "9", "15" };
        for (int i = 0; i < 5; ++i) g.drawText (nums[i], juce::Rectangle<float> (lr.getX() + lr.getWidth() * (((float) i + 0.5f) / 5.0f) - 10.0f, lr.getBottom() + 1.0f, 20.0f, 12.0f), juce::Justification::centred, false);
    }
    groove (410.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("ST CUE MASTERS", mx + 8.0f, 436.0f, 12.0f);
    groove (600.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("PHONES", mx + 8.0f, 628.0f, 12.0f);
    groove (770.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("EXT LEVEL", mx + 8.0f, 792.0f, 12.0f);
    groove (895.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("MONITOR SOURCE", mx + 8.0f, 905.0f, 12.0f);
    groove (965.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("MONITOR", mx + 8.0f, 985.0f, 12.0f);
    {
        const bool pfl = processor.pflActive.load();
        g.setColour (pfl ? juce::Colour (0xffffb046) : juce::Colour (0xff3a2a14)); g.fillEllipse (mx + 210.0f, 1052.0f, 10.0f, 10.0f);
        g.setColour (juce::Colour (0xffc3c6cd)); g.setFont (labelFont (10.0f));
        g.drawText ("PFL", juce::Rectangle<float> (mx + 192.0f, 1064.0f, 46.0f, 14.0f), juce::Justification::centred, false);
        meterRects.push_back (juce::Rectangle<int> ((int) mx + 190, 1048, 52, 32));
    }

    // ---- columna MAIN ----
    const float rx = (float) mainX;
    label ("MONITOR SOURCE", rx + 8.0f, 152.0f, 11.0f);
    {
        const juce::Rectangle<float> mr (rx + 50.0f, 176.0f, 56.0f, 270.0f);
        drawBars (g, mr, 2, monLvl, monHold);
        meterRects.push_back (mr.expanded (6.0f, 8.0f).getSmallestIntegerContainer());
    }
    groove (462.0f, rx + 4.0f, rx + (float) mainW - 6.0f);
    label ("BUS B MASTER", rx + 8.0f, 478.0f, 11.0f);
    {
        const juce::Rectangle<float> br (rx + 18.0f, 574.0f, 120.0f, 20.0f);
        g.setColour (juce::Colour (0xff07080a)); g.fillRoundedRectangle (br, 3.0f);
        for (int k = 0; k < 2; ++k)
        {
            const float w = juce::jlimit (0.0f, 1.0f, (bbLvl[k] + 42.0f) / 45.0f) * (br.getWidth() - 6.0f);
            g.setColour (juce::Colour (0xff3ddc6a)); g.fillRect (br.getX() + 3.0f, br.getY() + 3.0f + (float) k * 7.0f, w, 5.0f);
        }
        meterRects.push_back (br.expanded (3.0f).getSmallestIntegerContainer());
    }
    groove (606.0f, rx + 4.0f, rx + (float) mainW - 6.0f);
    label ("MAIN BUS", rx + 8.0f, 612.0f, 10.0f);
    groove (770.0f, rx + 4.0f, rx + (float) mainW - 6.0f);
    {
        auto& fs = faders.back()->slider;
        drawFaderScale (g, fs);
        const juce::Rectangle<float> mr (rx + 106.0f, (float) faderY + 10.0f, 28.0f, (float) faderH - 20.0f);
        drawBars (g, mr, 2, mainLvl, mainHold);
        meterRects.push_back (mr.expanded (6.0f, 8.0f).getSmallestIntegerContainer());
        g.setColour (juce::Colour (0xff3a3c42)); g.setFont (sectionFont (12.0f).withExtraKerningFactor (0.2f));
        g.drawText ("MAIN", juce::Rectangle<float> (rx, (float) nameY, (float) mainW, 24.0f), juce::Justification::centred, false);
    }

    for (auto& k : knobs) drawKnobScale (g, *k);

    // ---- barra inferior ----
    g.setColour (juce::Colour (0xff8a8e97));
    g.setFont (headFont (13.0f).withExtraKerningFactor (0.34f));
    g.drawText ("DARK SHAPE STUDIOS", juce::Rectangle<float> (0.0f, (float) barY, (float) kW, (float) (kH - barY)), juce::Justification::centred, false);
    g.setColour (juce::Colour (0xff5b5f68)); g.setFont (labelFont (12.0f));
    g.drawText ("v1.0", juce::Rectangle<float> (16.0f, (float) barY, 100.0f, (float) (kH - barY)), juce::Justification::centredLeft, false);
}
