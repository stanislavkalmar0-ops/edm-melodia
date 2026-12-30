#include <juce_audio_utils/juce_audio_utils.h>
#include <random>
#include <vector>
#include <algorithm>

struct N { int z, d, s; };
using R = std::vector<std::pair<int,int>>;
struct Genre { const char* name; int gate; R a, b; };

static const std::vector<Genre> genres = {
 {"Future House",55,{{0,3},{3,3},{6,2},{10,2},{12,2},{14,2}},{{2,2},{4,2},{7,3},{10,2},{14,2}}},
 {"Melodic Techno",60,{{0,2},{2,2},{4,2},{6,2},{8,2},{10,2},{12,2},{14,2}},{{0,3},{3,3},{6,3},{9,3},{12,4}}},
 {"Progressive House",85,{{0,3},{3,3},{6,4},{10,2},{12,4}},{{0,6},{6,6},{12,4}}},
 {"Big Room",60,{{0,4},{4,4},{8,3},{11,3},{14,2}},{{0,2},{2,2},{4,4},{8,4},{12,4}}},
 {"Trance",50,{{0,2},{2,1},{3,1},{4,2},{6,1},{7,1},{8,2},{10,1},{11,1},{12,2},{14,1},{15,1}},{{0,3},{3,3},{6,2},{8,3},{11,3},{14,2}}},
 {"Future Bass",95,{{0,3},{3,3},{6,4},{10,3},{13,3}},{{0,6},{6,4},{10,6}}},
 {"Slap House",50,{{0,2},{3,2},{6,2},{8,2},{11,2},{14,2}},{{2,2},{5,2},{8,2},{10,2},{13,3}}},
 {"Tech House",40,{{2,2},{6,1},{7,2},{14,2}},{{0,1},{3,1},{10,2},{13,1}}}
};

static juce::MidiFile generate(int genre, int key, int prog, int octave, int variant)
{
    const int minor[] = {0,2,3,5,7,8,10};
    const int progs[4][4] = {{0,5,2,6},{0,6,5,6},{5,6,0,0},{0,3,5,4}};
    std::mt19937 rng((unsigned) variant);
    auto pick = [&](int n) { return (int)(rng() % (unsigned) n); };
    auto chordTone = [](int s, int c) { int m = ((s - c) % 7 + 7) % 7; return m == 0 || m == 2 || m == 4; };
    auto nearest = [&](int target, int chord) {
        int best = 99;
        for (int s = -2; s < 10; ++s)
            if (chordTone(s, chord) && std::abs(s - target) < std::abs(best - target)) best = s;
        return best;
    };
    const Genre& g = genres[(size_t) genre];
    const R& rhythm = pick(2) == 0 ? g.a : g.b;

    std::vector<N> motif;
    int last = 2 * pick(3);
    for (auto [z, d] : rhythm) {
        if (z % 4 == 0 || d >= 3) last = nearest(last + pick(5) - 2, progs[prog][0]);
        else last = juce::jlimit(-2, 9, last + (pick(2) ? 1 : -1));
        motif.push_back({z, d, last});
    }

    juce::MidiMessageSequence seq;
    for (int bar = 0; bar < 8; ++bar) {
        int chord = progs[prog][bar % 4];
        auto notes = motif;
        if (bar % 4 == 3) {
            notes.resize(std::min<size_t>(3, notes.size()));
            auto& end = notes.back();
            end.d = 16 - end.z;
            end.s = nearest(bar == 7 ? 0 : 4, chord);
        } else {
            for (auto& n : notes) if (n.z % 4 == 0) n.s = nearest(n.s, chord);
        }
        for (auto n : notes) {
            int oct = n.s < 0 ? -1 : n.s / 7;
            int note = key + 12 * (octave + oct) + minor[(n.s + 7) % 7];
            double start = (bar * 16 + n.z) * 24.0;
            double len = std::max(1.0, n.d * 24.0 * g.gate / 100.0);
            seq.addEvent(juce::MidiMessage::noteOn(1, note, (juce::uint8)(n.z % 4 == 0 ? 108 : 88)), start);
            seq.addEvent(juce::MidiMessage::noteOff(1, note), start + len);
        }
    }
    seq.updateMatchedPairs();
    juce::MidiFile file;
    file.setTicksPerQuarterNote(96);
    file.addTrack(seq);
    return file;
}

class Editor : public juce::AudioProcessorEditor
{
    struct Drag : juce::Component {
        Editor& owner; bool busy = false;
        Drag(Editor& e) : owner(e) {}
        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colours::darkorange);
            g.setColour(juce::Colours::black);
            g.drawText("PRETIAHNI MIDI DO FL STUDIA", getLocalBounds(), juce::Justification::centred);
        }
        void mouseDown(const juce::MouseEvent&) override { busy = false; }
        void mouseDrag(const juce::MouseEvent& e) override {
            if (busy || e.getDistanceFromDragStart() < 5) return;
            busy = true;
            owner.exportMidi(this);
        }
    };
    juce::ComboBox genre, key, prog, octave;
    juce::Slider variant { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    Drag drag { *this };
public:
    Editor(juce::AudioProcessor& p) : AudioProcessorEditor(p) {
        for (auto& g : genres) genre.addItem(g.name, genre.getNumItems() + 1);
        for (auto s : {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}) key.addItem(juce::String(s) + " mol", key.getNumItems() + 1);
        prog.addItemList({"i-VI-III-VII","i-VII-VI-VII","VI-VII-i-i","i-iv-VI-v"}, 1);
        for (int o = 3; o <= 6; ++o) octave.addItem("Oktava " + juce::String(o), o);
        genre.setSelectedId(1); key.setSelectedId(10); prog.setSelectedId(1); octave.setSelectedId(5);
        variant.setRange(1, 500, 1);
        for (auto* c : std::initializer_list<juce::Component*>{&genre,&key,&prog,&octave,&variant,&drag}) addAndMakeVisible(c);
        setSize(360, 280);
    }
    void exportMidi(juce::Component* source) {
        auto f = juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("melodia_" + juce::String((int) variant.getValue()) + ".mid");
        f.deleteFile();
        {
            juce::FileOutputStream out(f);
            if (! out.openedOk()) return;
            generate(genre.getSelectedId() - 1, key.getSelectedId() - 1, prog.getSelectedId() - 1,
                     octave.getSelectedId(), (int) variant.getValue()).writeTo(out);
        }
        juce::DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, source);
    }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff202028)); }
    void resized() override {
        auto area = getLocalBounds().reduced(12);
        for (auto* c : std::initializer_list<juce::Component*>{&genre,&key,&prog,&octave,&variant})
            c->setBounds(area.removeFromTop(36).reduced(0, 4));
        drag.setBounds(area.reduced(0, 8));
    }
};

class Processor : public juce::AudioProcessor
{
public:
    Processor() : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "EDM Melodia"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.clear(); }
    juce::AudioProcessorEditor* createEditor() override { return new Editor(*this); }
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
