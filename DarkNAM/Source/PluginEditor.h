#pragma once

#include "PluginProcessor.h"
#include <juce_audio_utils/juce_audio_utils.h>

//==============================================================================
// Una sola pantalla: el archivo arriba, INPUT y OUTPUT abajo. Todo se dibuja en
// coordenadas fijas (560 x 340) y se escala con S / M / L.
//==============================================================================
class DarkNamKnobLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
};

class DarkNamView : public juce::Component,
                    public juce::FileDragAndDropTarget,
                    public juce::SettableTooltipClient,
                    private juce::Timer
{
public:
    static constexpr int W = 560, H = 340;

    explicit DarkNamView (DarkNamAudioProcessor&);
    ~DarkNamView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void tick();

    std::function<void()> onSizeChange;

private:
    enum Zone { none, file, prev, next, clear, power, size };
    Zone zoneAt (juce::Point<float>) const;
    void timerCallback() override { tick(); }
    void browse();
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float db, float hold) const;
    void drawArrow (juce::Graphics&, juce::Rectangle<float>, bool right, bool enabled, bool over) const;

    DarkNamAudioProcessor& proc;
    DarkNamKnobLook look;
    juce::Slider input, output;
    juce::AudioProcessorValueTreeState::SliderAttachment inputAtt, outputAtt;
    DarkNamAudioProcessor::Status status;
    Zone hover = none;
    bool dragging = false, bypassed = false;
    float db[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
    int holdAge[2] { 0, 0 };
    std::unique_ptr<juce::FileChooser> chooser;
};

class DarkNamAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit DarkNamAudioProcessorEditor (DarkNamAudioProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;
    DarkNamView view;

private:
    void applySize();
    DarkNamAudioProcessor& proc;
};
