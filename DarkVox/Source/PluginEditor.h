#pragma once
#include "PluginProcessor.h"

// Frontal de Dark Vox. Ambar = lo que hace el plugin (nota corregida, valores); turquesa = lo que entra (nota cantada).
namespace VoxCol
{
    static const juce::Colour bg { 0xff121211 }, panel { 0xff1a1a18 }, line { 0xff2e2d2a }, off { 0xff4a4843 },
                              text { 0xffe6e2d8 }, dim { 0xff9a958a }, amber { 0xffffa630 }, teal { 0xff39c6b4 }, red { 0xffe5484d };
}

class VoxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxLookAndFeel();
    static constexpr float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 6; }
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
};

class DarkVoxAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DarkVoxAudioProcessorEditor (DarkVoxAudioProcessor&);
    ~DarkVoxAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void setScaleFactor (float s) override { hostScale = s; applySize(); }

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Knob { juce::Slider s; juce::String title; juce::Point<int> c; int r = 30; juce::String onId; bool bar = false; std::unique_ptr<APVTS::SliderAttachment> att; };
    struct Btn { juce::TextButton b; std::unique_ptr<APVTS::ButtonAttachment> att; };

    void timerCallback() override;
    void knob (const char* id, const char* title, int x, int y, int r, const char* onId, double reset);
    void bar (const char* id, const char* title, juce::Rectangle<int>, double reset);
    juce::TextButton& toggle (const char* id, const juce::String& text, juce::Rectangle<int>, const char* style, bool invert = false);
    void drawRing (juce::Graphics&);
    void drawKeyStatus (juce::Graphics&);
    bool isOn (const juce::String& id) const { return processor.apvts.getRawParameterValue (id)->load() > 0.5f; }
    void applySize() { static constexpr float k[3] { 0.8f, 1.0f, 1.25f }; juce::AudioProcessorEditor::setScaleFactor (hostScale * k[sizeIdx]); }

    DarkVoxAudioProcessor& processor;
    VoxLookAndFeel laf;
    std::vector<std::unique_ptr<Knob>> knobs; std::vector<std::unique_ptr<Btn>> btns;
    juce::ComboBox keyBox, scaleBox; std::unique_ptr<APVTS::ComboBoxAttachment> keyAtt, scaleAtt;
    juce::TextButton div4 { "1/4" }, div8 { "1/8" }, sizes[3]; std::unique_ptr<juce::ParameterAttachment> divAtt;
    juce::TooltipWindow tips { this, 600 };
    juce::Image back; float hostScale = 1; int sizeIdx = 1;
    float inMidi = -1, outNote = -1, shownIn = -1, gr = 0, ess = 0, mIn = -90, mOut = -90; int voicedAge = 99, lastNote = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkVoxAudioProcessorEditor)
};
