#pragma once

#include "UIComponents.h"
#include "Scopes.h"
#include "Learn.h"

//==============================================================================
/** Raised 3D module plate with header, power switch and optional reorder arrows. */
class ModulePanel : public juce::Component
{
public:
    ModulePanel (APVTS&, const juce::String& title, const juce::String& subtitle, juce::Colour accent,
                 const char* onParam, bool reorderable);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    juce::Rectangle<int> content() const { return getLocalBounds().reduced (10).withTrimmedTop (50); }
    std::function<void (int)> onMove;
    int slot = 0;                 // 1..4 for re-orderable modules
    juce::Colour accent;

protected:
    juce::String title, subtitle;
    PowerButton power;
    juce::TextButton left { "<" }, right { ">" };
    bool reorderable;
    std::unique_ptr<APVTS::ButtonAttachment> powerAtt;
};

//------------------------------------------------------------------------------
class LowEndPanel : public ModulePanel
{
public:
    explicit LowEndPanel (APVTS&);
    void resized() override;
    MeterBar grMeter { "GRIP GR", Theme::lowEnd, 0.0f, 12.0f, false, false };
private:
    Knob cut, weight, grip, harm;
    ChoiceRow slope, freq;
};

class MultibandPanel : public ModulePanel
{
public:
    explicit MultibandPanel (APVTS&);
    void resized() override;
    void paint (juce::Graphics&) override;
    std::unique_ptr<MeterBar> gr[4];
private:
    Knob inTrim, outTrim;
    std::unique_ptr<Fader> bands[4];
};

class ColourPanel : public ModulePanel
{
public:
    explicit ColourPanel (APVTS&);
    void resized() override;
private:
    ChoiceRow mode, ips;
    Knob drive, lo, hi;
    Fader bias, mix, out;
};

class MeqCurve : public juce::Component
{
public:
    explicit MeqCurve (APVTS& s) : apvts (s) {}
    void paint (juce::Graphics&) override;
    bool checkChanged();
private:
    APVTS& apvts;
    float lastHash = 0;
};

class MeqPanel : public ModulePanel
{
public:
    explicit MeqPanel (APVTS&);
    void resized() override;
    MeqCurve curve;
private:
    ChoiceRow bodyQ;
    Knob bass, body, air, lowHz, tilt, highHz;
};

class PunchPanel : public ModulePanel
{
public:
    explicit PunchPanel (APVTS&);
    void resized() override;
    MeterBar impact { "IMPACT", Theme::punch, 0.0f, 18.0f, false, false };
private:
    Knob amount;
    Fader focus, intensity;
};

class DetailPanel : public ModulePanel
{
public:
    explicit DetailPanel (APVTS&);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    Knob low, mid, high, smLo, smHi;
};

class SpacePanel : public ModulePanel
{
public:
    explicit SpacePanel (APVTS&);
    void resized() override;
private:
    Knob width, halo, monoHz;
    ToggleBtn monoBass, monoCheck;
};

class ClipperPanel : public ModulePanel
{
public:
    explicit ClipperPanel (APVTS&);
    void resized() override;
    MeterBar gr { "CLIP GR", Theme::clipper, 0.0f, 12.0f, false, false };
private:
    Knob drive, out;
    ChoiceRow mode, character;
};

class LimiterPanel : public ModulePanel
{
public:
    explicit LimiterPanel (APVTS&);
    void resized() override;
    MeterBar gr { "LIMIT GR", Theme::limiter, 0.0f, 12.0f, false, false };
private:
    Knob gain, release, ceiling;
    ChoiceRow algo;
    ToggleBtn tp;
    Fader link;
};

//------------------------------------------------------------------------------
class MetersPanel : public juce::Component
{
public:
    MetersPanel (MateoMasteringAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();

private:
    MateoMasteringAudioProcessor& proc;
    MeterBar lufsM { "MOM", Theme::teal, -40.0f, 0.0f }, lufsS { "SHORT", Theme::teal, -40.0f, 0.0f },
             lufsI { "INT", Theme::multiband, -40.0f, 0.0f },
             grClip { "CLIP", Theme::clipper, 0.0f, 12.0f, true }, grLim { "LIMIT", Theme::limiter, 0.0f, 12.0f, true },
             outL { "OUT L", Theme::teal, -48.0f, 3.0f }, outR { "OUT R", Theme::teal, -48.0f, 3.0f };
    CorrelationMeter corr;
    Knob input, mix, output;
    juce::TextButton resetMeters { "RESET" };
    juce::Rectangle<int> tpBox;
    float tpShown = -100.0f, shownPk[2] {}, shownClip = 0, shownLim = 0;
};

//==============================================================================
class MainContent : public juce::Component
{
public:
    explicit MainContent (MateoMasteringAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

    static constexpr int W = 1500, H = 930;

private:
    MateoMasteringAudioProcessor& proc;
    AnalyzerHub hub;
    MetersPanel meters;
    LowEndPanel lowEnd;
    MultibandPanel multiband;
    ColourPanel colour;
    MeqPanel meq;
    PunchPanel punch;
    DetailPanel detail;
    SpacePanel space;
    ClipperPanel clipper;
    LimiterPanel limiter;
    juce::TextButton resetAll { "RESET ALL" }, learnBtn { "LEARN" }, slotA { "A" }, slotB { "B" }, copyBtn { "A > B" },
                     undoBtn { "UNDO" }, redoBtn { "REDO" };
    LearnPanel learnPanel;
    ToggleBtn bypass;
    int lastOrder = -1;
    float shownGr[8] {};

    ModulePanel* reorderPanel (int m);
    juce::Rectangle<int> slotRect[4];
};

class MateoMasteringAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MateoMasteringAudioProcessorEditor (MateoMasteringAudioProcessor&);
    ~MateoMasteringAudioProcessorEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (Theme::bg); }

private:
    void timerCallback() override { content.tick(); }
    LookAndFeel3D lnf;
    MainContent content;
};
