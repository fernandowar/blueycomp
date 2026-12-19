#pragma once

#include "PluginProcessor.h"
#include "Dark4kDsp.h"
#include <vector>

//==============================================================================
// Frontal estilo canal SSL 4000: EQ a la izquierda, fader y medidores al centro y el Dark VCA
// (compresor) a la derecha. Perillas SSL con tapa de color; botones grises con LED.
//==============================================================================
namespace D4kColours
{
    static const juce::Colour dot    { 0xfff0f1f4 };
    static const juce::Colour number { 0xffe4e6ec };
    static const juce::Colour title  { 0xffffffff };
    static const juce::Colour grey   { 0xff8d9098 };
    static const juce::Colour amber  { 0xffffb347 };
    static const juce::Colour red    { 0xffd8343f };
    static const juce::Colour green  { 0xff2faa7c };
    static const juce::Colour blue   { 0xff3f7fd0 };
    static const juce::Colour brown  { 0xff1b1c20 };
    static const juce::Colour white  { 0xffdcdde1 };
    static const juce::Colour silver { 0xffb4b7be };
}

class D4kLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;
    static constexpr float endAngle   = juce::MathConstants<float>::pi * 2.75f;
    static constexpr int faderThumbHalf = 36;

    static void paintKnob (juce::Graphics& g, juce::Point<float> centre, float radius, float proportion, juce::Colour cap);

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider& s) override { return s.isHorizontal() ? 6 : faderThumbHalf; }
};

class D4kButton : public juce::ToggleButton
{
public:
    D4kButton (const juce::String& text, juce::Colour led, bool glowWhenOn = false)
        : ledColour (led), glow (glowWhenOn)
    {
        setButtonText (text);
        setClickingTogglesState (true);
    }
    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

private:
    juce::Colour ledColour;
    bool glow;
};

//==============================================================================
class Dark4kAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer
{
public:
    explicit Dark4kAudioProcessorEditor (Dark4kAudioProcessor&);
    ~Dark4kAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    // La interfaz se dibuja al 80 %: la escala del host se multiplica por este factor
    void setScaleFactor (float s) override { hostScale = s; applySize(); }
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        juce::String title, unit;
        std::vector<std::pair<double, juce::String>> marks;
        float scaleR = 0, labelR = 0, fontSize = 10.0f;
    };
    struct Toggle
    {
        std::unique_ptr<D4kButton> button;
        std::unique_ptr<juce::ParameterAttachment> att;
    };

    Knob& addKnob (const juce::String& id, const juce::String& title, const juce::String& unit,
                   juce::Colour cap, double reset, std::vector<std::pair<double, juce::String>> marks, bool discrete = false);
    D4kButton& addToggle (const juce::String& id, const juce::String& text, juce::Colour led, bool glow = false, bool invert = false);

    void timerCallback() override;
    void buildTexture();
    void drawScrew (juce::Graphics&, juce::Point<float> c);
    void drawKnobScale (juce::Graphics&, Knob&);
    void drawMeters (juce::Graphics&, juce::Rectangle<float> r, const float* levels, const float* holds, const juce::String& title);
    void drawLadder (juce::Graphics&, juce::Rectangle<float>);
    void drawFaderScale (juce::Graphics&);
    void drawEqScreen (juce::Graphics&, juce::Rectangle<float>);
    static float cLx() { return 238.0f * 1.5f; }
    static float cW() { return (395.0f - 238.0f) * 1.5f; }

    // Tamano de la ventana: S / M / L (M = el tamano de siempre)
    static constexpr float kSizeMul[3] = { 0.80f, 1.0f, 1.25f };
    int sizeIdx = 1; float hostScale = 1.0f;
    void applySize() { juce::AudioProcessorEditor::setScaleFactor (hostScale * kSizeMul[sizeIdx] * 0.80f); }
    juce::Rectangle<int> sizeBtn (int i) const;

    Dark4kAudioProcessor& processor;
    D4kLookAndFeel laf;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    juce::Slider fader;
    juce::TextEditor nameEditor;
    juce::String lastName; int lastChan = -1; int nameTick = 0;
    void commitName();
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> faderAtt;
    D4kButton attackBtn { "MED", juce::Colour(), false };
    std::unique_ptr<juce::ParameterAttachment> attackAtt;

    juce::Image texture;
    float inLvl[2] { -100, -100 }, outLvl[2] { -100, -100 }, inHold[2] { -100, -100 }, outHold[2] { -100, -100 };
    int holdAge[4] { 0, 0, 0, 0 };
    float grSmoothed = 0.0f, gateGrSmoothed = 0.0f;
    float clipAge[4] { 0, 0, 0, 0 };

    juce::Rectangle<float> inMeterBox, outMeterBox, ladderBox, chDisplay, eqScreen;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Dark4kAudioProcessorEditor)
};
