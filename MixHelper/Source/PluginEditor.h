#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

// La interfaz es una página HTML (UI/index.html) servida desde los recursos del plugin.
class MixHelperAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit MixHelperAudioProcessorEditor (MixHelperAudioProcessor&);
    ~MixHelperAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);

    juce::WebBrowserComponent web;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixHelperAudioProcessorEditor)
};
