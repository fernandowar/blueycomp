#pragma once

#include "PluginProcessor.h"
#include "BigSixDsp.h"
#include <vector>

//==============================================================================
// Frontal estilo SSL Big Six (formato Dark 4K): EQ de 3 bandas a la izquierda, fader y medidores al centro,
// compresor Dark VCA y envios ST CUE a la derecha. Perillas SSL con tapa de color; botones grises con LED.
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
    static constexpr int faderThumbHalf = 33;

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
class BigSixAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer
{
public:
    explicit BigSixAudioProcessorEditor (BigSixAudioProcessor&, bool fullscreenInstance = false);
    ~BigSixAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override {}
    bool fullInstance = false;               // true = esta copia vive en la ventana de pantalla completa
    std::function<void()> onExit;            // cierra la pantalla completa
    void openFullscreen();
    void restoreSize() { applySize (sizeIdx); }
    // La interfaz se dibuja al 80 %: la escala del host se multiplica por este factor
    void setScaleFactor (float s) override { juce::AudioProcessorEditor::setScaleFactor (s * 0.80f); }

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        juce::String title, unit;
        std::vector<std::pair<double, juce::String>> marks;
        float scaleR = 0, labelR = 0, fontSize = 9.0f;
    };
    struct Toggle
    {
        std::unique_ptr<D4kButton> button;
        std::unique_ptr<juce::ParameterAttachment> att;
    };
    struct FaderCtl
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    void addKnob (const juce::String& id, const juce::String& title, const juce::String& unit, juce::Colour cap, double reset,
                  std::vector<std::pair<double, juce::String>> marks, float cx, float cy, float R);
    D4kButton& addToggle (const juce::String& id, const juce::String& text, int x, int y, int w, int h, float fontSize = 0.0f);
    void addChoice (const juce::String& id, const std::vector<juce::String>& labels, int x, int y, int w, int h, int dx, int dy, float fs);
    void addRadio (int value, const juce::String& text, int x, int y, int w, int h);
    void addFader (const juce::String& id, int x, int y, int w, int h);
    void layoutStrip (int c, int x, int w);

    void timerCallback() override;
    void buildTexture();
    void drawScrew (juce::Graphics&, juce::Point<float> c);
    void drawKnobScale (juce::Graphics&, Knob&);
    void drawBars (juce::Graphics&, juce::Rectangle<float> r, int nBars, const float* levels, const float* holds);
    void drawLeds (juce::Graphics&, juce::Rectangle<float> r, int n, const float* thresholds, const juce::Colour* cols, float value);
    void drawFaderScale (juce::Graphics&, juce::Slider&);
    void drawTop (juce::Graphics&);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void applySize (int idx);
    int sizeIdx = 1;
    int diagMode = 0; double diagLast = 0.0, diagGapMax = 0.0, diagPrev = 0.0; int diagTicks = 0;   // diagnostico de rendimiento (clic en el numero de version)

    BigSixAudioProcessor& processor;
    D4kLookAndFeel laf;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::vector<std::unique_ptr<FaderCtl>> faders;
    std::vector<std::pair<juce::String, int>> radios;        // boton -> valor de mon_src
    std::unique_ptr<juce::ParameterAttachment> monAtt;
    std::vector<D4kButton*> radioButtons;
    std::vector<std::unique_ptr<D4kButton>> choiceBtns;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> choiceAtts;

    juce::Image texture;
    float lvl[BigSixAudioProcessor::kCh][2], hold[BigSixAudioProcessor::kCh][2], mainLvl[2], mainHold[2], monLvl[2], monHold[2], bbLvl[2];
    int holdAge[BigSixAudioProcessor::kCh + 3][2] {};
    float grS[BigSixAudioProcessor::kCh] {}, gGrS = 0.0f;
    int loudMode = 1, gonioRd = 0;
    float peakHoldDb = -100.0f, peakWin = -100.0f; int peakTick = 0;
    float corrS = 0.0f;
    juce::Image gonioImg;
    float lufsMS = -200.0f, lufsSS = -200.0f, lufsIS = -200.0f, tpS = -200.0f;
    static constexpr int kDynS = 1;   // resolucion del fondo en cache (x3 para que los bordes se vean nitidos al hacer zoom)
    struct DynView : juce::Component
    {
        DynView (juce::Image b, juce::Point<int> o, std::function<void (juce::Graphics&)> f, std::function<int()> s) : bg (std::move (b)), origin (o), fn (std::move (f)), sig (std::move (s)) { setOpaque (true); setInterceptsMouseClicks (false, false); }
        static inline double gPaintMs = 0.0; static inline int gPaintN = 0;
        void paint (juce::Graphics& g) override
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            struct Done { double t0; ~Done() { DynView::gPaintMs += juce::Time::getMillisecondCounterHiRes() - t0; ++DynView::gPaintN; } } done { t0 };
            g.drawImage (bg, 0, 0, getWidth(), getHeight(), 0, 0, bg.getWidth(), bg.getHeight());   // fondo ya dibujado: una sola llamada
            g.addTransform (juce::AffineTransform::translation (-(float) origin.x, -(float) origin.y));
            fn (g);
        }
        void tick() { const int v = sig(); if (v != last) { last = v; repaint(); } }
        juce::Image bg; juce::Point<int> origin; std::function<void (juce::Graphics&)> fn; std::function<int()> sig; int last = 0x7fffffff;
    };
    std::vector<std::unique_ptr<DynView>> dyns;
    // lectura del valor mientras se arrastra una perilla/fader (en la barra inferior, mas liviano que la burbuja flotante)
    juce::String readout; int readoutAge = 0;
    void showReadout (juce::Slider& s);
    static juce::Rectangle<int> readoutRect();
    juce::Image makeBg (juce::Rectangle<int> designRect, const std::function<void (juce::Graphics&)>& base);
    void addDyn (juce::Rectangle<int> designRect, std::function<void (juce::Graphics&)> fn, std::function<int()> sig, std::function<void (juce::Graphics&)> base = {});
    void addMeter (juce::Rectangle<float> mr, const float* lv, const float* hd);
    void buildDyn();
    int gonioFrame = 0, gonioIdle = 0, nameTick = 0, tickN = 0;
    juce::String senderNames[BigSixAudioProcessor::kCh], nameOv[BigSixAudioProcessor::kCh];
    std::unique_ptr<juce::TextEditor> nameEd;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BigSixAudioProcessorEditor)
};
