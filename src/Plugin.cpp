#include <juce_audio_utils/juce_audio_utils.h>
#include "Dsp.h"

namespace {

struct Knob { const char* id; const char* name; float min, max, def; const char* unit; };

// Order: Impact, the air/punch row, the EQ row, Input.
const Knob knobs[] = {
    { "impact",  "IMPACT",       0, 100, 50,  " %" },
    { "midair",  "MID AIR",     -8,   6,  0,  " dB" },
    { "highair", "HIGH AIR",    -8,   6,  0,  " dB" },
    { "punch",   "KENDANG/KICK", 0, 100, 30,  " %" },
    { "width",   "LEBAR",      100, 200, 140, " %" },
    { "bass",    "BASS",        -6,  12,  3,  " dB" },
    { "mud",     "MENDEM",     -12,   6, -3,  " dB" },
    { "vocal",   "VOKAL",       -6,  12,  3,  " dB" },
    { "treble",  "TREBLE",      -6,  12,  2,  " dB" },
    { "input",   "INPUT",      -24,  12, -6,  " dB" },
};
constexpr int numKnobs = (int) std::size(knobs);

juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& k : knobs)
        l.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { k.id, 1 }, k.name,
            juce::NormalisableRange<float>(k.min, k.max, 0.5f), k.def,
            juce::AudioParameterFloatAttributes().withLabel(k.unit)));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

class Processor : public juce::AudioProcessor {
public:
    Processor()
        : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo())
                                          .withOutput("Output", juce::AudioChannelSet::stereo())),
          state(*this, nullptr, "HadrohHidup", layout()) {}

    void prepareToPlay(double sampleRate, int blockSize) override {
        engine.prepare(sampleRate);
        engine.set(params());
        spare.setSize(1, blockSize);
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        const auto in = b.getMainInputChannelSet();
        return in == b.getMainOutputChannelSet()
               && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (value("bypass") > 0.5f) return;
        engine.set(params());
        const int n = buffer.getNumSamples();
        auto* left = buffer.getWritePointer(0);
        if (buffer.getNumChannels() > 1) {
            engine.process(left, buffer.getWritePointer(1), n);
        } else {
            spare.setSize(1, n, false, false, true);
            spare.copyFrom(0, 0, left, n);
            engine.process(left, spare.getWritePointer(0), n);
        }
    }

    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Hadroh Hidup"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size))
            if (xml->hasTagName(state.state.getType())) state.replaceState(juce::ValueTree::fromXml(*xml));
    }

    juce::AudioProcessorValueTreeState state;

private:
    float value(const char* id) const { return state.getRawParameterValue(id)->load(); }
    hh::Params params() const {
        hh::Params p;
        p.inputDb = value("input");
        p.impact = value("impact") / 100;
        p.midAirDb = value("midair");
        p.highAirDb = value("highair");
        p.punch = value("punch") / 100;
        p.width = value("width") / 100;
        p.bassDb = value("bass");
        p.mudDb = value("mud");
        p.vocalDb = value("vocal");
        p.trebleDb = value("treble");
        return p;
    }

    hh::Engine engine;
    juce::AudioBuffer<float> spare;
};

class Editor : public juce::AudioProcessorEditor {
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(p) {
        for (int i = 0; i < numKnobs; ++i) {
            auto& s = sliders[i];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
            s.setTitle(knobs[i].name);
            addAndMakeVisible(s);
            attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state, knobs[i].id, s);
            s.setTextValueSuffix(knobs[i].unit);
            s.setDoubleClickReturnValue(true, knobs[i].def);

            labels[i].setText(knobs[i].name, juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(labels[i]);
        }
        addAndMakeVisible(bypass);
        bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state, "bypass", bypass);
        setSize(480, 560);
    }

    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff12302b)); }

    void resized() override {
        auto area = getLocalBounds().reduced(12);
        auto place = [this](int i, juce::Rectangle<int> r) {
            labels[i].setBounds(r.removeFromTop(20));
            sliders[i].setBounds(r);
        };
        place(0, area.removeFromTop(200));
        for (int row : { 1, 5 }) {
            auto r = area.removeFromTop(115);
            for (int i = row; i < row + 4; ++i) place(i, r.removeFromLeft(114));
        }
        place(9, area.removeFromLeft(114));
        bypass.setBounds(area.removeFromRight(100).withSizeKeepingCentre(100, 30));
    }

private:
    juce::Slider sliders[numKnobs];
    juce::Label labels[numKnobs];
    juce::ToggleButton bypass { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[numKnobs];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
