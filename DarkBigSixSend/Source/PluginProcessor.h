#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "SharedBus.h"

// Dark Big Six Send: manda el audio de la pista a un canal de la consola Dark Big Six (que esta en otra pista).
// El audio pasa por un bus compartido en memoria; la consola lo suma en el canal elegido.
class SendAudioProcessor : public juce::AudioProcessor,
                           private juce::VST3ClientExtensions
{
public:
    static const juce::StringArray& targetNames()
    {
        static const juce::StringArray n = []
        {
            juce::StringArray a { "OFF" };
            for (int i = 1; i <= 16; ++i) a.add ("CH " + juce::String (i));
            a.add ("EXT 1"); a.add ("EXT 2");
            return a;
        }();
        return n;
    }

    SendAudioProcessor();
    ~SendAudioProcessor() override;

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto& in = l.getMainInputChannelSet();
        return in == l.getMainOutputChannelSet() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dark Big Six Send"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // nombre de la pista: el que escribe el usuario o, si no hay, el del host
    juce::String getTrackName() const
    {
        const juce::String own = apvts.state.getProperty ("trackname", "").toString();
        if (own.isNotEmpty()) return own;
        const juce::ScopedLock sl (nameLock);
        return hostName;
    }
    void setCustomName (const juce::String& n) { apvts.state.setProperty ("trackname", n.trim().substring (0, 24), nullptr); nameDirty = true; }
    void updateTrackProperties (const TrackProperties&) override;
    void refreshHostName();      // Studio One (extension PreSonus ContextInfo)
    bool linked() const { return slot != nullptr && slot->owner.load() == token; }
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }

private:
    int32_t queryIEditController (const Steinberg::TUID iid, void** obj) override;
    void setIComponentHandler (Steinberg::FUnknown* handler) override;

    struct PslUnknown { virtual int32_t queryInterface (const char* iid, void** obj) = 0; virtual uint32_t addRef() = 0; virtual uint32_t release() = 0; };
    struct PslContextInfoProvider : PslUnknown
    {
        virtual int32_t getContextInfoValue (int32_t& value, const char* id) = 0;
        virtual int32_t getContextInfoString (char16_t* str, int32_t maxCharCount, const char* id) = 0;
    };
    struct PslContextInfoHandler : PslUnknown
    {
        explicit PslContextInfoHandler (SendAudioProcessor& o) : owner (o) {}
        int32_t queryInterface (const char* iid, void** obj) override;
        uint32_t addRef() override { return 1; }
        uint32_t release() override { return 1; }
        virtual void notifyContextInfoChange() { owner.hostNameDirty.store (true); }
        SendAudioProcessor& owner;
    };
    PslContextInfoHandler pslHandler { *this };
    PslContextInfoProvider* pslProvider = nullptr;
    std::atomic<bool> hostNameDirty { true };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    mutable juce::CriticalSection nameLock;
    juce::String hostName;
    std::atomic<bool> nameDirty { true };
    uint64_t token = 0;
    dbs::Slot* slot = nullptr;
    int beatCount = 0;
    std::atomic<float>* targetPrm = nullptr;
    std::atomic<float>* thruPrm = nullptr;
    std::atomic<float>* volPrm = nullptr;
    std::atomic<float>* panPrm = nullptr;
    float prevGL = 1.0f, prevGR = 1.0f;
    // lee el nombre de la pista en el hilo de mensajes (aunque la ventana este cerrada)
    struct NamePoll : juce::Timer { SendAudioProcessor* o = nullptr; void timerCallback() override { if (o != nullptr) o->refreshHostName(); } };
    NamePoll namePoll;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SendAudioProcessor)
};
