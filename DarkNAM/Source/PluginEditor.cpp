#include "PluginEditor.h"
#include "DarkNAMData.h"

namespace
{
    using R = juce::Rectangle<float>;
    using P = juce::Point<float>;

    const juce::Colour bgTop { 0xff181b21 }, bgBot { 0xff0c0d10 }, panel { 0xff14171c }, screen { 0xff0a0c10 },
                       line { 0xff2a2f38 }, track { 0xff252a32 }, ink { 0xffeef1f6 }, grey { 0xff8a92a0 },
                       dim { 0xff5a6476 }, accent { 0xffb8e04a }, red { 0xffff4a3a };

    const R slot (24, 74, 512, 88), prevBox (424, 98, 32, 40), nextBox (458, 98, 32, 40), clearBox (496, 98, 28, 40),
            powerBox (476, 22, 60, 28), sizeBox (434, 22, 34, 28),
            meterIn (24, 178, 14, 132), meterOut (522, 178, 14, 132);

    constexpr float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
    constexpr float scales[] = { 0.8f, 1.0f, 1.35f };

    juce::Font face (const char* data, int size, float h, float kern)
    {
        // Una sola carga por tipografía
        static std::map<const char*, juce::Typeface::Ptr> cache;
        auto& tf = cache[data];
        if (tf == nullptr)
            tf = juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
        return juce::Font (juce::FontOptions (tf).withHeight (h)).withExtraKerningFactor (kern);
    }
    juce::Font title (float h, float k = 0.08f)  { return face (DarkNAMData::Michroma_ttf, DarkNAMData::Michroma_ttfSize, h, k); }
    juce::Font strong (float h, float k = 0.0f)  { return face (DarkNAMData::BarlowSemiBold_ttf, DarkNAMData::BarlowSemiBold_ttfSize, h, k); }
    juce::Font label (float h, float k = 0.0f)   { return face (DarkNAMData::BarlowMedium_ttf, DarkNAMData::BarlowMedium_ttfSize, h, k); }
    juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
}

//==============================================================================
void DarkNamKnobLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s)
{
    const P c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
    const float r = (float) juce::jmin (w, h) * 0.5f, ring = r * 0.90f, thick = r * 0.08f;
    const float angle = a0 + pos * (a1 - a0);
    const float zero = a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0);
    const juce::PathStrokeType stroke (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, ring, ring, 0.0f, a0, a1, true);
    g.setColour (track);
    g.strokePath (arc, stroke);

    if (std::abs (angle - zero) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (c.x, c.y, ring, ring, 0.0f, juce::jmin (zero, angle), juce::jmax (zero, angle), true);
        g.setColour (accent);
        g.strokePath (value, stroke);
    }

    const float k = r * 0.70f;
    juce::Path body;
    body.addEllipse (R (k * 2, k * 2).withCentre (c));
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), (int) (k * 0.35f), { 0, (int) (k * 0.12f) }).drawForPath (g, body);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff353a44), c.x, c.y - k, juce::Colour (0xff15181d), c.x, c.y + k, false));
    g.fillPath (body);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawEllipse (R (k * 2 - 2, k * 2 - 2).withCentre (c), 1.0f);

    auto polar = [&] (float d) { return P (c.x + std::sin (angle) * d, c.y - std::cos (angle) * d); };
    g.setColour (ink);
    g.drawLine ({ polar (k * 0.42f), polar (k * 0.88f) }, 3.0f);
}

//==============================================================================
DarkNamView::DarkNamView (DarkNamAudioProcessor& p)
    : proc (p), inputAtt (p.apvts, "input", input), outputAtt (p.apvts, "output", output)
{
    for (auto* s : { &input, &output })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (a0, a1, true);
        s->setDoubleClickReturnValue (true, 0.0);
        s->setLookAndFeel (&look);
        s->onValueChange = [this] { repaint(); };
        addAndMakeVisible (s);
    }
    setSize (W, H);
    tick();
    startTimerHz (30);
}

DarkNamView::~DarkNamView()
{
    stopTimer();
    input.setLookAndFeel (nullptr);
    output.setLookAndFeel (nullptr);
}

void DarkNamView::resized()
{
    input.setBounds (juce::Rectangle<int> (104, 104).withCentre ({ 176, 226 }));
    output.setBounds (juce::Rectangle<int> (104, 104).withCentre ({ 384, 226 }));
}

void DarkNamView::tick()
{
    status = proc.getStatus();
    bypassed = proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    std::atomic<float>* src[2] = { &proc.inPeak, &proc.outPeak };
    for (int i = 0; i < 2; ++i)
    {
        const float now = juce::Decibels::gainToDecibels (src[i]->exchange (0.0f), -100.0f);
        db[i] = juce::jmax (now, db[i] - 1.2f);
        if (now >= hold[i])            { hold[i] = now; holdAge[i] = 0; }
        else if (++holdAge[i] > 45)    hold[i] = juce::jmax (-100.0f, hold[i] - 1.0f);
    }
    repaint();
}

//==============================================================================
DarkNamView::Zone DarkNamView::zoneAt (P p) const
{
    if (powerBox.contains (p)) return power;
    if (sizeBox.contains (p))  return size;
    if (status.loaded)
    {
        if (prevBox.contains (p))  return prev;
        if (nextBox.contains (p))  return next;
        if (clearBox.contains (p)) return clear;
    }
    return slot.contains (p) ? file : none;
}

void DarkNamView::mouseMove (const juce::MouseEvent& e)
{
    const auto z = zoneAt (e.position);
    if (z != hover)
    {
        hover = z;
        setMouseCursor (z == none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
        repaint();
    }
}

void DarkNamView::mouseExit (const juce::MouseEvent&) { hover = none; repaint(); }

void DarkNamView::mouseDown (const juce::MouseEvent& e)
{
    switch (zoneAt (e.position))
    {
        case file:  browse(); break;
        case prev:  proc.stepFile (-1); break;
        case next:  proc.stepFile (1); break;
        case clear: proc.unload(); break;
        case size:
            proc.uiSize = (proc.uiSize.load() + 1) % 3;
            if (onSizeChange) onSizeChange();
            break;
        case power:
            if (auto* b = proc.apvts.getParameter ("bypass"))
            {
                b->beginChangeGesture();
                b->setValueNotifyingHost (b->getValue() > 0.5f ? 0.0f : 1.0f);
                b->endChangeGesture();
            }
            break;
        case none: break;
    }
    tick();
}

void DarkNamView::browse()
{
    auto start = status.file.existsAsFile() ? status.file
                                            : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
    chooser = std::make_unique<juce::FileChooser> ("Elige un archivo NAM", start, "*.nam");
    juce::Component::SafePointer<DarkNamView> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File())
                                  safe->proc.loadFile (fc.getResult());
                          });
}

bool DarkNamView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".nam"))
            return true;
    return false;
}

void DarkNamView::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".nam"))
        {
            proc.loadFile (juce::File (f));
            break;
        }
    repaint();
}

//==============================================================================
void DarkNamView::drawMeter (juce::Graphics& g, R b, float level, float peak) const
{
    // -48 a 0 dBFS
    auto yOf = [&] (float v) { return juce::jmap (juce::jlimit (-48.0f, 0.0f, v), -48.0f, 0.0f, b.getBottom(), b.getY()); };
    constexpr int segs = 24;
    const float h = b.getHeight() / (float) segs;
    for (int i = 0; i < segs; ++i)
    {
        const float v = -48.0f + 48.0f * ((float) i + 0.5f) / (float) segs;
        const auto col = v > -3.0f ? red : accent;
        g.setColour (level >= v ? col : col.withAlpha (0.10f));
        g.fillRoundedRectangle (b.getX(), b.getBottom() - h * (float) (i + 1) + 1.0f, b.getWidth(), h - 2.0f, 1.0f);
    }
    if (peak > -48.0f)
    {
        g.setColour (peak >= 0.0f ? red : ink);
        g.fillRect (b.getX(), yOf (peak) - 0.5f, b.getWidth(), 2.0f);
    }
}

void DarkNamView::drawArrow (juce::Graphics& g, R b, bool right, bool enabled, bool over) const
{
    const auto c = b.getCentre();
    const float d = right ? 1.0f : -1.0f;
    juce::Path p;
    p.startNewSubPath (c.x - 4.0f * d, c.y - 7.0f);
    p.lineTo (c.x + 4.0f * d, c.y);
    p.lineTo (c.x - 4.0f * d, c.y + 7.0f);
    g.setColour (! enabled ? line : (over ? accent : grey));
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void DarkNamView::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (bgTop, 0.0f, 0.0f, bgBot, 0.0f, (float) H, false));
    g.fillAll();

    // Encabezado
    g.setColour (ink);
    g.setFont (title (22.0f));
    g.drawText ("DARK NAM", R (24, 18, 260, 36), juce::Justification::centredLeft);

    // S / M / L
    g.setColour (hover == size ? ink : grey);
    g.setFont (strong (14.0f));
    g.drawText (juce::String ("SML").substring (proc.uiSize, proc.uiSize + 1), sizeBox, juce::Justification::centred);
    g.setColour (line.brighter (hover == size ? 0.4f : 0.1f));
    g.drawRoundedRectangle (sizeBox.reduced (1.0f), 13.0f, 1.2f);

    // IN (encendido)
    const bool on = ! bypassed;
    g.setColour (on ? accent.withAlpha (0.14f) : panel);
    g.fillRoundedRectangle (powerBox.reduced (1.0f), 13.0f);
    g.setColour (on ? accent : line.brighter (hover == power ? 0.4f : 0.1f));
    g.drawRoundedRectangle (powerBox.reduced (1.0f), 13.0f, 1.2f);
    g.setColour (on ? accent : dim);
    g.fillEllipse (powerBox.getX() + 13.0f, powerBox.getCentreY() - 3.5f, 7.0f, 7.0f);
    g.setColour (on ? ink : grey);
    g.setFont (strong (14.0f, 0.06f));
    g.drawText ("IN", powerBox.withTrimmedLeft (22.0f).withTrimmedRight (8.0f), juce::Justification::centred);

    // Archivo
    const bool lit = dragging || hover == file;
    g.setColour (screen);
    g.fillRoundedRectangle (slot, 8.0f);
    g.setColour (dragging ? accent : (lit ? line.brighter (0.4f) : line));
    g.drawRoundedRectangle (slot.reduced (0.75f), 8.0f, dragging ? 2.0f : 1.2f);

    if (status.loaded && ! dragging)
    {
        const R text (slot.getX() + 20.0f, slot.getY() + 18.0f, prevBox.getX() - slot.getX() - 30.0f, 28.0f);
        g.setColour (on ? ink : grey);
        g.setFont (strong (23.0f));
        g.drawText (status.name, text, juce::Justification::centredLeft, true);

        g.setFont (label (14.0f, 0.02f));
        const bool bad = status.error.isNotEmpty();
        g.setColour (bad ? red : grey);
        g.drawText (bad ? "No carg" + u8 ("ó: ") + status.error : (status.loading ? u8 ("Cargando…") : status.info),
                    text.translated (0.0f, 28.0f).withHeight (20.0f), juce::Justification::centredLeft, true);

        const bool canStep = ! status.loading && status.file.getParentDirectory().isDirectory();
        drawArrow (g, prevBox, false, canStep, hover == prev);
        drawArrow (g, nextBox, true, canStep, hover == next);

        const auto c = clearBox.getCentre();
        g.setColour (hover == clear ? red : dim);
        g.drawLine (c.x - 5, c.y - 5, c.x + 5, c.y + 5, 2.0f);
        g.drawLine (c.x - 5, c.y + 5, c.x + 5, c.y - 5, 2.0f);
    }
    else
    {
        const bool bad = status.error.isNotEmpty() && ! dragging && ! status.loading;
        g.setColour (dragging ? accent : (lit ? ink : ink.withAlpha (0.85f)));
        g.setFont (strong (21.0f));
        g.drawText (dragging ? u8 ("Suéltalo aquí") : (status.loading ? u8 ("Cargando…") : u8 ("Cargar archivo .nam")),
                    slot.withTrimmedBottom (26.0f).withTrimmedTop (10.0f), juce::Justification::centred);
        g.setColour (bad ? red : grey);
        g.setFont (label (14.0f, 0.02f));
        g.drawText (bad ? "No carg" + u8 ("ó: ") + status.error : u8 ("Haz clic o arrástralo. Sin archivo, el audio pasa limpio"),
                    slot.withTrimmedTop (50.0f).withTrimmedBottom (14.0f).reduced (16.0f, 0.0f), juce::Justification::centred, true);
    }

    // Perillas
    auto readout = [&] (const juce::Slider& s, const char* name)
    {
        const float cx = (float) s.getBounds().getCentreX();
        const double v = s.getValue();
        g.setColour (ink);
        g.setFont (strong (18.0f));
        g.drawText ((v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB", R (120, 20).withCentre ({ cx, 289.0f }), juce::Justification::centred);
        g.setColour (grey);
        g.setFont (title (10.5f, 0.15f));
        g.drawText (name, R (120, 14).withCentre ({ cx, 308.0f }), juce::Justification::centred);
    };
    readout (input, "INPUT");
    readout (output, "OUTPUT");

    drawMeter (g, meterIn, db[0], hold[0]);
    drawMeter (g, meterOut, db[1], hold[1]);
    g.setFont (strong (12.0f));
    for (int i = 0; i < 2; ++i)
    {
        g.setColour (hold[i] >= 0.0f ? red : grey);
        const auto txt = hold[i] > -60.0f ? juce::String (hold[i], 1) : juce::String ("--");
        g.drawText (txt, i == 0 ? R (24, 314, 60, 14) : R (476, 314, 60, 14), i == 0 ? juce::Justification::centredLeft : juce::Justification::centredRight);
    }
    g.setColour (dim);
    g.setFont (label (11.0f, 0.04f));
    g.drawText ("v" JucePlugin_VersionString, R (250, 318, 60, 14), juce::Justification::centred);
}

//==============================================================================
DarkNamAudioProcessorEditor::DarkNamAudioProcessorEditor (DarkNamAudioProcessor& p)
    : AudioProcessorEditor (&p), view (p), proc (p)
{
    addAndMakeVisible (view);
    view.onSizeChange = [this] { applySize(); };
    applySize();
}

void DarkNamAudioProcessorEditor::applySize()
{
    const float s = scales[juce::jlimit (0, 2, proc.uiSize.load())];
    setSize (juce::roundToInt (DarkNamView::W * s), juce::roundToInt (DarkNamView::H * s));
    resized();
}

void DarkNamAudioProcessorEditor::resized()
{
    view.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) DarkNamView::W, (float) getHeight() / (float) DarkNamView::H));
}
