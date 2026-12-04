#include "PluginEditor.h"
#include "DarkLimiterFonts.h"
#include <map>

using namespace LimColours;

namespace
{
    constexpr int kW = 800, kH = 500;

    juce::Typeface::Ptr loadTypeface (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    // Tipografía: Jost (títulos y etiquetas) + dígitos LED de 7 segmentos (números)
    juce::Font fontFrom (const char* data, int size, float h)
    {
        static std::map<const char*, juce::Typeface::Ptr> cache;
        auto it = cache.find (data);
        if (it == cache.end()) it = cache.emplace (data, loadTypeface (data, size)).first;
        return juce::Font (juce::FontOptions (it->second).withHeight (h));
    }
    juce::Font titleFont (float s)  { return fontFrom (DarkLimiterFontData::JostBold_ttf, DarkLimiterFontData::JostBold_ttfSize, s); }
    juce::Font labelFont (float s)  { return fontFrom (DarkLimiterFontData::JostSemiBold_ttf, DarkLimiterFontData::JostSemiBold_ttfSize, s); }
    juce::Font numberFont (float s) { return fontFrom (DarkLimiterFontData::DSEG7ClassicBold_ttf, DarkLimiterFontData::DSEG7ClassicBold_ttfSize, s); }

    // Tapa de fader grafito (estilo consola) con grano, ranuras de agarre en relieve y línea central menta.
    // Se pinta una vez a 4x y se reutiliza.
    juce::Image makeCapImage()
    {
        const int S = 4, W = 26 * S, H = 54 * S;
        juce::Image img (juce::Image::ARGB, W, H, true);
        {
            juce::Graphics g (img);
            const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) W, (float) H);
            // mitad superior algo más clara que la inferior
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff343a41), 0.0f, 0.0f, juce::Colour (0xff2a3036), 0.0f, (float) H * 0.5f, false));
            g.fillRoundedRectangle (r, 3.0f * S);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff24292e), 0.0f, (float) H * 0.5f, juce::Colour (0xff1b1f23), 0.0f, (float) H, false));
            g.fillRect (0.0f, (float) H * 0.5f, (float) W, (float) H * 0.5f - 3.0f * S);
            g.fillRoundedRectangle (0.0f, (float) H - 8.0f * S, (float) W, 8.0f * S, 3.0f * S);
            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < 5; ++i)
                {
                    const float dy = (3.5f + (float) i * 3.0f) * (float) S;
                    const float y = side == 0 ? dy : (float) H - dy - 3.4f * S - 0.0f;
                    g.setColour (juce::Colour (0xff111417));
                    g.fillRect (5.0f * S, y, (float) W - 10.0f * S, 1.1f * S);
                    g.setColour (juce::Colour (0xff4a5259));
                    g.fillRect (5.0f * S, y + 1.1f * S, (float) W - 10.0f * S, 0.6f * S);
                }
            g.setColour (cyan);
            g.fillRect (1.0f * S, (float) H * 0.5f - 1.5f * S, (float) W - 2.0f * S, 3.0f * S);
            g.setColour (juce::Colour (0xff4a5258));
            g.drawRoundedRectangle (r.reduced (0.5f * S), 3.0f * S, 1.0f * S);
        }
        juce::Random rnd (7);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                auto px = bd.getPixelColour (x, y);
                if (px.getAlpha() == 0) continue;
                const float n = (rnd.nextFloat() - 0.5f) * 0.05f;
                bd.setPixelColour (x, y, n >= 0.0f ? px.brighter (n * 1.6f) : px.darker (-n * 1.6f));
            }
        return img;
    }

}

//==============================================================================
void LimiterLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float, float, juce::Slider::SliderStyle,
                                           juce::Slider&)
{
    const float cx = (float) x + (float) width * 0.5f;
    const float top = (float) y + (float) thumbHalf, bottom = (float) (y + height - thumbHalf);

    // ranura oscura, hundida
    g.setColour (juce::Colour (0xff05070b));
    g.fillRoundedRectangle (cx - 3.0f, top - 4.0f, 6.0f, bottom - top + 8.0f, 2.0f);
    g.setColour (juce::Colour (0xff1b2230));
    g.drawRoundedRectangle (cx - 3.0f, top - 4.0f, 6.0f, bottom - top + 8.0f, 2.0f, 1.0f);
    g.setColour (cyan.withAlpha (0.75f));
    g.fillRect (cx - 1.0f, sliderPos, 2.0f, bottom + 2.0f - sliderPos);

    // tapa de fader de consola (estilo SSL): se pinta una vez en una imagen con textura y se reutiliza
    juce::Rectangle<float> cap (cx - 13.0f, sliderPos - (float) thumbHalf, 26.0f, (float) thumbHalf * 2.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 10, { 0, 4 }).drawForRectangle (g, cap.toNearestInt());
    static const juce::Image capImg = makeCapImage();
    g.drawImage (capImg, cap, juce::RectanglePlacement::stretchToFit);
}

void LimButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto b = getLocalBounds().toFloat().reduced (1.5f);
    const bool on = getToggleState();
    g.setColour (on ? cyan.withAlpha (0.16f) : (over ? panel.brighter (0.1f) : panel));
    g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    g.setColour (on ? cyan : line);
    g.drawRoundedRectangle (b, b.getHeight() * 0.5f, 1.3f);
    const auto led = juce::Point<float> (b.getX() + 15.0f, b.getCentreY());
    if (on) { g.setColour (cyan.withAlpha (0.3f)); g.fillEllipse (led.x - 6.0f, led.y - 6.0f, 12.0f, 12.0f); }
    g.setColour (on ? cyan : juce::Colour (0xff3a4355));
    g.fillEllipse (led.x - 3.5f, led.y - 3.5f, 7.0f, 7.0f);
    g.setColour (on ? ink : grey);
    g.setFont (labelFont (14.0f).withExtraKerningFactor (0.1f));
    g.drawText (getButtonText(), b.withTrimmedLeft (24.0f), juce::Justification::centred, false);
}

//==============================================================================
DarkLimiterAudioProcessorEditor::DarkLimiterAudioProcessorEditor (DarkLimiterAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      thresholdAttachment (p.apvts, "threshold", thresholdFader),
      outputAttachment (p.apvts, "ceiling", outputFader),
      bypassAttachment (*p.apvts.getParameter ("bypass"),
                        [this] (float v) { btnIn.setToggleState (v < 0.5f, juce::dontSendNotification); })
{
    auto setupFader = [this] (juce::Slider& s, double resetValue)
    {
        s.setSliderStyle (juce::Slider::LinearVertical);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setDoubleClickReturnValue (true, resetValue);
        s.setLookAndFeel (&laf);
        s.setPopupDisplayEnabled (true, true, this);
        addAndMakeVisible (s);
    };
    setupFader (thresholdFader, 0.0);
    setupFader (outputFader, -0.2);

    btnIn.onClick       = [this] { bypassAttachment.setValueAsCompleteGesture (btnIn.getToggleState() ? 0.0f : 1.0f); };
    addAndMakeVisible (btnIn);

    bypassAttachment.sendInitialUpdate();

    setSize (kW, kH);
    startTimerHz (30);
}

DarkLimiterAudioProcessorEditor::~DarkLimiterAudioProcessorEditor()
{
    thresholdFader.setLookAndFeel (nullptr);
    outputFader.setLookAndFeel (nullptr);
}

void DarkLimiterAudioProcessorEditor::resized()
{
    thresholdFader.setBounds (50, 112, 60, 346);
    outputFader.setBounds (690, 112, 60, 346);
    graphBox = { 190.0f, 78.0f, 420.0f, 220.0f };
    tilesBox = { 190.0f, 312.0f, 420.0f, 96.0f };
    btnIn.setBounds (kW - 116, 14, 90, 30);
}

void DarkLimiterAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    int hit = -1;
    for (int i = 0; i < 2; ++i)
        if (modeButton (i).contains (e.position)) hit = i;
    if (hit < 0) return;
    if (auto* prm = processor.apvts.getParameter ("mode"))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) hit));
        prm->endChangeGesture();
    }
}

void DarkLimiterAudioProcessorEditor::timerCallback()
{
    const float grTarget = processor.gainReductionDb.load();
    grSmoothed += (grTarget > grSmoothed ? 0.6f : 0.12f) * (grTarget - grSmoothed);
    const float pk = processor.outputPeakDb.load();
    peakSmoothed += (pk > peakSmoothed ? 0.8f : 0.10f) * (pk - peakSmoothed);
    // números de los recuadros: más lentos que los medidores
    const float lf = processor.lufsShortTerm.load();
    dispGr  += (grTarget > dispGr ? 0.10f : 0.035f) * (grTarget - dispGr);
    dispPk  += (pk > dispPk ? 0.12f : 0.030f) * (pk - dispPk);
    lufsShown = (lufsShown < -69.0f || lf < -69.0f) ? lf : lufsShown + 0.05f * (lf - lufsShown);
    if (dispPk < -69.0f) dispPk = pk;

    // el historial guarda valores suavizados (ataque rápido, caída lenta) para que el gráfico fluya
    pkLine += (pk > pkLine ? 0.45f : 0.12f) * (pk - pkLine);
    grLine += (grTarget > grLine ? 0.45f : 0.12f) * (grTarget - grLine);
    grHist.push_back (grLine);
    pkHist.push_back (pkLine);
    while (grHist.size() > 300) grHist.pop_front();
    while (pkHist.size() > 300) pkHist.pop_front();
    repaint();
}

void DarkLimiterAudioProcessorEditor::drawFaderScale (juce::Graphics& g, const juce::Slider& s, float minV, float maxV,
                                                      float tickStep, float labelStep, bool labelsOnLeft)
{
    const auto b = s.getBounds().toFloat();
    const float cx = b.getCentreX();
    const float top = b.getY() + (float) LimiterLookAndFeel::thumbHalf;
    const float bottom = b.getBottom() - (float) LimiterLookAndFeel::thumbHalf;
    const float dir = labelsOnLeft ? -1.0f : 1.0f;

    g.setFont (numberFont (13.0f));
    const int steps = (int) std::round ((maxV - minV) / tickStep);
    for (int i = 0; i <= steps; ++i)
    {
        const float v = maxV - (float) i * tickStep;
        const float y = top + (maxV - v) / (maxV - minV) * (bottom - top);
        const bool major = std::abs (std::fmod (std::abs (v) + 0.001f, labelStep)) < 0.01f;
        g.setColour (grey.withAlpha (major ? 0.9f : 0.45f));
        const float x0 = cx + dir * 21.0f, x1 = x0 + dir * (major ? 8.0f : 4.0f);
        g.drawLine (x0, y, x1, y, 1.0f);
        if (major)
        {
            const float tx = x1 + dir * 3.0f;
            g.setColour (grey);
            g.drawText (juce::String ((int) std::round (v)),
                        juce::Rectangle<float> (labelsOnLeft ? tx - 30.0f : tx, y - 8.0f, 30.0f, 16.0f),
                        labelsOnLeft ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
        }
    }
}

void DarkLimiterAudioProcessorEditor::drawVMeter (juce::Graphics& g, juce::Rectangle<float> r, float value,
                                                  float minV, float maxV, bool fromTop, juce::Colour c)
{
    g.setColour (juce::Colour (0xff1b2230));
    g.fillRoundedRectangle (r, 2.0f);
    const float t = juce::jlimit (0.0f, 1.0f, (value - minV) / (maxV - minV));
    const float hgt = r.getHeight() * t;
    g.setColour (c);
    if (fromTop) g.fillRoundedRectangle (r.withHeight (hgt), 2.0f);
    else         g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() - hgt), 2.0f);
}

void DarkLimiterAudioProcessorEditor::drawGraph (juce::Graphics& g)
{
    const auto d = graphBox;
    g.setColour (panel);
    g.fillRoundedRectangle (d, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (d.reduced (0.5f), 8.0f, 1.0f);

    auto gr = d.reduced (12.0f, 12.0f).withTrimmedLeft (22.0f);
    constexpr float lo = -24.0f, hi = 0.0f;
    auto yOf = [&] (float db) { return gr.getBottom() - (juce::jlimit (lo, hi, db) - lo) / (hi - lo) * gr.getHeight(); };

    g.setFont (numberFont (11.0f));
    for (float v = -24.0f; v <= 0.0f; v += 6.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) yOf (v), gr.getX(), gr.getRight());
        g.setColour (grey);
        g.drawText (juce::String ((int) v), juce::Rectangle<float> (d.getX() + 4.0f, yOf (v) - 7.0f, 26.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }


    // historial del pico de salida: línea suave con degradado debajo; el tiempo corre de derecha a izquierda
    auto smoothPath = [] (juce::Path& p, const std::vector<juce::Point<float>>& q, bool moveFirst)
    {
        if (q.empty()) return;
        if (moveFirst) p.startNewSubPath (q[0]); else p.lineTo (q[0]);
        for (size_t i = 1; i + 1 < q.size(); ++i)
        {
            const auto mid = (q[i] + q[i + 1]) * 0.5f;
            p.quadraticTo (q[i], mid);
        }
        p.lineTo (q.back());
    };

    const float stepX = gr.getWidth() / 299.0f;
    if (pkHist.size() > 3)
    {
        std::vector<juce::Point<float>> q;
        const int sz = (int) pkHist.size();
        for (int i = 0; i < sz; i += 3)
            q.push_back ({ gr.getRight() - (float) (sz - 1 - i) * stepX, yOf (pkHist[(size_t) i]) });
        q.push_back ({ gr.getRight(), yOf (pkHist.back()) });

        juce::Path ln, area;
        smoothPath (ln, q, true);
        area = ln;
        area.lineTo (gr.getRight(), gr.getBottom());
        area.lineTo (q.front().x, gr.getBottom());
        area.closeSubPath();
        g.setGradientFill (juce::ColourGradient (cyan.withAlpha (0.28f), 0.0f, gr.getY(), cyan.withAlpha (0.0f), 0.0f, gr.getBottom(), false));
        g.fillPath (area);
        g.setColour (cyan);
        g.strokePath (ln, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    if (grHist.size() > 3)
    {
        std::vector<juce::Point<float>> q;
        const int sz = (int) grHist.size();
        for (int i = 0; i < sz; i += 3)
            q.push_back ({ gr.getRight() - (float) (sz - 1 - i) * stepX,
                           gr.getY() + juce::jlimit (0.0f, 12.0f, grHist[(size_t) i]) / 12.0f * gr.getHeight() * 0.5f });
        q.push_back ({ gr.getRight(), gr.getY() + juce::jlimit (0.0f, 12.0f, grHist.back()) / 12.0f * gr.getHeight() * 0.5f });

        juce::Path p;
        p.startNewSubPath (q.front().x, gr.getY());
        smoothPath (p, q, false);
        p.lineTo (gr.getRight(), gr.getY());
        p.closeSubPath();
        g.setColour (pink.withAlpha (0.45f));
        g.fillPath (p);
    }

    // línea del techo
    const float ceilY = yOf ((float) outputFader.getValue());
    g.setColour (ink.withAlpha (0.7f));
    const float dash[] = { 5.0f, 4.0f };
    g.drawDashedLine (juce::Line<float> (gr.getX(), ceilY, gr.getRight(), ceilY), dash, 2, 1.0f);

    g.setColour (grey);
    g.setFont (labelFont (10.0f).withExtraKerningFactor (0.15f));
    g.drawText ("OUTPUT PEAK", juce::Rectangle<float> (gr.getX() + 4.0f, gr.getBottom() - 16.0f, 100.0f, 14.0f), juce::Justification::centredLeft, false);
    g.setColour (pink);
    g.drawText ("CLIPPING", juce::Rectangle<float> (gr.getRight() - 124.0f, gr.getY() + 2.0f, 120.0f, 14.0f), juce::Justification::centredRight, false);
}

void DarkLimiterAudioProcessorEditor::drawTile (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title,
                                                const juce::String& value, const juce::String& unit, juce::Colour c)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    g.setColour (grey);
    g.setFont (labelFont (11.0f).withExtraKerningFactor (0.18f));
    g.drawText (title, r.withTrimmedTop (10.0f).withHeight (16.0f), juce::Justification::centred, false);
    g.setColour (c);
    g.setFont (numberFont (38.0f));
    g.drawText (value, r.withTrimmedTop (30.0f).withHeight (44.0f), juce::Justification::centred, false);
    g.setColour (grey);
    g.setFont (labelFont (12.0f).withExtraKerningFactor (0.15f));
    g.drawText (unit, r.withTrimmedTop (76.0f).withHeight (18.0f), juce::Justification::centred, false);
}

void DarkLimiterAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setGradientFill (juce::ColourGradient (bg.brighter (0.04f), 0.0f, 0.0f, bg, 0.0f, h, false));
    g.fillAll();

    // barra superior
    g.setColour (juce::Colour (0xff10141c));
    g.fillRect (0.0f, 0.0f, w, 58.0f);
    g.setColour (line);
    g.drawHorizontalLine (58, 0.0f, w);
    g.setColour (cyan);
    g.fillRoundedRectangle (24.0f, 20.0f, 4.0f, 20.0f, 2.0f);
    g.setColour (ink);
    g.setFont (titleFont (17.0f).withExtraKerningFactor (0.1f));
    g.drawText ("DARK LIMITER", 38, 16, 260, 28, juce::Justification::centredLeft);
    g.setColour (grey);
    g.setFont (labelFont (11.0f).withExtraKerningFactor (0.25f));

    // versión (barra superior) + modo del clipper (centrado bajo los medidores; clic para cambiarlo)
    {
        static const char* names[2] = { "1", "2" };
        const int mode = juce::jlimit (0, 1, juce::roundToInt (processor.apvts.getRawParameterValue ("mode")->load()));
        g.setFont (labelFont (12.0f).withExtraKerningFactor (0.08f));
        g.setColour (grey);
        g.drawText ("v2.0", (int) w - 24 - 120 - 100, 16, 100, 28, juce::Justification::centredRight, false);

        const auto mb = modeBox.toFloat();
        g.setColour (grey);
        g.setFont (labelFont (10.0f).withExtraKerningFactor (0.3f));
        g.drawText ("MODO", mb.withHeight (14.0f), juce::Justification::centred, false);
        for (int i = 0; i < 2; ++i)
        {
            const auto pill = modeButton (i);
            const bool on = (mode == i);
            g.setColour (on ? cyan : panel);
            g.fillRoundedRectangle (pill, 8.0f);
            g.setColour (on ? cyan : line);
            g.drawRoundedRectangle (pill, 8.0f, 1.2f);
            g.setColour (on ? bg : grey);
            g.setFont (titleFont (16.0f));
            g.drawText (names[i], pill, juce::Justification::centred, false);
        }
    }

    drawGraph (g);

    const bool valid = lufsShown > -69.0f;
    const float tw = (tilesBox.getWidth() - 20.0f) / 3.0f;
    drawTile (g, tilesBox.withWidth (tw), "SHORT TERM", valid ? juce::String (lufsShown, 1) : juce::String ("--.-"), "LUFS", cyan);
    drawTile (g, tilesBox.withWidth (tw).translated (tw + 10.0f, 0.0f), "CLIPPING", juce::String (dispGr, 1), "dB", pink);
    drawTile (g, tilesBox.withWidth (tw).translated ((tw + 10.0f) * 2.0f, 0.0f), "OUTPUT PEAK",
              dispPk > -69.0f ? juce::String (dispPk, 1) : juce::String ("--.-"), "dBFS",
              dispPk > -0.05f ? pink : green);

    // faders
    drawFaderScale (g, thresholdFader, -20.0f, 0.0f, 1.0f, 5.0f, true);
    drawFaderScale (g, outputFader, -12.0f, 0.0f, 1.0f, 2.0f, false);

    const float tY = (float) thresholdFader.getY() + (float) LimiterLookAndFeel::thumbHalf;
    const float tH = (float) thresholdFader.getHeight() - 2.0f * (float) LimiterLookAndFeel::thumbHalf;
    drawVMeter (g, { (float) thresholdFader.getRight() + 18.0f, tY, 6.0f, tH }, grSmoothed, 0.0f, 12.0f, true, pink);
    drawVMeter (g, { (float) outputFader.getX() - 24.0f, tY, 6.0f, tH }, peakSmoothed, -24.0f, 0.0f, false, peakSmoothed > -0.05f ? pink : cyan);

    auto drawFaderTitle = [&] (const juce::Slider& s, const juce::String& name, const juce::String& value)
    {
        const float cx = (float) s.getBounds().getCentreX();
        g.setColour (grey);
        g.setFont (labelFont (12.0f).withExtraKerningFactor (0.2f));
        g.drawText (name, juce::Rectangle<float> (140.0f, 18.0f).withCentre ({ cx, 70.0f }), juce::Justification::centred, false);
        g.setColour (ink);
        g.setFont (numberFont (22.0f));
        g.drawText (value, juce::Rectangle<float> (70.0f, 28.0f).withCentre ({ cx - 14.0f, 96.0f }), juce::Justification::centredRight, false);
        g.setFont (labelFont (12.0f).withExtraKerningFactor (0.1f));
        g.setColour (grey);
        g.drawText ("dB", juce::Rectangle<float> (26.0f, 28.0f).withCentre ({ cx + 34.0f, 97.0f }), juce::Justification::centredLeft, false);
    };
    drawFaderTitle (thresholdFader, "THRESHOLD", juce::String (thresholdFader.getValue(), 1));
    drawFaderTitle (outputFader, "OUTPUT", juce::String (outputFader.getValue(), 1));

    g.setColour (juce::Colour (0xff4b5466));
    g.setFont (labelFont (10.0f).withExtraKerningFactor (0.3f));
    g.drawText ("DARK SHAPE STUDIOS", juce::Rectangle<float> (0.0f, h - 28.0f, w, 14.0f), juce::Justification::centred, false);
}
