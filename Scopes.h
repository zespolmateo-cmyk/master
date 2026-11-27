#pragma once
// Mateo Mastering Procesor - analyzer hub: RTA, spectrogram, nebula (spatial spectrogram),
// waveform oscilloscope, stereo vectorscope and a detailed level / loudness view.

#include "UIComponents.h"

//==============================================================================
/** Pulls the stereo output FIFO once per frame and keeps a history ring for all scopes. */
class ScopeData
{
public:
    explicit ScopeData (MateoMasteringAudioProcessor& p, bool inputSide = false);
    void pull();
    double sampleRate() const { return proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0; }

    static constexpr int N = 16384;
    float L (int ago) const noexcept { return l[(size_t) ((pos - 1 - ago + 2 * N) % N)]; }
    float R (int ago) const noexcept { return r[(size_t) ((pos - 1 - ago + 2 * N) % N)]; }
    int fresh = 0;
    MateoMasteringAudioProcessor& proc;

private:
    std::vector<float> l, r;
    int pos = 0;
    bool input = false;
};

/** FFT helper (4096 points, Hann). */
class FFTBlock
{
public:
    static constexpr int order = 12, size = 1 << order;
    FFTBlock();
    /** Magnitudes (linear, normalised) of the newest 'size' samples of a channel selector (0 = L, 1 = R, 2 = mid). */
    const std::vector<float>& magnitudes (const ScopeData&, int which);
    /** Complex spectrum of a channel (re/im interleaved, size+2 floats). */
    const std::vector<float>& complexSpectrum (const ScopeData&, int which);

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> work, mags;
    void load (const ScopeData&, int which);
};

//==============================================================================
class ScopeView : public juce::Component
{
public:
    virtual void tick (ScopeData&) {}
};

class WaveformScope : public ScopeView
{
public:
    void tick (ScopeData&) override;
    void paint (juce::Graphics&) override;
private:
    static constexpr int W = 2048;
    std::vector<float> wl = std::vector<float> (W, 0.0f), wr = std::vector<float> (W, 0.0f);
    double sr = 48000.0;
};

class VectorScope : public ScopeView
{
public:
    void tick (ScopeData&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    std::vector<float> density;
    int dw = 1, dh = 1;
    juce::Image img;
    float corr = 1.0f;
};

class Spectrogram : public ScopeView
{
public:
    void tick (ScopeData&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    FFTBlock fft;
    juce::Image img;
    juce::Rectangle<int> plot;
};

class NebulaScope : public ScopeView
{
public:
    void tick (ScopeData&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    FFTBlock fftL, fftR;
    std::vector<float> density;
    std::vector<juce::Colour> rowColour;
    int dw = 1, dh = 1;
    juce::Image img;
    juce::Rectangle<int> plot;
};

/** Stereo width per frequency (spread around the centre line) + correlation, input vs output. */
class StereoField : public ScopeView
{
public:
    explicit StereoField (ScopeData& inputData) : in (inputData) {}
    void tick (ScopeData&) override;
    void paint (juce::Graphics&) override;
private:
    static constexpr int bands = 64;
    void analyse (ScopeData&, FFTBlock&, FFTBlock&, float* width, float* corr, float* level);
    ScopeData& in;
    FFTBlock oL, oR, iL, iR;
    float wOut[bands] {}, wIn[bands] {}, cOut[bands] {}, cIn[bands] {}, lvOut[bands] {}, lvIn[bands] {};
    float corrTotal = 1.0f;
    bool monoBass = false;
    float monoHz = 120.0f;
};

class LevelsView : public ScopeView
{
public:
    explicit LevelsView (MateoMasteringAudioProcessor&);
    void tick (ScopeData&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    MateoMasteringAudioProcessor& proc;
    juce::TextButton reset { "RESET" };
    float pk[2] {}, rms[2] {}, tp[2] {}, pkHold[2] { -100, -100 }, tpHold[2] { -100, -100 };
};

//==============================================================================
class AnalyzerHub : public juce::Component
{
public:
    explicit AnalyzerHub (MateoMasteringAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

    bool expanded = false;
    std::function<void()> onExpandChanged;

    enum Views { vRTA = 0, vSpectrogram, vNebula, vWave, vVector, vLevels, vStereo, numViews };

private:
    juce::Component* view (int v);
    void setLayout (int panes);
    void setPaneView (int pane, int v);
    void save();

    MateoMasteringAudioProcessor& proc;
    ScopeData data, dataIn;
    SpectrumAnalyzer rta;
    Spectrogram spectrogram;
    NebulaScope nebula;
    WaveformScope wave;
    VectorScope vector;
    LevelsView levels;
    StereoField stereo;

    juce::OwnedArray<juce::TextButton> layoutButtons;
    juce::TextButton expandBtn { "EXPAND" }, freezeBtn { "FREEZE" };
    juce::ComboBox selectors[4];
    int layout = 3;
    int paneView[4] { vRTA, vStereo, vVector, vLevels };
    bool frozen = false;
};
