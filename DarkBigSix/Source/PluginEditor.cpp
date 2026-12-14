#include "PluginEditor.h"
#ifndef DS_VERSION_STRING
 #define DS_VERSION_STRING "v1.6"
#endif
#include <map>
#include "DarkBigSixFonts.h"

using namespace D4kColours;

namespace
{
    constexpr int kShift = 110, kHd = 1468, kW = 14 + 17 * 130 + 276 + 156 + 14, kH = kHd - kShift;   // kShift: franja superior recortada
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
    {   // la sombra difuminada es lo mas caro del dibujo: se genera una sola vez por tamano de perilla y despues solo se copia
        static std::map<int, juce::Image> shadowCache;
        const int key = (int) std::lround (R * 10.0f);
        auto& img = shadowCache[key];
        const int m = (int) std::ceil (R * 1.0f), W = (int) std::ceil (cr * 2.0f) + 2 * m;
        if (! img.isValid())
        {
            img = juce::Image (juce::Image::ARGB, W, W, true);
            juce::Graphics ig (img);
            juce::Path sp; sp.addEllipse ((float) m, (float) m, cr * 2.0f, cr * 2.0f);
            juce::DropShadow (juce::Colours::black.withAlpha (0.65f), (int) (R * 0.45f), { (int) (R * 0.10f), (int) (R * 0.18f) }).drawForPath (ig, sp);
        }
        g.drawImageAt (img, (int) std::lround (cc.x - cr - (float) m), (int) std::lround (botY - cr - (float) m));
    }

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

    // tapa negra con linea blanca central (como la Big Six real): se dibuja una vez (con su sombra) y despues solo se copia
    const float hh = (float) faderThumbHalf;
    const float cw = 40.0f, ch = hh * 2.0f;
    constexpr int m = 14, S = 3;
    static juce::Image capImg; static int capHh = -1;
    if (! capImg.isValid() || capHh != faderThumbHalf)
    {
        capHh = faderThumbHalf;
        capImg = juce::Image (juce::Image::ARGB, (int) (cw + 2 * m) * S, (int) (ch + 2 * m) * S, true);
        juce::Graphics ig (capImg);
        ig.addTransform (juce::AffineTransform::scale ((float) S));
        const juce::Rectangle<float> capR ((float) m, (float) m, cw, ch);
        juce::Path rr; rr.addRoundedRectangle (capR, 3.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 9, { 0, 4 }).drawForPath (ig, rr);
        {
            juce::Graphics::ScopedSaveState ss (ig);
            ig.reduceClipRegion (rr);
            ig.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3b3f), 0.0f, capR.getY(), juce::Colour (0xff0e0e10), 0.0f, capR.getBottom(), false));
            ig.fillRect (capR);
            for (int i = 1; i < 15; ++i)   // estrias horizontales
            {
                const float y = capR.getY() + ch * (float) i / 15.0f;
                if (i == 7 || i == 8) continue;
                ig.setColour (juce::Colours::black.withAlpha (0.55f)); ig.fillRect (capR.getX(), y, cw, 1.4f);
                ig.setColour (juce::Colours::white.withAlpha (0.07f)); ig.fillRect (capR.getX(), y + 1.4f, cw, 1.0f);
            }
            ig.setColour (juce::Colour (0xfff2f2f4)); ig.fillRect (capR.getX(), capR.getCentreY() - 1.5f, cw, 3.0f);
        }
        ig.setColour (juce::Colour (0xff5b5d62).withAlpha (0.8f));
        ig.strokePath (rr, juce::PathStrokeType (0.9f));
    }
    g.drawImage (capImg, (int) std::lround (cx - cw * 0.5f) - m, (int) std::lround (sliderPos - hh) - m, (int) cw + 2 * m, (int) ch + 2 * m, 0, 0, capImg.getWidth(), capImg.getHeight());
}

//==============================================================================
void D4kButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    // boton cuadrado claro estilo consola (como la Big Six real) con LED verde cuando esta activo
    const bool isCycle = (bool) getProperties().getWithDefault ("ssl", false);
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    const bool on = getToggleState() && ! isCycle;

    juce::Path sh; sh.addRoundedRectangle (b, 3.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 3, { 0, 1 }).drawForPath (g, sh);
    const bool pressed = down || on;
    g.setGradientFill (juce::ColourGradient (juce::Colour (pressed ? 0xffc9cbd0 : 0xfff1f2f4), b.getX(), b.getY(),
                                             juce::Colour (pressed ? 0xff9fa2a8 : 0xffc3c5ca), b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 3.0f);
    g.setColour (juce::Colour (over ? 0xff6c6f77 : 0xff4a4d54));
    g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawHorizontalLine ((int) (b.getY() + 1.0f), b.getX() + 3.0f, b.getRight() - 3.0f);

    // LED
    {
        const float r = juce::jlimit (2.0f, 3.2f, b.getHeight() * 0.13f);
        const juce::Point<float> p (b.getRight() - r - 3.0f, b.getY() + r + 3.0f);
        if (on) { g.setColour (juce::Colour (0xff5dff7a).withAlpha (0.35f)); g.fillEllipse (p.x - r * 2.2f, p.y - r * 2.2f, r * 4.4f, r * 4.4f); }
        g.setColour (on ? juce::Colour (0xff7dff94) : juce::Colour (0xff3b5a43));
        g.fillEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.drawEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f, 0.8f);
    }

    const float size = (float) (double) getProperties().getWithDefault ("fs", b.getHeight() >= 26.0f ? 15.0 : 13.5);
    g.setFont (sectionFont (size));
    g.setColour (juce::Colour (0xff25272b));
    g.drawText (getButtonText(), b.withTrimmedTop (b.getHeight() * 0.18f), juce::Justification::centred, false);
}

//==============================================================================
namespace Lay
{
    constexpr int stripX0 = 14, stW = 130, masterX = 14 + 17 * 130, masterW = 276, mainX = masterX + masterW, mainW = 156;
    constexpr int topH = 140, faderY = 974, faderH = 374, btnY = 1358, nameY = 1406, barY = 1440;
    inline int stripXOf (int c) { return stripX0 + c * stW; }
    inline int stripWOf (int) { return stW; }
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
    s.onValueChange = [this, &s] { showReadout (s); };
    addAndMakeVisible (s);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, s);
    s.setName (id);
    s.setBounds (juce::Rectangle<float> (R * 2.0f, R * 2.0f).withCentre ({ cx, cy }).toNearestInt());
    k->scaleR = R * 1.22f; k->labelR = R * 1.58f; k->fontSize = R >= 20.0f ? 11.0f : 9.3f;
    knobs.push_back (std::move (k));
}

void BigSixAudioProcessorEditor::addChoice (const juce::String& id, const std::vector<juce::String>& labels, int x, int y, int w, int h, int dx, int dy, float fs)
{
    auto* param = processor.apvts.getParameter (id);
    auto grp = std::make_shared<std::vector<D4kButton*>>();
    for (size_t i = 0; i < labels.size(); ++i)
    {
        auto b = std::make_unique<D4kButton> (labels[i], juce::Colours::transparentBlack, true);
        b->setBounds (x + (int) i * dx, y + (int) i * dy, w, h);
        b->getProperties().set ("fs", (double) fs);
        b->setName (id + "_" + juce::String ((int) i));
        addAndMakeVisible (*b);
        grp->push_back (b.get());
        b->onClick = [param, grp, i]
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) i));
            param->endChangeGesture();
            for (size_t k = 0; k < grp->size(); ++k) (*grp)[k]->setToggleState (k == i, juce::dontSendNotification);
        };
        choiceBtns.push_back (std::move (b));
    }
    auto att = std::make_unique<juce::ParameterAttachment> (*param, [grp] (float v)
    {
        const int sel = (int) std::lround (v);
        for (size_t k = 0; k < grp->size(); ++k) (*grp)[k]->setToggleState ((int) k == sel, juce::dontSendNotification);
    }, nullptr);
    att->sendInitialUpdate();
    choiceAtts.push_back (std::move (att));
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
    s.setName (id);
    s.onValueChange = [this, &s] { showReadout (s); };
    s.setVelocityBasedMode (true);   // arrastre mas firme: lento = ajuste fino, rapido = recorrido grande
    s.setVelocityModeParameters (0.6, 1, 0.06, false);
    addAndMakeVisible (s);
    f->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, s);
    s.setBounds (x, y, w, h);
    faders.push_back (std::move (f));
}

void BigSixAudioProcessorEditor::layoutStrip (int c, int x, int w)
{
    using namespace Lay;
    using M = std::vector<std::pair<double, juce::String>>;
    const bool mic = false;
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
        addKnob (p + "gain", "GAIN", "dB", juce::Colour (0xffd8343f), 0.0, { { -20, "-20" }, { 0, "0" }, { 20, "+20" } }, (float) x + 92, 202, 25.3f);
    }
    else
    {
        addToggle (p + "mono", "MONO", x + 10, 178, 46, 28, 11.0f);
        addKnob (p + "gain", "TRIM", "dB", juce::Colour (0xff8d97a8), 0.0, { { -10, "-10" }, { 0, "0" }, { 20, "+20" } }, (float) x + 90, 202, 25.0f);
    }
    // fila B: filtros HPF / LPF   fila C: envios a REVERB y DELAY
    {
        const float xa = 40.0f, xb = 90.0f;
        addKnob (p + "hpff", "HPF", "", juce::Colour (0xffd9dbe0), 20.0, { { 20, "OFF" }, { 500, "" } }, (float) x + xa, 294, 22.0f);
        addKnob (p + "lpff", "LPF", "", juce::Colour (0xffd9dbe0), 20000.0, { { 2000, "" }, { 20000, "OFF" } }, (float) x + xb, 294, 22.0f);
        addKnob (p + "q1lvl", "REV", "", juce::Colour (0xff9a62e0), -80.0, cueMarks, (float) x + xa, 410, 22.0f);
        addKnob (p + "q2lvl", "DLY", "", juce::Colour (0xffe8a62c), -80.0, cueMarks, (float) x + xb, 410, 22.0f);
    }
    // fila D: EQ completo (HF/MF/LF con BELL, IN y 200)
    addKnob (p + "hfg", "", "", juce::Colour (0xffd8322e), 0.0, eqMarks, (float) x + 44, 546, 24.0f);
    addToggle (p + "hfbell", "BELL", x + 88, 534, 38, 22, 10.0f);
    addKnob (p + "mfg", "", "", juce::Colour (0xff2f6fe0), 0.0, eqMarks, (float) x + 44, 626, 24.0f);
    addToggle (p + "eqin", "IN", x + 88, 614, 38, 22, 10.5f);
    addKnob (p + "lfg", "", "", brown, 0.0, eqMarks, (float) x + 44, 706, 24.0f);
    addToggle (p + "lf200", "200", x + 88, 692, 38, 22, 10.0f);
    addToggle (p + "lfbell", "BELL", x + 88, 718, 38, 22, 10.0f);
    // fila E: compresor Dark VCA
    addKnob (p + "thr", "THRESH", "", juce::Colour (0xff2faa7c), 20.0, { { 20, "+20" }, { 0, "0" }, { -20, "-20" } }, (float) x + 40, 800, 21.0f);
    addToggle (p + "cin", "IN", x + 88, 778, 38, 22, 10.0f);
    addToggle (p + "fast", "FAST", x + 88, 804, 38, 22, 9.5f);
    // fila F: pan L / pan R
    addKnob (p + "panl", "PAN L", "", juce::Colour (0xff3f7fd0), 0.0, M { { -1, "" }, { 0, "C" }, { 1, "" } }, (float) x + 36, 893, 21.0f);
    addKnob (p + "panr", "PAN R", "", juce::Colour (0xff3f7fd0), 0.0, M { { -1, "" }, { 0, "C" }, { 1, "" } }, (float) x + 94, 893, 21.0f);

    // fader y botones
    addFader (p + "lvl", x + 25, faderY, 80, faderH);
        addToggle (p + "mute", "MUTE", x + 10, btnY, 54, 30, 11.0f);
    addToggle (p + "pfl", "SOLO", x + 68, btnY, 52, 30, 11.0f);
    (void) w;
}

BigSixAudioProcessorEditor::BigSixAudioProcessorEditor (BigSixAudioProcessor& p, bool fullscreenInstance)
    : AudioProcessorEditor (&p), processor (p)
{
    fullInstance = fullscreenInstance;
    using M = std::vector<std::pair<double, juce::String>>;
    using namespace Lay;
    const juce::String inf = juce::String::fromUTF8 ("\xe2\x88\x9e");
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c) layoutStrip (c, stripXOf (c), stripWOf (c));

    // ---- VCA general (columna 17) ----
    addFader ("vca_lvl", stripXOf (BigSixAudioProcessor::kCh) + 25, faderY, 80, faderH);

    // ---- master: compresor de bus tipo G ----
    const int mx = masterX;
    addKnob ("g_thr", "THRESHOLD", "dB", juce::Colour (0xff2faa7c), 20.0, { { 20, "+20" }, { 10, "" }, { 0, "0" }, { -10, "" }, { -20, "-20" } }, (float) mx + 70, 235, 27.8f);
    addToggle ("g_auto", "AUTO RELEASE", mx + 150, 168, 110, 24, 10.5f);
    addKnob ("g_make", "MAKE UP", "dB", juce::Colour (0xff2faa7c), 0.0, { { 0, "0" }, { 10, "" }, { 20, "+20" } }, (float) mx + 206, 285, 25.2f);
    addToggle ("g_in", "IN", mx + 20, 330, 52, 28, 11.0f);
    // efectos: reverb plate y delay 1/4
    addChoice ("rev_len", { "SHORT", "MEDIUM" }, mx + 86, 494, 104, 30, 0, 38, 11.0f);
    addKnob ("dly_fb", "FEEDBACK", "%", juce::Colour (0xffd08a3f), 35.0, { { 0, "0" }, { 45, "" }, { 90, "90" } }, (float) mx + 138, 678, 23.9f);
    addChoice ("dly_div", { "1/4", "1/8", "1/32" }, mx + 18, 738, 76, 26, 84, 0, 11.0f);
    // EXT
    // monitor
    addRadio (2, "EXT 1", mx + 12, 800, 58, 24); addRadio (3, "EXT 2", mx + 76, 800, 58, 24);
    addRadio (0, "MAIN", mx + 142, 800, 58, 24);

    // ---- columna MAIN ----
    const int rx = mainX;
    addToggle ("ext1_main", "EXT 1", rx + 18, 625, 120, 26, 10.5f);
    addToggle ("ext2_main", "EXT 2", rx + 18, 659, 120, 26, 10.5f);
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
    gonioImg = juce::Image (juce::Image::ARGB, 380, 380, true);
    { juce::Graphics gg (gonioImg); gg.fillAll (juce::Colour (0xff111317)); }
    buildTexture();
    setSize (kW, kH);
    for (auto* ch : getChildren()) ch->setTopLeftPosition (ch->getX(), ch->getY() - kShift);
    // todo lo estatico (perillas, faders, botones) se guarda como imagen: si una region grande se repinta por culpa de los medidores, solo se copian imagenes
    for (auto* ch : getChildren()) ch->setBufferedToImage (true);
    buildDyn();
    sizeIdx = juce::jlimit (0, 2, (int) processor.apvts.state.getProperty ("uiSize", 1));
    if (! fullInstance) applySize (sizeIdx);
    startTimerHz (60);
}

// ---- pantalla completa: una ventana propia (sin marco, modo kiosco) con otra copia del editor escalada para llenar la pantalla ----
namespace
{
struct FsWrap : juce::Component, juce::KeyListener
{
    FsWrap (BigSixAudioProcessor& p, std::function<void()> c) : close (std::move (c))
    {
        ed = std::make_unique<BigSixAudioProcessorEditor> (p, true);
        ed->onExit = close;
        addAndMakeVisible (*ed);
        ed->addKeyListener (this); addKeyListener (this);
        setWantsKeyboardFocus (true);
    }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override
    {
        const float s = juce::jmin ((float) getWidth() / (float) kW, (float) getHeight() / (float) kH);
        ed->setTransform (juce::AffineTransform::scale (s));
        ed->setBounds (juce::roundToInt (((float) getWidth() - (float) kW * s) * 0.5f), juce::roundToInt (((float) getHeight() - (float) kH * s) * 0.5f), kW, kH);
    }
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { if (k == juce::KeyPress::escapeKey) { close(); return true; } return false; }
    std::unique_ptr<BigSixAudioProcessorEditor> ed; std::function<void()> close;
};

struct FullWin : juce::DocumentWindow
{
    FullWin (BigSixAudioProcessor& p, std::function<void()> c) : juce::DocumentWindow ("Dark Big Six", juce::Colours::black, 0), close (std::move (c))
    {
        setUsingNativeTitleBar (false); setTitleBarHeight (0); setResizable (false, false);
        setContentOwned (new FsWrap (p, close), false);
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) setBounds (d->totalArea);
        setVisible (true);
        juce::Desktop::getInstance().setKioskModeComponent (this, false);
        toFront (true);
    }
    void closeButtonPressed() override { close(); }
    std::function<void()> close;
};

std::unique_ptr<FullWin> gFs;
std::atomic<bool> gFsOpen { false };

void closeFs()
{
    juce::MessageManager::callAsync ([]
    {
        if (gFs) { juce::Desktop::getInstance().setKioskModeComponent (nullptr); gFs.reset(); }
        gFsOpen = false;
    });
}
}

void BigSixAudioProcessorEditor::openFullscreen()
{
    if (gFs) return;
    gFsOpen = true;
    gFs = std::make_unique<FullWin> (processor, [] { closeFs(); });
}

juce::Rectangle<int> BigSixAudioProcessorEditor::readoutRect() { return { kW - 700, Lay::barY - kShift, 480, kHd - Lay::barY }; }

void BigSixAudioProcessorEditor::showReadout (juce::Slider& s)
{
    if (auto* p = processor.apvts.getParameter (s.getName()))
        readout = p->getName (40) + "   " + p->getCurrentValueAsText();
    readoutAge = 0;
    repaint (readoutRect());
}

BigSixAudioProcessorEditor::~BigSixAudioProcessorEditor()
{
    if (! fullInstance && gFs) { juce::Desktop::getInstance().setKioskModeComponent (nullptr); gFs.reset(); gFsOpen = false; }
    for (auto& k : knobs) k->slider.setLookAndFeel (nullptr);
    for (auto& f : faders) f->slider.setLookAndFeel (nullptr);
}

namespace { juce::Rectangle<int> sizeBtn (int i) { return i < 3 ? juce::Rectangle<int> { kW - 210 + i * 46, 3, 42, 24 } : juce::Rectangle<int> { kW - 72, 3, 60, 24 }; } }

void BigSixAudioProcessorEditor::applySize (int idx)
{
    // Ajuste automatico a la pantalla: L = ocupa todo el alto disponible, M/S un poco menos
    float fit = 0.62f, fullFit = 0.62f;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        auto a = d->userArea;
        fit = juce::jmin ((a.getHeight() - 70) / (float) kH, (a.getWidth() - 10) / (float) kW);
        fullFit = juce::jmin ((a.getHeight() - 36) / (float) kH, (float) a.getWidth() / (float) kW);   // FULL: todo el area util de la pantalla
    }
    fit = juce::jlimit (0.30f, 1.0f, fit);
    fullFit = juce::jlimit (0.30f, 2.5f, fullFit);
    const float sc[4] = { fit * 0.78f / 0.80f, fit * 0.89f / 0.80f, fit * 1.0f / 0.80f, fullFit / 0.80f };
    sizeIdx = idx;
    processor.apvts.state.setProperty ("uiSize", idx, nullptr);
    setScaleFactor (sc[idx]);
    repaint();
}

void BigSixAudioProcessorEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = e.getPosition().translated (0, kShift);
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c)
    {
        const juce::Rectangle<int> r (Lay::stripXOf (c) + 2, Lay::nameY, Lay::stW - 4, 24);
        if (! r.contains (p)) continue;
        nameEd = std::make_unique<juce::TextEditor>();
        nameEd->setBounds (r.translated (0, -kShift));
        nameEd->setFont (juce::Font (juce::FontOptions (13.0f).withStyle ("Bold")));
        nameEd->setJustification (juce::Justification::centred);
        nameEd->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0b0c0e));
        nameEd->setColour (juce::TextEditor::textColourId, juce::Colour (0xffe9eaec));
        nameEd->setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff66e6a0));
        nameEd->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xff66e6a0));
        nameEd->setInputRestrictions (24);
        nameEd->setText (nameOv[c], false);
        nameEd->setSelectAllWhenFocused (true);
        auto commit = [this, c]
        {
            if (nameEd == nullptr) return;
            processor.apvts.state.setProperty ("name" + juce::String (c), nameEd->getText().trim(), nullptr);
            juce::Component::SafePointer<BigSixAudioProcessorEditor> sp (this);
            juce::MessageManager::callAsync ([sp] { if (sp != nullptr) { sp->nameEd.reset(); sp->repaint(); } });
        };
        nameEd->onReturnKey = commit; nameEd->onFocusLost = commit;
        nameEd->onEscapeKey = [this] { juce::Component::SafePointer<BigSixAudioProcessorEditor> sp (this); juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->nameEd.reset(); }); };
        addAndMakeVisible (*nameEd);
        nameEd->grabKeyboardFocus();
        return;
    }
}

void BigSixAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < 4; ++i)
        if (sizeBtn (i).contains (e.getPosition())) { if (fullInstance) { if (i == 3 && onExit) onExit(); } else if (i == 3) openFullscreen(); else applySize (i); return; }
    if (juce::Rectangle<int> (Lay::masterX + 14, 878, Lay::masterW - 28, 104).contains (e.getPosition().translated (0, kShift))) { peakHoldDb = peakWin = -100.0f; peakTick = 0; repaint(); }
}

void BigSixAudioProcessorEditor::buildTexture()
{
    using namespace Lay;
    texture = juce::Image (juce::Image::RGB, kW, kHd, false);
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
    auto bevel = [&] (juce::Rectangle<int> r)
    {
        const auto rf = r.toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.08f), rf.getX(), 0.0f, juce::Colours::transparentWhite, rf.getX() + rf.getWidth() * 0.45f, 0.0f, false));
        g.fillRect (r);
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, rf.getX() + rf.getWidth() * 0.5f, 0.0f, juce::Colours::black.withAlpha (0.26f), rf.getRight(), 0.0f, false));
        g.fillRect (r);
        g.setColour (juce::Colours::white.withAlpha (0.24f)); g.fillRect (r.getX(), r.getY(), r.getWidth(), 2); g.fillRect (r.getX(), r.getY(), 2, r.getHeight());
        g.setColour (juce::Colours::black.withAlpha (0.60f)); g.fillRect (r.getX(), r.getBottom() - 2, r.getWidth(), 2); g.fillRect (r.getRight() - 2, r.getY(), 2, r.getHeight());
    };
    brushed ({ 0, 0, kW, kHd }, juce::Colour (0xff1e2026), juce::Colour (0xff121419), 0.05f, false);
    brushed ({ 0, 0, kW, topH }, juce::Colour (0xff23262d), juce::Colour (0xff17191e), 0.07f, false);
    for (int c = 0; c <= BigSixAudioProcessor::kCh; ++c)
    {
        const int x = stripXOf (c), w = stripWOf (c);
        brushed ({ x, topH, w, faderY - 20 - topH }, juce::Colour (0xff343841), juce::Colour (0xff272a31), 0.10f, false);
        brushed ({ x, faderY - 20, w, barY - faderY + 20 }, juce::Colour (0xff2d3037), juce::Colour (0xff22252b), 0.08f, false);
        bevel ({ x, topH, w, faderY - 20 - topH }); bevel ({ x, faderY - 20, w, barY - faderY + 20 });
        g.setColour (juce::Colour (0xff07080a)); g.fillRect (x - 2, topH, 3, barY - topH);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (x + 1, topH, 1, barY - topH);
    }
    brushed ({ masterX, topH, masterW, barY - topH }, juce::Colour (0xff343841), juce::Colour (0xff272a31), 0.10f, false);
    brushed ({ mainX, topH, mainW, faderY - 20 - topH }, juce::Colour (0xff343841), juce::Colour (0xff272a31), 0.10f, false);
    brushed ({ mainX, faderY - 20, mainW, barY - faderY + 20 }, juce::Colour (0xff2d3037), juce::Colour (0xff22252b), 0.08f, false);
    bevel ({ masterX, topH, masterW, barY - topH }); bevel ({ mainX, topH, mainW, faderY - 20 - topH }); bevel ({ mainX, faderY - 20, mainW, barY - faderY + 20 });
    for (int x : { masterX, mainX, mainX + mainW })
    {
        g.setColour (juce::Colour (0xff07080a)); g.fillRect (x - 2, topH, 3, barY - topH);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (x + 1, topH, 1, barY - topH);
    }
    brushed ({ 0, barY, kW, kHd - barY }, juce::Colour (0xff1e2026), juce::Colour (0xff121419), 0.05f, false);
    g.setColour (juce::Colour (0xff07080a)); g.fillRect (0, barY - 2, kW, 3);
    g.setColour (juce::Colour (0xff07080a)); g.fillRect (0, topH - 2, kW, 3);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (0, topH + 1, kW, 1);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRect (0, 0, kW, kHd, 1);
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
    const auto c = k.slider.getBounds().translated (0, kShift).toFloat().getCentre();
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
            g.drawText (m.second, juce::Rectangle<float> (juce::jmax (12.0f, 6.4f * (float) m.second.length() + 4.0f), 12.0f).withCentre (q), juce::Justification::centred, false);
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
        const float sp = r.getWidth() / (float) n, gl = juce::jmin (16.0f, sp * 1.5f), co = juce::jmin (8.0f, sp * 0.8f);
        if (lit) { g.setColour (cols[i].withAlpha (0.35f)); g.fillEllipse (x - gl * 0.5f, y - gl * 0.5f, gl, gl); }
        g.setColour (cols[i].withMultipliedBrightness (lit ? 1.0f : 0.18f + 0.6f * fr));
        g.fillEllipse (x - co * 0.5f, y - co * 0.5f, co, co);
    }
}

void BigSixAudioProcessorEditor::drawFaderScale (juce::Graphics& g, juce::Slider& f)
{
    const auto b = f.getBounds().translated (0, kShift).toFloat();
    const float top = b.getY() + (float) D4kLookAndFeel::faderThumbHalf, bottom = b.getBottom() - (float) D4kLookAndFeel::faderThumbHalf;
    const float cx = b.getCentreX();
    struct T { double v; const char* t; };
    g.setFont (headFont (13.0f));
    for (auto t : { T { 12, "12" }, T { 6, "6" }, T { 0, "0" }, T { -5, "5" }, T { -10, "10" }, T { -20, "20" }, T { -30, "30" },
                    T { -40, "40" }, T { -50, "50" }, T { -80, "\xe2\x88\x9e" } })
    {
        const float y = bottom - (float) f.valueToProportionOfLength (t.v) * (bottom - top);
        g.setColour (juce::Colour (0xffb7bac2));
        g.drawLine (cx - 30.0f, y, cx - 22.0f, y, 1.2f);
        g.drawLine (cx + 22.0f, y, cx + 30.0f, y, 1.2f);
        g.setColour (juce::Colour (0xffe6e8ec));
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
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff050608), cx, cy - 18.0f, juce::Colour (0xff2b2e35), cx, cy + 18.0f, false));
        g.fillEllipse (cx - 18.0f, cy - 18.0f, 36.0f, 36.0f);
        g.setColour (juce::Colours::white.withAlpha (0.22f)); g.drawEllipse (cx - 26.0f, cy - 25.0f, 52.0f, 52.0f, 1.0f);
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
    // boton blanco decorativo (solo adorno) con su rotulo debajo y LED opcional
    auto deco = [&] (float x, float y, float w, float h, const juce::String& cap, bool capLeft = false)
    {
        juce::Rectangle<float> r (x, y, w, h);
        juce::Path sp; sp.addRoundedRectangle (r, 2.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 3, { 0, 2 }).drawForPath (g, sp);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f5f7), x, y, juce::Colour (0xffb9bbc1), x, y + h, false));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colour (0xff3d4046)); g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawHorizontalLine ((int) y + 1, x + 2.0f, x + w - 2.0f);
        g.setColour (juce::Colour (0xffd9dce2)); g.setFont (labelFont (8.0f));
        if (capLeft) g.drawText (cap, juce::Rectangle<float> (x - 34.0f, y, 31.0f, h), juce::Justification::centredRight, false);
        else         g.drawText (cap, juce::Rectangle<float> (x - 10.0f, y + h + 2.0f, w + 20.0f, 10.0f), juce::Justification::centred, false);
    };
    auto redLed = [&] (float cx, float cy)
    {
        g.setColour (juce::Colour (0xffff3a2a).withAlpha (0.30f)); g.fillEllipse (cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff8a7a), cx - 2.0f, cy - 2.0f, juce::Colour (0xffc01808), cx + 3.0f, cy + 3.0f, true));
        g.fillEllipse (cx - 4.0f, cy - 4.0f, 8.0f, 8.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawEllipse (cx - 4.0f, cy - 4.0f, 8.0f, 8.0f, 0.8f);
    };
    g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
    for (int c = 0; c < 4; ++c)
    {
        const float x = (float) stripXOf (c);
        socketXlr (x + 40.0f, 52.0f);
        socketJack (x + 102.0f, 40.0f, 17.0f);
        g.setColour (juce::Colour (0xffd9dce2));
        g.drawText ("SUPERANALOGUE IN " + juce::String (c + 1), juce::Rectangle<float> (x + 6.0f, 118.0f, (float) stW - 12.0f, 16.0f), juce::Justification::centredLeft, false);
        redLed (x + 12.0f, 90.0f);
        deco (x + 28.0f, 83.0f, 22.0f, 14.0f, "48V"); deco (x + 60.0f, 83.0f, 22.0f, 14.0f, "HPF"); deco (x + 92.0f, 83.0f, 22.0f, 14.0f, "[LINE]");
        deco (x + 97.0f, 62.0f, 22.0f, 12.0f, "HI-Z", true);
        g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
    }
    // entrada de talkback (adorno)
    {
        const float tx = (float) masterX - 74.0f;
        socketXlr (tx, 52.0f);
        redLed (tx - 36.0f, 90.0f);
        deco (tx - 20.0f, 83.0f, 22.0f, 14.0f, "48V"); deco (tx + 12.0f, 83.0f, 22.0f, 14.0f, "LMC");
        g.setColour (juce::Colour (0xffd9dce2)); g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.1f));
        g.drawText ("TALKBACK IN", juce::Rectangle<float> (tx - 60.0f, 118.0f, 120.0f, 16.0f), juce::Justification::centred, false);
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
        // salidas de auriculares (adorno)
        const float px = (float) mainX + 80.0f;
        socketJack (px, 52.0f, 15.0f); socketJack (px, 98.0f, 15.0f);
        g.setColour (juce::Colour (0xffd9dce2)); g.setFont (labelFont (10.0f));
        g.drawText ("1", juce::Rectangle<float> (px + 20.0f, 45.0f, 14.0f, 14.0f), juce::Justification::centred, false);
        g.drawText ("2", juce::Rectangle<float> (px + 20.0f, 91.0f, 14.0f, 14.0f), juce::Justification::centred, false);
        juce::Path hp; hp.addCentredArc (px - 40.0f, 78.0f, 9.0f, 9.0f, 0.0f, -1.9f, 1.9f, true);
        g.setColour (juce::Colour (0xffd9dce2)); g.strokePath (hp, juce::PathStrokeType (2.0f));
        g.fillRoundedRectangle (px - 51.0f, 79.0f, 4.0f, 8.0f, 1.5f); g.fillRoundedRectangle (px - 33.0f, 79.0f, 4.0f, 8.0f, 1.5f);
    }
}

// ---- vistas dinamicas: cada medidor es un componente opaco propio (se repinta solo el, no toda la ventana) ----
juce::Image BigSixAudioProcessorEditor::makeBg (juce::Rectangle<int> r, const std::function<void (juce::Graphics&)>& base)
{
    juce::Image im (juce::Image::RGB, r.getWidth() * kDynS, r.getHeight() * kDynS, false);
    juce::Graphics g (im);
    g.addTransform (juce::AffineTransform::translation (-(float) r.getX(), -(float) r.getY()).scaled ((float) kDynS));
    g.drawImageAt (texture, 0, 0);
    if (base) base (g);
    return im;
}

void BigSixAudioProcessorEditor::addDyn (juce::Rectangle<int> r, std::function<void (juce::Graphics&)> fn, std::function<int()> sig, std::function<void (juce::Graphics&)> base)
{
    auto d = std::make_unique<DynView> (makeBg (r, base), r.getPosition(), std::move (fn), std::move (sig));
    d->setBounds (r.translated (0, -kShift));
    addAndMakeVisible (*d);
    dyns.push_back (std::move (d));
}

static int qdb (float v) { return (int) std::lround (juce::jlimit (-100.0f, 20.0f, v) * 2.0f); }

// medidor de barras ULTRA liviano: el fondo (marco + barras apagadas) se dibuja una vez; cada frame solo se pintan hasta 3 rectangulos por barra (verde/ambar/rojo)
void BigSixAudioProcessorEditor::addMeter (juce::Rectangle<float> mr, const float* lv, const float* hd)
{
    constexpr float lo = -42.0f, hi = 3.0f;
    const juce::Colour cG (0xff3ddc6a), cA (0xffe8a32e), cR (0xffe03a3a);
    const auto rect = mr.expanded (5.0f, 6.0f).getSmallestIntegerContainer();
    const float gap = 3.0f, bw = (mr.getWidth() - gap) * 0.5f, H = mr.getHeight();
    auto yOf = [mr, H] (float db) { return mr.getBottom() - (juce::jlimit (lo, hi, db) - lo) / (hi - lo) * H; };
    addDyn (rect, [=] (juce::Graphics& g)
    {
        for (int b = 0; b < 2; ++b)
        {
            const float x = mr.getX() + (float) b * (bw + gap), L = lv[b];
            if (L > lo)
            {
                const float yG = yOf (juce::jmin (L, -12.0f));
                g.setColour (cG); g.fillRect (x, yG, bw, mr.getBottom() - yG);
                if (L > -12.0f) { const float yA = yOf (juce::jmin (L, -1.0f)); g.setColour (cA); g.fillRect (x, yA, bw, yG - yA);
                    if (L > -1.0f) { const float yR = yOf (L); g.setColour (cR); g.fillRect (x, yR, bw, yA - yR); } }
            }
            if (hd[b] > lo) { g.setColour (juce::Colour (0xffffe2bd)); g.fillRect (x, yOf (hd[b]) - 1.0f, bw, 2.0f); }
        }
    }, [lv, hd, H] {
        auto px = [H] (float v) { return v <= -42.0f ? 0 : 1 + (int) ((juce::jlimit (-42.0f, 3.0f, v) + 42.0f) / 45.0f * H / 2.0f); };   // cambia solo si se mueve >= 2 px
        return ((px (lv[0]) * 211 + px (lv[1])) * 211 + px (hd[0])) * 211 + px (hd[1]); },
    [this, mr, cG, cA, cR, bw, gap, yOf] (juce::Graphics& g)
    {
        g.setColour (juce::Colour (0xff050608)); g.fillRoundedRectangle (mr.expanded (4.0f, 5.0f), 3.0f);
        g.setColour (juce::Colour (0xff3a3d45)); g.drawRoundedRectangle (mr.expanded (4.0f, 5.0f).reduced (0.5f), 3.0f, 1.0f);
        for (int b = 0; b < 2; ++b)
        {
            const float x = mr.getX() + (float) b * (bw + gap);
            g.setColour (cG.withMultipliedBrightness (0.13f)); g.fillRect (x, yOf (-12.0f), bw, mr.getBottom() - yOf (-12.0f));
            g.setColour (cA.withMultipliedBrightness (0.13f)); g.fillRect (x, yOf (-1.0f), bw, yOf (-12.0f) - yOf (-1.0f));
            g.setColour (cR.withMultipliedBrightness (0.13f)); g.fillRect (x, mr.getY(), bw, yOf (-1.0f) - mr.getY());
        }
    });
}

void BigSixAudioProcessorEditor::buildDyn()
{
    using namespace Lay;
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c)
    {
        const int x = stripXOf (c), w = stripWOf (c);
        const juce::Rectangle<float> lr ((float) x + 84.0f, 832.0f, 44.0f, 20.0f);
        addDyn (lr.expanded (3.0f).getSmallestIntegerContainer(), [this, c, lr] (juce::Graphics& g)
        {
            // verde = hasta 1-2 dB, amarillo = 3-4 dB, rojo = mas de 4 dB
            const float th[5] = { 1.0f, 2.0f, 3.0f, 4.0f, 6.0f };
            const juce::Colour cols[5] = { juce::Colour (0xff3ddc6a), juce::Colour (0xff3ddc6a), juce::Colour (0xffffd23a), juce::Colour (0xffffd23a), juce::Colour (0xffff3a3a) };
            drawLeds (g, lr, 5, th, cols, grS[c]);
        }, [this, c] { return (int) std::lround (grS[c] * 2.0f); });
        addMeter ({ (float) (x + w - 34), (float) faderY + 10.0f, 20.0f, 310.0f }, lvl[c], hold[c]);
    }
    const float mx = (float) masterX, rx = (float) mainX;
    {
        const juce::Rectangle<float> lr (mx + 92.0f, 333.0f, 172.0f, 24.0f);
        addDyn (lr.expanded (3.0f, 2.0f).getSmallestIntegerContainer(), [this, lr] (juce::Graphics& g)
        {
            const float th[5] = { 1.0f, 3.0f, 6.0f, 9.0f, 15.0f };
            const juce::Colour cols[5] = { juce::Colour (0xff3ddc6a), juce::Colour (0xff3ddc6a), juce::Colour (0xffffd23a), juce::Colour (0xffff9a2e), juce::Colour (0xffff3a3a) };
            drawLeds (g, lr, 5, th, cols, gGrS);
        }, [this] { return (int) std::lround (gGrS * 2.0f); });
    }
    {
        addMeter ({ rx + 40.0f, 176.0f, 76.0f, 400.0f }, monLvl, monHold);
        addMeter ({ rx + 106.0f, (float) faderY + 10.0f, 28.0f, 310.0f }, mainLvl, mainHold);
    }
    addDyn ({ masterX + 11, 875, masterW - 22, 110 }, [this, mx] (juce::Graphics& g)
    {

        const juce::Rectangle<float> box (mx + 14.0f, 878.0f, (float) masterW - 28.0f, 104.0f);
        g.setColour (juce::Colour (0xff07080a)); g.fillRoundedRectangle (box, 5.0f);
        g.setColour (juce::Colour (0xff4a4e58)); g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (juce::Colour (0xff9a9ea8)); g.setFont (sectionFont (10.5f).withExtraKerningFactor (0.14f));
        g.drawText ("PEAK", box.withTrimmedLeft (12.0f).withHeight (20.0f).translated (0.0f, 4.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xff5b5f68)); g.setFont (labelFont (9.0f));
        g.drawText ("CLICK = RESET", box.withTrimmedRight (12.0f).withHeight (20.0f).translated (0.0f, 4.0f), juce::Justification::centredRight, false);
        const bool clip = peakHoldDb > -0.05f;
        juce::Colour col (0xff7dff94);
        if (clip) col = juce::Colour (0xffff4a3a); else if (peakHoldDb > -3.0f) col = juce::Colour (0xffffb046);
        g.setColour (peakHoldDb <= -99.0f ? juce::Colour (0xff3d6a48) : col);
        g.setFont (numberFont (50.0f));
        g.drawText (peakHoldDb <= -99.0f ? juce::String::fromUTF8 ("-\xe2\x88\x9e") : juce::String (peakHoldDb, 1), box.withTrimmedLeft (12.0f).withWidth (170.0f).withTrimmedTop (22.0f).withHeight (56.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (11.0f));
        g.drawText ("dBFS", juce::Rectangle<float> (box.getRight() - 56.0f, box.getY() + 44.0f, 48.0f, 16.0f), juce::Justification::centredRight, false);
        for (int k = 0; k < 2; ++k)
        {
            const juce::Rectangle<float> bar (box.getX() + 12.0f, box.getBottom() - 22.0f + (float) k * 8.0f, box.getWidth() - 24.0f, 5.0f);
            g.setColour (juce::Colour (0xff15171b)); g.fillRect (bar);
            const float fr = juce::jlimit (0.0f, 1.0f, (mainLvl[k] + 60.0f) / 60.0f);
            g.setColour (mainLvl[k] > -0.5f ? juce::Colour (0xffff4a3a) : mainLvl[k] > -6.0f ? juce::Colour (0xffffb046) : juce::Colour (0xff3ddc6a));
            g.fillRect (bar.withWidth (bar.getWidth() * fr));
        }
    
    }, [this] { return qdb (peakHoldDb) * 131 + (int) std::lround (juce::jmax (mainLvl[0], mainLvl[1]) * 2.0f) * 7; });
    addDyn ({ masterX + 33, 990, 210, 236 }, [this, mx] (juce::Graphics& g)
    {

        const juce::Rectangle<float> gb (mx + 43.0f, 1000.0f, 190.0f, 190.0f);
        g.setColour (juce::Colour (0xff050608)); g.fillRoundedRectangle (gb.expanded (4.0f), 4.0f);
        g.setColour (juce::Colour (0xff3a3d45)); g.drawRoundedRectangle (gb.expanded (4.0f).reduced (0.5f), 4.0f, 1.0f);
        g.setColour (juce::Colour (0xff111317)); g.fillRect (gb);
        g.setColour (juce::Colour (0xff2a2d34));
        g.drawLine (gb.getX(), gb.getCentreY(), gb.getRight(), gb.getCentreY(), 1.0f); g.drawLine (gb.getCentreX(), gb.getY(), gb.getCentreX(), gb.getBottom(), 1.0f);
        g.drawLine (gb.getX(), gb.getY(), gb.getRight(), gb.getBottom(), 0.8f); g.drawLine (gb.getRight(), gb.getY(), gb.getX(), gb.getBottom(), 0.8f);
        g.setColour (juce::Colour (0xff6b6e75)); g.setFont (labelFont (9.0f));
        g.drawText ("L", juce::Rectangle<float> (gb.getX() + 2.0f, gb.getY() + 1.0f, 12.0f, 11.0f), juce::Justification::centredLeft, false);
        g.drawText ("R", juce::Rectangle<float> (gb.getRight() - 14.0f, gb.getY() + 1.0f, 12.0f, 11.0f), juce::Justification::centredRight, false);
        g.drawText ("M", juce::Rectangle<float> (gb.getCentreX() + 3.0f, gb.getY() + 1.0f, 12.0f, 11.0f), juce::Justification::centredLeft, false);
        g.drawImage (gonioImg, gb, juce::RectanglePlacement::stretchToFit);
        const juce::Rectangle<float> cb (gb.getX(), 1202.0f, gb.getWidth(), 10.0f);
        g.setColour (juce::Colour (0xff07080a)); g.fillRoundedRectangle (cb.expanded (2.0f), 3.0f);
        const float cx0 = cb.getCentreX(), cw = cb.getWidth() * 0.5f * corrS;
        g.setColour (corrS < 0.0f ? juce::Colour (0xffff4a3a) : juce::Colour (0xff3ddc6a));
        g.fillRect (juce::jmin (cx0, cx0 + cw), cb.getY() + 1.0f, std::abs (cw), cb.getHeight() - 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (cx0 - 0.5f, cb.getY() - 2.0f, 1.0f, cb.getHeight() + 4.0f);
        g.setColour (juce::Colour (0xff8d919a)); g.setFont (labelFont (9.0f));
        g.drawText ("-1", juce::Rectangle<float> (cb.getX(), cb.getBottom() + 2.0f, 20.0f, 11.0f), juce::Justification::centredLeft, false);
        g.drawText ("PHASE", juce::Rectangle<float> (cx0 - 25.0f, cb.getBottom() + 2.0f, 50.0f, 11.0f), juce::Justification::centred, false);
        g.drawText ("+1", juce::Rectangle<float> (cb.getRight() - 20.0f, cb.getBottom() + 2.0f, 20.0f, 11.0f), juce::Justification::centredRight, false);
    
    }, [this] { return gonioFrame / 3; });   // el goniometro se refresca a 10 Hz
}

void BigSixAudioProcessorEditor::timerCallback()
{
    if (! isVisible() || (gFsOpen && ! fullInstance)) return;   // con la pantalla completa abierta, la copia de la ventana del host no trabaja
    if (readout.isNotEmpty() && ++readoutAge > 90) { readout = {}; repaint (readoutRect()); }
    using namespace Lay;
    auto upd = [] (float& shown, float& hld, int& age, float linv)
    {
        const float db = juce::Decibels::gainToDecibels (linv, -100.0f);
        // ataque instantaneo; caida lineal y suave (el pico llega por bloques: no se apaga entre bloques)
        if (db > shown) shown = db; else shown = juce::jmax (db, shown - 0.55f);
        if (db >= hld) { hld = db; age = 0; }
        else if (++age > 60) hld = juce::jmax (shown, hld - 0.8f);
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
    {
        constexpr int N = BigSixAudioProcessor::kGonio;
        const int wp = processor.gonioPos.load();
        int n = (wp - gonioRd + N) % N;
        if (n > 400) n = 400;
        juce::Graphics gg (gonioImg);
        gg.setColour (juce::Colour (0xff111317).withAlpha (0.28f)); gg.fillAll();
        const float S = (float) gonioImg.getWidth() * 0.5f;
        gg.setColour (juce::Colour (0xff6dffa0).withAlpha (0.85f));
        for (int i = 0; i < n; ++i)
        {
            const int k = (wp - n + i + N) % N;
            const float l = processor.gonio[0][k], r = processor.gonio[1][k];
            const float mS = (l + r) * 0.7071f, sS = (r - l) * 0.7071f;
            const float px = S + juce::jlimit (-1.0f, 1.0f, sS * 1.6f) * S, py = S - juce::jlimit (-1.0f, 1.0f, mS * 1.6f) * S;
            gg.fillRect (px - 1.2f, py - 1.2f, 2.4f, 2.4f);
        }
        gonioRd = wp;
        if (n > 0) gonioIdle = 0; else ++gonioIdle;
        if (gonioIdle < 40) ++gonioFrame;
        // el numero PEAK se refresca cada 3 s con el pico maximo de esa ventana
        peakWin = juce::jmax (peakWin, juce::jmax (mainLvl[0], mainLvl[1]));
        if (++peakTick >= 180) { peakTick = 0; peakHoldDb = peakWin; peakWin = -100.0f; }
        corrS += 0.25f * (processor.phaseCorr.load() - corrS);
    }
    lufsMS = processor.lufsM.load(); lufsSS = processor.lufsS.load(); lufsIS = processor.lufsI.load(); tpS = processor.tpkMax.load();
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c) { const float gr = processor.chGr[c].load(); grS[c] += (gr > grS[c] ? 0.8f : 0.4f) * (gr - grS[c]); }
    { const float gr = processor.gGr.load(); gGrS += (gr > gGrS ? 0.8f : 0.4f) * (gr - gGrS); }

    if ((++nameTick & 15) == 1)
    {
        bool changed = false;
        for (int c = 0; c < BigSixAudioProcessor::kCh; ++c) { const auto o = processor.apvts.state.getProperty ("name" + juce::String (c), "").toString(); if (o != nameOv[c]) { nameOv[c] = o; changed = true; } }
        for (int c = 0; c < BigSixAudioProcessor::kCh; ++c) { const auto n = processor.senderNames (c); if (n != senderNames[c]) { senderNames[c] = n; changed = true; } }
        if (changed) repaint (0, nameY - kShift, kW, 28);
    }
    for (auto& d : dyns) d->tick();
}

void BigSixAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace Lay;
    g.saveState();
    g.addTransform (juce::AffineTransform::translation (0.0f, (float) -kShift));
    g.drawImageAt (texture, 0, 0);

    auto groove = [&] (float y, float x0, float x1)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawLine (x0, y - 1.5f, x1, y - 1.5f, 1.4f);
        g.setColour (juce::Colour (0xff060708)); g.drawLine (x0, y, x1, y, 1.6f);
        g.setColour (juce::Colours::white.withAlpha (0.28f)); g.drawLine (x0, y + 1.6f, x1, y + 1.6f, 1.2f);
    };
    auto label = [&] (const juce::String& t, float x, float y, float size, juce::Justification j = juce::Justification::centredLeft, float w = 150.0f)
    {
        g.setColour (size >= 14.0f ? juce::Colour (0xfff2f3f5) : juce::Colour (0xffd9dce2));
        g.setFont (sectionFont (size + 1.0f).withExtraKerningFactor (0.06f));
        g.drawText (t, juce::Rectangle<float> (x, y - 10.0f, w, 20.0f), j, false);
    };

    // ---- canales ----
    for (int c = 0; c < BigSixAudioProcessor::kCh; ++c)
    {
        const int x = stripXOf (c), w = stripWOf (c);
        const bool mic = false;
        g.setColour (juce::Colour (0xffe4e6ec)); g.setFont (numberFont (15.0f));
        g.drawText (juce::String (c + 1), juce::Rectangle<float> ((float) x + 8.0f, 142.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
        label ("FILTERS", (float) x + 8.0f, 346.0f, 10.0f); label ("SENDS", (float) x + 8.0f, 462.0f, 10.0f);
        groove (356.0f, (float) x + 4.0f, (float) (x + w) - 6.0f); groove (472.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        label ("EQ", (float) x + 8.0f, 486.0f, 12.0f);
        groove (498.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        label ("HF", (float) x + 8.0f, 530.0f, 10.0f); label ("MF", (float) x + 8.0f, 610.0f, 10.0f); label ("LF", (float) x + 8.0f, 690.0f, 10.0f);
        g.setColour (juce::Colour (0xff6b6e75)); g.setFont (labelFont (9.0f));
        g.drawText ("8K", juce::Rectangle<float> ((float) x + 8.0f, 542.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
        g.drawText ("800", juce::Rectangle<float> ((float) x + 8.0f, 622.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
        g.drawText ("60", juce::Rectangle<float> ((float) x + 8.0f, 702.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
        groove (744.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        label ("COMP", (float) x + 8.0f, 755.0f, 10.0f);
        // fader + medidor
        auto& fs = faders[(size_t) c]->slider;
        drawFaderScale (g, fs);
        g.setColour (juce::Colour (0xffc3c6cd)); g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.12f));
        {
            const juce::String sn = nameOv[c].isNotEmpty() ? nameOv[c] : senderNames[c];
            const juce::String def = "CH " + juce::String (c + 1);
            if (sn.isNotEmpty()) { g.setColour (juce::Colour (0xff66e6a0)); g.setFont (sectionFont (12.5f).withExtraKerningFactor (0.08f)); }
            g.drawText (sn.isNotEmpty() ? sn.toUpperCase() : def, juce::Rectangle<float> ((float) x + 2.0f, (float) nameY, (float) w - 4.0f, 24.0f), juce::Justification::centred, true);
        }
    }

    // ---- VCA general (columna 17) ----
    {
        const int x = stripXOf (BigSixAudioProcessor::kCh), w = stripWOf (BigSixAudioProcessor::kCh);
        g.setColour (juce::Colour (0xffe4e6ec)); g.setFont (numberFont (15.0f));
        g.drawText ("17", juce::Rectangle<float> ((float) x + 8.0f, 142.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xff9fe3b4)); g.setFont (numberFont (46.0f));
        g.drawText ("VCA", juce::Rectangle<float> ((float) x, 380.0f, (float) w, 56.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffc3c6cd)); g.setFont (sectionFont (12.0f).withExtraKerningFactor (0.2f));
        g.drawText ("MASTER", juce::Rectangle<float> ((float) x, 438.0f, (float) w, 18.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (10.0f));
        g.drawText ("MOVES ALL CHANNELS", juce::Rectangle<float> ((float) x + 4.0f, 460.0f, (float) w - 8.0f, 14.0f), juce::Justification::centred, false);
        groove (356.0f, (float) x + 4.0f, (float) (x + w) - 6.0f); groove (486.0f, (float) x + 4.0f, (float) (x + w) - 6.0f);
        drawFaderScale (g, faders[(size_t) BigSixAudioProcessor::kCh]->slider);
        g.setColour (juce::Colour (0xffc3c6cd)); g.setFont (sectionFont (11.0f).withExtraKerningFactor (0.12f));
        g.drawText ("VCA", juce::Rectangle<float> ((float) x + 2.0f, (float) nameY, (float) w - 4.0f, 24.0f), juce::Justification::centred, true);
    }

    // ---- master (centro) ----
    const float mx = (float) masterX;
    label ("G-SERIES BUS COMPRESSOR", mx + 8.0f, 392.0f, 12.0f, juce::Justification::centredLeft, 260.0f);
    {
        const juce::Rectangle<float> lr (mx + 92.0f, 333.0f, 172.0f, 24.0f);
        g.setColour (juce::Colour (0xff7e828b)); g.setFont (labelFont (9.0f));
        const char* nums[5] = { "1", "3", "6", "9", "15" };
        for (int i = 0; i < 5; ++i) g.drawText (nums[i], juce::Rectangle<float> (lr.getX() + lr.getWidth() * (((float) i + 0.5f) / 5.0f) - 10.0f, lr.getBottom() + 1.0f, 20.0f, 12.0f), juce::Justification::centred, false);
    }
    groove (410.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("REVERB  PLATE", mx + 8.0f, 436.0f, 12.0f);
    label ("TIME", mx + 86.0f, 470.0f, 10.0f);
    groove (600.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("DELAY  (TEMPO)", mx + 8.0f, 610.0f, 12.0f);
    groove (770.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("MONITOR SOURCE", mx + 8.0f, 780.0f, 12.0f);
    groove (840.0f, mx + 4.0f, mx + (float) masterW - 6.0f);
    label ("PEAK  /  PHASE", mx + 8.0f, 860.0f, 12.0f);
    // placa con el nombre
    {
        const juce::Rectangle<float> pl (mx + 14.0f, 1230.0f, (float) masterW - 28.0f, 150.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (pl.translated (0.0f, 1.5f).expanded (1.0f), 7.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff111317), 0.0f, pl.getY(), juce::Colour (0xff1c1f25), 0.0f, pl.getBottom(), false));
        g.fillRoundedRectangle (pl, 6.0f);
        g.setColour (juce::Colour (0xff050608)); g.drawRoundedRectangle (pl.reduced (0.5f), 6.0f, 1.2f);
        g.setFont (logoFont (30.0f).withExtraKerningFactor (0.06f));
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawText ("DARK", pl.withHeight (56.0f).translated (0.0f, 12.0f), juce::Justification::centred, false);
        g.drawText ("CONSOLE", pl.withHeight (56.0f).translated (0.0f, 52.0f), juce::Justification::centred, false);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f5f7), 0.0f, pl.getY() + 10.0f, juce::Colour (0xff9fa3ac), 0.0f, pl.getY() + 110.0f, false));
        g.drawText ("DARK", pl.withHeight (56.0f).translated (0.0f, 10.0f), juce::Justification::centred, false);
        g.drawText ("CONSOLE", pl.withHeight (56.0f).translated (0.0f, 50.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xff4fe08a).withAlpha (0.55f));
        g.fillRect (pl.getCentreX() - 60.0f, pl.getBottom() - 22.0f, 120.0f, 1.0f);
        g.setColour (juce::Colour (0xff8d919a)); g.setFont (sectionFont (9.5f).withExtraKerningFactor (0.30f));
        g.drawText ("SUPERANALOGUE MIXER", pl.withTrimmedTop (pl.getHeight() - 20.0f), juce::Justification::centred, false);
    }

    // ---- columna MAIN ----
    const float rx = (float) mainX;
    label ("MASTER", rx + 8.0f, 152.0f, 11.0f);
    groove (606.0f, rx + 4.0f, rx + (float) mainW - 6.0f);
    label ("MAIN BUS", rx + 8.0f, 612.0f, 10.0f);
    groove (770.0f, rx + 4.0f, rx + (float) mainW - 6.0f);
    {
        auto& fs = faders.back()->slider;
        drawFaderScale (g, fs);
        g.setColour (juce::Colour (0xffc3c6cd)); g.setFont (sectionFont (12.0f).withExtraKerningFactor (0.2f));
        g.drawText ("MAIN", juce::Rectangle<float> (rx, (float) nameY, (float) mainW, 24.0f), juce::Justification::centred, false);
    }

    for (auto& k : knobs) drawKnobScale (g, *k);

    // ---- barra inferior ----
    g.setColour (juce::Colour (0xff8a8e97));
    g.setFont (headFont (13.0f).withExtraKerningFactor (0.34f));
    g.drawText ("DARK SHAPE STUDIOS", juce::Rectangle<float> (0.0f, (float) barY, (float) kW, (float) (kHd - barY)), juce::Justification::centred, false);
    g.setColour (juce::Colour (0xff5b5f68)); g.setFont (labelFont (12.0f));
    g.drawText (juce::String::fromUTF8 (DS_VERSION_STRING), juce::Rectangle<float> (16.0f, (float) barY, 260.0f, (float) (kHd - barY)), juce::Justification::centredLeft, false);
    if (readout.isNotEmpty()) { g.setColour (juce::Colour (0xffe9eaec)); g.setFont (labelFont (15.0f)); g.drawText (readout, juce::Rectangle<float> ((float) (kW - 700), (float) barY, 480.0f, (float) (kHd - barY)), juce::Justification::centredRight, false); }
    g.restoreState();
    {
        static const char* lab[4] = { "S", "M", "L", "FULL" };
        for (int i = 0; i < 4; ++i)
            if (! (fullInstance && i < 3))
        {
            auto r = sizeBtn (i).toFloat();
            g.setColour (i == sizeIdx ? juce::Colour (0xffd9dbe0) : juce::Colour (0xff15171b)); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colour (0xff4a4e57)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            g.setColour (i == sizeIdx ? juce::Colour (0xff15171b) : juce::Colour (0xffb9bbc0)); g.setFont (numberFont (i == 3 ? 12.0f : 15.0f));
            g.drawText (fullInstance ? "SALIR" : lab[i], r, juce::Justification::centred, false);
        }
    }
}

