#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static AudioProcessorValueTreeState::ParameterLayout layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "ab", 1 }, "A/B", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Match", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "trim", 1 }, "Ref Volume", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    return l;
}

DarkReferenceAudioProcessor::DarkReferenceAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DarkReference", layout())
{
    pAB = apvts.getRawParameterValue ("ab"); pMatch = apvts.getRawParameterValue ("match"); pTrim = apvts.getRawParameterValue ("trim");
    formats.registerBasicFormats();
   #if JUCE_WINDOWS
    // si el DAW se cerró mal pueden quedar temporales; los que están en uso Windows no los deja borrar
    for (const auto& f : dab::Track::tempFolder().findChildFiles (File::findFiles, false, "*.raw"))
        if (Time::getCurrentTime() - f.getLastModificationTime() > RelativeTime::hours (12)) f.deleteFile();
   #endif
    for (auto* m : { &mA, &mB }) for (auto& p : m->peak) p = 0.0f;
    startTimer (500);
}

DarkReferenceAudioProcessor::~DarkReferenceAudioProcessor()
{
    stopTimer();
    for (auto& s : slots) ++s.gen;
    pool.removeAllJobs (true, 20000);
}

bool DarkReferenceAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == l.getMainInputChannelSet() && (o == AudioChannelSet::stereo() || o == AudioChannelSet::mono());
}

void DarkReferenceAudioProcessor::prepareToPlay (double sr, int block)
{
    hostRate = sr;
    lmA.prepare (sr); lmB.prepare (sr);
    for (auto* f : { &xLow, &xHigh, &xAlign }) { f->prepare ({ sr, (uint32) jmax (1, block), 2 }); f->reset(); }
    xLow.setCutoffFrequency (kLowHz); xHigh.setCutoffFrequency (kHighHz); xAlign.setCutoffFrequency (kHighHz);
    soloMix = 0.0f; hostWasPlaying = false;
    const int n = jmax (256, block);
    for (auto& b : bufB) b.assign ((size_t) n, 0.0f);
    fadeStep = (float) (1.0 / (0.008 * sr));
    gainCoef = (float) (1.0 - std::exp (-1.0 / (0.02 * sr)));
    cur = {}; old = {}; curSlot = -1; mix = 0.0f; lastWantB = false; lastMatch = false;

    // referencias pendientes, o convertidas a otra frecuencia de muestreo
    for (int i = 0; i < kSlots; ++i)
    {
        const auto t = track (i);
        if (slots[(size_t) i].state != slotEmpty && slots[(size_t) i].state != slotError && (t == nullptr || t->sr != sr)) startLoad (i);
    }
}

//==============================================================================
bool DarkReferenceAudioProcessor::canLoad (const String& path) const
{
    return File (path).hasFileExtension (wildcard().replace ("*", ""));
}

int DarkReferenceAudioProcessor::loadFiles (const StringArray& paths, int first)
{
    int slot = jlimit (0, kSlots - 1, first), left = 0, firstLoaded = -1;
    bool replaceFirst = true;   // el primero reemplaza el slot elegido; el resto llena los vacíos
    for (const auto& p : paths)
    {
        if (! canLoad (p)) continue;
        if (! replaceFirst)
        {
            int k = 0;
            while (k < kSlots && slotState ((slot + k) % kSlots) != slotEmpty) ++k;
            if (k == kSlots) { ++left; continue; }
            slot = (slot + k) % kSlots;
        }
        replaceFirst = false;
        auto& s = slots[(size_t) slot];
        { const ScopedLock sl (metaLock); s.file = File (p); }
        swapTrack (slot, {});
        s.pos = 0.0; s.l0 = 0.0; s.l1 = 0.0; s.loop = false; s.offset = 0.0; s.fresh = true;
        startLoad (slot);
        if (firstLoaded < 0) firstLoaded = slot;
    }
    if (firstLoaded >= 0 && slotState (sel) == slotEmpty) selectSlot (firstLoaded);
    return left;
}

void DarkReferenceAudioProcessor::startLoad (int i)
{
    auto& s = slots[(size_t) i];
    const int gen = ++s.gen;
    const double sr = hostRate.load() > 0.0 ? hostRate.load() : 48000.0;
    File f; { const ScopedLock sl (metaLock); f = s.file; }
    s.progress = 0.0f; s.state = slotLoading;
    pool.addJob ([this, i, gen, sr, f]
    {
        auto& slot = slots[(size_t) i];
        auto cancelled = [&] { return slot.gen.load() != gen; };
        if (cancelled()) return;
        auto t = dab::Track::load (formats, f, sr, slot.progress, cancelled);
        if (cancelled()) return;
        const bool ok = t != nullptr;
        if (ok && slot.fresh.exchange (false)) slot.pos = t->loudestSec;
        swapTrack (i, std::move (t));
        slot.state = ok ? slotReady : slotError;
        rematch = true;
    });
}

void DarkReferenceAudioProcessor::swapTrack (int i, std::shared_ptr<dab::Track> t)
{
    const SpinLock::ScopedLockType sl (trackLock);
    auto& s = slots[(size_t) i];
    if (s.track != nullptr) retired.push_back (std::move (s.track));
    s.track = std::move (t);
}

void DarkReferenceAudioProcessor::timerCallback()
{
    std::vector<std::shared_ptr<dab::Track>> dead;   // se destruyen al salir, sin el lock tomado
    const SpinLock::ScopedLockType sl (trackLock);
    for (size_t i = retired.size(); i-- > 0;)
        if (retired[i].use_count() == 1) { dead.push_back (std::move (retired[i])); retired.erase (retired.begin() + (std::ptrdiff_t) i); }
}

void DarkReferenceAudioProcessor::clearSlot (int i)
{
    auto& s = slots[(size_t) i];
    ++s.gen;
    s.fresh = false;
    s.state = slotEmpty;
    { const ScopedLock sl (metaLock); s.file = File(); }
    s.pos = 0.0; s.l0 = 0.0; s.l1 = 0.0; s.loop = false; s.offset = 0.0;
    swapTrack (i, {});
}

void DarkReferenceAudioProcessor::selectSlot (int i) { sel = jlimit (0, kSlots - 1, i); }

void DarkReferenceAudioProcessor::seek (double sec)
{
    auto& s = slots[(size_t) sel.load()];
    if (sync) s.offset = sec - hostSec.load();   // en SYNC, el click alinea la referencia con el tema
    seekReq = jmax (0.0, sec);
}

void DarkReferenceAudioProcessor::setLoop (double a, double b)
{
    auto& s = slots[(size_t) sel.load()];
    s.loop = false; s.l0 = jmin (a, b); s.l1 = jmax (a, b); s.loop = true;
    if (! sync) seek (jmin (a, b));
    rematch = true;
}

void DarkReferenceAudioProcessor::setLoopOn (bool on)
{
    auto& s = slots[(size_t) sel.load()];
    if (on && s.l1 - s.l0 < 0.25) return;
    s.loop = on;
    if (on && ! sync) seek (s.l0);
    rematch = true;
}

//==============================================================================
void DarkReferenceAudioProcessor::jump (std::shared_ptr<dab::Track> t, int64 p)
{
    if (cur.t != nullptr && cur.g > 0.0f && cur.pos < cur.t->length) { old = cur; old.target = 0.0f; }
    cur.t = std::move (t); cur.g = 0.0f; cur.target = 1.0f;
    cur.pos = cur.t != nullptr ? jlimit ((int64) 0, cur.t->length - 1, p) : 0;
}

// Ganancia de B: iguala a la vez el integrado y el short term de las partes fuertes.
// Una sola ganancia no puede calzar los dos si la dinámica es distinta, así que queda justo al medio
// y la diferencia que sobra se reparte entre los dos.
void DarkReferenceAudioProcessor::computeMatch()
{
    if (cur.t == nullptr || lmA.memoryBlocks() < 30) { matchState = matchWaiting; return; }
    const auto& s = slots[(size_t) curSlot];
    const double now = (double) cur.pos / cur.t->sr;
    const bool inLoop = s.loop && now >= s.l0 - 0.01 && now < s.l1;
    const auto a = lmA.loudness();
    const auto b = inLoop ? cur.t->rangeLoud (s.l0, s.l1) : cur.t->loud;
    if (a.integrated <= 0.0 || a.shortTerm <= 0.0 || b.integrated <= 0.0 || b.shortTerm <= 0.0) { matchState = matchWaiting; return; }
    const float dI = (float) (10.0 * std::log10 (a.integrated / b.integrated)), dS = (float) (10.0 * std::log10 (a.shortTerm / b.shortTerm));
    float db = 0.5f * (dI + dS);
    const float room = jmax (0.0f, -Decibels::gainToDecibels (inLoop ? cur.t->rangePeak (s.l0, s.l1) : cur.t->peak, -100.0f));   // subir B nunca la hace clipear
    const float missing = jmax (0.0f, db - room);
    db = jmin (db, room);
    matchDb = db; matchMissing = missing;
    errShort = db - dS;
    matchState = missing > 0.1f ? matchCapped : matchOk;
    matchPending = false;
}

void DarkReferenceAudioProcessor::renderB (float* L, float* R, int n, bool run)
{
    const auto& s = slots[(size_t) curSlot];
    int64 l0 = 0, l1 = -1;
    if (s.loop && cur.t != nullptr)
    {
        l0 = (int64) (s.l0 * cur.t->sr); l1 = jmin (cur.t->length, (int64) (s.l1 * cur.t->sr));
        if (l1 - l0 < (int64) (0.2 * cur.t->sr)) l1 = -1;
    }
    cur.target = run ? 1.0f : 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float l = 0.0f, r = 0.0f;
        for (auto* v : { &old, &cur })
        {
            if (v->t == nullptr) continue;
            v->g = v->target > v->g ? jmin (v->target, v->g + fadeStep) : jmax (v->target, v->g - fadeStep);
            if (v->g <= 0.0f) continue;
            const float* d = v->t->data + v->pos * 2;
            l += d[0] * v->g; r += d[1] * v->g;
            if (++v->pos >= v->t->length)
            {
                if (v == &cur && l1 < 0) v->pos = 0;
                else if (v == &old) { v->pos = v->t->length - 1; v->g = v->target = 0.0f; }
            }
            if (v == &cur && ((l1 >= 0 && v->pos == l1) || v->pos >= v->t->length)) jump (cur.t, l0);
        }
        L[i] = l; R[i] = r;
    }
    if (old.g <= 0.0f) old.t = nullptr;
}

void DarkReferenceAudioProcessor::pushScope (Scope& s, const float* l, const float* r, int n)
{
    int w = s.w.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        s.l[(size_t) w].store (l[i], std::memory_order_relaxed); s.r[(size_t) w].store (r[i], std::memory_order_relaxed);
        w = (w + 1) & (kFft - 1);
    }
    s.w.store (w, std::memory_order_release);
}

void DarkReferenceAudioProcessor::processBlock (AudioBuffer<float>& buf, MidiBuffer&)
{
    ScopedNoDenormals nd;
    if (buf.getNumSamples() == 0 || buf.getNumChannels() == 0 || bufB[0].empty()) return;
    const bool offline = isNonRealtime();
    processAB (buf, offline);
    processSolo (buf, offline);
}

// Tres bandas Linkwitz-Riley de 24 dB/oct. Van después del switch: A y B pasan por el mismo filtro.
// Sin solo no se toca una sola muestra, y al exportar offline tampoco.
void DarkReferenceAudioProcessor::processSolo (AudioBuffer<float>& buf, bool offline)
{
    bool on[3]; int count = 0;
    for (int k = 0; k < 3; ++k) { on[k] = solo[k]; count += on[k] ? 1 : 0; }
    const bool active = count > 0 && count < 3 && ! offline;
    if (offline) soloMix = 0.0f;
    const int ch = jmin (2, buf.getNumChannels()), n = buf.getNumSamples();
    for (int i = 0; i < n; ++i)
    {
        soloMix = active ? jmin (1.0f, soloMix + fadeStep) : jmax (0.0f, soloMix - fadeStep);
        if (active)
            for (int k = 0; k < 3; ++k)
            {
                const float t = on[k] ? 1.0f : 0.0f;
                bandGain[k] = soloMix <= fadeStep ? t : (t > bandGain[k] ? jmin (t, bandGain[k] + fadeStep) : jmax (t, bandGain[k] - fadeStep));
            }
        for (int c = 0; c < ch; ++c)
        {
            float* d = buf.getWritePointer (c);
            float low, rest, mid, high, a, b;
            xLow.processSample (c, d[i], low, rest);
            xHigh.processSample (c, rest, mid, high);
            xAlign.processSample (c, low, a, b);   // misma fase que el corte de arriba
            if (soloMix > 0.0f) d[i] += soloMix * ((a + b) * bandGain[0] + mid * bandGain[1] + high * bandGain[2] - d[i]);
        }
    }
}

void DarkReferenceAudioProcessor::processAB (AudioBuffer<float>& buf, bool offline)
{
    const int total = buf.getNumSamples(), ch = buf.getNumChannels();
    const double sr = hostRate;
    float* outL = buf.getWritePointer (0); float* outR = buf.getWritePointer (jmin (1, ch - 1));

    // --- estado del host ---
    bool hostPlaying = false;
    if (auto* ph = getPlayHead())
        if (const auto p = ph->getPosition())
        {
            hostPlaying = p->getIsPlaying();
            if (const auto t = p->getTimeInSamples()) hostSec = (double) *t / sr;
            else if (const auto ts = p->getTimeInSeconds()) hostSec = *ts;
        }
    if (hostPlaying && ! hostWasPlaying) lmA.restartIntegrated();
    hostWasPlaying = hostPlaying;

    // --- medir A (siempre, aunque estés escuchando B) ---
    bool newA = false;
    float pk[2] {};
    for (int i = 0; i < total; ++i)
    {
        pk[0] = jmax (pk[0], std::abs (outL[i])); pk[1] = jmax (pk[1], std::abs (outR[i]));
        newA = lmA.push (outL[i], outR[i]) || newA;
    }
    if (newA) { mA.st = lmA.shortTerm(); }
    raise (mA.peak[0], pk[0]); raise (mA.peak[1], pk[1]);
    pushScope (scA, outL, outR, total);

    // --- pista elegida ---
    const int want = sel;
    std::shared_ptr<dab::Track> t = cur.t;
    {
        const SpinLock::ScopedTryLockType sl (trackLock);
        if (sl.isLocked()) t = slots[(size_t) want].track; else if (want != curSlot) t = nullptr;
    }
    if (t != nullptr && t->sr != sr) t = nullptr;
    auto& slot = slots[(size_t) want];
    if (want != curSlot || t != cur.t)
    {
        curSlot = want;
        jump (t, t != nullptr ? (int64) (slot.pos * sr) : 0);
        matchPending = true;
        lmB.clearShort(); mB.st = -200.0f;
    }
    const double sk = seekReq.exchange (-1.0);
    const bool syncOn = sync;
    if (cur.t != nullptr && sk >= 0.0 && ! syncOn) { jump (cur.t, (int64) (sk * sr)); matchPending = true; lmB.clearShort(); }
    if (rematch.exchange (false)) matchPending = true;

    // al exportar sale siempre tu mezcla; sin referencia cargada, también
    const bool wantB = pAB->load() > 0.5f && ! offline && cur.t != nullptr;
    const bool run = syncOn ? hostPlaying : (playing.load() && (wantB || mix > 0.0f));

    if (syncOn && hostPlaying && cur.t != nullptr)
    {
        const int64 len = cur.t->length;
        int64 p = (int64) std::llround ((hostSec + slot.offset) * sr);
        if (slot.loop)
        {
            const int64 a = (int64) (slot.l0 * sr), b = jmin (len, (int64) (slot.l1 * sr));
            if (b > a && p >= a) p = a + (p - a) % (b - a);
        }
        p = ((p % len) + len) % len;
        if (std::abs (p - cur.pos) > 32) { jump (cur.t, p); matchPending = true; }
    }

    // --- match: se calcula al cambiar a B, de tema o de loop; mientras escuchas B no se mueve ---
    const bool matchOn = pMatch->load() > 0.5f;
    if (matchOn && (! lastMatch || (wantB && ! lastWantB) || (newA && ! wantB && mix <= 0.0f))) matchPending = true;   // en A se mantiene al día
    if (! matchOn) { matchState = matchOff; matchDb = 0.0f; matchMissing = 0.0f; }
    else if (matchPending) computeMatch();
    lastMatch = matchOn; lastWantB = wantB;
    gainTarget = Decibels::decibelsToGain ((matchOn ? matchDb.load() : 0.0f) + pTrim->load());
    if (mix <= 0.0f) gain = gainTarget;

    // --- B ---
    const bool active = run || cur.g > 0.0f || old.t != nullptr || mix > 0.0f || wantB;
    bRunning = run && cur.t != nullptr;
    if (cur.t == nullptr && old.t == nullptr && mix <= 0.0f) return;
    if (cur.t != nullptr) slot.pos = (double) cur.pos / sr;
    if (! active) return;

    const int maxN = (int) bufB[0].size();
    float pb[2] {};
    for (int off = 0; off < total; off += maxN)
    {
        const int n = jmin (maxN, total - off);
        float *bl = bufB[0].data(), *br = bufB[1].data(), *ol = outL + off, *orr = outR + off;
        renderB (bl, br, n, run);
        for (int i = 0; i < n; ++i)
        {
            gain += gainCoef * (gainTarget - gain);
            bl[i] *= gain; br[i] *= gain;
            mix = wantB ? jmin (1.0f, mix + fadeStep) : jmax (0.0f, mix - fadeStep);
            if (mix > 0.0f)
            {
                if (ch > 1) { ol[i] += mix * (bl[i] - ol[i]); orr[i] += mix * (br[i] - orr[i]); }
                else          ol[i] += mix * (0.5f * (bl[i] + br[i]) - ol[i]);
            }
            pb[0] = jmax (pb[0], std::abs (bl[i])); pb[1] = jmax (pb[1], std::abs (br[i]));
            if (run && lmB.push (bl[i], br[i])) mB.st = lmB.shortTerm();
        }
        if (run) pushScope (scB, bl, br, n);
    }
    raise (mB.peak[0], pb[0]); raise (mB.peak[1], pb[1]);
    if (cur.t != nullptr) slot.pos = (double) cur.pos / sr;
}

//==============================================================================
void DarkReferenceAudioProcessor::getStateInformation (MemoryBlock& mb)
{
    auto st = apvts.copyState();
    st.removeChild (st.getChildWithName ("refs"), nullptr);
    ValueTree refs ("refs");
    refs.setProperty ("sel", sel.load(), nullptr);
    refs.setProperty ("sync", sync.load(), nullptr);
    refs.setProperty ("ui", uiWidth.load(), nullptr);
    const ScopedLock sl (metaLock);
    for (int i = 0; i < kSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        if (s.state == slotEmpty) continue;
        ValueTree r ("ref");
        r.setProperty ("i", i, nullptr);
        r.setProperty ("file", s.file.getFullPathName(), nullptr);
        r.setProperty ("pos", s.pos.load(), nullptr);
        r.setProperty ("l0", s.l0.load(), nullptr);
        r.setProperty ("l1", s.l1.load(), nullptr);
        r.setProperty ("loop", s.loop.load(), nullptr);
        r.setProperty ("off", s.offset.load(), nullptr);
        refs.appendChild (r, nullptr);
    }
    st.appendChild (refs, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, mb);
}

void DarkReferenceAudioProcessor::setStateInformation (const void* d, int n)
{
    auto xml = getXmlFromBinary (d, n);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto st = ValueTree::fromXml (*xml);
    const auto refs = st.getChildWithName ("refs").createCopy();
    st.removeChild (st.getChildWithName ("refs"), nullptr);
    apvts.replaceState (st);
    if (auto* p = apvts.getParameter ("ab")) p->setValueNotifyingHost (0.0f);   // el proyecto abre siempre en A

    for (int i = 0; i < kSlots; ++i) clearSlot (i);
    sync = (bool) refs.getProperty ("sync", false);
    uiWidth = (int) refs.getProperty ("ui", 0);
    for (const auto& r : refs)
    {
        const int i = r.getProperty ("i", -1);
        const String path = r.getProperty ("file").toString();
        if (i < 0 || i >= kSlots || ! File::isAbsolutePath (path)) continue;
        auto& s = slots[(size_t) i];
        { const ScopedLock sl (metaLock); s.file = File (path); }
        s.pos = (double) r.getProperty ("pos", 0.0); s.l0 = (double) r.getProperty ("l0", 0.0); s.l1 = (double) r.getProperty ("l1", 0.0);
        s.loop = (bool) r.getProperty ("loop", false); s.offset = (double) r.getProperty ("off", 0.0);
        s.state = slotLoading;
        if (hostRate.load() > 0.0) startLoad (i);   // si no, lo carga prepareToPlay con la frecuencia correcta
    }
    selectSlot ((int) refs.getProperty ("sel", 0));
}

AudioProcessorEditor* DarkReferenceAudioProcessor::createEditor() { return new DarkReferenceAudioProcessorEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DarkReferenceAudioProcessor(); }
