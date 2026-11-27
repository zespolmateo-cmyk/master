#pragma once
// Mateo Mastering Procesor - AUTO LEARN: prepare (reference / your mix), compare, apply in B.
// Learn only proposes settings; it never replaces listening and never applies anything automatically.

#include "UIComponents.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace learn
{
constexpr int numBands = 31;                       // 1/3-octave bands from 20 Hz
inline float bandCentre (int k) { return 20.0f * std::pow (2.0f, (float) k / 3.0f); }

struct Features
{
    bool valid = false;
    std::array<float, numBands> ltas {};           // long-term spectrum, dB per band
    float integrated = -100.0f, shortMax = -100.0f, truePeak = -100.0f, plr = 0.0f;
    std::array<float, 4> crest {};                 // dB per band (120 / 1k / 5k split)
    float sideMid = 0.0f, sideLow = 0.0f, sideHigh = 0.0f;   // side / mid energy ratios
    double seconds = 0.0;
};

struct Options
{
    float strength = 0.85f;
    bool tone = true, dynamics = true, width = true, level = true;
};

struct Proposal
{
    juce::ValueTree state;
    juce::StringArray summary;
    float targetLufs = -100.0f;
    bool levelMatch = false;
};

Features analyse (const juce::AudioBuffer<float>&, double sr, const std::atomic<bool>* cancel = nullptr);
juce::Range<int> loudestRegion (const juce::AudioBuffer<float>&, double sr, double seconds = 15.0);
juce::AudioBuffer<float> loadAudioFile (const juce::File&, double targetSr, juce::String& error);
juce::AudioBuffer<float> slice (const juce::AudioBuffer<float>&, juce::Range<int>);
Proposal buildProposal (const juce::ValueTree& current, const Features& mix, const Features* ref, const Options&);
float getParam (const juce::ValueTree& state, const juce::String& id);
void setParam (juce::ValueTree& state, const juce::String& id, float value);

//==============================================================================
/** Runs the analysis + verification on a background thread with a 10 s budget. */
class LearnJob : public juce::Thread
{
public:
    LearnJob (MateoMasteringAudioProcessor& offlineEngine, juce::AudioBuffer<float> mix, juce::AudioBuffer<float> reference,
              bool haveReference, double sampleRate, juce::ValueTree currentState, Options options);
    ~LearnJob() override { stopThread (4000); }
    void run() override;

    static constexpr double budgetSeconds = 10.0;
    std::atomic<float> elapsed { 0.0f };
    std::atomic<bool> finished { false }, success { false }, cancelled { false };
    std::atomic<bool> cancelFlag { false };

    Proposal result;
    juce::String message;
    float measuredLufs = -100.0f, measuredTp = -100.0f;

private:
    bool verify (const juce::ValueTree& state, float& lufs, float& tp);
    bool overBudget() const;

    MateoMasteringAudioProcessor& offline;
    juce::AudioBuffer<float> mixAudio, refAudio;
    bool haveRef;
    double sr;
    juce::ValueTree current;
    Options opts;
    double startMs = 0.0;
};
} // namespace learn

//==============================================================================
/** Waveform overview with a draggable region. */
class WaveOverview : public juce::Component
{
public:
    void setAudio (const juce::AudioBuffer<float>* b);
    void setRegion (juce::Range<int> r) { region = r; repaint(); }
    juce::Range<int> getRegion() const { return region; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    bool editable = true;
    int playhead = -1;
    juce::Colour colour = Theme::teal;
    std::function<void()> onRegionChanged;

private:
    int xToSample (float x) const;
    std::vector<float> peaks;      // max |x| per column bucket
    int numSamples = 0, dragStart = 0;
    juce::Range<int> region;
};

/** Area that accepts dropped audio files or opens a file browser when clicked. */
class DropZone : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit DropZone (juce::String prompt) : text (std::move (prompt)) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { hover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

    std::function<void (const juce::File&)> onFile;
    juce::String text, loadedName;

private:
    bool hover = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
class LearnPanel : public juce::Component, private juce::Timer
{
public:
    explicit LearnPanel (MateoMasteringAudioProcessor&);
    ~LearnPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void open();
    void loadReferenceFile (const juce::File& f) { loadFile (true, f); }
    void loadMixFile (const juce::File& f) { loadFile (false, f); }
    void startMatch();
    std::function<void()> onClose;

private:
    enum class Phase { idle, analysing, ready, failed, cancelled, applied };

    void timerCallback() override;
    void loadFile (bool reference, const juce::File&);
    void setReference (juce::AudioBuffer<float> b, const juce::String& name);
    void setMix (juce::AudioBuffer<float> b, const juce::String& name);
    void toggleRecord (int target);
    void finishRecording();
    void cancelMatch();
    void apply();
    void updateButtons();
    juce::Rectangle<int> box() const;

    MateoMasteringAudioProcessor& proc;
    double sr() const { return proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0; }

    // sources
    juce::AudioBuffer<float> refAudio, mixAudio;
    bool haveRef = false, haveMix = false, refConfirmed = false, editingRegion = false;
    juce::Range<int> confirmedRegion, mixRegion;
    juce::String refName, mixName;
    int recording = 0;                       // 0 none, 1 reference, 2 mix

    // match
    learn::Options options;
    std::unique_ptr<MateoMasteringAudioProcessor> offline;
    std::unique_ptr<learn::LearnJob> job;
    Phase phase = Phase::idle;
    learn::Proposal result;
    juce::String statusNote;
    float shownElapsed = 0.0f;
    double matchStartMs = 0.0;

    // UI
    DropZone refDrop { "DROP REFERENCE AUDIO  /  BROWSE" }, mixDrop { "DROP YOUR MIX  /  BROWSE" };
    WaveOverview refWave, mixWave;
    juce::TextButton closeBtn { "CLOSE" }, recRefBtn { "RECORD REFERENCE AUDIO" }, recMixBtn { "RECORD YOUR MIX  15 s" },
                     autoRegionBtn { "AUTO REGION" }, useRefBtn { "USE REFERENCE" }, backBtn { "BACK" },
                     playBtn { "PLAY" }, pauseBtn { "PAUSE" }, stopBtn { "STOP" }, loopBtn { "LOOP" }, clearRefBtn { "CLEAR" },
                     toneBtn { "TONE" }, dynBtn { "DYNAMICS" }, widthBtn { "WIDTH" }, levelBtn { "LEVEL" },
                     runBtn { "SUGGEST SETTINGS" }, cancelBtn { "CANCEL" }, tryBtn { "TRY SETTINGS IN B" }, tweakBtn { "TWEAK" };
    juce::Slider matchSlider;
};
