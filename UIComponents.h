#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

namespace Theme
{
    const juce::Colour bg       { 0xff0d1116 };
    const juce::Colour panelTop { 0xff222932 };
    const juce::Colour panelBot { 0xff161b21 };
    const juce::Colour edge     { 0xff2e3640 };
    const juce::Colour well     { 0xff0a0d11 };
    const juce::Colour text     { 0xffe2e8ef };
    const juce::Colour dim      { 0xff8592a1 };
    const juce::Colour teal     { 0xff3fe0c5 };

    const juce::Colour lowEnd   { 0xff8bdc6e };
    const juce::Colour multiband     { 0xff5aa9ff };
    const juce::Colour colour   { 0xffff8f5a };
    const juce::Colour meq      { 0xffffcf5c };
    const juce::Colour punch   { 0xff3fe0c5 };
    const juce::Colour detail   { 0xff57d6ff };
    const juce::Colour space    { 0xffc48bff };
    const juce::Colour clipper  { 0xffff5d73 };
    const juce::Colour limiter  { 0xffb9a7ff };

    juce::Font font (float h, bool bold = true);
}

/** Raised 3D panel plate (shadow, gradient, bevel). */
void drawPlate (juce::Graphics&, juce::Rectangle<float>, float radius = 8.0f);

//==============================================================================
class LookAndFeel3D : public juce::LookAndFeel_V4
{
public:
    LookAndFeel3D();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h,
                           float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    int getSliderThumbRadius (juce::Slider&) override { return 12; }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Theme::font (12.0f); }
    juce::Font getPopupMenuFont() override { return Theme::font (13.0f, false); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return Theme::font (13.0f); }
    int getSliderPopupPlacement (juce::Slider&) override { return juce::BubbleComponent::above; }
};

//==============================================================================
using APVTS = juce::AudioProcessorValueTreeState;

/** 3D rotary knob with caption and value read-out. */
class Knob : public juce::Component
{
public:
    Knob (APVTS&, const char* paramId, const juce::String& caption, juce::Colour accent, bool bipolar = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;

private:
    juce::String caption;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

/** 3D fader (vertical or horizontal) with caption and value. */
class Fader : public juce::Component
{
public:
    Fader (APVTS&, const char* paramId, const juce::String& caption, juce::Colour accent, bool vertical, bool bipolar = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;

private:
    juce::String caption;
    bool isVertical;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

/** Row of radio buttons bound to a choice parameter. */
class ChoiceRow : public juce::Component
{
public:
    ChoiceRow (APVTS&, const char* paramId, const juce::StringArray& labels, juce::Colour accent, const juce::String& caption = {});
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> att;
    juce::String caption;
};

/** Toggle button bound to a bool parameter. */
class ToggleBtn : public juce::Component
{
public:
    ToggleBtn (APVTS&, const char* paramId, const juce::String& text, juce::Colour accent);
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::TextButton button;

private:
    std::unique_ptr<APVTS::ButtonAttachment> att;
};

/** Round 3D power button with LED. */
class PowerButton : public juce::ToggleButton
{
public:
    explicit PowerButton (juce::Colour a) : accent (a) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    juce::Colour accent;
};

/** Recessed LED meter bar. */
class MeterBar : public juce::Component
{
public:
    MeterBar (const juce::String& label, juce::Colour c, float minDb, float maxDb, bool topDown = false, bool showText = true);
    void setValue (float db, const juce::String& txt, float secondaryDb = -200.0f);
    void paint (juce::Graphics&) override;
    bool horizontal = false;

private:
    juce::String label, text;
    juce::Colour colour;
    float lo, hi, value = -200.0f, value2 = -200.0f;
    bool fromTop, showText;
};

class CorrelationMeter : public juce::Component
{
public:
    void setValue (float c) { if (std::abs (c - value) > 0.002f) { value = c; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    float value = 1.0f;
};

//==============================================================================
class SpectrumAnalyzer : public juce::Component
{
public:
    explicit SpectrumAnalyzer (MateoMasteringAudioProcessor&);
    void update();                 // called by editor timer
    void paint (juce::Graphics&) override;
    bool freeze = false;

private:
    static constexpr int order = 12, size = 1 << order;
    void pull (juce::AbstractFifo&, std::vector<float>& src, std::vector<float>& ring, int& pos, int& fresh);
    void analyse (const std::vector<float>& ring, int pos, std::vector<float>& outDb);
    juce::Path makePath (const std::vector<float>& db, juce::Rectangle<float> r, bool closed) const;

    MateoMasteringAudioProcessor& proc;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> ringOut, ringIn, work, dbOut, dbIn;
    int posOut = 0, posIn = 0, freshOut = 0, freshIn = 0;

    static constexpr int numLayers = 10;            // trailing "history" layers
    std::array<std::vector<float>, numLayers> history;
    int histIdx = 0, histTick = 0;
    juce::ColourGradient rainbow (juce::Rectangle<float> r, float alpha, float brightness) const;
};
