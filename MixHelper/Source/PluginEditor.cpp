#include "PluginEditor.h"
#include "MixHelperUI.h"

MixHelperAudioProcessorEditor::MixHelperAudioProcessorEditor (MixHelperAudioProcessor& p)
    : AudioProcessorEditor (&p),
      web (juce::WebBrowserComponent::Options{}
               .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
               .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2{}
                                            .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                                     .getChildFile ("DarkShapeMixHelper")))
               .withResourceProvider ([] (const juce::String& url) { return getResource (url); })
               .withKeepPageLoadedWhenBrowserIsHidden())
{
    addAndMakeVisible (web);
    setSize (960, 600);
    web.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
}

std::optional<juce::WebBrowserComponent::Resource> MixHelperAudioProcessorEditor::getResource (const juce::String& url)
{
    // Solo existe una página: index.html (todo lo demás va embebido dentro de ella)
    const auto path = url.fromLastOccurrenceOf ("/", false, false);
    if (path.isEmpty() || path == "index.html")
    {
        const auto* begin = reinterpret_cast<const std::byte*> (MixHelperUIData::index_html);
        std::vector<std::byte> data (begin, begin + MixHelperUIData::index_htmlSize);
        return juce::WebBrowserComponent::Resource { std::move (data), "text/html" };
    }
    return std::nullopt;
}

void MixHelperAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff07061a));
}

void MixHelperAudioProcessorEditor::resized()
{
    web.setBounds (getLocalBounds());
}
