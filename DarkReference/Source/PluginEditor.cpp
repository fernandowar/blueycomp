#include "PluginEditor.h"
#include "DarkReferenceFonts.h"
#include <map>

using namespace juce;

namespace
{
    // misma paleta del Dark Limiter: menta = tu mezcla (A), coral = referencia (B)
    const Colour bg (0xff0a100e), panel (0xff070c0b), raised (0xff101a16), line (0xff1a2b25), ink (0xffe6efe9), grey (0xff7f968c), dim (0xff4d6158),
                 mint (0xff34e0a1), coral (0xffff7a66);

    Font fontOf (const char* d, int n, float h)
    {
        static std::map<const char*, Typeface::Ptr> c;
        auto it = c.find (d);
        if (it == c.end()) it = c.emplace (d, Typeface::createSystemTypefaceFor (d, (size_t) n)).first;
        return Font (FontOptions (it->second).withHeight (h));
    }
    Font brand (float h) { return fontOf (DarkReferenceFontData::ArchivoBold_ttf, DarkReferenceFontData::ArchivoBold_ttfSize, h); }
    Font label (float h) { return fontOf (DarkReferenceFontData::JostSemiBold_ttf, DarkReferenceFontData::JostSemiBold_ttfSize, h); }
    Font led (float h)   { return fontOf (DarkReferenceFontData::DSEG7ClassicBold_ttf, DarkReferenceFontData::DSEG7ClassicBold_ttfSize, h); }
    String u8 (const char* s) { return String::fromUTF8 (s); }

    // izquierda: la lista; derecha: espectro, onda y, abajo, A contra B con el switch al medio
    const Rectangle<float> rLoad (20, 52, 196, 34), rGrid (20, 98, 196, 540), rSpec (256, 20, 804, 226), rWave (256, 294, 804, 82),
                           rPlay (256, 388, 72, 32), rLoop (336, 388, 72, 32), rSync (416, 388, 72, 32), rInfo (506, 388, 312, 32), rTrim (906, 394, 112, 20),
                           rMeterA (256, 436, 270, 204), rMeterB (790, 436, 270, 204), rDiff (532, 440, 252, 20),
                           rA (540, 468, 118, 106), rB (658, 468, 118, 106), rMatch (540, 586, 236, 52);

    // solo de bandas: cada boton ocupa su zona de frecuencias, justo bajo el espectro
    Rectangle<float> soloRect (int k)
    {
        auto xOf = [] (float f) { return rSpec.getX() + rSpec.getWidth() * std::log10 (f / 20.0f) / 3.0f; };
        const float x[4] { rSpec.getX(), xOf (DarkReferenceAudioProcessor::kLowHz), xOf (DarkReferenceAudioProcessor::kHighHz), rSpec.getRight() };
        return { x[k] + (k > 0 ? 3.0f : 0.0f), 252.0f, x[k + 1] - x[k] - (k == 1 ? 6.0f : 3.0f), 32.0f };
    }

    String clock (double s) { const int t = (int) s; return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2); }
}

DarkReferenceView::DarkReferenceView (DarkReferenceAudioProcessor& p) : proc (p)
{
    const int n = DarkReferenceAudioProcessor::kFft;
    window.resize ((size_t) n); work.resize ((size_t) n * 2); power.resize ((size_t) n / 2 + 2);
    for (int i = 0; i < n; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) n);
    setSize (W, H);
    setOpaque (true);
    startTimerHz (30);
}

//==============================================================================
void DarkReferenceView::updateSpec (DarkReferenceAudioProcessor::Scope& s, Spec& out, bool active)
{
    if (! active) return;   // congelado: la última curva queda para comparar
    constexpr int n = DarkReferenceAudioProcessor::kFft;
    std::fill (power.begin(), power.end(), 0.0f);
    const int w = s.w.load (std::memory_order_acquire);
    float total = 0.0f;
    for (auto* ch : { &s.l, &s.r })
    {
        for (int i = 0; i < n; ++i) work[(size_t) i] = (*ch)[(size_t) ((w + i) & (n - 1))].load (std::memory_order_relaxed) * window[(size_t) i];
        std::fill (work.begin() + n, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        for (int i = 1; i <= n / 2; ++i) { const float m = work[(size_t) i] * 4.0f / (float) n; power[(size_t) i] += 0.5f * m * m; total += m * m; }
    }
    if (total < 1.0e-8f) return;

    std::vector<double> cum (power.size() + 1, 0.0);
    for (size_t i = 0; i < power.size(); ++i) cum[i + 1] = cum[i] + power[i];
    auto cumAt = [&] (double b) { b = jlimit (0.0, (double) power.size() - 1.0, b); const auto k = (size_t) b; return cum[k] + (b - (double) k) * power[k]; };
    const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0, half = std::pow (2.0, 1.0 / 12.0);
    for (int i = 0; i < kPts; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (kPts - 1));
        double b0 = f / half * n / sr + 0.5, b1 = f * half * n / sr + 0.5;
        if (b1 - b0 < 1.0) { const double c = 0.5 * (b0 + b1); b0 = c - 0.5; b1 = c + 0.5; }
        const double e = (cumAt (b1) - cumAt (b0)) / (b1 - b0);
        const float db = (float) (10.0 * std::log10 (e + 1.0e-14) + 4.5 * std::log2 (f / 1000.0));
        auto& v = out.db[(size_t) i];
        v = out.any ? v + 0.10f * (db - v) : db;
    }
    out.any = true;
}

void DarkReferenceView::tick()
{
    auto upd = [] (Bars& b, DarkReferenceAudioProcessor::Meter& m)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float t = Decibels::gainToDecibels (m.peak[c].exchange (0.0f), -90.0f);
            b.v[c] = jmax (t, b.v[c] - 0.9f);
            if (b.v[c] >= b.hold[c]) { b.hold[c] = b.v[c]; b.age[c] = 0; }
            else if (++b.age[c] > 45) b.hold[c] = jmax (b.v[c], b.hold[c] - 0.6f);
        }
    };
    upd (bA, proc.mA); upd (bB, proc.mB);
    updateSpec (proc.scA, sA, true);
    updateSpec (proc.scB, sB, proc.bRunning);
    if (noticeAge > 0) --noticeAge;
    repaint();
}

//==============================================================================
void DarkReferenceView::drawButton (Graphics& g, R r, const String& t, bool on, Colour c) const
{
    const bool over = r.contains (hover);
    g.setColour (on ? c.withAlpha (0.16f) : (over ? raised.brighter (0.06f) : raised)); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? c : line.brighter (0.15f)); g.drawRoundedRectangle (r.reduced (0.6f), 6.0f, 1.2f);
    g.setColour (on ? c : ink.withAlpha (0.8f)); g.setFont (label (14.0f).withExtraKerningFactor (0.06f));
    g.drawText (t, r, Justification::centred, false);
}

void DarkReferenceView::drawMeter (Graphics& g, R r, const Bars& b, float st, Colour c, const char* name, const char* sub, bool on) const
{
    // A se lee de izquierda a derecha y B en espejo: los dos empujan hacia el switch del centro
    const bool mir = r == rMeterB;
    g.setColour (panel); g.fillRoundedRectangle (r, 10.0f);
    if (on) { g.setGradientFill (ColourGradient (c.withAlpha (0.0f), mir ? r.getRight() : r.getX(), 0, c.withAlpha (0.13f), mir ? r.getX() : r.getRight(), 0, false)); g.fillRoundedRectangle (r, 10.0f); }
    g.setColour (on ? c.withAlpha (0.7f) : line); g.drawRoundedRectangle (r.reduced (0.6f), 10.0f, 1.2f);
    const R in = r.reduced (16, 12);
    const auto outer = mir ? Justification::centredRight : Justification::centredLeft, inner = mir ? Justification::centredLeft : Justification::centredRight;
    const float pk = jmax (b.hold[0], b.hold[1]);
    g.setColour (on ? c : c.withAlpha (0.75f)); g.setFont (label (15.0f)); g.drawText (String (name) + "  " + sub, in.withHeight (20), outer, false);
    g.setColour (grey); g.setFont (label (13.0f)); g.drawText (pk > -80.0f ? "Peak " + String (pk, 1) + " dB" : String ("Peak --"), in.withHeight (20), inner, false);

    const bool ok = st > -69.0f;
    const R num (in.getX(), in.getY() + 34, in.getWidth(), 52);
    g.setFont (label (12.5f));
    g.drawText ("LUFS", num.withHeight (24).translated (0, 4), inner, false); g.drawText ("short term", num.withHeight (18).translated (0, 24), inner, false);
    g.setColour (ok ? ink : dim); g.setFont (led (50.0f)); g.drawText (ok ? String (st, 1) : String ("--.-"), num, outer, false);

    const R area (in.getX(), in.getY() + 108, in.getWidth(), 46);
    auto xOf = [&] (float db) { const float q = jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f); return mir ? area.getRight() - q * area.getWidth() : area.getX() + q * area.getWidth(); };
    auto bar = [&] (float y, float h, float db, float alpha)
    {
        g.setColour (raised.brighter (0.03f)); g.fillRect (area.getX(), y, area.getWidth(), h);
        g.setColour (c.withAlpha (alpha)); g.fillRect (R::leftTopRightBottom (jmin (xOf (-48), xOf (db)), y, jmax (xOf (-48), xOf (db)), y + h));
    };
    bar (area.getY(), 8, b.v[0], 0.45f); bar (area.getY() + 11, 24, st, 1.0f); bar (area.getY() + 38, 8, b.v[1], 0.45f);
    g.setColour (ink);
    for (int i = 0; i < 2; ++i) if (b.hold[i] > -48.0f) g.fillRect (xOf (b.hold[i]) - 1.0f, area.getY() + (i == 0 ? 0.0f : 38.0f), 2.0f, 8.0f);
    g.setFont (label (11.0f)); g.setColour (grey);
    for (int d : { 0, -12, -24, -36, -48 })
    {
        const R t (xOf ((float) d) - 15, area.getBottom() + 4, 30, 13);
        g.drawText (String (d), t.withX (jlimit (area.getX(), area.getRight() - 30.0f, t.getX())),
                    d == 0 ? (mir ? Justification::centredLeft : Justification::centredRight) : d == -48 ? (mir ? Justification::centredRight : Justification::centredLeft) : Justification::centred, false);
    }
}

void DarkReferenceView::drawSpectrum (Graphics& g) const
{
    const R r = rSpec;
    g.setColour (panel); g.fillRoundedRectangle (r, 8.0f);
    Graphics::ScopedSaveState ss (g);
    Path clip; clip.addRoundedRectangle (r, 8.0f); g.reduceClipRegion (clip);
    auto xOf = [&] (float f) { return r.getX() + r.getWidth() * std::log10 (f / 20.0f) / 3.0f; };
    constexpr float top = -18.0f, bot = -78.0f;
    auto yOf = [&] (float db) { return jmap (db, bot, top, r.getBottom() - 20.0f, r.getY() + 14.0f); };
    g.setFont (label (11.5f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.setColour (line); g.fillRect (xOf (f), r.getY() + 14.0f, 1.0f, r.getHeight() - 34.0f);
        g.setColour (grey); g.drawText (f >= 1000.0f ? String ((int) f / 1000) + "k" : String ((int) f), R (xOf (f) - 20, r.getBottom() - 18, 40, 14), Justification::centred, false);
    }
    for (int d = -30; d >= -66; d -= 12) { g.setColour (line); g.fillRect (r.getX(), yOf ((float) d), r.getWidth(), 1.0f); }

    const bool b = flag ("ab");
    auto curve = [&] (const Spec& s, Colour c, bool front)
    {
        if (! s.any) return;
        Path p;
        for (int i = 0; i < kPts; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (kPts - 1), y = jmin (r.getBottom() + 4.0f, yOf (s.db[(size_t) i]));
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        Path f (p); f.lineTo (r.getRight(), r.getBottom() + 5); f.lineTo (r.getX(), r.getBottom() + 5); f.closeSubPath();
        g.setGradientFill (ColourGradient (c.withAlpha (front ? 0.26f : 0.10f), 0, r.getY() + 14, c.withAlpha (0.02f), 0, r.getBottom(), false)); g.fillPath (f);
        g.setColour (c.withAlpha (front ? 1.0f : 0.75f)); g.strokePath (p, PathStrokeType (front ? 2.0f : 1.4f, PathStrokeType::curved));
    };
    curve (b ? sA : sB, b ? mint : coral, false);
    curve (b ? sB : sA, b ? coral : mint, true);

    // con solo activo, lo que no se escucha queda apagado
    const bool so[3] { proc.solo[0], proc.solo[1], proc.solo[2] };
    if (so[0] || so[1] || so[2])
        for (int k = 0; k < 3; ++k)
            if (! so[k])
            {
                const float x0 = k == 0 ? r.getX() : xOf (k == 1 ? DarkReferenceAudioProcessor::kLowHz : DarkReferenceAudioProcessor::kHighHz);
                const float x1 = k == 2 ? r.getRight() : xOf (k == 0 ? DarkReferenceAudioProcessor::kLowHz : DarkReferenceAudioProcessor::kHighHz);
                g.setColour (bg.withAlpha (0.78f)); g.fillRect (R::leftTopRightBottom (x0, r.getY(), x1, r.getBottom()));
            }
}

double DarkReferenceView::waveTime (float x) const
{
    const auto t = proc.track (proc.selected());
    return t == nullptr ? 0.0 : t->seconds() * jlimit (0.0, 1.0, (double) ((x - rWave.getX()) / rWave.getWidth()));
}

void DarkReferenceView::drawWave (Graphics& g) const
{
    const R r = rWave;
    const int s = proc.selected();
    const auto t = proc.track (s);
    g.setColour (panel); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (line); g.drawRoundedRectangle (r.reduced (0.6f), 8.0f, 1.2f);
    if (t == nullptr)
    {
        const auto st = proc.slotState (s);
        g.setColour (st == DarkReferenceAudioProcessor::slotError ? coral : grey); g.setFont (label (15.0f));
        g.drawText (st == DarkReferenceAudioProcessor::slotLoading ? "Cargando " + proc.slotName (s) + "..."
                    : st == DarkReferenceAudioProcessor::slotError ? u8 ("No encontré o no pude leer: ") + proc.slotName (s)
                    : u8 ("Arrastra tus canciones aquí o usa CARGAR (hasta 16)"), r, Justification::centred, true);
        return;
    }
    Graphics::ScopedSaveState ss (g);
    Path clip; clip.addRoundedRectangle (r, 8.0f); g.reduceClipRegion (clip);
    const double sec = t->seconds();
    auto xOf = [&] (double q) { return r.getX() + r.getWidth() * (float) (q / sec); };
    const auto lr = proc.loopRange(); const bool hasLoop = lr.getLength() > 0.2, lp = proc.loopOn();
    if (hasLoop) { g.setColour (coral.withAlpha (lp ? 0.16f : 0.06f)); g.fillRect (R::leftTopRightBottom (xOf (lr.getStart()), r.getY(), xOf (lr.getEnd()), r.getBottom())); }
    const float px = xOf (proc.position()), cy = r.getCentreY(), hh = r.getHeight() * 0.5f - 8.0f;
    const int n = (int) r.getWidth() / 2;
    for (int i = 0; i < n; ++i)
    {
        const int a = i * dab::Track::kBins / n, b = jmax (a + 1, (i + 1) * dab::Track::kBins / n);
        float v = 0.0f; for (int k = a; k < b; ++k) v = jmax (v, t->wave[(size_t) k]);
        const float x = r.getX() + (float) i * 2.0f, h = jmax (0.6f, jmin (1.0f, v) * hh);
        g.setColour (coral.withAlpha (x <= px ? 0.95f : 0.42f)); g.fillRect (x, cy - h, 1.3f, h * 2.0f);
    }
    if (hasLoop) { g.setColour (coral.withAlpha (lp ? 1.0f : 0.4f)); for (double e : { lr.getStart(), lr.getEnd() }) g.fillRect (xOf (e) - 0.75f, r.getY(), 1.5f, r.getHeight()); }
    if (drag == wave && dragMoved) { g.setColour (ink.withAlpha (0.15f)); g.fillRect (R::leftTopRightBottom (jmin (dragX, hover.x), r.getY(), jmax (dragX, hover.x), r.getBottom())); }
    g.setColour (ink); g.fillRect (px - 0.75f, r.getY(), 1.5f, r.getHeight());
}

DarkReferenceView::R DarkReferenceView::slotRect (int i) const
{
    const float gap = 4.0f, h = (rGrid.getHeight() - 15 * gap) / 16.0f;
    return { rGrid.getX(), rGrid.getY() + (float) i * (h + gap), rGrid.getWidth(), h };
}
int DarkReferenceView::slotAt (Point<float> p) const { for (int i = 0; i < DarkReferenceAudioProcessor::kSlots; ++i) if (slotRect (i).contains (p)) return i; return -1; }

void DarkReferenceView::drawSlots (Graphics& g) const
{
    using P = DarkReferenceAudioProcessor;
    for (int i = 0; i < P::kSlots; ++i)
    {
        const R r = slotRect (i);
        const auto st = proc.slotState (i);
        const bool on = i == proc.selected() && st != P::slotEmpty, over = r.contains (hover);
        g.setColour (on ? coral : over ? raised.brighter (0.06f) : (st == P::slotEmpty ? panel : raised)); g.fillRoundedRectangle (r, 5.0f);
        if (st == P::slotLoading) { g.setColour (coral.withAlpha (0.3f)); g.fillRoundedRectangle (r.withWidth (r.getWidth() * proc.slotProgress (i)), 5.0f); }
        g.setColour (dropSlot == i ? ink : on ? coral : line); g.drawRoundedRectangle (r.reduced (0.6f), 5.0f, dropSlot == i ? 2.0f : 1.0f);
        const Colour txt = on ? bg : ink;
        g.setFont (label (12.5f)); g.setColour (on ? bg.withAlpha (0.7f) : dim.brighter (0.2f)); g.drawText (String (i + 1), r.withWidth (26), Justification::centred, false);
        if (st == P::slotEmpty)
        {
            if (over) { g.setColour (grey); g.setFont (label (13.0f)); g.drawText ("+ Cargar", r.withTrimmedLeft (28), Justification::centredLeft, false); }
            continue;
        }
        g.setColour (st == P::slotError ? coral : txt); g.setFont (label (14.0f));
        g.drawText (proc.slotName (i), r.withTrimmedLeft (28).withTrimmedRight (44), Justification::centredLeft, true);
        const R right = r.withLeft (r.getRight() - 44);
        if (over) { g.setColour (on ? bg : grey); const auto c = right.getCentre(); g.drawLine (c.x - 4, c.y - 4, c.x + 4, c.y + 4, 1.8f); g.drawLine (c.x + 4, c.y - 4, c.x - 4, c.y + 4, 1.8f); }
        else if (st == P::slotError) { g.setFont (label (12.0f)); g.drawText ("falta", right, Justification::centred, false); }
        else if (const auto t = proc.track (i)) { g.setColour (on ? bg.withAlpha (0.75f) : grey); g.setFont (label (12.5f)); g.drawText (t->integrated > -69.0f ? String (t->integrated, 1) : String ("--"), right, Justification::centred, false); }
    }
}

void DarkReferenceView::paint (Graphics& g)
{
    using P = DarkReferenceAudioProcessor;
    g.fillAll (bg);
    g.setColour (panel); g.fillRect (0, 0, 236, H); g.setColour (line); g.fillRect (235, 0, 1, H);
    const bool b = flag ("ab"), m = flag ("match");
    g.setColour (b ? coral : mint); g.fillRoundedRectangle (20, 18, 4, 19, 2);
    g.setColour (ink); g.setFont (brand (16.5f).withExtraKerningFactor (0.06f)); g.drawText ("DARK REFERENCE", 34, 14, 190, 27, Justification::centredLeft, false);
    g.setColour (dim.brighter (0.2f)); g.setFont (label (12.0f)); g.drawText ("Dark Shape Studios   v0.2", 20, 641, 196, 15, Justification::centred);

    const int sel = proc.selected();
    const bool ready = proc.track (sel) != nullptr;
    const float la = proc.mA.st, lb = proc.mB.st;
    drawMeter (g, rMeterA, bA, la, mint, "A", "Tu mezcla", ! b);
    drawMeter (g, rMeterB, bB, lb, coral, "B", "Referencia", b);
    const int st = proc.matchState;
    const String note = ! m ? String() : st == P::matchWaiting ? (ready ? "Dale play a tu mezcla para medirla" : "Carga una referencia")
                      : st == P::matchCapped ? "Faltan " + String (proc.matchMissing.load(), 1) + " dB: B ya toca 0 dBFS" : String();
    g.setFont (label (14.0f));
    if (note.isNotEmpty()) { g.setColour (coral); g.drawText (note, rDiff, Justification::centred, false); }
    else if ((m && st == P::matchOk) || (la > -69.0f && lb > -69.0f))
    {
        // con MATCH, lo que quedo de diferencia; sin MATCH, lo que marcan los medidores
        const float d = m && st == P::matchOk ? proc.errShort.load() : lb - la;
        g.setColour (std::abs (d) < 0.5f ? mint : ink);
        g.drawText (std::abs (d) < 0.5f ? String ("Mismo volumen") : "B suena " + String (std::abs (d), 1) + (d > 0 ? u8 (" LU más fuerte") : u8 (" LU más bajo")), rDiff, Justification::centred, false);
    }

    // switch A | B
    {
        const R all = rA.getUnion (rB);
        g.setColour (panel); g.fillRoundedRectangle (all, 12.0f);
        g.setColour (line.brighter (0.15f)); g.drawRoundedRectangle (all.reduced (0.6f), 12.0f, 1.2f);
        const R on = (b ? rB : rA).reduced (6.0f);
        g.setColour (b ? coral : mint); g.fillRoundedRectangle (on, 8.0f);
        g.setFont (brand (54.0f));
        g.setColour (b ? dim : bg); g.drawText ("A", rA, Justification::centred, false);
        g.setColour (b ? bg : dim); g.drawText ("B", rB, Justification::centred, false);
    }
    // match
    {
        const bool over = rMatch.contains (hover);
        g.setColour (m ? ink : over ? raised.brighter (0.06f) : raised); g.fillRoundedRectangle (rMatch, 8.0f);
        g.setColour (m ? ink : line.brighter (0.15f)); g.drawRoundedRectangle (rMatch.reduced (0.6f), 8.0f, 1.2f);
        g.setColour (m ? bg : ink); g.setFont (brand (17.0f).withExtraKerningFactor (0.06f));
        const bool num = m && (st == P::matchOk || st == P::matchCapped);
        g.drawText ("MATCH", num ? rMatch.withTrimmedRight (104) : rMatch, Justification::centred, false);
        if (num) { g.setFont (label (15.0f)); const float d = proc.matchDb; g.drawText ("B " + String (d > 0 ? "+" : "") + String (d, 1) + " dB", rMatch.withTrimmedLeft (114), Justification::centred, false); }
    }
    // volumen de la referencia
    {
        const float v = proc.apvts.getRawParameterValue ("trim")->load(), cy = rTrim.getCentreY(), x = rTrim.getX() + rTrim.getWidth() * (v + 12.0f) / 24.0f, mid = rTrim.getCentreX();
        g.setColour (grey); g.setFont (label (12.5f)); g.drawText ("Volumen B", R (830, rTrim.getY(), 70, 20), Justification::centredLeft, false);
        g.setColour (raised.brighter (0.08f)); g.fillRoundedRectangle (rTrim.getX(), cy - 2, rTrim.getWidth(), 4, 2);
        g.setColour (coral); g.fillRect (jmin (x, mid), cy - 2, std::abs (x - mid), 4.0f);
        g.setColour (ink); g.fillEllipse (x - 7, cy - 7, 14, 14);
        g.drawText ((v > 0.04f ? "+" : "") + String (v, 1), R (1022, rTrim.getY(), 38, 20), Justification::centredRight, false);
    }

    drawSpectrum (g);
    for (int k = 0; k < 3; ++k)
    {
        const R q = soloRect (k); const bool on = proc.solo[k];
        g.setColour (on ? ink : q.contains (hover) ? raised.brighter (0.06f) : raised); g.fillRoundedRectangle (q, 6.0f);
        g.setColour (on ? ink : line.brighter (0.15f)); g.drawRoundedRectangle (q.reduced (0.6f), 6.0f, 1.2f);
        const char* name[3] { "SOLO LOWS", "SOLO MIDS", "SOLO HIGHS" }; const char* range[3] { "20 - 200 Hz", "200 Hz - 4 kHz", "4 - 20 kHz" };
        const bool wide = q.getWidth() > 220.0f;
        g.setColour (on ? bg : ink.withAlpha (0.85f)); g.setFont (label (14.0f).withExtraKerningFactor (0.05f));
        g.drawText (name[k], wide ? q.withTrimmedRight (q.getWidth() * 0.42f) : q.withTrimmedLeft (10).withWidth (96), wide ? Justification::centredRight : Justification::centredLeft, false);
        g.setColour (on ? bg.withAlpha (0.7f) : grey); g.setFont (label (12.5f));
        g.drawText (range[k], wide ? q.withTrimmedLeft (q.getWidth() * 0.58f + 10.0f) : q.withTrimmedRight (10), wide ? Justification::centredLeft : Justification::centredRight, false);
    }
    drawWave (g);
    drawButton (g, rPlay, proc.playing ? "PAUSA" : "PLAY", false, coral);
    drawButton (g, rLoop, "LOOP", proc.loopOn(), coral);
    drawButton (g, rSync, "SYNC", proc.sync, mint);
    drawButton (g, rLoad, "CARGAR", false, coral);
    // linea de info: avisos, o datos de la referencia
    g.setFont (label (13.5f));
    if (noticeAge > 0 || (b && ! ready))
    {
        g.setColour (coral);
        g.drawText (noticeAge > 0 ? notice : u8 ("B está vacía: sigue sonando tu mezcla"), rInfo, Justification::centredLeft, true);
    }
    else if (const auto t = proc.track (sel))
    {
        g.setColour (grey);
        g.drawText (clock (proc.position()) + " / " + clock (t->seconds()) + "    " + String (t->integrated, 1) + " LUFS int    Peak " + String (Decibels::gainToDecibels (t->peak), 1) + " dB",
                    rInfo, Justification::centredLeft, true);
    }
    int used = 0; for (int i = 0; i < P::kSlots; ++i) used += proc.slotState (i) != P::slotEmpty;
    g.setColour (grey); g.setFont (label (12.5f)); g.drawText (String (used) + "/16", rLoad.withTrimmedRight (10), Justification::centredRight, false);
    drawSlots (g);
}

//==============================================================================
void DarkReferenceView::setParam (const char* id, float v)
{
    if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); }
    repaint();
}

void DarkReferenceView::browse (int slot)
{
    chooser = std::make_unique<FileChooser> ("Elige una o varias referencias", File::getSpecialLocation (File::userMusicDirectory), proc.wildcard());
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [safe = Component::SafePointer<DarkReferenceView> (this), slot] (const FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              StringArray a; for (const auto& f : fc.getResults()) a.add (f.getFullPathName());
                              safe->add (a, slot);
                          });
}

void DarkReferenceView::add (const StringArray& files, int slot)
{
    if (files.isEmpty()) return;
    if (slot < 0) for (slot = 0; slot < DarkReferenceAudioProcessor::kSlots && proc.slotState (slot) != DarkReferenceAudioProcessor::slotEmpty;) ++slot;
    if (slot >= DarkReferenceAudioProcessor::kSlots) { notice = u8 ("Los 16 espacios están llenos: borra una"); noticeAge = 150; return; }
    const int left = proc.loadFiles (files, slot);
    if (left > 0) { notice = u8 ("16 espacios llenos: ") + String (left) + " sin cargar"; noticeAge = 150; }
    repaint();
}

void DarkReferenceView::mouseDown (const MouseEvent& e)
{
    using P = DarkReferenceAudioProcessor;
    const auto p = hover = e.position;
    drag = none; dragMoved = false;
    if (rA.contains (p) || rB.contains (p)) return setParam ("ab", flag ("ab") ? 0.0f : 1.0f);   // un click en cualquier lado alterna
    for (int k = 0; k < 3; ++k) if (soloRect (k).contains (p)) { proc.solo[k] = ! proc.solo[k]; repaint(); return; }
    if (rMatch.contains (p)) return setParam ("match", flag ("match") ? 0.0f : 1.0f);
    if (rPlay.contains (p)) { proc.playing = ! proc.playing; return; }
    if (rLoop.contains (p))
    {
        if (proc.loopRange().getLength() < 0.25) { notice = u8 ("Arrastra sobre la onda para marcar el loop"); noticeAge = 120; }
        proc.setLoopOn (! proc.loopOn());
        return;
    }
    if (rSync.contains (p)) { proc.sync = ! proc.sync; return; }
    if (rLoad.contains (p)) return browse (-1);
    if (rTrim.expanded (8, 6).contains (p)) { drag = trim; if (auto* q = proc.apvts.getParameter ("trim")) q->beginChangeGesture(); return mouseDrag (e); }
    if (rWave.contains (p)) { if (proc.track (proc.selected()) != nullptr) { drag = wave; dragX = p.x; } else if (proc.slotState (proc.selected()) != P::slotLoading) browse (proc.selected()); return; }
    if (const int i = slotAt (p); i >= 0)
    {
        if (proc.slotState (i) == P::slotEmpty) browse (i);
        else if (p.x > slotRect (i).getRight() - 44) proc.clearSlot (i);
        else if (proc.slotState (i) == P::slotError) browse (i);   // archivo perdido: buscarlo de nuevo
        else proc.selectSlot (i);
    }
}

void DarkReferenceView::mouseDrag (const MouseEvent& e)
{
    hover = e.position;
    if (drag == wave) dragMoved = dragMoved || std::abs (e.position.x - dragX) > 5.0f;
    if (drag == trim) if (auto* q = proc.apvts.getParameter ("trim")) q->setValueNotifyingHost (jlimit (0.0f, 1.0f, (e.position.x - rTrim.getX()) / rTrim.getWidth()));
    repaint();
}

void DarkReferenceView::mouseUp (const MouseEvent& e)
{
    if (drag == wave)
    {
        const double a = waveTime (dragX), b = waveTime (e.position.x);
        if (dragMoved && std::abs (b - a) >= 0.25) proc.setLoop (a, b); else proc.seek (waveTime (e.position.x));
    }
    if (drag == trim) if (auto* q = proc.apvts.getParameter ("trim")) q->endChangeGesture();
    drag = none; dragMoved = false;
    repaint();
}

void DarkReferenceView::mouseDoubleClick (const MouseEvent& e) { if (rTrim.expanded (8, 6).contains (e.position)) setParam ("trim", 0.5f); }

void DarkReferenceView::mouseMove (const MouseEvent& e)
{
    hover = e.position;
    bool band = false;
    for (int k = 0; k < 3; ++k) band = band || soloRect (k).contains (hover);
    const bool hot = band || rA.contains (hover) || rB.contains (hover) || rMatch.contains (hover) || rPlay.contains (hover) || rLoop.contains (hover)
                  || rSync.contains (hover) || rLoad.contains (hover) || slotAt (hover) >= 0;
    setMouseCursor (hot ? MouseCursor::PointingHandCursor : rWave.contains (hover) ? MouseCursor::IBeamCursor : MouseCursor::NormalCursor);
}

bool DarkReferenceView::isInterestedInFileDrag (const StringArray& f) { for (const auto& s : f) if (proc.canLoad (s)) return true; return false; }
void DarkReferenceView::fileDragMove (const StringArray&, int x, int y) { dropSlot = slotAt (Point<int> (x, y).toFloat()); repaint(); }
void DarkReferenceView::filesDropped (const StringArray& f, int x, int y) { dropSlot = -1; add (f, slotAt (Point<int> (x, y).toFloat())); }

//==============================================================================
DarkReferenceAudioProcessorEditor::DarkReferenceAudioProcessorEditor (DarkReferenceAudioProcessor& p) : AudioProcessorEditor (&p), view (p), proc (p)
{
    addAndMakeVisible (view);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) DarkReferenceView::W / DarkReferenceView::H);
    setResizeLimits (756, 462, 2160, 1320);
    const int w = p.uiWidth > 0 ? jlimit (756, 2160, p.uiWidth.load()) : DarkReferenceView::W;
    setSize (w, roundToInt ((double) w * DarkReferenceView::H / DarkReferenceView::W));
}

void DarkReferenceAudioProcessorEditor::resized()
{
    view.setTransform (AffineTransform::scale ((float) getWidth() / (float) DarkReferenceView::W, (float) getHeight() / (float) DarkReferenceView::H));
    proc.uiWidth = getWidth();
}
