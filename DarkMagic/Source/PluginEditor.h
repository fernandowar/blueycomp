#pragma once
#include "PluginProcessor.h"

class DarkMagicAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DarkMagicAudioProcessorEditor (DarkMagicAudioProcessor&);
    ~DarkMagicAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob : juce::Slider
    {
        Knob() { setSliderStyle (juce::Slider::RotaryVerticalDrag); setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true); setMouseDragSensitivity (220); setScrollWheelEnabled (false); }
        void paint (juce::Graphics&) override {}   // la perilla la dibuja el editor
    };
    struct Orb : juce::ToggleButton { void paintButton (juce::Graphics&, bool, bool) override {} };   // dibujado por el editor
    struct Tube { float v[2] { 0, 0 }, hold[2] { 0, 0 }; };

    void timerCallback() override;
    void drawKnob (juce::Graphics&, const Knob&, const juce::String& label, const juce::String& value) const;
    void drawTube (juce::Graphics&, juce::Rectangle<float>, const Tube&, const juce::String& label, int mode) const;
    void drawOrb (juce::Graphics&) const;
    void drawFrame (juce::Graphics&) const;

    DarkMagicAudioProcessor& proc;
    Knob kMix, kOut;
    Orb bypass;
    juce::AudioProcessorValueTreeState::SliderAttachment aMix, aOut;
    juce::AudioProcessorValueTreeState::ButtonAttachment aBypass;
    Tube tIn, tDrive, tOut;
    juce::Image bgCache;
};
