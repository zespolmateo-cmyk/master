#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include "DSP.h"
#include <unordered_map>
#include <string>

namespace PID
{
    // global
    inline constexpr const char* inGain = "inGain", *outGain = "outGain", *mix = "mix", *bypass = "bypass", *order = "order";
    // low end
    inline constexpr const char* lowOn = "lowOn", *lowSlope = "lowSlope", *lowCut = "lowCut", *bassWeight = "bassWeight",
                                 *bassFreq = "bassFreq", *grip = "grip", *harm = "harm";
    // multiband x
    inline constexpr const char* dynOn = "dynOn", *dynB0 = "dynLow", *dynB1 = "dynLoMid", *dynB2 = "dynHiMid", *dynB3 = "dynHigh",
                                 *dynIn = "dynIn", *dynOut = "dynOut";
    // colour
    inline constexpr const char* colOn = "colOn", *colDrive = "colDrive", *colMode = "colMode", *colLo = "colLo", *colHi = "colHi",
                                 *colBias = "colBias", *colIps = "colIps", *colMix = "colMix", *colOut = "colOut";
    // meq
    inline constexpr const char* eqOn = "eqOn", *eqBass = "eqBass", *eqBody = "eqBody", *eqAir = "eqAir", *eqLowHz = "eqLowHz",
                                 *eqTilt = "eqTilt", *eqHighHz = "eqHighHz", *eqBodyQ = "eqBodyQ";
    // punch
    inline constexpr const char* punOn = "punOn", *punAmount = "punAmount", *punFocus = "punFocus", *punInt = "punIntensity";
    // detail
    inline constexpr const char* detOn = "detOn", *detLow = "detLow", *detMid = "detMid", *detHigh = "detHigh",
                                 *detSmLo = "detSmoothLo", *detSmHi = "detSmoothHi";
    // space
    inline constexpr const char* spcOn = "spcOn", *spcWidth = "spcWidth", *spcHalo = "spcHalo", *spcMonoBass = "spcMonoBass",
                                 *spcMonoHz = "spcMonoHz", *spcMonoCheck = "spcMonoCheck";
    // clipper
    inline constexpr const char* clpOn = "clpOn", *clpDrive = "clpDrive", *clpMode = "clpMode", *clpChar = "clpChar", *clpOut = "clpOut";
    // limiter
    inline constexpr const char* limOn = "limOn", *limGain = "limGain", *limRelease = "limRelease", *limCeiling = "limCeiling",
                                 *limAlgo = "limAlgo", *limTP = "limTP", *limLink = "limLink";
}

/** The four re-orderable modules. */
enum ReorderModule { kMultiband = 0, kColour, kMeq, kPunch };
inline const char* reorderName (int m)
{
    static const char* n[] = { "MULTIBAND", "COLOUR", "MEQ", "PUNCH" };
    return n[juce::jlimit (0, 3, m)];
}

inline std::array<int, 4> permFromIndex (int idx)
{
    std::array<int, 4> a { 0, 1, 2, 3 };
    for (int i = 0; i < juce::jlimit (0, 23, idx); ++i) std::next_permutation (a.begin(), a.end());
    return a;
}

inline int indexFromPerm (const std::array<int, 4>& p)
{
    std::array<int, 4> a { 0, 1, 2, 3 };
    for (int i = 0; i < 24; ++i) { if (a == p) return i; std::next_permutation (a.begin(), a.end()); }
    return 0;
}

//==============================================================================
class MateoMasteringAudioProcessor : public juce::AudioProcessor
{
public:
    MateoMasteringAudioProcessor();
    ~MateoMasteringAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Mateo Mastering Procesor"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    void resetAllParameters();
    void moveModule (int module, int direction);

    // ---- metering (read by the editor) ----
    mdsp::LowEnd lowEnd;  mdsp::Multiband multiband;  mdsp::Colour colour;  mdsp::MEQ meq;
    mdsp::Punch punch;  mdsp::Detail detail;  mdsp::Space space;  mdsp::Clipper clipper;  mdsp::Limiter limiter;
    mdsp::Loudness loudness;

    std::atomic<float> truePeakMax { -100.0f }, peak[2], rms[2], correlation { 1.0f };
    std::atomic<bool> resetMetersRequest { false };

    // analyzer FIFOs (mono, base rate)
    juce::AbstractFifo fifoOut { 16384 }, fifoIn { 16384 };
    std::vector<float> fifoOutBuf, fifoInBuf;

    // stereo output FIFO for the scopes + per-channel levels for the LEVELS view
    juce::AbstractFifo fifoSt { 32768 }, fifoStIn { 32768 };
    std::vector<float> fifoStL, fifoStR, fifoStInL, fifoStInR;
    std::atomic<float> levelPeak[2], levelTp[2];

    // ---- Auto Learn: recording of the plugin input -------------------------------
    std::vector<float> recL, recR;
    std::atomic<int> recMode { 0 };          // 0 = off, 1 = reference, 2 = mix
    std::atomic<int> recCount { 0 };
    std::atomic<bool> recWaitSignal { false }, recStarted { false };
    int recMax = 0;
    void startRecording (int mode, bool waitForSignal);
    void stopRecording() { recMode = 0; }

    // ---- Auto Learn: reference preview (plays instead of the mix) -----------------
    juce::SpinLock refLock;
    std::vector<float> refL, refR;
    std::atomic<bool> refPlay { false }, refLoop { true };
    std::atomic<int> refPos { 0 }, refStart { 0 }, refEnd { 0 };
    void setPreviewAudio (const juce::AudioBuffer<float>& b);   // already at the plugin sample rate

    // ---- A/B slots + undo / redo ---------------------------------------------------
    juce::ValueTree captureState() { return apvts.copyState(); }
    void restoreState (const juce::ValueTree& t);
    void selectSlot (int s);
    void copyActiveToOther();
    void applyProposalToB (const juce::ValueTree& proposal);
    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    int activeSlot = 0;

private:
    struct Snapshot { juce::ValueTree current, a, b; int active = 0; };
    Snapshot makeSnapshot();
    void loadSnapshot (const Snapshot&);
    juce::ValueTree slots[2];
    std::vector<Snapshot> undoStack, redoStack;

    void pushFifo (juce::AbstractFifo&, std::vector<float>&, const float* L, const float* R, int n);
    static void pushStereo (juce::AbstractFifo&, std::vector<float>& bl, std::vector<float>& br, const float* L, const float* R, int n);

    double baseRate = 48000.0, osRate = 96000.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    mdsp::TruePeakDetector meterTp;
    juce::AudioBuffer<float> dryBuf, tpBuf, monoTmp;
    std::vector<float> dryDelay[2];
    int dryPos = 0, latency = 0;

    juce::SmoothedValue<float> inSm, outSm, mixSm, bypassSm;
    float corrLR = 0, corrLL = 0, corrRR = 0, corrCoef = 0.999f, rmsAcc[2] {}, rmsCoef = 0.999f;

    std::unordered_map<std::string, std::atomic<float>*> p;
    float v (const char* id) const { return p.at (id)->load(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MateoMasteringAudioProcessor)
};
