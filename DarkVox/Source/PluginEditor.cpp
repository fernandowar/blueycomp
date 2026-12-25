#include "PluginEditor.h"
#include "DarkVoxFonts.h"
using namespace VoxCol;

namespace
{
    constexpr int kW = 960, kH = 560, kStrip = 344;
    constexpr float kPiF = juce::MathConstants<float>::pi;
    juce::Font mk (const char* d, int n, float h, juce::Typeface::Ptr& tf) { if (tf == nullptr) tf = juce::Typeface::createSystemTypefaceFor (d, (size_t) n); return juce::Font (juce::FontOptions (tf).withHeight (h)); }
    juce::Font semi (float h) { static juce::Typeface::Ptr t; return mk (DarkVoxFontData::BarlowSemiBold_ttf, DarkVoxFontData::BarlowSemiBold_ttfSize, h, t); }
    juce::Font med  (float h) { static juce::Typeface::Ptr t; return mk (DarkVoxFontData::BarlowMedium_ttf, DarkVoxFontData::BarlowMedium_ttfSize, h, t); }
    juce::Font logo (float h) { static juce::Typeface::Ptr t; return mk (DarkVoxFontData::TomorrowSemiBold_ttf, DarkVoxFontData::TomorrowSemiBold_ttfSize, h, t); }
    juce::Point<float> polar (juce::Point<float> c, float a, float r) { return { c.x + std::sin (a) * r, c.y - std::cos (a) * r }; }
    const juce::Point<float> kRing { 190.0f, 198.0f };
}

//==============================================================================
VoxLookAndFeel::VoxLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, panel); setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, amber); setColour (juce::PopupMenu::highlightedTextColourId, bg);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panel); setColour (juce::TooltipWindow::textColourId, text); setColour (juce::TooltipWindow::outlineColourId, off);
}

void VoxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s)
{
    const juce::Point<float> c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
    const float R = (float) juce::jmin (w, h) * 0.5f - 2.0f, ang = a0 + pos * (a1 - a0);
    const bool on = (bool) s.getProperties().getWithDefault ("on", true);
    // escala: rayas que se encienden hasta el valor
    const int ticks = R > 45 ? 41 : 25;
    for (int i = 0; i < ticks; ++i)
    {
        const float p = (float) i / (float) (ticks - 1), a = a0 + p * (a1 - a0);
        const bool lit = on && p <= pos + 0.001f && pos > 0.001f;
        g.setColour (lit ? amber : off.withAlpha (0.75f));
        g.drawLine ({ polar (c, a, R - R * 0.10f), polar (c, a, R) }, R > 45 ? 2.4f : 1.9f);
    }
    // cuerpo: goma negra con borde torneado
    const float r = R * 0.78f;
    juce::Path body; body.addEllipse (c.x - r, c.y - r, r * 2, r * 2);
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), (int) (R * 0.35f), { 0, (int) (R * 0.14f) }).drawForPath (g, body);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4b4944), c.x, c.y - r, juce::Colour (0xff0e0e0d), c.x, c.y + r, false)); g.fillPath (body);
    const int flutes = R > 45 ? 44 : 30;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    for (int i = 0; i < flutes; ++i) { const float a = ang + 2 * kPiF * (float) i / (float) flutes; g.drawLine ({ polar (c, a, r * 0.89f), polar (c, a, r * 0.99f) }, 1.3f); }
    const float r2 = r * 0.85f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff34322e), c.x, c.y - r2, juce::Colour (0xff1d1c1a), c.x, c.y + r2, false)); g.fillEllipse (c.x - r2, c.y - r2, r2 * 2, r2 * 2);
    g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawEllipse (c.x - r2, c.y - r2, r2 * 2, r2 * 2, 1.0f);
    g.setColour (on ? text : dim.withAlpha (0.6f));
    const float lw = juce::jmax (2.4f, R * 0.065f);
    juce::Path p; p.addRoundedRectangle (-lw * 0.5f, -r2 * 0.92f, lw, r2 * 0.46f, lw * 0.5f); g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c));
}

// controles secundarios (LOW CUT, DE-ESS): barra horizontal fina
void VoxLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h * 0.5f, l = (float) x, r = (float) (x + w); const bool lit = s.getValue() > s.getMinimum() + 0.5;
    g.setColour (juce::Colour (0xff0b0b0a)); g.fillRoundedRectangle (l, cy - 3, r - l, 6, 3);
    g.setColour (off); g.drawRoundedRectangle (l, cy - 3, r - l, 6, 3, 1.0f);
    if (lit) { g.setColour (amber); g.fillRoundedRectangle (l, cy - 3, juce::jmax (6.0f, pos - l), 6, 3); }
    const float gr = (float) (double) s.getProperties().getWithDefault ("gr", 0.0);        // reduccion actual del de-esser
    if (gr > 0.01f) { g.setColour (teal); g.fillRoundedRectangle (l, cy + 7, (r - l) * juce::jlimit (0.0f, 1.0f, gr), 3, 1.5f); }
    const juce::Rectangle<float> t (juce::jlimit (l, r - 12, pos - 6), cy - 9, 12, 18);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4b4944), t.getX(), t.getY(), juce::Colour (0xff1d1c1a), t.getX(), t.getBottom(), false)); g.fillRoundedRectangle (t, 3);
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (t, 3, 1.0f);
    g.setColour (lit ? text : dim); g.fillRect (t.getCentreX() - 1.0f, cy - 5.5f, 2.0f, 11.0f);
}

juce::Font VoxLookAndFeel::getComboBoxFont (juce::ComboBox&) { return semi (19.0f); }
juce::Font VoxLookAndFeel::getPopupMenuFont() { return semi (17.0f); }
void VoxLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h) { g.fillAll (panel); g.setColour (off); g.drawRect (0, 0, w, h); }
void VoxLookAndFeel::positionComboBoxText (juce::ComboBox& b, juce::Label& l) { l.setBounds (10, 1, b.getWidth() - 32, b.getHeight() - 2); l.setFont (getComboBoxFont (b)); }
void VoxLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (juce::Colour (0xff0b0b0a)); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (b.isMouseOver (true) ? dim : off); g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path p; const float cx = (float) w - 16.0f, cy = (float) h * 0.5f; p.startNewSubPath (cx - 4.5f, cy - 2.5f); p.lineTo (cx, cy + 2.5f); p.lineTo (cx + 4.5f, cy - 2.5f);
    g.setColour (dim); g.strokePath (p, juce::PathStrokeType (1.8f));
}

void VoxLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool)
{
    const auto style = b.getProperties()["style"].toString(); const bool on = b.getToggleState();
    const auto r = b.getLocalBounds().toFloat().reduced (0.75f);
    if (style == "title")
    {
        const float d = 9.0f, cy = r.getCentreY();
        if (on) { g.setColour (amber.withAlpha (0.22f)); g.fillEllipse (r.getX() - 1.0f, cy - d * 0.5f - 3.0f, d + 6.0f, d + 6.0f); }
        g.setColour (on ? amber : off); g.fillEllipse (r.getX() + 2.0f, cy - d * 0.5f, d, d);
        return;
    }
    if (style == "size") return;
    if (style == "power")
    {
        g.setColour (on ? (over ? dim : off) : amber); const auto c = r.getCentre(); /* encendido = sin bypass */ juce::Path p; p.addCentredArc (c.x, c.y + 1.0f, 8.0f, 8.0f, 0, 0.65f, 2 * kPiF - 0.65f, true);
        p.startNewSubPath (c.x, c.y - 9.0f); p.lineTo (c.x, c.y - 1.0f); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); return;
    }
    g.setColour (on ? amber : juce::Colour (0xff0b0b0a)); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? amber.brighter (0.3f) : (over ? dim : off)); g.drawRoundedRectangle (r, 4.0f, 1.0f);
}
void VoxLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    const auto style = b.getProperties()["style"].toString(); const bool on = b.getToggleState();
    if (style == "power") return;
    if (style == "title") { g.setFont (semi (17.0f)); g.setColour (on ? text : (over ? dim : dim.withAlpha (0.7f))); g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (20), juce::Justification::centredLeft, false); return; }
    if (style == "size")  { g.setFont (semi (14.0f)); g.setColour (on ? amber : (over ? text : dim)); g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false); return; }
    g.setFont (semi (15.0f)); g.setColour (on ? bg : text); g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
void DarkVoxAudioProcessorEditor::knob (const char* id, const char* title, int x, int y, int r, const char* onId, double reset)
{
    auto k = std::make_unique<Knob>(); k->title = title; k->c = { x, y }; k->r = r; k->onId = onId;
    k->s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->s.setRotaryParameters (VoxLookAndFeel::a0, VoxLookAndFeel::a1, true); k->s.setLookAndFeel (&laf); k->s.setName (id); k->s.setTitle (title);
    addAndMakeVisible (k->s); k->att = std::make_unique<APVTS::SliderAttachment> (processor.apvts, id, k->s); k->s.setDoubleClickReturnValue (true, reset);
    k->s.setBounds (x - r, y - r, r * 2, r * 2);
    k->s.onValueChange = [this, p = k.get()] { repaint (p->c.x - 60, p->c.y - p->r - 26, 120, p->r * 2 + 52); };
    knobs.push_back (std::move (k));
}

void DarkVoxAudioProcessorEditor::bar (const char* id, const char* title, juce::Rectangle<int> b, double reset)
{
    auto k = std::make_unique<Knob>(); k->title = title; k->bar = true;
    k->s.setSliderStyle (juce::Slider::LinearHorizontal); k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); k->s.setLookAndFeel (&laf); k->s.setName (id); k->s.setTitle (title);
    addAndMakeVisible (k->s); k->att = std::make_unique<APVTS::SliderAttachment> (processor.apvts, id, k->s); k->s.setDoubleClickReturnValue (true, reset); k->s.setBounds (b);
    k->s.onValueChange = [this, p = k.get()] { repaint (p->s.getBounds().expanded (90, 26)); };
    knobs.push_back (std::move (k));
}

juce::TextButton& DarkVoxAudioProcessorEditor::toggle (const char* id, const juce::String& t, juce::Rectangle<int> b, const char* style, bool)
{
    auto x = std::make_unique<Btn>(); x->b.setButtonText (t); x->b.setClickingTogglesState (true); x->b.setLookAndFeel (&laf); x->b.getProperties().set ("style", style); x->b.setBounds (b);
    addAndMakeVisible (x->b); x->att = std::make_unique<APVTS::ButtonAttachment> (processor.apvts, id, x->b); btns.push_back (std::move (x)); return btns.back()->b;
}

DarkVoxAudioProcessorEditor::DarkVoxAudioProcessorEditor (DarkVoxAudioProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    tips.setLookAndFeel (&laf);
    toggle ("tune", "TUNE", { 26, 66, 90, 26 }, "title");
    knob ("retune", "RETUNE", 442, 196, 72, "tune", 10); knob ("human", "HUMANIZE", 590, 214, 40, "tune", 30);

    for (auto* b : { &keyBox, &scaleBox }) { b->setLookAndFeel (&laf); addAndMakeVisible (*b); }
    keyBox.addItemList (DarkVoxAudioProcessor::keyNames(), 1); scaleBox.addItemList (DarkVoxAudioProcessor::scaleNames(), 1);
    keyBox.setTitle ("Key"); scaleBox.setTitle ("Scale");
    keyBox.setBounds (688, 100, 76, 34); scaleBox.setBounds (772, 100, 162, 34);
    keyAtt = std::make_unique<APVTS::ComboBoxAttachment> (processor.apvts, "key", keyBox); scaleAtt = std::make_unique<APVTS::ComboBoxAttachment> (processor.apvts, "scale", scaleBox);
    toggle ("autokey", "AUTO KEY", { 688, 152, 112, 34 }, "pill").setTooltip (juce::String::fromUTF8 ("Escucha la voz, o el beat por sidechain, y pone la escala sola"));
    toggle ("live", "LIVE", { 688, 284, 76, 30 }, "pill").setTooltip (juce::String::fromUTF8 ("Baja latencia para grabar. Apágalo para mezclar"));

    const int y = kStrip + 14, ky = kStrip + 108;
    toggle ("comp", "COMP", { 26, y, 80, 24 }, "title"); toggle ("limit", "LIMIT", { 190, y, 62, 24 }, "pill");
    knob ("peak", "PEAK RED.", 76, ky, 42, "comp", 0); knob ("gain", "GAIN", 198, ky, 34, "comp", 0);
    toggle ("airon", "AIR", { 292, y, 70, 24 }, "title"); knob ("airmid", "MID", 313, ky - 14, 31, "airon", 0); knob ("airhigh", "HIGH", 379, ky - 14, 31, "airon", 0);
    bar ("deess", "DE-ESS", { 286, 522, 120, 28 }, 0); bar ("lowcut", "LOW CUT", { 422, 304, 164, 26 }, 20);
    toggle ("dly", "DELAY", { 434, y, 80, 24 }, "title"); knob ("dlymix", "MIX", 482, ky, 42, "dly", 0); knob ("dlyfb", "FEEDBACK", 594, ky, 34, "dly", 30);
    toggle ("rev", "PLATE", { 676, y, 80, 24 }, "title"); knob ("revmix", "MIX", 730, ky, 42, "rev", 0);
    knob ("out", "OUTPUT", 860, ky, 34, "", 0);

    int gx = 540;
    for (auto* b : { &div4, &div8 }) { b->setLookAndFeel (&laf); b->getProperties().set ("style", "pill"); b->setBounds (gx, y, 48, 24); gx += 52; addAndMakeVisible (*b); }
    divAtt = std::make_unique<juce::ParameterAttachment> (*processor.apvts.getParameter ("dlydiv"), [this] (float x) { div4.setToggleState (x < 0.5f, juce::dontSendNotification); div8.setToggleState (x > 0.5f, juce::dontSendNotification); });
    div4.onClick = [this] { divAtt->setValueAsCompleteGesture (0); }; div8.onClick = [this] { divAtt->setValueAsCompleteGesture (1); }; divAtt->sendInitialUpdate();

    sizeIdx = juce::jlimit (0, 2, (int) processor.apvts.state.getProperty ("uiSize", 1));
    for (int i = 0; i < 3; ++i)
    {
        auto& b = sizes[i]; b.setButtonText (juce::StringArray { "S", "M", "L" }[i]); b.setLookAndFeel (&laf); b.getProperties().set ("style", "size"); b.setBounds (820 + i * 26, 14, 24, 24); b.setToggleState (i == sizeIdx, juce::dontSendNotification); addAndMakeVisible (b);
        b.onClick = [this, i] { sizeIdx = i; processor.apvts.state.setProperty ("uiSize", i, nullptr); for (int j = 0; j < 3; ++j) sizes[j].setToggleState (j == i, juce::dontSendNotification); applySize(); };
    }
    auto& pw = toggle ("bypass", "", { 908, 10, 32, 32 }, "power"); pw.setTooltip ("Bypass"); pw.setTitle ("Bypass");

    // fondo
    back = juce::Image (juce::Image::RGB, kW * 2, kH * 2, false);
    {
        juce::Graphics g (back); g.addTransform (juce::AffineTransform::scale (2.0f)); g.fillAll (bg);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff211f1c), 190, 190, bg, 640, 420, true)); g.fillRect (0, 52, kW, kStrip - 52);
        g.setColour (panel); g.fillRect (0, kStrip, kW, kH - kStrip); g.setColour (juce::Colour (0xff0c0c0b)); g.fillRect (0, 0, kW, 52);
        g.setColour (line); g.fillRect (0, 52, kW, 1); g.fillRect (0, kStrip, kW, 1);
        for (int x : { 274, 416, 658, 802 }) g.fillRect (x, kStrip + 16, 1, kH - kStrip - 32);
        juce::Image::BitmapData bd (back, juce::Image::BitmapData::readWrite); juce::Random rnd (3);
        for (int yy = 0; yy < bd.height; ++yy) for (int xx = 0; xx < bd.width; ++xx) { auto c = bd.getPixelColour (xx, yy); const int n = rnd.nextInt (7) - 3; auto q = [n] (int a) { return (juce::uint8) juce::jlimit (0, 255, a + n); }; bd.setPixelColour (xx, yy, juce::Colour (q (c.getRed()), q (c.getGreen()), q (c.getBlue()))); }
    }
    setOpaque (true); setSize (kW, kH); applySize(); timerCallback(); startTimerHz (30);
}

DarkVoxAudioProcessorEditor::~DarkVoxAudioProcessorEditor()
{
    stopTimer(); tips.setLookAndFeel (nullptr); for (auto& k : knobs) k->s.setLookAndFeel (nullptr); for (auto& b : btns) b->b.setLookAndFeel (nullptr);
    keyBox.setLookAndFeel (nullptr); scaleBox.setLookAndFeel (nullptr); div4.setLookAndFeel (nullptr); div8.setLookAndFeel (nullptr); for (auto& b : sizes) b.setLookAndFeel (nullptr);
}
void DarkVoxAudioProcessorEditor::resized() {}

void DarkVoxAudioProcessorEditor::timerCallback()
{
    inMidi = processor.uiIn.load(); outNote = processor.uiOut.load();
    if (inMidi >= 0) { voicedAge = 0; shownIn = shownIn < 0 || std::abs (inMidi - shownIn) > 2 ? inMidi : shownIn + 0.5f * (inMidi - shownIn); lastNote = (int) outNote; } else ++voicedAge;
    const float g1 = processor.uiGr.exchange (0.0f); gr += (g1 > gr ? 0.7f : 0.25f) * (g1 - gr);
    auto m = [] (float& s, float pk) { const float d = juce::Decibels::gainToDecibels (pk, -90.0f); s = d > s ? d : juce::jmax (d, s - 1.6f); };
    m (mIn, processor.inPk.exchange (0)); m (mOut, processor.outPk.exchange (0));
    for (auto& k : knobs) if (k->onId.isNotEmpty()) { const bool on = isOn (k->onId); if ((bool) k->s.getProperties().getWithDefault ("on", true) != on) { k->s.getProperties().set ("on", on); k->s.repaint(); repaint (k->c.x - 60, k->c.y - k->r - 26, 120, k->r * 2 + 52); } }
    ess = juce::jmax (processor.uiEss.exchange (0.0f), ess * 0.8f); for (auto& k : knobs) if (k->bar && k->s.getName() == "deess") { k->s.getProperties().set ("gr", (double) (ess / 18.0f)); k->s.repaint(); }
    repaint (40, 52, 310, 290); repaint (684, 190, 260, 90); repaint (26, 516, 240, 30); repaint (900, kStrip + 10, 50, 200); repaint (590, 520, 60, 24);
}

void DarkVoxAudioProcessorEditor::drawRing (juce::Graphics& g)
{
    const int key = (int) processor.apvts.getRawParameterValue ("key")->load(), mask = DarkVoxAudioProcessor::scaleMask (key, (int) processor.apvts.getRawParameterValue ("scale")->load());
    const bool on = isOn ("tune"), live = on && voicedAge < 12; const float R = 124, r = 92, step = kPiF / 6.0f;
    const int cur = live && lastNote >= 0 ? lastNote % 12 : -1;
    for (int i = 0; i < 12; ++i)
    {
        const float a = (float) i * step; const bool in = ((mask >> i) & 1) != 0, hit = i == cur;
        juce::Path p; p.addPieSegment (kRing.x - R, kRing.y - R, R * 2, R * 2, a - step * 0.5f + 0.022f, a + step * 0.5f - 0.022f, r / R);
        if (hit) { g.setColour (amber.withAlpha (0.16f)); g.strokePath (p, juce::PathStrokeType (9.0f)); }
        g.setColour (hit ? amber : in ? juce::Colour (0xff3a3731) : juce::Colour (0xff181716)); g.fillPath (p);
        if (! in) { g.setColour (line); g.strokePath (p, juce::PathStrokeType (1.0f)); }
        const auto c = polar (kRing, a, (R + r) * 0.5f);
        g.setFont (semi (i == key ? 19.0f : 16.0f)); g.setColour (hit ? bg : in ? (on ? text : dim) : off);
        g.drawText (DarkVoxAudioProcessor::keyNames()[i], juce::Rectangle<float> (36, 22).withCentre (c), juce::Justification::centred, false);
        if (i == key && ! hit) { g.setColour (amber); g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (polar (kRing, a, R + 8))); }
    }
    if (live && shownIn >= 0)   // aguja: nota que realmente se esta cantando
    {
        const float a = std::fmod (shownIn, 12.0f) * step;
        juce::Path n; const auto t = polar (kRing, a, r - 3), b1 = polar (kRing, a - 0.085f, r - 19), b2 = polar (kRing, a + 0.085f, r - 19); n.addTriangle (t.x, t.y, b1.x, b1.y, b2.x, b2.y);
        g.setColour (teal); g.fillPath (n);
    }
    const auto c = kRing;
    if (live && lastNote >= 0)
    {
        g.setFont (logo (54)); g.setColour (amber); g.drawText (DarkVoxAudioProcessor::keyNames()[lastNote % 12], juce::Rectangle<float> (130, 60).withCentre (c.translated (0, -8)), juce::Justification::centred, false);
        const int cents = (int) std::lround ((shownIn - (float) lastNote) * 100.0f);
        g.setFont (semi (16)); g.setColour (teal); g.drawText ((cents > 0 ? "+" : "") + juce::String (cents) + " cents", juce::Rectangle<float> (110, 20).withCentre (c.translated (0, 32)), juce::Justification::centred, false);
    }
    else { g.setFont (med (16)); g.setColour (dim); g.drawText (on ? "Esperando voz" : "Tune apagado", juce::Rectangle<float> (140, 22).withCentre (c), juce::Justification::centred, false); }
}

void DarkVoxAudioProcessorEditor::drawKeyStatus (juce::Graphics& g)
{
    const bool on = isOn ("autokey"); const int fk = processor.foundKey.load(); const float conf = processor.keyConfidence.load();
    juce::String a, b; juce::String name;
    if (fk >= 0) { const bool mi = processor.foundMinor.load(); const auto& kn = DarkVoxAudioProcessor::keyNames(); name = kn[fk] + (mi ? " Minor" : " Major") + " / " + kn[(fk + (mi ? 3 : 9)) % 12] + (mi ? " Major" : " Minor"); }
    if (on) { a = processor.keyFromSidechain.load() ? "Escuchando el beat (sidechain)" : "Escuchando la voz"; b = fk >= 0 ? name + "  " + juce::String ((int) std::lround (conf * 100)) + "%" : "Dale play a la pista"; }
    else if (fk >= 0) { a = "Escala detectada y fijada"; b = name; } else { a = "Escala manual"; b = juce::String::fromUTF8 ("Prende AUTO KEY para detectarla"); }
    g.setFont (med (15)); g.setColour (dim); g.drawText (a, 688, 194, 250, 20, juce::Justification::centredLeft, false);
    g.setFont (semi (17)); g.setColour (text); g.drawText (b, 688, 213, 250, 22, juce::Justification::centredLeft, false);
    // 12 barras del cromatismo escuchado -> confianza
    const juce::Rectangle<float> bar (688, 243, 246, 4); g.setColour (juce::Colour (0xff0b0b0a)); g.fillRoundedRectangle (bar, 2); if (on || fk >= 0) { g.setColour (amber); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, conf)), 2); }
}

void DarkVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImage (back, getLocalBounds().toFloat());
    g.setFont (logo (27)); g.setColour (text); g.drawText ("DARK", 26, 10, 90, 32, juce::Justification::centredLeft, false);
    const float dw = juce::GlyphArrangement::getStringWidth (logo (27), "DARK "); g.setColour (amber); g.drawText ("VOX", 26 + (int) dw, 10, 90, 32, juce::Justification::centredLeft, false);
    g.setFont (med (14)); g.setColour (dim); g.drawText ("v0.3", 150, 15, 40, 24, juce::Justification::centredLeft, false); g.drawText ("Dark Shape Studios", 640, 14, 164, 24, juce::Justification::centredRight, false);

    drawRing (g); drawKeyStatus (g);
    g.setFont (semi (14)); g.setColour (dim); g.drawText ("KEY", 688, 76, 60, 20, juce::Justification::centredLeft, false); g.drawText ("SCALE", 772, 76, 80, 20, juce::Justification::centredLeft, false);
    g.setFont (med (14)); g.drawText (isOn ("live") ? "Para grabar: 4 ms" : "Para mezclar: 31 ms", 774, 284, 170, 30, juce::Justification::centredLeft, false);

    for (auto& k : knobs)
    {
        if (k->bar)
        {
            auto* p = processor.apvts.getParameter (k->s.getName()); auto t = p->getCurrentValueAsText(); if (p->getLabel().isNotEmpty() && t != "OFF") t << " " << p->getLabel(); if (t == "0") t = "OFF";
            const auto b = k->s.getBounds().reduced (6, 0); const bool side = b.getY() < kStrip;           // LOW CUT lleva el texto a los lados
            g.setFont (semi (14)); g.setColour (dim); g.drawText (k->title, side ? b.getX() - 78 : b.getX(), side ? b.getY() : b.getY() - 17, 74, side ? b.getHeight() : 18, juce::Justification::centredLeft, false);
            g.setFont (semi (15)); g.setColour (t == "OFF" ? dim : text); g.drawText (t, side ? b.getRight() + 10 : b.getRight() - 60, side ? b.getY() : b.getY() - 17, 60, side ? b.getHeight() : 18, side ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
            continue;
        }
        const bool on = k->onId.isEmpty() || isOn (k->onId); const bool big = k->r > 60;
        const int top = k->c.y - k->r; 
        g.setFont (semi (big ? 17.0f : 14.0f)); g.setColour (on ? (big ? text : dim) : off); g.drawText (k->title, k->c.x - (k->r < 32 ? 33 : 60), top - 22, k->r < 32 ? 66 : 120, 20, juce::Justification::centred, false);
        auto* p = processor.apvts.getParameter (k->s.getName()); auto t = p->getCurrentValueAsText(); const auto u = p->getLabel(); if (u.isNotEmpty()) t << (u == "%" ? "" : " ") << u;
        g.setFont (semi (big ? 22.0f : 16.0f)); g.setColour (on ? text : off); g.drawText (t, k->c.x - (k->r < 32 ? 33 : 60), k->c.y + k->r - (big ? 4 : 2), k->r < 32 ? 66 : 120, 24, juce::Justification::centred, false);
    }
    // extremos del RETUNE
    g.setFont (med (14)); g.setColour (dim); g.drawText (juce::String::fromUTF8 ("Robótico"), 352, 262, 60, 18, juce::Justification::centred, false); g.drawText ("Natural", 472, 262, 60, 18, juce::Justification::centred, false);
    g.drawText ("4.0 s", 756, kStrip + 14, 36, 24, juce::Justification::centredRight, false);
    g.drawText (juce::String (juce::roundToInt (processor.uiBpm.load())) + " BPM", 554, 520, 80, 20, juce::Justification::centred, false);

    // reduccion del compresor
    g.setFont (med (13)); g.setColour (dim); g.drawText ("GR", 26, 522, 20, 14, juce::Justification::centredLeft, false);
    for (int i = 0; i < 20; ++i) { g.setColour (isOn ("comp") && gr > (float) i + 0.5f ? amber : juce::Colour (0xff2b2a27)); g.fillRect (50 + i * 9, 525, 7, 8); }
    g.setColour (dim); g.drawText (juce::String (gr, 1), 232, 522, 30, 14, juce::Justification::centredRight, false);
    // medidores entrada / salida
    int mx = 908;
    for (float lv : { mIn, mOut })
    {
        const juce::Rectangle<float> r ((float) mx, (float) kStrip + 40, 8, 136); g.setColour (juce::Colour (0xff0b0b0a)); g.fillRect (r);
        const float f = juce::jlimit (0.0f, 1.0f, (lv + 60.0f) / 60.0f); g.setColour (lv > -0.1f ? red : mx == 908 ? teal : amber); g.fillRect (r.withTop (r.getBottom() - r.getHeight() * f));
        g.setFont (med (13)); g.setColour (dim); g.drawText (mx == 908 ? "IN" : "OUT", mx - 10, kStrip + 180, 28, 14, juce::Justification::centred, false); mx += 22;
    }
}
