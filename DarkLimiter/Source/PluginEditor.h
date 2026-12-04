#pragma once

#include "PluginProcessor.h"
#include <deque>
#include <vector>

//==============================================================================
// Frontal negro cepillado (como Bluey / Dark VCA): dos faders (THRESHOLD de entrada y
// OUTPUT = techo), pantalla central con LUFS de corto plazo, historial, medidores de
// gain reduction y pico de salida, y botones TRUE PEAK / IN.
//==============================================================================
namespace LimColours
{
    static const juce::Colour bg     { 0xff0a100e };
    static const juce::Colour panel  { 0xff070c0b };
    static const juce::Colour line   { 0xff1a2b25 };
    static const juce::Colour ink    { 0xffe6efe9 };
    static const juce::Colour grey   { 0xff7f968c };
    static const juce::Colour cyan   { 0xff34e0a1 };   // acento menta (se llama cyan por historia)
    static const juce::Colour pink   { 0xffff6a5a };   // aviso / clipping
    static const juce::Colour green  { 0xff34e0a1 };
}

class LimiterLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static constexpr int thumbHalf = 27;   // tapa tipo SSL 4K (proporción ~2:1, 54 px de alto)
    int getSliderThumbRadius (juce::Slider&) override { return thumbHalf; }
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

// Botón plano estilo Ozone (píldora con acento cian)
class LimButton : public juce::ToggleButton
{
public:
    explicit LimButton (const juce::String& t) { setButtonText (t); setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;
};

//==============================================================================
class DarkLimiterAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        private juce::Timer
{
public:
    explicit DarkLimiterAudioProcessorEditor (DarkLimiterAudioProcessor&);
    ~DarkLimiterAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void drawFaderScale (juce::Graphics&, const juce::Slider&, float minV, float maxV,
                         float tickStep, float labelStep, bool labelsOnLeft);
    void drawGraph (juce::Graphics&);
    void drawVMeter (juce::Graphics&, juce::Rectangle<float> r, float value, float minV, float maxV, bool fromTop, juce::Colour c);
    void drawTile (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title, const juce::String& value,
                   const juce::String& unit, juce::Colour c);

    DarkLimiterAudioProcessor& processor;

    LimiterLookAndFeel laf;
    juce::Slider thresholdFader, outputFader;
    LimButton btnIn { "ON" };

    juce::AudioProcessorValueTreeState::SliderAttachment thresholdAttachment;
    juce::AudioProcessorValueTreeState::SliderAttachment outputAttachment;
    juce::ParameterAttachment bypassAttachment;

    float grSmoothed = 0.0f, peakSmoothed = -100.0f, lufsShown = -100.0f;
    float dispGr = 0.0f, dispPk = -100.0f;
    using PeakRec = DarkLimiterAudioProcessor::PeakRec;
    static constexpr int kHistLen = 1000;     // ~5 s a 200 registros/s
    std::deque<PeakRec> recHist;

    juce::Rectangle<float> graphBox, tilesBox;
    juce::Rectangle<int> modeBox { 190, 418, 420, 52 };
    // dos botones 1 | 2 centrados bajo la etiqueta MODO
    juce::Rectangle<float> modeButton (int i) const { return { 400.0f - 95.0f + (float) i * 66.0f, 436.0f, 58.0f, 28.0f }; }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkLimiterAudioProcessorEditor)
};
