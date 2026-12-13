#pragma once
#include "PluginProcessor.h"

class SendAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SendAudioProcessorEditor (SendAudioProcessor&);
    ~SendAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override;
    void step (int d);
    void editName();
    juce::Rectangle<int> nameBar() const { return { 12, 30, getWidth() - 24, 34 }; }
    juce::Rectangle<int> chanBar() const { return { 12, 72, getWidth() - 24 - 62, 34 }; }
    juce::Rectangle<int> thruBtn() const { return { getWidth() - 12 - 54, 72, 54, 34 }; }

    struct KnobLnF : juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    } knobLnF;
    juce::Slider volSl, panSl;
    std::unique_ptr<juce::SliderParameterAttachment> volAtt, panAtt;
    juce::Rectangle<int> volArea() const { return { 14, 114, 130, 70 }; }
    juce::Rectangle<int> panArea() const { return { getWidth() - 144, 114, 130, 70 }; }

    SendAudioProcessor& proc;
    juce::Label nameEdit;
    juce::ParameterAttachment targetAtt, thruAtt;
    int target = 0; bool thru = false; bool linkedNow = false; juce::String shownName;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SendAudioProcessorEditor)
};
