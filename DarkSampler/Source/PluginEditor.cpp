#include "PluginEditor.h"
#include "DarkSamplerFonts.h"
#include <map>

using namespace juce;
using namespace smpcol;

namespace
{
Typeface::Ptr loadTf (const char* data, int size) { return Typeface::createSystemTypefaceFor (data, (size_t) size); }
Font fontFrom (const char* data, int size, float h)
{
    static std::map<const char*, Typeface::Ptr> cache;
    auto it = cache.find (data);
    if (it == cache.end()) it = cache.emplace (data, loadTf (data, size)).first;
    return Font (FontOptions (it->second).withHeight (h));
}
Font labelFont (float s) { return fontFrom (DarkSamplerFontData::ArchivoBold_ttf, DarkSamplerFontData::ArchivoBold_ttfSize, s); }
Font lcdFont (float s)   { return fontFrom (DarkSamplerFontData::PlexMono_ttf, DarkSamplerFontData::PlexMono_ttfSize, s); }
}

// ---------------------------------------------------------------- look & feel / knobs
void SampleLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&)
{
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (c.x - r + 1.5f, c.y - r + 3.0f, r * 2, r * 2);
    g.setGradientFill (ColourGradient (Colour (0xff5a5a5c), c.x - r * 0.5f, c.y - r * 0.6f, Colour (0xff1c1c1e), c.x + r * 0.6f, c.y + r * 0.8f, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colour (0xff0d0d0e));
    g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 1.2f);
    const float ang = a0 + pos * (a1 - a0);
    Path p;
    p.addRoundedRectangle (-1.4f, -r + 2.0f, 2.8f, r * 0.45f, 1.2f);
    g.setColour (Colour (0xfff2efe6));
    g.fillPath (p, AffineTransform::rotation (ang).translated (c.x, c.y));
}

void DataKnob::mouseDrag (const MouseEvent& e)
{
    const float y = (float) -e.getDistanceFromDragStartY();
    const float d = y - lastY;
    lastY = y;
    angle += d * 0.05f;
    if (onTurn) onTurn (d);
    repaint();
}

void DataKnob::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (3.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (c.x - r + 2.0f, c.y - r + 4.0f, r * 2, r * 2);
    g.setGradientFill (ColourGradient (Colour (0xfff1ecdd), c.x - r * 0.6f, c.y - r * 0.7f, Colour (0xffb9b3a0), c.x + r * 0.7f, c.y + r * 0.9f, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colour (0xff8d8776));
    g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 1.4f);
    g.setColour (Colour (0xffa39d8b));
    g.drawEllipse (c.x - r * 0.78f, c.y - r * 0.78f, r * 1.56f, r * 1.56f, 1.0f);
    // hoyo para el dedo, gira con el knob
    const float da = angle;
    const Point<float> hole (c.x + std::sin (da) * r * 0.5f, c.y - std::cos (da) * r * 0.5f);
    g.setColour (Colour (0xff8b8574));
    g.fillEllipse (hole.x - 5.5f, hole.y - 5.5f, 11.0f, 11.0f);
    g.setColour (Colour (0xffe9e4d4));
    g.drawEllipse (hole.x - 5.5f, hole.y - 5.0f, 11.0f, 11.0f, 0.8f);
}

// ---------------------------------------------------------------- editor
DarkSamplerAudioProcessorEditor::DarkSamplerAudioProcessorEditor (DarkSamplerAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setSize (kW, kH);
    setLookAndFeel (&laf);

    for (auto* s : { &masterKnob, &pvelKnob })
    {
        s->setSliderStyle (Slider::RotaryVerticalDrag);
        s->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (degreesToRadians (-135.0f), degreesToRadians (135.0f), true);
        addAndMakeVisible (*s);
    }
    masterAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "master", masterKnob);
    pvelAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "pvel", pvelKnob);

    addAndMakeVisible (dataKnob);
    dataKnob.onBegin = [this] { if (auto* prm = paramFor (pageDefs (page) ? pageDefs (page)[cell].id : nullptr)) prm->beginChangeGesture(); };
    dataKnob.onEnd   = [this] { if (auto* prm = paramFor (pageDefs (page) ? pageDefs (page)[cell].id : nullptr)) prm->endChangeGesture(); };
    dataKnob.onTurn  = [this] (float s) { turnSelected (s); };

    startTimerHz (30);
}

DarkSamplerAudioProcessorEditor::~DarkSamplerAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void DarkSamplerAudioProcessorEditor::resized()
{
    masterKnob.setBounds (52, 166, 48, 48);
    pvelKnob.setBounds (52, 262, 48, 48);
    dataKnob.setBounds (672, 356, 80, 80);
}

Rectangle<int> DarkSamplerAudioProcessorEditor::padRect (int pad) const
{
    const int col = pad % 4, row = pad / 4;     // pad 1 abajo a la izquierda, como en la MPC
    return { 160 + col * 100, 398 + (3 - row) * 100, 86, 86 };
}

Rectangle<int> DarkSamplerAudioProcessorEditor::bigKey (int i) const
{
    const auto t = transportPanel();
    return { t.getX() + 12 + (i % 3) * 74, t.getY() + 40 + (i / 3) * 60, 66, 46 };
}

int DarkSamplerAudioProcessorEditor::padAt (Point<int> pt) const
{
    for (int p = 0; p < dsmp::kPads; ++p)
        if (padRect (p).contains (pt)) return p;
    return -1;
}

const DarkSamplerAudioProcessorEditor::PDef* DarkSamplerAudioProcessorEditor::pageDefs (int p) const
{
    static const PDef tone[]   = { { "tune", "TUNE" }, { "level", "LEVEL" }, { "decay", "DECAY" }, { "start", "START" } };
    static const PDef filter[] = { { "cutoff", "CUTOFF" }, { "res", "RESO" }, { "drive", "DRIVE" }, { "pan", "PAN" } };
    static const PDef lofi[]   = { { "bits", "BITS" }, { "rate", "RATE" }, { "choke", "CHOKE" } };
    return p == 1 ? tone : p == 2 ? filter : p == 3 ? lofi : nullptr;
}

int DarkSamplerAudioProcessorEditor::pageCells (int p) const { return p == 3 ? 3 : 4; }

RangedAudioParameter* DarkSamplerAudioProcessorEditor::paramFor (const char* id) const
{
    if (id == nullptr) return nullptr;
    return dynamic_cast<RangedAudioParameter*> (proc.apvts.getParameter (DarkSamplerAudioProcessor::pid (proc.selectedPad.load(), id)));
}

String DarkSamplerAudioProcessorEditor::valueText (int pad, const char* id) const
{
    const auto ps = proc.getPadSettings (pad);
    const String s (id);
    if (s == "tune")   return String (ps.tuneSemis, 2) + " ST";
    if (s == "level")  return String (ps.levelDb, 1) + " DB";
    if (s == "pan")    return ps.pan < -0.01f ? "L" + String (roundToInt (-ps.pan * 50)) : ps.pan > 0.01f ? "R" + String (roundToInt (ps.pan * 50)) : "CENTER";
    if (s == "start")  return String (roundToInt (ps.start * 100.0f)) + " %";
    if (s == "decay")  return ps.decay >= 0.999f ? "OFF" : String (roundToInt (1000.0f * 0.008f * std::pow (750.0f, ps.decay))) + " MS";
    if (s == "cutoff") return ps.cutoff >= 0.999f ? "OPEN" : String (roundToInt (40.0f * std::pow (18000.0f / 40.0f, ps.cutoff))) + " HZ";
    if (s == "res")    return String (roundToInt (ps.res * 100.0f)) + " %";
    if (s == "drive")  return String (roundToInt (ps.drive * 100.0f)) + " %";
    if (s == "bits")   return ps.bits == 0 ? "16 BIT" : ps.bits == 1 ? "12 BIT" : "8 BIT";
    if (s == "rate")   { static const char* t[] = { "OFF", "32.0K", "26.0K", "22.0K", "16.0K" }; return t[jlimit (0, 4, ps.rate)]; }
    if (s == "choke")  return ps.choke == 0 ? "OFF" : "GRP " + String (ps.choke);
    return {};
}

void DarkSamplerAudioProcessorEditor::turnSelected (float steps)
{
    const auto* defs = pageDefs (page);
    if (defs == nullptr) return;
    auto* prm = paramFor (defs[cell].id);
    if (prm == nullptr) return;
    const String id (defs[cell].id);
    if (id == "bits" || id == "rate" || id == "choke")
    {
        static float acc = 0.0f;
        acc += steps;
        const int n = (int) (acc / 9.0f);
        if (n != 0)
        {
            acc -= (float) n * 9.0f;
            const int count = id == "bits" ? 3 : id == "rate" ? 5 : 5;
            const int cur = roundToInt (prm->convertFrom0to1 (prm->getValue()));
            const int nv = jlimit (0, count - 1, cur + n);
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) nv));
        }
    }
    else
        prm->setValueNotifyingHost (jlimit (0.0f, 1.0f, prm->getValue() + steps * 0.004f));
    repaint (lcdBezel());
}

// ---------------------------------------------------------------- acciones
void DarkSamplerAudioProcessorEditor::pressPad (int pad, float velocity)
{
    proc.selectedPad.store (pad);
    proc.triggerPad (pad, velocity);
    padPressedGlow[pad] = 6;
    repaint();
}

void DarkSamplerAudioProcessorEditor::doLoad()
{
    chooser = std::make_shared<FileChooser> ("Cargar sample en el pad " + String (proc.selectedPad.load() + 1), File(),
                                             "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && proc.loadSampleFromFile (proc.selectedPad.load(), f))
                                  proc.triggerPad (proc.selectedPad.load(), 0.8f);
                          });
}

void DarkSamplerAudioProcessorEditor::doExport (bool print)
{
    const int pad = proc.selectedPad.load();
    auto smp = proc.getSample (pad);
    if (smp == nullptr) return;
    const String base = smp->name.isEmpty() ? "pad" + String (pad + 1) : smp->name;
    chooser = std::make_shared<FileChooser> (print ? "Exportar con el sonido aplicado" : "Exportar sample original",
                                             File::getSpecialLocation (File::userDesktopDirectory).getChildFile (base + (print ? "_print.wav" : ".wav")),
                                             "*.wav");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this, pad, print] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != File()) proc.exportSample (pad, f, print);
                          });
}

void DarkSamplerAudioProcessorEditor::softKeyPressed (int i)
{
    if (page == 0)
    {
        if (i == 0) doLoad();
        else if (i == 1) doExport (false);
        else if (i == 2) doExport (true);
        else if (i == 3) proc.clearSample (proc.selectedPad.load());
    }
    else if (i < pageCells (page))
        cell = i;
    repaint (lcdBezel());
}

void DarkSamplerAudioProcessorEditor::bigKeyPressed (int i)
{
    switch (i)
    {
        case 0: doLoad(); break;
        case 1: doExport (false); break;
        case 2: doExport (true); break;
        case 3: proc.clearSample (proc.selectedPad.load()); break;
        case 4: proc.stopAll(); break;
        case 5: proc.triggerPad (proc.selectedPad.load(), (float) proc.apvts.getRawParameterValue ("pvel")->load()); padPressedGlow[proc.selectedPad.load()] = 6; break;
        default: break;
    }
    repaint();
}

void DarkSamplerAudioProcessorEditor::mouseDown (const MouseEvent& e)
{
    const auto pt = e.getPosition();
    const int pad = padAt (pt);
    if (pad >= 0)
    {
        const auto r = padRect (pad);
        const float ty = (float) (pt.y - r.getY()) / (float) r.getHeight();   // arriba = fuerte, abajo = suave
        pressPad (pad, jlimit (0.25f, 1.0f, 1.0f - ty * 0.7f));
        return;
    }
    for (int i = 0; i < 4; ++i)
        if (pageKey (i).contains (pt)) { page = i; cell = 0; repaint(); return; }
    if (kitKey().contains (pt)) { proc.loadFactoryKit(); repaint(); return; }
    for (int i = 0; i < 6; ++i)
        if (bigKey (i).contains (pt)) { bigKeyPressed (i); return; }
    for (int i = 0; i < 4; ++i)
        if (softKey (i).contains (pt)) { softKeyPressed (i); return; }
    const auto sc = lcdScreen();
    if (Rectangle<int> (sc.getX(), sc.getBottom() - 44, sc.getWidth(), 44).contains (pt))
        softKeyPressed ((pt.x - sc.getX()) / 98);
}

void DarkSamplerAudioProcessorEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (lcdBezel().contains (e.getPosition()))
    {
        if (auto* prm = paramFor (pageDefs (page) ? pageDefs (page)[cell].id : nullptr)) prm->beginChangeGesture();
        turnSelected (w.deltaY * 30.0f);
        if (auto* prm = paramFor (pageDefs (page) ? pageDefs (page)[cell].id : nullptr)) prm->endChangeGesture();
    }
}

void DarkSamplerAudioProcessorEditor::filesDropped (const StringArray& files, int x, int y)
{
    int pad = padAt ({ x, y });
    if (pad < 0) pad = proc.selectedPad.load();
    for (const auto& path : files)
    {
        if (pad >= dsmp::kPads) break;
        if (proc.loadSampleFromFile (pad, File (path))) ++pad;
    }
    const int first = jlimit (0, dsmp::kPads - 1, padAt ({ x, y }) >= 0 ? padAt ({ x, y }) : proc.selectedPad.load());
    proc.selectedPad.store (first);
    proc.triggerPad (first, 0.8f);
    repaint();
}

void DarkSamplerAudioProcessorEditor::timerCallback()
{
    bool dirty = false;
    const int v = proc.sampleVersion.load();
    if (v != lastVersion) { lastVersion = v; dirty = true; }
    static bool prev[dsmp::kPads] {};
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        const bool now = proc.isPadPlaying (p) || padPressedGlow[p] > 0;
        if (padPressedGlow[p] > 0) --padPressedGlow[p];
        if (now != prev[p]) { prev[p] = now; dirty = true; }
    }
    if (dirty) repaint();
}

// ---------------------------------------------------------------- dibujo
void DarkSamplerAudioProcessorEditor::drawKey (Graphics& g, Rectangle<int> r, const String& text, bool lit, Colour cap, bool dark)
{
    const auto f = r.toFloat();
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (f.translated (0.0f, 2.0f), 4.0f);
    g.setGradientFill (ColourGradient (cap.brighter (0.15f), f.getX(), f.getY(), cap.darker (0.12f), f.getX(), f.getBottom(), false));
    g.fillRoundedRectangle (f, 4.0f);
    g.setColour (cap.darker (0.5f));
    g.drawRoundedRectangle (f.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (dark ? Colour (0xfff4f1e6) : ink);
    g.setFont (labelFont (r.getHeight() > 30 ? 12.0f : 10.0f));
    g.drawFittedText (text, r.reduced (3, 2), Justification::centred, 2, 0.8f);
    if (lit)
    {
        g.setColour (red);
        g.fillEllipse ((float) r.getCentreX() - 3.0f, (float) r.getY() - 9.0f, 6.0f, 6.0f);
        g.setColour (red.withAlpha (0.3f));
        g.fillEllipse ((float) r.getCentreX() - 6.0f, (float) r.getY() - 12.0f, 12.0f, 12.0f);
    }
}

void DarkSamplerAudioProcessorEditor::drawLcd (Graphics& g)
{
    const auto bz = lcdBezel(), sc = lcdScreen();
    // marco oscuro del LCD
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (bz.toFloat().translated (0, 2), 6.0f);
    g.setColour (Colour (0xff4a4a48));
    g.fillRoundedRectangle (bz.toFloat(), 6.0f);
    g.setColour (Colour (0xff2c2c2b));
    g.drawRoundedRectangle (bz.toFloat().reduced (0.5f), 6.0f, 1.2f);

    // pantalla
    g.setGradientFill (ColourGradient (lcd.brighter (0.12f), (float) sc.getX(), (float) sc.getY(), lcd.darker (0.1f), (float) sc.getX(), (float) sc.getBottom(), false));
    g.fillRect (sc);
    g.setColour (Colour (0xff10205e));
    g.drawRect (sc, 2);
    // retícula de pixeles sutil
    g.setColour (lcdInk.withAlpha (0.05f));
    for (int yy = sc.getY(); yy < sc.getBottom(); yy += 3) g.drawHorizontalLine (yy, (float) sc.getX(), (float) sc.getRight());

    const int pad = proc.selectedPad.load();
    auto smp = proc.getSample (pad);
    g.setColour (lcdInk);
    g.setFont (lcdFont (13.0f));
    const String note = MidiMessage::getMidiNoteName (dsmp::kFirstNote + pad, true, true, 3);
    const String head = String::formatted ("PAD %02d  %-3s ", pad + 1, note.toRawUTF8()) + (smp ? smp->name.toUpperCase().substring (0, 18) : String ("<EMPTY>"));
    g.drawText (head, sc.getX() + 8, sc.getY() + 4, sc.getWidth() - 16, 16, Justification::centredLeft, false);
    const char* pageNames[] = { "SAMPLE", "TONE", "FILTER", "LO-FI" };
    g.drawText (pageNames[page], sc.getX() + 8, sc.getY() + 4, sc.getWidth() - 16, 16, Justification::centredRight, false);
    g.setColour (lcdInk.withAlpha (0.6f));
    g.drawHorizontalLine (sc.getY() + 22, (float) sc.getX() + 6.0f, (float) sc.getRight() - 6.0f);

    // forma de onda
    const Rectangle<int> wf (sc.getX() + 8, sc.getY() + 27, sc.getWidth() - 16, 52);
    g.setColour (lcdInk);
    if (smp != nullptr)
    {
        const int len = smp->length();
        const int cols = wf.getWidth();
        const float* d = smp->data.getReadPointer (0);
        const float cy = (float) wf.getCentreY();
        for (int c = 0; c < cols; ++c)
        {
            const int i0 = (int) ((int64) c * len / cols), i1 = jmax (i0 + 1, (int) ((int64) (c + 1) * len / cols));
            const int stride = jmax (1, (i1 - i0) / 16);
            float mn = 0.0f, mx = 0.0f;
            for (int i = i0; i < i1; i += stride) { mn = jmin (mn, d[i]); mx = jmax (mx, d[i]); }
            const float h0 = cy - mx * (float) wf.getHeight() * 0.5f, h1 = cy - mn * (float) wf.getHeight() * 0.5f;
            g.fillRect ((float) (wf.getX() + c), h0, 1.0f, jmax (1.0f, h1 - h0));
        }
        const auto ps = proc.getPadSettings (pad);
        const int sx = wf.getX() + (int) (ps.start * (float) cols);
        g.setColour (lcdInk.withAlpha (0.8f));
        g.drawVerticalLine (sx, (float) wf.getY(), (float) wf.getBottom());
        g.setFont (lcdFont (9.0f));
        g.drawText (String ((double) len / smp->sampleRate, 2) + " S  " + String (smp->sampleRate / 1000.0, 1) + " KHZ", wf.getX(), wf.getBottom() - 11, wf.getWidth(), 11, Justification::centredRight, false);
    }
    else
    {
        g.setFont (lcdFont (12.0f));
        g.drawText ("ARRASTRA UN SAMPLE AQUI", wf, Justification::centred, false);
    }

    // fila de funciones / valores
    const int rowY = sc.getBottom() - 46;
    g.setColour (lcdInk.withAlpha (0.6f));
    g.drawHorizontalLine (rowY - 3, (float) sc.getX() + 6.0f, (float) sc.getRight() - 6.0f);
    const auto* defs = pageDefs (page);
    for (int i = 0; i < 4; ++i)
    {
        Rectangle<int> c (sc.getX() + 4 + i * 98, rowY, 92, 42);
        String top, bottom;
        bool sel = false;
        if (page == 0)
        {
            const char* acts[] = { "LOAD", "EXPORT", "PRINT", "CLEAR" };
            top = acts[i];
            bottom = i == 1 ? "RAW" : i == 2 ? "+SOUND" : i == 0 ? "FILE" : "PAD";
        }
        else if (i < pageCells (page))
        {
            top = defs[i].label;
            bottom = valueText (pad, defs[i].id);
            sel = (i == cell);
        }
        if (sel)
        {
            g.setColour (lcdInk);
            g.fillRect (c);
            g.setColour (lcd.brighter (0.25f));
        }
        else
            g.setColour (lcdInk);
        g.setFont (lcdFont (11.0f));
        g.drawText (top, c.removeFromTop (16), Justification::centred, false);
        g.setFont (lcdFont (12.5f));
        g.drawText (bottom, c, Justification::centred, false);
    }
}

void DarkSamplerAudioProcessorEditor::drawPads (Graphics& g)
{
    const int sel = proc.selectedPad.load();
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        const auto r = padRect (p).toFloat();
        const bool playing = proc.isPadPlaying (p) || padPressedGlow[p] > 0;
        g.setColour (Colours::black.withAlpha (0.4f));
        g.fillRoundedRectangle (r.translated (0, 3), 7.0f);
        g.setColour (Colour (0xff3b3d3c));
        g.fillRoundedRectangle (r.expanded (3.0f), 9.0f);
        const Colour base = playing ? Colour (0xffb7bab8) : pad;
        g.setGradientFill (ColourGradient (base.brighter (0.12f), r.getX(), r.getY(), base.darker (0.18f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 1.0f);
        if (p == sel)
        {
            g.setColour (red);
            g.drawRoundedRectangle (r.expanded (1.5f), 8.0f, 2.2f);
            g.fillEllipse (r.getRight() - 14.0f, r.getY() + 6.0f, 7.0f, 7.0f);
        }
        auto smp = proc.getSample (p);
        g.setColour (Colour (0xff202221));
        g.setFont (labelFont (10.0f));
        g.drawText (String::formatted ("%02d", p + 1), (int) r.getX() + 6, (int) r.getY() + 5, 30, 12, Justification::centredLeft, false);
        if (smp != nullptr)
        {
            g.setFont (labelFont (9.5f));
            g.drawFittedText (smp->name.toUpperCase(), (int) r.getX() + 6, (int) r.getBottom() - 30, (int) r.getWidth() - 12, 24, Justification::bottomLeft, 2, 0.8f);
        }
    }
}

void DarkSamplerAudioProcessorEditor::paint (Graphics& g)
{
    const auto full = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient (body.brighter (0.05f), 0.0f, 0.0f, bodyLo, 0.0f, (float) kH, false));
    g.fillAll();
    // borde del chasis
    g.setColour (Colour (0xffa6a191));
    g.drawRect (full, 3.0f);
    g.setColour (Colours::white.withAlpha (0.25f));
    g.drawRect (full.reduced (3.0f), 1.0f);

    // rejillas del parlante, arriba a la derecha
    g.setColour (Colour (0xff66665f));
    for (int b = 0; b < 4; ++b)
        for (int s = 0; s < 9; ++s)
            g.fillRoundedRectangle ((float) (560 + b * 70), (float) (28 + s * 6), 56.0f, 3.0f, 1.5f);

    // marca
    g.setColour (red);
    g.setFont (labelFont (30.0f).withExtraKerningFactor (0.04f));
    g.drawText ("DARK", 46, 26, 130, 36, Justification::centredLeft, false);
    g.setColour (ink);
    g.setFont (labelFont (12.0f).withExtraKerningFactor (0.2f));
    g.drawText ("SHAPE STUDIOS", 48, 60, 200, 16, Justification::centredLeft, false);
    g.setFont (labelFont (26.0f).withExtraKerningFactor (0.06f));
    g.drawText ("DRUM SAMPLER", 260, 30, 300, 32, Justification::centredLeft, false);
    g.setColour (ink2);
    g.setFont (labelFont (9.5f).withExtraKerningFactor (0.12f));
    g.drawText ("16 PADS  /  12-16 BIT  /  4-POLE FILTER", 262, 68, 300, 14, Justification::centredLeft, false);

    // knobs de la izquierda
    g.setColour (ink);
    g.setFont (labelFont (9.5f).withExtraKerningFactor (0.1f));
    g.drawText ("MASTER", 30, 148, 92, 14, Justification::centred, false);
    g.drawText ("PREVIEW", 30, 244, 92, 14, Justification::centred, false);
    g.drawText ("VELOCITY", 30, 314, 92, 14, Justification::centred, false);

    drawLcd (g);

    // soft keys
    g.setColour (ink2);
    g.setFont (labelFont (9.0f).withExtraKerningFactor (0.1f));
    for (int i = 0; i < 4; ++i)
    {
        drawKey (g, softKey (i), "", false, key);
        g.setColour (ink2);
        g.drawText ("SOFT KEY " + String (i + 1), softKey (i).getX() - 12, softKey (i).getBottom() + 3, 82, 12, Justification::centred, false);
    }

    // comandos: páginas
    g.setColour (ink);
    g.setFont (labelFont (10.0f).withExtraKerningFactor (0.18f));
    g.drawText ("COMMANDS", 612, 130, 206, 14, Justification::centred, false);
    const char* pn[] = { "SAMPLE", "TONE", "FILTER", "LO-FI" };
    for (int i = 0; i < 4; ++i)
        drawKey (g, pageKey (i), pn[i], page == i, key);

    // data entry
    g.setColour (ink);
    g.drawText ("DATA ENTRY", 640, 336, 144, 14, Justification::centred, false);
    g.setFont (labelFont (9.0f));
    g.drawText ("TURN / WHEEL", 640, 440, 144, 12, Justification::centred, false);

    // panel de preview (como el bloque de transporte)
    const auto tp = transportPanel();
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (tp.toFloat().translated (0, 2), 5.0f);
    g.setColour (Colour (0xff8a8c8a));
    g.fillRoundedRectangle (tp.toFloat(), 5.0f);
    g.setColour (Colour (0xff6f716f));
    g.drawRoundedRectangle (tp.toFloat().reduced (0.5f), 5.0f, 1.2f);
    g.setColour (ink);
    g.setFont (labelFont (10.0f).withExtraKerningFactor (0.18f));
    g.drawText ("SAMPLE  /  PREVIEW", tp.getX(), tp.getY() + 8, tp.getWidth(), 14, Justification::centred, false);
    const char* bn[] = { "LOAD", "EXPORT", "PRINT", "CLEAR", "STOP", "PLAY" };
    const Colour caps[] = { key, key, key, key, Colour (0xffa63a37), Colour (0xff3f8f55) };
    for (int i = 0; i < 6; ++i)
        drawKey (g, bigKey (i), bn[i], false, caps[i], i >= 4);

    drawKey (g, kitKey(), "FACTORY KIT", false, key);

    drawPads (g);

    // base del chasis
    g.setColour (Colour (0xffb0ab9b));
    g.fillRect (0, kH - 54, kW, 54);
    g.setColour (Colour (0xff9a9585));
    g.drawHorizontalLine (kH - 54, 0.0f, (float) kW);
    g.setColour (ink2);
    g.setFont (labelFont (10.0f).withExtraKerningFactor (0.3f));
    g.drawText ("DARK SHAPE STUDIOS", 0, kH - 34, kW, 14, Justification::centred, false);
}
