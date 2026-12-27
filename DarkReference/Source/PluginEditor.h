#pragma once
#include "PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>

// Todo se dibuja en coordenadas fijas (1080 x 660) y se escala con la ventana.
class DarkReferenceView : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    static constexpr int W = 1080, H = 660, kPts = 240;
    explicit DarkReferenceView (DarkReferenceAudioProcessor&);
    ~DarkReferenceView() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = {}; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragMove (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override { dropSlot = -1; repaint(); }
    void tick();   // un cuadro de medidores (lo usa el timer y los previews)

private:
    using R = juce::Rectangle<float>;
    struct Spec { std::array<float, kPts> db {}; bool any = false; };
    struct Bars { float v[2] { -90, -90 }, hold[2] { -90, -90 }; int age[2] { 0, 0 }; };

    void timerCallback() override { tick(); }
    void updateSpec (DarkReferenceAudioProcessor::Scope&, Spec&, bool active);
    void drawMeter (juce::Graphics&, R, const Bars&, float st, juce::Colour, const char* name, const char* sub, bool on) const;
    void drawSpectrum (juce::Graphics&) const;
    void drawWave (juce::Graphics&) const;
    void drawSlots (juce::Graphics&) const;
    void drawButton (juce::Graphics&, R, const juce::String&, bool on, juce::Colour) const;
    R slotRect (int) const;
    int slotAt (juce::Point<float>) const;
    double waveTime (float x) const;
    bool flag (const char* id) const { return proc.apvts.getRawParameterValue (id)->load() > 0.5f; }
    void setParam (const char* id, float value01);
    void browse (int slot);
    void add (const juce::StringArray&, int slot);

    DarkReferenceAudioProcessor& proc;
    juce::dsp::FFT fft { 13 };
    std::vector<float> window, work, power;
    Spec sA, sB;
    Bars bA, bB;
    juce::Point<float> hover;
    int dropSlot = -1, noticeAge = 0;
    juce::String notice;
    enum Drag { none, wave, trim } drag = none;
    float dragX = 0.0f; bool dragMoved = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

class DarkReferenceAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit DarkReferenceAudioProcessorEditor (DarkReferenceAudioProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;
    DarkReferenceView view;
private:
    DarkReferenceAudioProcessor& proc;
};
