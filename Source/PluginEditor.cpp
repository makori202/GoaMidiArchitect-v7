#include "PluginEditor.h"
#include "BinaryData.h"

namespace {
class BridgeWebView : public juce::WebBrowserComponent {
public:
    BridgeWebView(const Options& opts, std::function<void(const juce::String&)> cb)
        : juce::WebBrowserComponent(opts), onBridge(std::move(cb)) {}

    bool pageAboutToLoad(const juce::String& newURL) override {
        if (newURL.startsWith("https://juce.bridge/")) {
            if (onBridge) onBridge(newURL);
            return false;
        }
        return true;
    }

private:
    std::function<void(const juce::String&)> onBridge;
};
}

GoaMidiArchitectEditor::GoaMidiArchitectEditor(GoaMidiArchitectProcessor& p)
    : AudioProcessorEditor(&p), processor(p) {
    setResizable(true, true);
    setSize(1260, 740);

    auto wvDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("ShamanApe_GoaMidiArchitect_WV2");
    wvDir.createDirectory();

    auto opts = juce::WebBrowserComponent::Options{}
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder(wvDir)
        );

    juce::Component::SafePointer<GoaMidiArchitectEditor> safeThis(this);
    webView = std::make_unique<BridgeWebView>(opts, [safeThis](const juce::String& url) {
        if (safeThis != nullptr)
            safeThis->handleBridgeUrl(url);
    });
    addAndMakeVisible(*webView);
    webView->setBounds(getLocalBounds());

    auto html = juce::String::fromUTF8(BinaryData::ui_html, BinaryData::ui_htmlSize);
    auto tempHtml = wvDir.getChildFile("goa_midi_architect_ui.html");
    tempHtml.replaceWithText(html);
    auto targetUrl = juce::URL(tempHtml).toString(false);

    juce::MessageManager::callAsync([safeThis, targetUrl]() {
        if (safeThis != nullptr && safeThis->webView != nullptr)
            safeThis->webView->goToURL(targetUrl);
    });
}

GoaMidiArchitectEditor::~GoaMidiArchitectEditor() {
    webView.reset();
}

void GoaMidiArchitectEditor::resized() {
    if (webView)
        webView->setBounds(getLocalBounds());
}

void GoaMidiArchitectEditor::handleBridgeUrl(const juce::String& url) {
    auto path = url.fromFirstOccurrenceOf("https://juce.bridge/", false, false)
                   .upToFirstOccurrenceOf("?", false, false);

    if (path == "sync") {
        auto jsonStr = juce::URL::removeEscapeChars(url.fromFirstOccurrenceOf("data=", false, false));
        processor.updatePatternFromJson("{\"type\":\"sync\",\"payload\":" + jsonStr + "}");
    } else if (path == "drag") {
        auto filename = juce::URL::removeEscapeChars(
            url.fromFirstOccurrenceOf("name=", false, false).upToFirstOccurrenceOf("&", false, false));
        filename = juce::File::createLegalFileName(filename);
        if (filename.isEmpty()) filename = "goa_pattern.mid";

        auto arrStr = juce::URL::removeEscapeChars(url.fromFirstOccurrenceOf("data=", false, false));
        auto parsed = juce::JSON::parse(arrStr);
        if (auto* arr = parsed.getArray()) {
            if (arr->isEmpty() || arr->size() > 1048576) return;
            juce::MemoryBlock mb;
            for (auto& b : *arr) {
                juce::uint8 byteVal = (juce::uint8)juce::jlimit(0, 255, (int)b);
                mb.append(&byteVal, 1);
            }
            auto dragDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                               .getChildFile("ShamanApe_MidiDrag");
            dragDir.createDirectory();
            auto outFile = dragDir.getChildFile(filename);
            if (outFile.replaceWithData(mb.getData(), mb.getSize())) {
                juce::Component::SafePointer<GoaMidiArchitectEditor> safeThis(this);
                auto fullPath = outFile.getFullPathName();
                juce::MessageManager::callAsync([safeThis, fullPath]() {
                    if (safeThis != nullptr)
                        safeThis->performExternalDragDropOfFiles({ fullPath }, false);
                });
            }
        }
    }
}
