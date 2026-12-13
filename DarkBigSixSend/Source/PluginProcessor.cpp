#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstring>

namespace
{
    // UIDs de PreSonus (DECLARE_CLASS_IID) en el orden de bytes que usa VST3 (COM en Windows, big-endian en el resto)
    struct Tuid { char b[16]; };
    constexpr Tuid makeTuid (uint32_t l1, uint32_t l2, uint32_t l3, uint32_t l4)
    {
       #if JUCE_WINDOWS
        return { { (char) (l1 & 0xff), (char) ((l1 >> 8) & 0xff), (char) ((l1 >> 16) & 0xff), (char) ((l1 >> 24) & 0xff),
                   (char) ((l2 >> 16) & 0xff), (char) ((l2 >> 24) & 0xff), (char) (l2 & 0xff), (char) ((l2 >> 8) & 0xff),
                   (char) ((l3 >> 24) & 0xff), (char) ((l3 >> 16) & 0xff), (char) ((l3 >> 8) & 0xff), (char) (l3 & 0xff),
                   (char) ((l4 >> 24) & 0xff), (char) ((l4 >> 16) & 0xff), (char) ((l4 >> 8) & 0xff), (char) (l4 & 0xff) } };
       #else
        return { { (char) ((l1 >> 24) & 0xff), (char) ((l1 >> 16) & 0xff), (char) ((l1 >> 8) & 0xff), (char) (l1 & 0xff),
                   (char) ((l2 >> 24) & 0xff), (char) ((l2 >> 16) & 0xff), (char) ((l2 >> 8) & 0xff), (char) (l2 & 0xff),
                   (char) ((l3 >> 24) & 0xff), (char) ((l3 >> 16) & 0xff), (char) ((l3 >> 8) & 0xff), (char) (l3 & 0xff),
                   (char) ((l4 >> 24) & 0xff), (char) ((l4 >> 16) & 0xff), (char) ((l4 >> 8) & 0xff), (char) (l4 & 0xff) } };
       #endif
    }
    constexpr Tuid kIdProvider = makeTuid (0x483e61ea, 0x17994494, 0x8199a35a, 0xebb35e3c);   // IContextInfoProvider
    constexpr Tuid kIdHandler  = makeTuid (0xc3b17bc0, 0x2c174494, 0x80293402, 0xfbc4bbf8);   // IContextInfoHandler
    constexpr Tuid kIdUnknown  = makeTuid (0x00000000, 0x00000000, 0xC0000000, 0x00000046);   // FUnknown
    bool sameId (const char* a, const Tuid& t) { return std::memcmp (a, t.b, 16) == 0; }
}


juce::AudioProcessorValueTreeState::ParameterLayout SendAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "target", 1 }, "Send To", targetNames(), 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "thru", 1 }, "Thru", false));
    {
        juce::NormalisableRange<float> r (-80.0f, 12.0f, 0.1f);
        r.setSkewForCentre (-12.0f);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vol", 1 }, "Send Volume", r, 0.0f,
               juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return v <= -79.5f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e")) : juce::String (v, 1); })));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "pan", 1 }, "Send Pan", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));
    }
    return l;
}

SendAudioProcessor::SendAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    targetPrm = apvts.getRawParameterValue ("target");
    thruPrm = apvts.getRawParameterValue ("thru");
    volPrm = apvts.getRawParameterValue ("vol");
    panPrm = apvts.getRawParameterValue ("pan");
    token = (uint64_t) juce::Random::getSystemRandom().nextInt64() | 1ull;
    namePoll.o = this;
    namePoll.startTimer (1000);
}

void SendAudioProcessor::updateTrackProperties (const TrackProperties& props)
{
    const juce::ScopedLock sl (nameLock);
    hostName = props.name.has_value() ? *props.name : juce::String();
    nameDirty = true;
}

int32_t SendAudioProcessor::PslContextInfoHandler::queryInterface (const char* iid, void** obj)
{
    if (sameId (iid, kIdHandler) || sameId (iid, kIdUnknown)) { *obj = this; return 0; }   // kResultOk
    *obj = nullptr;
    return -1;
}

int32_t SendAudioProcessor::queryIEditController (const Steinberg::TUID iid, void** obj)
{
    if (sameId (reinterpret_cast<const char*> (iid), kIdHandler)) { *obj = static_cast<PslUnknown*> (&pslHandler); return 0; }
    *obj = nullptr;
    return -1;
}

void SendAudioProcessor::setIComponentHandler (Steinberg::FUnknown* handler)
{
    if (pslProvider != nullptr) { pslProvider->release(); pslProvider = nullptr; }
    if (handler == nullptr) return;
    void* p = nullptr;
    if (reinterpret_cast<PslUnknown*> (handler)->queryInterface (kIdProvider.b, &p) == 0 && p != nullptr)
    {
        pslProvider = static_cast<PslContextInfoProvider*> (p);
        hostNameDirty.store (true);
    }
}

void SendAudioProcessor::refreshHostName()
{
    if (pslProvider == nullptr) return;
    char16_t buf[128] = {};
    if (pslProvider->getContextInfoString (buf, 127, "name") != 0) return;
    juce::String n (juce::CharPointer_UTF16 (reinterpret_cast<const juce::CharPointer_UTF16::CharType*> (buf)));
    const juce::ScopedLock sl (nameLock);
    hostName = n.trim();
    nameDirty = true;
}

SendAudioProcessor::~SendAudioProcessor()
{
    namePoll.stopTimer();
    if (pslProvider != nullptr) { pslProvider->release(); pslProvider = nullptr; }
    if (slot != nullptr && slot->owner.load() == token) { slot->target.store (0); slot->owner.store (0); }
}

void SendAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int N = buffer.getNumSamples(), nc = buffer.getNumChannels();
    if (N == 0 || nc == 0) return;
    const int target = juce::jlimit (0, 18, (int) std::lround (targetPrm->load()));

    if (target == 0)
    {
        if (slot != nullptr && slot->owner.load() == token) slot->target.store (0);
        return;   // apagado: la pista pasa tal cual
    }
    if (slot == nullptr || slot->owner.load() != token) { slot = dbs::Bus::get().claim (token); nameDirty = true; }
    if (slot == nullptr) return;

    slot->target.store (target);
    if ((++beatCount & 7) == 0) slot->beatMs.store (juce::Time::currentTimeMillis());
    if (nameDirty.exchange (false) || (beatCount & 7) == 0)   // el nombre se reescribe seguido: nunca se pierde
    {
        const juce::String n = getTrackName();
        std::memset (slot->name, 0, sizeof (slot->name));
        n.copyToUTF8 (slot->name, sizeof (slot->name) - 1);
    }
    uint64_t wr = slot->wr.load (std::memory_order_relaxed);
    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getReadPointer (nc > 1 ? 1 : 0);
    // volumen y pan del envio (el pan del DAW es post-plugin y no se puede leer: por eso va aqui)
    float gL, gR;
    {
        const float v = volPrm->load(), p = panPrm->load();
        const float gv = v <= -79.5f ? 0.0f : std::pow (10.0f, v / 20.0f);
        if (nc == 1) { const float a = (p + 1.0f) * 0.25f * juce::MathConstants<float>::pi; gL = std::cos (a); gR = std::sin (a); }   // pista mono: pan de potencia constante
        else         { gL = p > 0.0f ? std::cos (p * juce::MathConstants<float>::halfPi) : 1.0f; gR = p < 0.0f ? std::cos (-p * juce::MathConstants<float>::halfPi) : 1.0f; }   // estereo: balance
        gL *= gv; gR *= gv;
    }
    const float dL = (gL - prevGL) / (float) N, dR = (gR - prevGR) / (float) N;
    float cL = prevGL, cR = prevGR;
    for (int i = 0; i < N; ++i)
    {
        cL += dL; cR += dR;
        const size_t idx = (size_t) ((wr + (uint64_t) i) & (uint64_t) (dbs::kRing - 1));
        slot->data[0][idx] = l[i] * cL; slot->data[1][idx] = r[i] * cR;
    }
    prevGL = gL; prevGR = gR;
    slot->wr.store (wr + (uint64_t) N, std::memory_order_release);

    if (thruPrm->load() < 0.5f) buffer.clear();   // la pista suena solo por la consola
}

juce::AudioProcessorEditor* SendAudioProcessor::createEditor() { return new SendAudioProcessorEditor (*this); }

void SendAudioProcessor::getStateInformation (juce::MemoryBlock& d)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d);
}

void SendAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) { apvts.replaceState (juce::ValueTree::fromXml (*xml)); nameDirty = true; }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SendAudioProcessor(); }
