#pragma once

#include "PluginProcessor.h"

// Paleta (cuerpo beige-gris de MPC, LCD azul, teclas grises, LEDs rojo/verde)
namespace smpcol
{
    const juce::Colour body    { 0xffc9c4b6 };
    const juce::Colour bodyLo  { 0xffb7b2a3 };
    const juce::Colour ink     { 0xff2b2b2b };
    const juce::Colour ink2    { 0xff5c5a52 };
    const juce::Colour red     { 0xffcc2b2b };
    const juce::Colour lcd     { 0xff3a5fd2 };
    const juce::Colour lcdInk  { 0xff060f3a };
    const juce::Colour pad     { 0xff8d908f };
    const juce::Colour key     { 0xffe3dccb };
    const juce::Colour panel   { 0xff8d8f8e };
}

class SampleLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
};

class DataKnob : public juce::Component
{
public:
    std::function<void (float steps)> onTurn;
    std::function<void()> onBegin, onEnd;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { lastY = 0.0f; accum = 0.0f; angle = angle; if (onBegin) onBegin(); }
    void mouseUp (const juce::MouseEvent&) override { if (onEnd) onEnd(); }
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { if (onBegin) onBegin(); if (onTurn) onTurn (w.deltaY * 8.0f); angle += w.deltaY * 2.0f; repaint(); if (onEnd) onEnd(); }
private:
    float lastY = 0.0f, accum = 0.0f, angle = 0.0f;
};

class DarkSamplerAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        public juce::FileDragAndDropTarget,
                                        private juce::Timer
{
public:
    explicit DarkSamplerAudioProcessorEditor (DarkSamplerAudioProcessor&);
    ~DarkSamplerAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void setScaleFactor (float s) override { hostScale = s; applySize(); }

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int x, int y) override;

    void showPage (int p, int c) { page = p; cell = c; repaint(); }
    static constexpr int kW = 860, kH = 860;

private:
    DarkSamplerAudioProcessor& proc;
    SampleLookAndFeel laf;

    juce::Slider masterKnob, pvelKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAtt, pvelAtt;
    DataKnob dataKnob;

    // tamano de la ventana: S / M / L (la interfaz se disena a 860 x 860)
    static constexpr float kSizeMul[3] = { 0.62f, 0.80f, 1.0f };
    int sizeIdx = 1;
    float hostScale = 1.0f;
    void applySize() { juce::AudioProcessorEditor::setScaleFactor (hostScale * kSizeMul[sizeIdx]); }
    juce::Rectangle<int> sizeBtn (int i) const { return { 100 + i * 40, kH - 44, 34, 24 }; }

    int toastFrames = 0;
    juce::String toast;
    void stepPad (int dir);
    void startCloneFile (const juce::File&);
    void doSong();
    void doSaveKit();
    void drawCloneScreen (juce::Graphics&, juce::Rectangle<int> sc);
    juce::Rectangle<int> cloneKey() const { return { 720, 266, 98, 28 }; }

    int page = 0;        // 0 SAMPLE, 1 TONE, 2 FILTER, 3 LO-FI, 4 CLONE
    int cell = 0;        // celda (soft key) seleccionada de la página
    int lastVersion = -1;
    std::shared_ptr<juce::FileChooser> chooser;
    int padPressedGlow[dsmp::kPads] {};

    // geometría
    juce::Rectangle<int> lcdBezel() const { return { 150, 128, 424, 190 }; }
    juce::Rectangle<int> lcdScreen() const { return { 166, 146, 392, 134 }; }
    juce::Rectangle<int> softKey (int i) const { return { 166 + i * 98 + 20, 330, 58, 24 }; }
    juce::Rectangle<int> padRect (int pad) const;
    juce::Rectangle<int> pageKey (int i) const { return { 612 + (i % 2) * 108, 150 + (i / 2) * 58, 98, 42 }; }
    juce::Rectangle<int> bigKey (int i) const;   // 0 LOAD 1 EXPORT 2 PRINT 3 CLEAR 4 STOP 5 PLAY 6 PREV 7 NEXT 8 AUTO
    juce::Rectangle<int> kitKey() const { return { 612, 266, 98, 28 }; }
    juce::Rectangle<int> transportPanel() const { return { 600, 596, 236, 196 }; }

    int padAt (juce::Point<int>) const;
    void pressPad (int pad, float velocity);
    void softKeyPressed (int i);
    void bigKeyPressed (int i);
    void doLoad();
    void doExport (bool print);

    struct PDef { const char* id; const char* label; };
    const PDef* pageDefs (int p) const;
    int pageCells (int p) const;
    juce::String valueText (int pad, const char* id) const;
    juce::RangedAudioParameter* paramFor (const char* id) const;
    void turnSelected (float steps);

    void drawLcd (juce::Graphics&);
    void drawPads (juce::Graphics&);
    void drawKey (juce::Graphics&, juce::Rectangle<int>, const juce::String&, bool lit, juce::Colour cap, bool dark = false);

    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DarkSamplerAudioProcessorEditor)
};
