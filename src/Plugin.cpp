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

    // Loudest sample since the window last asked.
    std::atomic<float> level { 0 }, compIn { 0 }, compDb { 0 }, limitDb { 0 };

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

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        process(buffer, midi);
        const auto m = engine.take();
        compIn = std::max(compIn.load(), m.level);
        compDb = std::max(compDb.load(), m.compDb);
        limitDb = std::max(limitDb.load(), m.limitDb);
        level = std::max(level.load(), buffer.getMagnitude(0, buffer.getNumSamples()));
    }

    void process(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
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
    hh::Engine engine;
    juce::AudioBuffer<float> spare;
};

const juce::Colour gold(0xffe8c46a), cream(0xfff6efdc), deep(0xff06201b), emerald(0xff0f5a47);

class Look : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                          float start, float end, juce::Slider& s) override {
        const auto box = juce::Rectangle<int>(x, y, w, h).toFloat();
        const float r = juce::jmin(box.getWidth(), box.getHeight()) / 2 - 8;
        const auto c = box.getCentre();
        const float angle = start + pos * (end - start), thick = juce::jmax(4.0f, r * 0.08f);

        auto arc = [&](float to, float width, juce::Colour col) {
            juce::Path path;
            path.addCentredArc(c.x, c.y, r, r, 0, start, to, true);
            g.setColour(col);
            g.strokePath(path, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        arc(end, thick, juce::Colours::black.withAlpha(0.45f));
        arc(angle, thick * 2.4f, gold.withAlpha(0.18f)); // glow
        arc(angle, thick, gold);

        const float face = r - thick - 5;
        const auto disc = juce::Rectangle<float>(face * 2, face * 2).withCentre(c);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillEllipse(disc.translated(0, 5));
        g.setGradientFill({ cream, c.x, disc.getY(), juce::Colour(0xffc9bd9c), c.x, disc.getBottom(), false });
        g.fillEllipse(disc);

        g.setColour(emerald);
        g.drawLine({ c.getPointOnCircumference(face * 0.72f, angle),
                     c.getPointOnCircumference(face * 0.93f, angle) }, juce::jmax(2.5f, face * 0.06f));
        g.setColour(deep);
        g.setFont(juce::Font(juce::FontOptions(juce::jmax(13.0f, face * 0.32f), juce::Font::bold)));
        g.drawText(s.getTextFromValue(s.getValue()), disc, juce::Justification::centred);
        if (s.hasKeyboardFocus(true)) { g.setColour(cream); g.drawEllipse(disc.expanded(2), 1.5f); }
    }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override {
        const auto r = b.getLocalBounds().toFloat().reduced(1);
        const bool off = b.getToggleState();
        g.setColour(off ? juce::Colour(0xff8c2f2f) : gold.withAlpha(over ? 0.3f : 0.15f));
        g.fillRoundedRectangle(r, r.getHeight() / 2);
        g.setColour(b.hasKeyboardFocus(true) ? cream : gold);
        g.drawRoundedRectangle(r, r.getHeight() / 2, 1.5f);
        g.setColour(cream);
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.drawText(off ? "BYPASS" : "AKTIF", r, juce::Justification::centred);
    }
};

// EQ curve, compressor curve and gain-reduction history.
class Graphs : public juce::Component {
public:
    explicit Graphs(Processor& p) : processor(p) {}

    void tick() {
        in = juce::jmax(processor.compIn.exchange(0), in * 0.85f);
        std::rotate(std::begin(comp), std::begin(comp) + 1, std::end(comp));
        std::rotate(std::begin(limit), std::begin(limit) + 1, std::end(limit));
        comp[points - 1] = processor.compDb.exchange(0);
        limit[points - 1] = processor.limitDb.exchange(0);
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto params = processor.params();
        drawEq(g, panel(g, { 0, 0, 336, 214 }, "EQUALIZER"), params);
        drawComp(g, panel(g, { 0, 224, 336, 184 }, "KOMPRESOR"), params.impact);
        drawHistory(g, panel(g, { 0, 418, 336, 144 }, "PENGURANGAN: KOMPRESOR (emas) / LIMITER (merah)"));
    }

private:
    static juce::Rectangle<float> panel(juce::Graphics& g, juce::Rectangle<int> r, const char* title) {
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.fillRoundedRectangle(r.toFloat(), 12);
        g.setColour(gold);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(title, r.removeFromTop(24).reduced(10, 0), juce::Justification::centredLeft);
        return r.reduced(10, 4).toFloat();
    }

    void drawEq(juce::Graphics& g, juce::Rectangle<float> r, const hh::Params& params) {
        const double rate = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000;
        hh::Engine view;
        view.prepare(rate);
        view.set(params);
        auto xOf = [&](double f) { return r.getX() + r.getWidth() * (float) (std::log(f / 20) / std::log(1000.0)); };
        auto yOf = [&](double db) { return r.getCentreY() - (float) juce::jlimit(-18.0, 18.0, db) / 18 * r.getHeight() / 2; };

        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        for (double f : { 100.0, 1000.0, 10000.0 }) {
            g.setColour(cream.withAlpha(0.15f));
            g.drawVerticalLine((int) xOf(f), r.getY(), r.getBottom());
            g.setColour(cream.withAlpha(0.6f));
            g.drawText(f < 1000 ? "100" : f < 10000 ? "1k" : "10k", (int) xOf(f) + 3, (int) r.getBottom() - 12, 30, 12,
                       juce::Justification::left);
        }
        g.setColour(cream.withAlpha(0.3f));
        g.drawHorizontalLine((int) yOf(0), r.getX(), r.getRight());

        juce::Path curve;
        for (int i = 0; i <= 160; ++i) {
            const double f = 20 * std::pow(1000.0, i / 160.0);
            const juce::Point<float> pt { xOf(f), yOf(view.responseDb(juce::jmin(f, rate * 0.49))) };
            if (i == 0) curve.startNewSubPath(pt); else curve.lineTo(pt);
        }
        juce::Path fill(curve);
        fill.lineTo(r.getRight(), yOf(0));
        fill.lineTo(r.getX(), yOf(0));
        fill.closeSubPath();
        g.setColour(gold.withAlpha(0.18f));
        g.fillPath(fill);
        g.setColour(gold);
        g.strokePath(curve, juce::PathStrokeType(2.5f));
    }

    // Same law as the engine: up to 3:1 above -12 dB, plus makeup, all scaled by Impact.
    void drawComp(juce::Graphics& g, juce::Rectangle<float> r, float impact) {
        const auto box = r.withSizeKeepingCentre(r.getHeight(), r.getHeight()).withX(r.getX());
        auto outOf = [impact](float db) { return db + impact * (4 - juce::jmax(db + 12, 0.0f) * 2 / 3); };
        auto at = [&](float db, float out) {
            return juce::Point<float>(box.getX() + (db + 48) / 48 * box.getWidth(),
                                      box.getBottom() - (juce::jlimit(-48.0f, 0.0f, out) + 48) / 48 * box.getHeight());
        };
        g.setColour(cream.withAlpha(0.2f));
        g.drawRect(box);
        g.drawLine({ at(-48, -48), at(0, 0) });
        juce::Path curve;
        curve.startNewSubPath(at(-48, outOf(-48)));
        for (int db = -47; db <= 0; ++db) curve.lineTo(at((float) db, outOf((float) db)));
        g.setColour(gold);
        g.strokePath(curve, juce::PathStrokeType(2.5f));

        const float now = juce::jlimit(-48.0f, 0.0f, juce::Decibels::gainToDecibels(in, -48.0f));
        g.setColour(cream);
        g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(at(now, outOf(now))));

        auto text = r.withLeft(box.getRight() + 14);
        g.setFont(juce::Font(juce::FontOptions(13.0f)));
        for (auto line : { juce::String("Mulai: -12 dB"),
                           "Masuk: " + juce::String(now, 1) + " dB",
                           "Tekan: " + juce::String(comp[points - 1], 1) + " dB",
                           "Limiter: " + juce::String(limit[points - 1], 1) + " dB" })
            g.drawText(line, text.removeFromTop(22), juce::Justification::centredLeft);
    }

    // Newest on the right; bars hang from the top, full height is 12 dB.
    void drawHistory(juce::Graphics& g, juce::Rectangle<float> r) {
        const float step = r.getWidth() / points;
        auto bars = [&](const float* values, juce::Colour colour) {
            g.setColour(colour);
            for (int i = 0; i < points; ++i)
                g.fillRect(r.getX() + i * step, r.getY(), step * 0.8f,
                           juce::jmin(values[i], 12.0f) / 12 * r.getHeight());
        };
        bars(comp, gold.withAlpha(0.8f));
        bars(limit, juce::Colour(0xffff6b57).withAlpha(0.85f));
        g.setColour(cream.withAlpha(0.25f));
        g.drawHorizontalLine((int) r.getY(), r.getX(), r.getRight());
    }

    static constexpr int points = 120;
    Processor& processor;
    float in = 0, comp[points] = {}, limit[points] = {};
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(p), processor(p), graphs(p) {
        addAndMakeVisible(graphs);
        setLookAndFeel(&look);
        for (int i = 0; i < numKnobs; ++i) {
            auto& s = sliders[i];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            s.setTitle(knobs[i].name);
            s.setWantsKeyboardFocus(true);
            addAndMakeVisible(s);
            attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state, knobs[i].id, s);
            s.setTextValueSuffix(knobs[i].unit);
            s.setDoubleClickReturnValue(true, knobs[i].def);
        }
        bypass.setTitle("Bypass");
        addAndMakeVisible(bypass);
        bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state, "bypass", bypass);
        setSize(1000, 640);
        startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override {
        g.setGradientFill({ emerald, 420.0f, 200.0f, deep, 0.0f, 640.0f, true });
        g.fillAll();

        // Eight-point stars: two overlaid squares.
        g.setColour(gold.withAlpha(0.07f));
        for (int y = 0; y <= getHeight(); y += 80)
            for (int x = 0; x <= getWidth(); x += 80)
                for (float turn : { 0.0f, 0.785398f }) {
                    juce::Path sq;
                    sq.addRectangle(x - 24.0f, y - 24.0f, 48.0f, 48.0f);
                    g.strokePath(sq, juce::PathStrokeType(1.2f),
                                 juce::AffineTransform::rotation(turn, (float) x, (float) y));
                }

        g.setColour(gold);
        g.setFont(juce::Font(juce::FontOptions(30.0f, juce::Font::bold)).withExtraKerningFactor(0.25f));
        g.drawText("HADROH HIDUP", 24, 14, 420, 40, juce::Justification::centredLeft);

        // Level meter, -48 to 0 dB.
        const auto meter = juce::Rectangle<float>(24, 66, 592, 26);
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(meter, 8);
        constexpr int segments = 48;
        const float lit = (juce::Decibels::gainToDecibels(shown, -48.0f) + 48) / 48 * segments;
        for (int i = 0; i < segments; ++i) {
            const auto col = i >= 45 ? juce::Colour(0xffff6b57) : i >= 36 ? gold : juce::Colour(0xff55e0a8);
            g.setColour(col.withAlpha(i < lit ? 1.0f : 0.12f));
            g.fillRoundedRectangle(meter.getX() + 8 + i * 12.0f, meter.getY() + 7, 8, 12, 2);
        }

        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.fillRoundedRectangle(24, 500, 592, 128, 14);

        for (int i = 0; i < numKnobs; ++i) {
            g.setColour(i == 0 ? gold : cream);
            g.setFont(juce::Font(juce::FontOptions(i == 0 ? 18.0f : 13.0f, juce::Font::bold)).withExtraKerningFactor(0.1f));
            auto b = sliders[i].getBounds();
            g.drawText(knobs[i].name, b.getX() - 20, b.getBottom() - 2, b.getWidth() + 40, 20,
                       juce::Justification::centred);
        }
    }

    void resized() override {
        bypass.setBounds(872, 20, 104, 30);
        graphs.setBounds(640, 66, 336, 562);
        sliders[0].setBounds(195, 104, 250, 236);                 // Impact
        sliders[1].setBounds(30, 150, 160, 160);                  // Mid Air
        sliders[2].setBounds(450, 150, 160, 160);                 // High Air
        const int lower[] = { 3, 4, 9 };                          // Punch, Width, Input
        for (int i = 0; i < 3; ++i) sliders[lower[i]].setBounds(108 + i * 162, 366, 100, 104);
        for (int i = 0; i < 4; ++i) sliders[5 + i].setBounds(64 + i * 144, 510, 80, 92); // EQ
    }

private:
    void timerCallback() override {
        shown = juce::jmax(processor.level.exchange(0), shown * 0.85f);
        repaint(24, 66, 592, 26);
        graphs.tick();
    }

    Processor& processor;
    Graphs graphs;
    Look look;
    float shown = 0;
    juce::Slider sliders[numKnobs];
    juce::ToggleButton bypass;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[numKnobs];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
