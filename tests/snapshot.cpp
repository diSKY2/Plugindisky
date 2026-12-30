// Renders the plugin window to a PNG so layout changes can be checked in CI.
#include <juce_audio_utils/juce_audio_utils.h>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main() {
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile("window.png");
    file.deleteFile();
    juce::FileOutputStream out(file);
    return out.openedOk() && juce::PNGImageFormat().writeImageToStream(image, out) ? 0 : 1;
}
