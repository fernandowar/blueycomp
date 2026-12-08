#include "PluginEditor.h"
#include "DarkBigSixSendFonts.h"

namespace
{
    juce::Font mk (const char* d, int n, float h)
    {
        return juce::Font (juce::FontOptions (juce::Typeface::createSystemTypefaceFor (d, (size_t) n)).withHeight (h));
    }
    juce::Font barlow (float h) { static juce::Typeface::Ptr t = juce::Typeface::createSystemTypefaceFor (SendFontData::BarlowSemiBold_ttf, (size_t) SendFontData::BarlowSemiBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    juce::Font bold (float h) { static juce::Typeface::Ptr t = juce::Typeface::createSystemTypefaceFor (SendFontData::LiberationSansBold_ttf, (size_t) SendFontData::LiberationSansBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    const juce::Colour bg { 0xff17181b }, panel { 0xff0c0d0f }, edge { 0xff3a3d44 }, txt { 0xffe9eaec }, dim { 0xff8a8d94 }, green { 0xff6fd07a }, amber { 0xffe0a93a };
}

SendAudioProcessorEditor::SendAudioProcessorEditor (SendAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      targetAtt (*p.apvts.getParameter ("target"), [this] (float v) { target = (int) std::lround (v); repaint(); }, nullptr),
      thruAtt (*p.apvts.getParameter ("thru"), [this] (float v) { thru = v > 0.5f; repaint(); }, nullptr)
{
    juce::ignoreUnused (mk);
    setSize (300, 120);
    nameEdit.setFont (bold (16.0f));
    nameEdit.setJustificationType (juce::Justification::centred);
    nameEdit.setColour (juce::Label::textColourId, txt);
    nameEdit.setColour (juce::Label::backgroundColourId, panel);
    nameEdit.setColour (juce::TextEditor::textColourId, txt);
    nameEdit.setColour (juce::TextEditor::backgroundColourId, panel);
    nameEdit.setEditable (false, false, false);
    nameEdit.onEditorHide = [this] { nameEdit.setVisible (false); };
    nameEdit.onTextChange = [this] { proc.setCustomName (nameEdit.getText()); repaint(); };
    addChildComponent (nameEdit);
    targetAtt.sendInitialUpdate(); thruAtt.sendInitialUpdate();
    startTimerHz (4);
}

SendAudioProcessorEditor::~SendAudioProcessorEditor() = default;

void SendAudioProcessorEditor::resized() { nameEdit.setBounds (nameBar().reduced (2)); }

void SendAudioProcessorEditor::timerCallback()
{
    proc.refreshHostName();
    const auto n = proc.getTrackName();
    const bool l = proc.linked();
    if (n != shownName || l != linkedNow) { shownName = n; linkedNow = l; repaint(); }
}

void SendAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (juce::Colour (0xff25272c)); g.drawRect (getLocalBounds(), 1);
    g.setFont (barlow (13.0f)); g.setColour (dim);
    g.drawText ("DARK BIG SIX  SEND", 12, 8, 200, 18, juce::Justification::centredLeft);
    g.setColour (target > 0 ? (linkedNow ? green : amber) : edge);
    g.fillEllipse ((float) getWidth() - 22.0f, 12.0f, 9.0f, 9.0f);

    auto bar = [&] (juce::Rectangle<int> r, const juce::String& t, juce::Colour c, float fs)
    {
        g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), 4.0f);
        g.setColour (edge);  g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.setColour (c); g.setFont (bold (fs));
        g.drawText (t, r.reduced (8, 0), juce::Justification::centred, true);
    };
    bar (nameBar(), shownName.isEmpty() ? juce::String ("TRACK NAME") : shownName.toUpperCase(), shownName.isEmpty() ? dim : txt, 16.0f);

    const auto cb = chanBar();
    bar (cb, SendAudioProcessor::targetNames()[target], target > 0 ? green : dim, 18.0f);
    g.setColour (dim); g.setFont (bold (16.0f));
    auto cr = cb;
    g.drawText ("<", cr.removeFromLeft (26), juce::Justification::centred);
    g.drawText (">", cr.removeFromRight (26), juce::Justification::centred);

    const auto tb = thruBtn();
    g.setColour (thru ? amber.withAlpha (0.25f) : panel); g.fillRoundedRectangle (tb.toFloat(), 4.0f);
    g.setColour (thru ? amber : edge); g.drawRoundedRectangle (tb.toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (thru ? amber : dim); g.setFont (barlow (13.0f));
    g.drawText ("THRU", tb, juce::Justification::centred);
}

void SendAudioProcessorEditor::step (int d)
{
    const int n = SendAudioProcessor::targetNames().size();
    const int v = ((target + d) % n + n) % n;
    targetAtt.setValueAsCompleteGesture ((float) v / (float) (n - 1));
}

void SendAudioProcessorEditor::editName()
{
    nameEdit.setText (proc.getTrackName(), juce::dontSendNotification);
    nameEdit.setVisible (true);
    nameEdit.setEditable (true, true, false);
    nameEdit.showEditor();
}

void SendAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (nameBar().contains (p)) { editName(); return; }
    if (thruBtn().contains (p)) { thruAtt.setValueAsCompleteGesture (thru ? 0.0f : 1.0f); return; }
    if (chanBar().contains (p))
    {
        if (p.x < chanBar().getX() + 40) { step (-1); return; }
        if (p.x > chanBar().getRight() - 40) { step (1); return; }
        juce::PopupMenu m;
        for (int i = 0; i < SendAudioProcessor::targetNames().size(); ++i)
            m.addItem (i + 1, SendAudioProcessor::targetNames()[i], true, i == target);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (chanBar())),
                         [this] (int r) { if (r > 0) targetAtt.setValueAsCompleteGesture ((float) (r - 1) / (float) (SendAudioProcessor::targetNames().size() - 1)); });
    }
}

void SendAudioProcessorEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (chanBar().contains (e.getPosition()) && w.deltaY != 0.0f) step (w.deltaY > 0 ? -1 : 1);
}
