#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "DarkSamplerKit.h"

using namespace juce;

DarkSamplerAudioProcessor::DarkSamplerAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& p : padPlaying) p.store (false);
    for (auto& f : padFam) f.store (-1);
    loadFactoryKit();
}


void DarkSamplerAudioProcessor::loadFactoryKit()
{
    using namespace DarkSamplerKitData;
    struct K { const char* data; int size; const char* name; int choke; };
    const K kit[dsmp::kPads] = {
        { _01_KICK_wav, _01_KICK_wavSize, "KICK", 0 },       { _02_SNARE_wav, _02_SNARE_wavSize, "SNARE", 0 },
        { _03_HAT_C_wav, _03_HAT_C_wavSize, "HAT C", 1 },    { _04_HAT_O_wav, _04_HAT_O_wavSize, "HAT O", 1 },
        { _05_KICK_2_wav, _05_KICK_2_wavSize, "KICK 2", 0 }, { _06_SNARE_2_wav, _06_SNARE_2_wavSize, "SNARE 2", 0 },
        { _07_HAT_PED_wav, _07_HAT_PED_wavSize, "HAT PED", 1 }, { _08_RIDE_wav, _08_RIDE_wavSize, "RIDE", 0 },
        { _09_TOM_LO_wav, _09_TOM_LO_wavSize, "TOM LO", 0 }, { _10_TOM_MID_wav, _10_TOM_MID_wavSize, "TOM MID", 0 },
        { _11_TOM_HI_wav, _11_TOM_HI_wavSize, "TOM HI", 0 }, { _12_CRASH_wav, _12_CRASH_wavSize, "CRASH", 0 },
        { _13_RIM_wav, _13_RIM_wavSize, "RIM", 0 },          { _14_CLAP_wav, _14_CLAP_wavSize, "CLAP", 0 },
        { _15_SHAKER_wav, _15_SHAKER_wavSize, "SHAKER", 0 }, { _16_CONGA_wav, _16_CONGA_wavSize, "CONGA", 0 } };

    WavAudioFormat wav;
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        std::unique_ptr<AudioFormatReader> rd (wav.createReaderFor (new MemoryInputStream (kit[p].data, (size_t) kit[p].size, false), true));
        if (rd == nullptr) continue;
        const int n = (int) rd->lengthInSamples;
        auto s = std::make_shared<dsmp::Sample>();
        s->data.setSize (2, n);
        rd->read (&s->data, 0, n, 0, true, true);
        s->data.copyFrom (1, 0, s->data, 0, 0, n);
        s->sampleRate = rd->sampleRate;
        s->name = kit[p].name;
        padFam[(size_t) p].store (-1);
        setSample (p, s);
        if (auto* prm = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (pid (p, "choke"))))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) kit[p].choke));
    }
}

AudioProcessorValueTreeState::ParameterLayout DarkSamplerAudioProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    using F = AudioParameterFloat;
    using C = AudioParameterChoice;
    using I = AudioParameterInt;

    layout.add (std::make_unique<F> (ParameterID { "master", 1 }, "Master", NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), 0.0f));
    layout.add (std::make_unique<F> (ParameterID { "pvel", 1 }, "Preview Velocity", NormalisableRange<float> (0.1f, 1.0f, 0.01f), 0.8f));

    for (int p = 0; p < dsmp::kPads; ++p)
    {
        const String n = "Pad " + String (p + 1) + " ";
        auto id = [p] (const char* s) { return ParameterID { pid (p, s), 1 }; };
        layout.add (std::make_unique<F> (id ("tune"),  n + "Tune",   NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f));
        layout.add (std::make_unique<F> (id ("level"), n + "Level",  NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), 0.0f));
        layout.add (std::make_unique<F> (id ("pan"),   n + "Pan",    NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));
        layout.add (std::make_unique<F> (id ("start"), n + "Start",  NormalisableRange<float> (0.0f, 0.95f, 0.001f), 0.0f));
        layout.add (std::make_unique<F> (id ("decay"), n + "Decay",  NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f));
        layout.add (std::make_unique<F> (id ("cutoff"), n + "Cutoff", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f));
        layout.add (std::make_unique<F> (id ("res"),   n + "Resonance", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<F> (id ("drive"), n + "Drive",  NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<C> (id ("bits"),  n + "Bits",   StringArray { "16 BIT", "12 BIT", "8 BIT" }, 0));
        layout.add (std::make_unique<C> (id ("rate"),  n + "Rate",   StringArray { "OFF", "32.0K", "26.0K", "22.0K", "16.0K" }, 0));
        layout.add (std::make_unique<I> (id ("choke"), n + "Choke",  0, 4, 0));
    }
    return layout;
}

bool DarkSamplerAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void DarkSamplerAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& v : voices) v.active = false;
    for (auto& p : padPlaying) p.store (false);
}

dsmp::PadSettings DarkSamplerAudioProcessor::getPadSettings (int p) const
{
    auto get = [this, p] (const char* s) { return apvts.getRawParameterValue (pid (p, s))->load(); };
    dsmp::PadSettings ps;
    ps.tuneSemis = get ("tune");
    ps.levelDb = get ("level");
    ps.pan = get ("pan");
    ps.start = get ("start");
    ps.decay = get ("decay");
    ps.cutoff = get ("cutoff");
    ps.res = get ("res");
    ps.drive = get ("drive");
    ps.bits = (int) get ("bits");
    ps.rate = (int) get ("rate");
    ps.choke = (int) get ("choke");
    return ps;
}

std::shared_ptr<const dsmp::Sample> DarkSamplerAudioProcessor::getSample (int pad) const
{
    const SpinLock::ScopedLockType sl (sampleLock);
    return samples[(size_t) pad];
}

void DarkSamplerAudioProcessor::setSample (int pad, std::shared_ptr<dsmp::Sample> s)
{
    {
        const SpinLock::ScopedLockType sl (sampleLock);
        samples[(size_t) pad] = std::move (s);
    }
    sampleVersion.fetch_add (1);
}

void DarkSamplerAudioProcessor::clearSample (int pad) { padFam[(size_t) pad].store (-1); setSample (pad, nullptr); }

bool DarkSamplerAudioProcessor::loadSampleFromFile (int pad, const File& f)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 1) return false;

    const int n = (int) jmin ((int64) (reader->sampleRate * 60.0), reader->lengthInSamples);   // máximo 60 s
    auto s = std::make_shared<dsmp::Sample>();
    s->data.setSize (2, n);
    s->data.clear();
    AudioBuffer<float> tmp ((int) jmax (1u, reader->numChannels), n);
    reader->read (&tmp, 0, n, 0, true, true);
    s->data.copyFrom (0, 0, tmp, 0, 0, n);
    s->data.copyFrom (1, 0, tmp, tmp.getNumChannels() > 1 ? 1 : 0, 0, n);
    s->sampleRate = reader->sampleRate;
    s->name = f.getFileNameWithoutExtension();
    s->path = f.getFullPathName();
    padFam[(size_t) pad].store (-1);
    setSample (pad, s);
    return true;
}


// ---------------------------------------------------------------- carpeta: anterior / siguiente
static Array<File> audioFilesNextTo (const File& f)
{
    Array<File> list;
    for (const auto& e : RangedDirectoryIterator (f.getParentDirectory(), false, "*", File::findFiles))
    {
        const auto x = e.getFile();
        if (x.getFileName().startsWith (".")) continue;
        if (x.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;caf")) list.add (x);
    }
    struct Cmp { static int compareElements (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName(), false); } } cmp;
    list.sort (cmp);
    return list;
}

bool DarkSamplerAudioProcessor::hasFolderFile (int pad) const
{
    auto s = getSample (pad);
    return s != nullptr && s->path.isNotEmpty() && File (s->path).existsAsFile();
}

bool DarkSamplerAudioProcessor::stepSample (int pad, int dir)
{
    auto s = getSample (pad);
    if (s == nullptr || s->path.isEmpty()) return false;
    const File cur (s->path);
    if (! cur.existsAsFile()) return false;
    const auto list = audioFilesNextTo (cur);
    if (list.size() < 2) return false;
    int idx = -1;
    for (int i = 0; i < list.size(); ++i) if (list[i] == cur) { idx = i; break; }
    if (idx < 0) return false;
    for (int tries = 0; tries < list.size(); ++tries)    // salta los que no se puedan leer
    {
        idx = (idx + (dir >= 0 ? 1 : -1) + list.size()) % list.size();
        if (loadSampleFromFile (pad, list[idx])) return true;
    }
    return false;
}

int DarkSamplerAudioProcessor::exportAllSamples (const File& folder)
{
    folder.createDirectory();
    int n = 0;
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        auto s = getSample (p);
        if (s == nullptr) continue;
        const String nm = String (p + 1).paddedLeft ('0', 2) + "_" + File::createLegalFileName (s->name.isEmpty() ? "PAD" : s->name);
        if (exportSample (p, folder.getChildFile (nm + ".wav"), false)) ++n;
    }
    return n;
}

// ---------------------------------------------------------------- Drum Clone
struct DarkSamplerAudioProcessor::CloneWorker : public Thread
{
    CloneWorker (DarkSamplerAudioProcessor& o, const File& f, const dclone::Params& p) : Thread ("Dark Clone"), owner (o), file (f), params (p) {}
    ~CloneWorker() override { cancelFlag.store (true); stopThread (20000); }

    void setStage (const String& s) { const SpinLock::ScopedLockType sl (owner.cloneLock); owner.cloneStage = s; }

    void run() override
    {
        owner.cloneBusy.store (true);
        owner.cloneProgress.store (0.0f);
        setStage ("LEYENDO");
        AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples < 8192)
        {
            setStage ("NO SE PUDO LEER");
            owner.cloneBusy.store (false);
            return;
        }
        const int n = (int) jmin ((int64) (reader->sampleRate * 60.0 * 8.0), reader->lengthInSamples);   // hasta 8 minutos
        AudioBuffer<float> tmp ((int) jmax (1u, reader->numChannels), n);
        reader->read (&tmp, 0, n, 0, true, true);
        AudioBuffer<float> st (2, n);
        st.copyFrom (0, 0, tmp, 0, 0, n);
        st.copyFrom (1, 0, tmp, tmp.getNumChannels() > 1 ? 1 : 0, 0, n);
        owner.cloneProgress.store (0.01f);

        auto res = dclone::analyse (st, reader->sampleRate, file.getFileNameWithoutExtension(), params,
                                    [this] (float p, const char* s) { owner.cloneProgress.store (p); setStage (s); }, cancelFlag);
        if (cancelFlag.load() || threadShouldExit()) { owner.cloneBusy.store (false); return; }
        owner.applyCloneResult (res);
        setStage (res->hits.empty() ? "SIN GOLPES" : "LISTO");
        owner.cloneProgress.store (1.0f);
        owner.cloneBusy.store (false);
    }

    DarkSamplerAudioProcessor& owner;
    File file;
    dclone::Params params;
    std::atomic<bool> cancelFlag { false };
};

DarkSamplerAudioProcessor::~DarkSamplerAudioProcessor()
{
    if (cloneWorker != nullptr)
    {
        cloneWorker->cancelFlag.store (true);
        cloneWorker->stopThread (20000);
    }
}

void DarkSamplerAudioProcessor::startClone (const File& song)
{
    if (cloneBusy.load()) return;
    cloneWorker.reset();   // el anterior ya termino (el destructor espera al hilo)
    cloneFile = song.getFullPathName();
    dclone::Params p;
    p.isolate = cloneIsolate.load();
    cloneWorker = std::make_unique<CloneWorker> (*this, song, p);
    cloneBusy.store (true);
    cloneWorker->startThread (Thread::Priority::background);
}

void DarkSamplerAudioProcessor::rerunClone()
{
    if (cloneFile.isNotEmpty() && File (cloneFile).existsAsFile()) startClone (File (cloneFile));
}

void DarkSamplerAudioProcessor::applyCloneResult (const std::shared_ptr<dclone::Result>& res)
{
    {
        const SpinLock::ScopedLockType sl (cloneLock);
        cloneResult = res;
    }
    if (res == nullptr || res->hits.empty()) return;
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        auto s = res->pads[(size_t) p];
        padFam[(size_t) p].store (s != nullptr ? res->padFam[(size_t) p] : -1);
        setSample (p, s);
        const int fam = res->padFam[(size_t) p];
        const int choke = (s != nullptr && (fam == dclone::HatC || fam == dclone::HatO)) ? 1 : 0;
        if (auto* prm = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (pid (p, "choke"))))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) choke));
    }
    selectedPad.store (0);
}

bool DarkSamplerAudioProcessor::exportSample (int pad, const File& dest, bool printWithSound)
{
    auto smp = getSample (pad);
    if (smp == nullptr) return false;

    AudioBuffer<float> buf;
    double rate = smp->sampleRate;
    if (printWithSound)
    {
        rate = 44100.0;
        buf = dsmp::renderPadOffline (smp, getPadSettings (pad), rate);
    }
    else
        buf.makeCopyOf (smp->data);

    File target = dest.hasFileExtension ("wav") ? dest : dest.withFileExtension ("wav");
    target.deleteFile();
    std::unique_ptr<FileOutputStream> os (target.createOutputStream());
    if (os == nullptr) return false;
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, 24, {}, 0));
    if (w == nullptr) return false;
    os.release();   // el writer es dueño del stream
    return w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
}

void DarkSamplerAudioProcessor::triggerPad (int pad, float velocity)
{
    int s1, z1, s2, z2;
    fifo.prepareToWrite (1, s1, z1, s2, z2);
    if (z1 > 0) { fifoStore[(size_t) s1] = { 0, jlimit (0, dsmp::kPads - 1, pad), jlimit (0.0f, 1.0f, velocity) }; fifo.finishedWrite (1); }
}

void DarkSamplerAudioProcessor::stopAll()
{
    int s1, z1, s2, z2;
    fifo.prepareToWrite (1, s1, z1, s2, z2);
    if (z1 > 0) { fifoStore[(size_t) s1] = { 1, 0, 0.0f }; fifo.finishedWrite (1); }
}

void DarkSamplerAudioProcessor::startVoice (int pad, float vel)
{
    std::shared_ptr<const dsmp::Sample> s;
    {
        const SpinLock::ScopedTryLockType sl (sampleLock);
        if (! sl.isLocked()) return;
        s = samples[(size_t) pad];
    }
    if (s == nullptr) return;

    const auto ps = getPadSettings (pad);
    if (ps.choke > 0)
        for (int i = 0; i < dsmp::kPads; ++i)
            if (i != pad && voices[(size_t) i].active && getPadSettings (i).choke == ps.choke)
                voices[(size_t) i].choking = true;

    voices[(size_t) pad].start (std::move (s), pad, vel, ps.start);
}

void DarkSamplerAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // eventos de la interfaz (botones de preview, clicks en pads)
    {
        int s1, z1, s2, z2;
        fifo.prepareToRead (fifo.getNumReady(), s1, z1, s2, z2);
        auto handle = [this] (const Event& e)
        {
            if (e.type == 0) startVoice (e.pad, e.vel);
            else for (auto& v : voices) v.choking = v.active;
        };
        for (int i = 0; i < z1; ++i) handle (fifoStore[(size_t) (s1 + i)]);
        for (int i = 0; i < z2; ++i) handle (fifoStore[(size_t) (s2 + i)]);
        fifo.finishedRead (z1 + z2);
    }

    // MIDI: notas 36..51 = pads 1..16 (one-shot, no hace falta el note off)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int pad = m.getNoteNumber() - dsmp::kFirstNote;
            if (pad >= 0 && pad < dsmp::kPads) startVoice (pad, m.getFloatVelocity());
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (auto& v : voices) v.choking = v.active;
    }

    for (int p = 0; p < dsmp::kPads; ++p) blockSettings[(size_t) p] = getPadSettings (p);

    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        auto& v = voices[(size_t) p];
        v.render (blockSettings[(size_t) p], sr, l, r, n);
        padPlaying[(size_t) p].store (v.active);
    }

    const float master = Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load(), -60.0f);
    buffer.applyGain (master);
    // seguridad: nunca pasar de ±1 por mucho
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i) d[i] = jlimit (-2.0f, 2.0f, d[i]);
    }
}

AudioProcessorEditor* DarkSamplerAudioProcessor::createEditor() { return new DarkSamplerAudioProcessorEditor (*this); }

void DarkSamplerAudioProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    ValueTree smp ("SAMPLES");
    FlacAudioFormat flac;
    for (int p = 0; p < dsmp::kPads; ++p)
    {
        auto s = getSample (p);
        if (s == nullptr) continue;
        MemoryBlock mb;
        {
            auto os = std::make_unique<MemoryOutputStream> (mb, false);
            std::unique_ptr<AudioFormatWriter> w (flac.createWriterFor (os.get(), s->sampleRate, 2, 24, {}, 5));
            if (w == nullptr) continue;
            os.release();
            w->writeFromAudioSampleBuffer (s->data, 0, s->length());
        }   // al destruirse el writer se completa el stream
        ValueTree e ("PAD");
        e.setProperty ("index", p, nullptr);
        e.setProperty ("name", s->name, nullptr);
        e.setProperty ("path", s->path, nullptr);
        e.setProperty ("fam", padFam[(size_t) p].load(), nullptr);
        e.setProperty ("data", var (mb), nullptr);
        smp.appendChild (e, nullptr);
    }
    state.removeChild (state.getChildWithName ("SAMPLES"), nullptr);
    state.appendChild (smp, nullptr);
    state.setProperty ("selectedPad", selectedPad.load(), nullptr);
    state.setProperty ("uiSize", uiSize.load(), nullptr);
    state.setProperty ("cloneIsolate", cloneIsolate.load(), nullptr);
    MemoryOutputStream out (dest, false);
    state.writeToStream (out);
}

void DarkSamplerAudioProcessor::setStateInformation (const void* data, int size)
{
    auto state = ValueTree::readFromData (data, (size_t) size);
    if (! state.isValid()) return;

    FlacAudioFormat flac;
    auto smp = state.getChildWithName ("SAMPLES");
    std::array<std::shared_ptr<dsmp::Sample>, dsmp::kPads> loaded;
    std::array<int, dsmp::kPads> famLoaded; famLoaded.fill (-1);
    for (auto e : smp)
    {
        const int p = e.getProperty ("index", -1);
        auto* mb = e.getProperty ("data").getBinaryData();
        if (p < 0 || p >= dsmp::kPads || mb == nullptr) continue;
        std::unique_ptr<AudioFormatReader> rd (flac.createReaderFor (new MemoryInputStream (mb->getData(), mb->getSize(), false), true));
        if (rd == nullptr) continue;
        auto s = std::make_shared<dsmp::Sample>();
        s->data.setSize (2, (int) rd->lengthInSamples);
        rd->read (&s->data, 0, (int) rd->lengthInSamples, 0, true, true);
        if (rd->numChannels < 2) s->data.copyFrom (1, 0, s->data, 0, 0, s->data.getNumSamples());
        s->sampleRate = rd->sampleRate;
        s->name = e.getProperty ("name").toString();
        s->path = e.getProperty ("path").toString();
        famLoaded[(size_t) p] = (int) e.getProperty ("fam", -1);
        loaded[(size_t) p] = s;
    }
    state.removeChild (smp, nullptr);
    const int sel = state.getProperty ("selectedPad", 0);
    apvts.replaceState (state);
    for (int p = 0; p < dsmp::kPads; ++p) { padFam[(size_t) p].store (famLoaded[(size_t) p]); setSample (p, loaded[(size_t) p]); }
    uiSize.store ((int) state.getProperty ("uiSize", -1));
    cloneIsolate.store (jlimit (0, 2, (int) state.getProperty ("cloneIsolate", 1)));
    selectedPad.store (jlimit (0, dsmp::kPads - 1, sel));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DarkSamplerAudioProcessor(); }
