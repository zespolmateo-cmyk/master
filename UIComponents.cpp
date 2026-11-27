#include "UIComponents.h"

using namespace juce;

Font Theme::font (float h, bool bold)
{
    return Font (FontOptions (h).withStyle (bold ? "Bold" : "Regular"));
}

void drawPlate (Graphics& g, Rectangle<float> r, float radius)
{
    for (int i = 0; i < 6; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.08f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f + (float) i).expanded ((float) i * 0.7f), radius + (float) i);
    }
    g.setGradientFill (ColourGradient (Theme::panelTop, r.getX(), r.getY(), Theme::panelBot, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawLine (r.getX() + radius, r.getY() + 0.8f, r.getRight() - radius, r.getY() + 0.8f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r, radius, 1.0f);
}

//==============================================================================
// LookAndFeel3D
//==============================================================================
LookAndFeel3D::LookAndFeel3D()
{
    setColour (BubbleComponent::backgroundColourId, Theme::well.withAlpha (0.95f));
    setColour (BubbleComponent::outlineColourId, Theme::teal.withAlpha (0.5f));
    setColour (TooltipWindow::textColourId, Theme::text);
    setColour (TextButton::textColourOffId, Theme::dim);
    setColour (TextButton::textColourOnId, Theme::text);
    setColour (Label::textColourId, Theme::text);
    setColour (ComboBox::backgroundColourId, Colour (0xd0101626));
    setColour (ComboBox::textColourId, Theme::text);
    setColour (ComboBox::outlineColourId, Theme::edge);
    setColour (ComboBox::arrowColourId, Theme::teal);
    setColour (PopupMenu::backgroundColourId, Theme::panelTop);
    setColour (PopupMenu::textColourId, Theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Theme::teal.withAlpha (0.8f));
    setColour (PopupMenu::highlightedTextColourId, Theme::bg);
}

void LookAndFeel3D::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                      float pos, float start, float end, Slider& s)
{
    const auto accent = s.findColour (Slider::rotarySliderFillColourId);
    const bool bipolar = (bool) s.getProperties()["bipolar"];

    auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float R = jmin (area.getWidth(), area.getHeight()) * 0.5f - 3.0f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);
    auto pt = [c] (float r, float a) { return Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };

    // ---- LED ring -----------------------------------------------------------
    const float ringR = R - 2.5f;
    Path track;
    track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, start, end, true);
    g.setColour (Theme::well);
    g.strokePath (track, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colours::white.withAlpha (0.04f));
    g.strokePath (track, PathStrokeType (6.5f, PathStrokeType::curved, PathStrokeType::rounded));

    const float from = bipolar ? (start + end) * 0.5f : start;
    if (std::abs (angle - from) > 0.005f)
    {
        Path arc;
        arc.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, jmin (from, angle), jmax (from, angle), true);
        g.setColour (accent.withAlpha (0.16f));
        g.strokePath (arc, PathStrokeType (10.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (arc, PathStrokeType (3.2f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // ---- knob ---------------------------------------------------------------
    const float rk = R * 0.70f;

    // soft drop shadow
    for (int i = 0; i < 8; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.07f));
        const float rr = rk + (float) i * 1.3f;
        g.fillEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (c.translated (0.0f, rk * 0.16f + (float) i * 0.7f)));
    }

    // skirt (cylinder side)
    auto skirt = Rectangle<float> (rk * 2, rk * 2).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff4f5864), c.x, skirt.getY(), Colour (0xff101317), c.x, skirt.getBottom(), false));
    g.fillEllipse (skirt);

    // knurling
    for (int i = 0; i < 60; ++i)
    {
        const float a = (float) i / 60.0f * MathConstants<float>::twoPi;
        const float shade = 0.5f + 0.5f * std::cos (a);          // lighter on top
        g.setColour ((i % 2 == 0 ? Colours::black.withAlpha (0.30f) : Colours::white.withAlpha (0.05f + 0.07f * shade)));
        g.drawLine (Line<float> (pt (rk * 0.84f, a), pt (rk * 0.985f, a)), 1.1f);
    }

    // top face (slightly raised towards the viewer)
    const float rf = rk * 0.80f;
    const auto fc = c.translated (0.0f, -rk * 0.04f);
    auto face = Rectangle<float> (rf * 2, rf * 2).withCentre (fc);
    g.setGradientFill (ColourGradient (Colour (0xff747e8b), fc.x - rf * 0.35f, fc.y - rf * 0.5f,
                                       Colour (0xff22272d), fc.x + rf * 0.6f, fc.y + rf * 0.95f, true));
    g.fillEllipse (face);

    // subtle concentric machining
    for (int i = 1; i < 6; ++i)
    {
        g.setColour (Colours::white.withAlpha (0.025f));
        const float rr = rf * (float) i / 6.0f;
        g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (fc), 0.8f);
    }

    // bevelled rim
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.45f), fc.x, face.getY(),
                                       Colours::black.withAlpha (0.5f), fc.x, face.getBottom(), false));
    g.drawEllipse (face.reduced (0.6f), 1.3f);

    // specular highlight
    auto spec = Rectangle<float> (rf * 1.25f, rf * 0.75f).withCentre (fc.translated (-rf * 0.12f, -rf * 0.42f));
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.30f), spec.getCentreX(), spec.getCentreY(),
                                       Colours::white.withAlpha (0.0f), spec.getRight(), spec.getBottom(), true));
    g.fillEllipse (spec);

    // pointer (engraved groove + glowing accent)
    const auto p1 = Point<float> (fc.x + rf * 0.28f * std::sin (angle), fc.y - rf * 0.28f * std::cos (angle));
    const auto p2 = Point<float> (fc.x + rf * 0.88f * std::sin (angle), fc.y - rf * 0.88f * std::cos (angle));
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawLine (Line<float> (p1.translated (0.0f, 1.0f), p2.translated (0.0f, 1.0f)), 3.6f);
    g.setColour (accent.withAlpha (0.35f));
    g.drawLine (Line<float> (p1, p2), 5.0f);
    g.setColour (accent.brighter (0.3f));
    g.drawLine (Line<float> (p1, p2), 2.2f);
    g.setColour (Colours::white);
    g.fillEllipse (Rectangle<float> (3.2f, 3.2f).withCentre (p2));

    if (! s.isEnabled())
    {
        g.setColour (Theme::panelBot.withAlpha (0.55f));
        g.fillEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c));
    }
}

void LookAndFeel3D::drawLinearSlider (Graphics& g, int x, int y, int w, int h,
                                      float sliderPos, float minPos, float maxPos,
                                      Slider::SliderStyle style, Slider& s)
{
    const auto accent = s.findColour (Slider::trackColourId);
    const bool bipolar = (bool) s.getProperties()["bipolar"];
    const bool vertical = style == Slider::LinearVertical;
    auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);

    // recessed track
    Rectangle<float> track = vertical ? Rectangle<float> (r.getCentreX() - 3.5f, r.getY() - 4.0f, 7.0f, r.getHeight() + 8.0f)
                                      : Rectangle<float> (r.getX() - 4.0f, r.getCentreY() - 3.5f, r.getWidth() + 8.0f, 7.0f);
    g.setColour (Theme::well);
    g.fillRoundedRectangle (track, 3.5f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), track.getX(), track.getY(),
                                       Colours::transparentBlack, track.getX(), track.getY() + 4.0f, false));
    g.fillRoundedRectangle (track, 3.5f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (track.expanded (1.0f), 4.5f, 1.0f);

    // fill
    const float centrePos = vertical ? (minPos + maxPos) * 0.5f : (minPos + maxPos) * 0.5f;
    const float fromPos = bipolar ? centrePos : (vertical ? minPos : minPos);
    Rectangle<float> fill = vertical
        ? Rectangle<float> (track.getX() + 1.5f, jmin (fromPos, sliderPos), track.getWidth() - 3.0f, std::abs (fromPos - sliderPos))
        : Rectangle<float> (jmin (fromPos, sliderPos), track.getY() + 1.5f, std::abs (fromPos - sliderPos), track.getHeight() - 3.0f);
    g.setColour (accent.withAlpha (0.18f));
    g.fillRoundedRectangle (fill.expanded (3.0f), 4.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (fill, 2.0f);

    // ticks
    g.setColour (Colours::white.withAlpha (0.12f));
    for (int i = 0; i <= 10; ++i)
    {
        const float t = (float) i / 10.0f;
        if (vertical)
        {
            const float yy = r.getBottom() - t * r.getHeight();
            const float len = (i % 5 == 0) ? 7.0f : 4.0f;
            g.drawHorizontalLine ((int) yy, track.getX() - 6.0f - len, track.getX() - 6.0f);
            g.drawHorizontalLine ((int) yy, track.getRight() + 6.0f, track.getRight() + 6.0f + len);
        }
    }

    // 3D cap
    auto cap = vertical ? Rectangle<float> (jmin (34.0f, r.getWidth() + 8.0f), 20.0f).withCentre ({ r.getCentreX(), sliderPos })
                        : Rectangle<float> (16.0f, 24.0f).withCentre ({ sliderPos, r.getCentreY() });
    for (int i = 0; i < 5; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.09f));
        g.fillRoundedRectangle (cap.translated (0.0f, 2.0f + (float) i * 0.8f).expanded ((float) i * 0.8f), 5.0f);
    }
    g.setGradientFill (ColourGradient (Colour (0xff6b7480), cap.getX(), cap.getY(), Colour (0xff1d2127), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 4.0f);
    auto top = cap.reduced (2.0f).withTrimmedBottom (cap.getHeight() * 0.25f);
    g.setGradientFill (ColourGradient (Colour (0xff8a94a1), top.getX(), top.getY(), Colour (0xff3a414a), top.getX(), top.getBottom(), false));
    g.fillRoundedRectangle (top, 3.0f);
    g.setColour (Colours::white.withAlpha (0.45f));
    g.drawLine (cap.getX() + 4.0f, cap.getY() + 1.0f, cap.getRight() - 4.0f, cap.getY() + 1.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (cap, 4.0f, 1.0f);

    g.setColour (accent);
    if (vertical) g.fillRoundedRectangle (cap.getX() + 4.0f, sliderPos - 1.2f, cap.getWidth() - 8.0f, 2.4f, 1.0f);
    else          g.fillRoundedRectangle (sliderPos - 1.2f, cap.getY() + 4.0f, 2.4f, cap.getHeight() - 8.0f, 1.0f);
}

void LookAndFeel3D::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const bool on = b.getToggleState();
    const auto accent = b.findColour (TextButton::buttonOnColourId);

    // shadow
    g.setColour (Colours::black.withAlpha (down ? 0.2f : 0.45f));
    g.fillRoundedRectangle (r.translated (0.0f, down ? 0.5f : 1.5f), 5.0f);

    auto body = down ? r.translated (0.0f, 1.0f) : r;
    Colour top = on ? accent.withMultipliedBrightness (0.55f).withMultipliedSaturation (0.8f) : Colour (0xff3a424c);
    Colour bot = on ? accent.withMultipliedBrightness (0.28f) : Colour (0xff1c2127);
    if (highlighted) { top = top.brighter (0.12f); bot = bot.brighter (0.08f); }
    g.setGradientFill (ColourGradient (top, body.getX(), body.getY(), bot, body.getX(), body.getBottom(), false));
    g.fillRoundedRectangle (body, 5.0f);

    g.setColour (Colours::white.withAlpha (on ? 0.35f : 0.18f));
    g.drawLine (body.getX() + 5.0f, body.getY() + 1.0f, body.getRight() - 5.0f, body.getY() + 1.0f, 1.0f);
    g.setColour (on ? accent.withAlpha (0.9f) : Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (body, 5.0f, 1.0f);
    if (on)
    {
        g.setColour (accent.withAlpha (0.12f));
        g.drawRoundedRectangle (body.expanded (2.0f), 7.0f, 3.0f);
    }
}

void LookAndFeel3D::drawButtonText (Graphics& g, TextButton& b, bool, bool down)
{
    const bool on = b.getToggleState();
    g.setFont (Theme::font (jmin (12.5f, (float) b.getHeight() * 0.52f)));
    g.setColour (on ? Colours::white : Theme::dim.brighter (0.15f));
    g.drawText (b.getButtonText(), b.getLocalBounds().translated (0, down ? 1 : 0), Justification::centred);
}

//==============================================================================
// Knob / Fader / Choice / Toggle
//==============================================================================
Knob::Knob (APVTS& s, const char* id, const String& cap, Colour accent, bool bipolar) : caption (cap)
{
    slider.setSliderStyle (Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setColour (Slider::rotarySliderFillColourId, accent);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setMouseDragSensitivity (240);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    addAndMakeVisible (slider);
    att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    slider.setDoubleClickReturnValue (true, (double) s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (15);
    r.removeFromBottom (16);
    const int sz = jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (sz, sz));
}

void Knob::paint (Graphics& g)
{
    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::dim.brighter (0.2f));
    g.drawText (caption, getLocalBounds().removeFromTop (15), Justification::centred);
    g.setFont (Theme::font (12.0f));
    g.setColour (Theme::text);
    g.drawText (slider.getTextFromValue (slider.getValue()), getLocalBounds().removeFromBottom (16), Justification::centred);
}

Fader::Fader (APVTS& s, const char* id, const String& cap, Colour accent, bool vertical, bool bipolar)
    : caption (cap), isVertical (vertical)
{
    slider.setSliderStyle (vertical ? Slider::LinearVertical : Slider::LinearHorizontal);
    slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    slider.setColour (Slider::trackColourId, accent);
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);
    att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    slider.setDoubleClickReturnValue (true, (double) s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

void Fader::resized()
{
    auto r = getLocalBounds();
    if (isVertical) { r.removeFromTop (16); r.removeFromBottom (16); slider.setBounds (r); }
    else            { r.removeFromTop (14); slider.setBounds (r.reduced (6, 0)); }
}

void Fader::paint (Graphics& g)
{
    const auto val = slider.getTextFromValue (slider.getValue());
    if (isVertical)
    {
        g.setFont (Theme::font (11.0f));
        g.setColour (Theme::text);
        g.drawText (val, getLocalBounds().removeFromTop (16), Justification::centred);
        g.setColour (Theme::dim.brighter (0.2f));
        g.drawText (caption, getLocalBounds().removeFromBottom (16), Justification::centred);
    }
    else
    {
        auto top = getLocalBounds().removeFromTop (14);
        g.setFont (Theme::font (11.0f));
        g.setColour (Theme::dim.brighter (0.2f));
        g.drawText (caption, top.withTrimmedLeft (2), Justification::centredLeft);
        g.setColour (Theme::text);
        g.drawText (val, top.withTrimmedRight (2), Justification::centredRight);
    }
}

ChoiceRow::ChoiceRow (APVTS& s, const char* id, const StringArray& labels, Colour accent, const String& cap) : caption (cap)
{
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new TextButton (labels[i]));
        b->setColour (TextButton::buttonOnColourId, accent);
        b->onClick = [this, i] { att->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    att = std::make_unique<ParameterAttachment> (*s.getParameter (id), [this] (float v)
    {
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == roundToInt (v), dontSendNotification);
    });
    att->sendInitialUpdate();
}

void ChoiceRow::resized()
{
    auto r = getLocalBounds();
    if (caption.isNotEmpty()) r.removeFromTop (15);
    const int w = r.getWidth() / jmax (1, buttons.size());
    for (auto* b : buttons) b->setBounds (r.removeFromLeft (w).reduced (1, 0));
}

void ChoiceRow::paint (Graphics& g)
{
    if (caption.isEmpty()) return;
    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::dim.brighter (0.2f));
    g.drawText (caption, getLocalBounds().removeFromTop (15), Justification::centred);
}

ToggleBtn::ToggleBtn (APVTS& s, const char* id, const String& text, Colour accent)
{
    button.setButtonText (text);
    button.setClickingTogglesState (true);
    button.setColour (TextButton::buttonOnColourId, accent);
    addAndMakeVisible (button);
    att = std::make_unique<APVTS::ButtonAttachment> (s, id, button);
}

void PowerButton::paintButton (Graphics& g, bool highlighted, bool)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const auto c = r.getCentre();
    const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const bool on = getToggleState();

    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c.translated (0, 1.5f)));
    g.setGradientFill (ColourGradient (Colour (0xff5a636e), c.x, c.y - rad, Colour (0xff1a1e23), c.x, c.y + rad, false));
    g.fillEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c));

    if (on)
    {
        g.setColour (accent.withAlpha (0.25f));
        g.fillEllipse (Rectangle<float> (rad * 2.6f, rad * 2.6f).withCentre (c));
    }
    Path icon;
    const float ir = rad * 0.48f;
    icon.addCentredArc (c.x, c.y, ir, ir, 0.0f, 0.6f, MathConstants<float>::twoPi - 0.6f, true);
    icon.startNewSubPath (c.x, c.y - ir * 1.25f);
    icon.lineTo (c.x, c.y - ir * 0.2f);
    g.setColour (on ? accent.brighter (0.3f) : Theme::dim.withAlpha (highlighted ? 0.9f : 0.6f));
    g.strokePath (icon, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
// Meters
//==============================================================================
MeterBar::MeterBar (const String& l, Colour c, float minDb, float maxDb, bool topDown, bool txt)
    : label (l), colour (c), lo (minDb), hi (maxDb), fromTop (topDown), showText (txt) {}

void MeterBar::setValue (float db, const String& t, float secondaryDb)
{
    if (std::abs (db - value) > 0.05f || t != text || std::abs (secondaryDb - value2) > 0.05f)
    {
        value = db; text = t; value2 = secondaryDb;
        repaint();
    }
}

void MeterBar::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (label.isNotEmpty())
    {
        g.setFont (Theme::font (11.0f));
        g.setColour (Theme::dim.brighter (0.2f));
        g.drawText (label, r.removeFromTop (15.0f), Justification::centred);
    }
    if (showText)
    {
        auto tr = r.removeFromBottom (18.0f);
        g.setFont (Theme::font (13.0f));
        g.setColour (colour.brighter (0.2f));
        g.drawText (text, tr, Justification::centred);
    }

    auto bar = r.reduced (horizontal ? 0.0f : 3.0f, 2.0f);
    g.setColour (Theme::well);
    g.fillRoundedRectangle (bar, 3.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.7f), bar.getX(), bar.getY(), Colours::transparentBlack, bar.getX() + 5.0f, bar.getY() + 5.0f, false));
    g.fillRoundedRectangle (bar, 3.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (bar.expanded (1.0f), 4.0f, 1.0f);

    auto inner = bar.reduced (2.0f);
    auto norm = [this] (float db) { return jlimit (0.0f, 1.0f, (db - lo) / (hi - lo)); };

    // LED segments
    const int segs = horizontal ? jmax (4, (int) (inner.getWidth() / 5.0f)) : jmax (4, (int) (inner.getHeight() / 4.0f));
    const float v1 = norm (value);
    for (int i = 0; i < segs; ++i)
    {
        const float t0 = (float) i / (float) segs, t1 = (float) (i + 1) / (float) segs;
        Rectangle<float> seg;
        if (horizontal) seg = Rectangle<float> (inner.getX() + t0 * inner.getWidth(), inner.getY(), inner.getWidth() / (float) segs - 1.0f, inner.getHeight());
        else if (fromTop) seg = Rectangle<float> (inner.getX(), inner.getY() + t0 * inner.getHeight(), inner.getWidth(), inner.getHeight() / (float) segs - 1.0f);
        else seg = Rectangle<float> (inner.getX(), inner.getBottom() - t1 * inner.getHeight(), inner.getWidth(), inner.getHeight() / (float) segs - 1.0f);

        const bool lit = t1 <= v1 + 0.0001f || (t0 < v1);
        Colour cc = colour;
        if (! fromTop && ! horizontal && lo < 0 && hi > -6)   // level meters: warm colours near the top
        {
            const float db = lo + t1 * (hi - lo);
            if (db > -0.5f) cc = Colour (0xffff4d5e); else if (db > -6.0f) cc = Colour (0xffffc94a);
        }
        g.setColour (lit ? cc : cc.withAlpha (0.07f));
        g.fillRect (seg);
    }

    if (value2 > -199.0f && ! horizontal)
    {
        const float y2 = inner.getBottom() - norm (value2) * inner.getHeight();
        g.setColour (Colours::white.withAlpha (0.85f));
        g.fillRect (inner.getX(), y2 - 1.0f, inner.getWidth(), 2.0f);
    }
}

void CorrelationMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::dim.brighter (0.2f));
    g.drawText ("CORRELATION", r.removeFromTop (15.0f), Justification::centred);
    auto labels = r.removeFromBottom (13.0f);
    g.setFont (Theme::font (10.0f, false));
    g.drawText ("-1", labels, Justification::centredLeft);
    g.drawText ("0", labels, Justification::centred);
    g.drawText ("+1", labels, Justification::centredRight);

    auto bar = r.reduced (0.0f, 3.0f);
    g.setColour (Theme::well);
    g.fillRoundedRectangle (bar, 3.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (bar.expanded (1.0f), 4.0f, 1.0f);

    const float cx = bar.getCentreX();
    const float px = bar.getX() + (value + 1.0f) * 0.5f * bar.getWidth();
    const auto col = value < 0.0f ? Colour (0xffff5d73) : Theme::teal;
    g.setColour (col.withAlpha (0.8f));
    g.fillRect (Rectangle<float> (jmin (cx, px), bar.getY() + 2.0f, std::abs (px - cx), bar.getHeight() - 4.0f));
    g.setColour (Colours::white);
    g.fillRect (px - 1.0f, bar.getY(), 2.0f, bar.getHeight());
}

//==============================================================================
// Spectrum analyzer
//==============================================================================
SpectrumAnalyzer::SpectrumAnalyzer (MateoMasteringAudioProcessor& p) : proc (p)
{
    ringOut.assign ((size_t) size, 0.0f);
    ringIn.assign ((size_t) size, 0.0f);
    work.assign ((size_t) size * 2, 0.0f);
    dbOut.assign ((size_t) size / 2, -120.0f);
    dbIn.assign ((size_t) size / 2, -120.0f);
    for (auto& h : history) h.assign ((size_t) size / 2, -140.0f);
}

ColourGradient SpectrumAnalyzer::rainbow (Rectangle<float> r, float alpha, float brightness) const
{
    // colour follows frequency: lows red/orange, mids yellow/green, highs cyan/blue/violet
    ColourGradient grad (Colour (0xffff2d3a).withMultipliedBrightness (brightness).withAlpha (alpha), r.getX(), 0.0f,
                         Colour (0xffb45cff).withMultipliedBrightness (brightness).withAlpha (alpha), r.getRight(), 0.0f, false);
    const std::pair<double, uint32> stops[] = { { 0.10, 0xffff5a1f }, { 0.22, 0xffff9d0a }, { 0.34, 0xffffd60a },
                                                { 0.46, 0xffb6e61e }, { 0.56, 0xff3ddc55 }, { 0.68, 0xff22e3c8 },
                                                { 0.80, 0xff2fa8ff }, { 0.90, 0xff5c6bff } };
    for (auto& st : stops)
        grad.addColour (st.first, Colour (st.second).withMultipliedBrightness (brightness).withAlpha (alpha));
    return grad;
}

void SpectrumAnalyzer::pull (AbstractFifo& f, std::vector<float>& src, std::vector<float>& ring, int& pos, int& fresh)
{
    const int ready = f.getNumReady();
    if (ready <= 0) return;
    int s1, n1, s2, n2;
    f.prepareToRead (ready, s1, n1, s2, n2);
    auto push = [&] (int start, int count)
    {
        for (int i = 0; i < count; ++i) { ring[(size_t) pos] = src[(size_t) (start + i)]; pos = (pos + 1) % size; }
    };
    push (s1, n1); push (s2, n2);
    f.finishedRead (n1 + n2);
    fresh += n1 + n2;
}

void SpectrumAnalyzer::analyse (const std::vector<float>& ring, int pos, std::vector<float>& outDb)
{
    for (int i = 0; i < size; ++i) work[(size_t) i] = ring[(size_t) ((pos + i) % size)];
    std::fill (work.begin() + size, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (work.data());

    const float norm = 4.0f / (float) size;     // hann + one-sided
    for (int b = 1; b < size / 2; ++b)
    {
        const float db = Decibels::gainToDecibels (work[(size_t) b] * norm, -140.0f);
        auto& d = outDb[(size_t) b];
        d = db > d ? d + (db - d) * 0.6f : jmax (db, d - 1.2f);     // fast rise, smooth fall
    }
}

void SpectrumAnalyzer::update()
{
    pull (proc.fifoOut, proc.fifoOutBuf, ringOut, posOut, freshOut);
    pull (proc.fifoIn,  proc.fifoInBuf,  ringIn,  posIn,  freshIn);
    if (freeze) { freshOut = freshIn = 0; return; }
    if (freshOut > 0)
    {
        analyse (ringOut, posOut, dbOut); freshOut = 0;
        if (++histTick >= 3)          // snapshot every ~100 ms
        {
            histTick = 0;
            history[(size_t) histIdx] = dbOut;
            histIdx = (histIdx + 1) % numLayers;
        }
    }
    if (freshIn > 0)  { analyse (ringIn, posIn, dbIn); freshIn = 0; }
    repaint();
}

Path SpectrumAnalyzer::makePath (const std::vector<float>& db, Rectangle<float> r, bool closed) const
{
    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    const float minDb = -90.0f, maxDb = 6.0f;
    Path p;
    bool started = false;
    for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
    {
        const float f0 = 20.0f * std::pow (1000.0f, (x - r.getX()) / r.getWidth());
        const float f1 = 20.0f * std::pow (1000.0f, (x + 2.0f - r.getX()) / r.getWidth());
        const double fb0 = f0 / sr * size, fb1 = f1 / sr * size;
        float m = -140.0f;
        if (fb1 - fb0 < 1.0)
        {
            // fewer than one FFT bin per pixel step: interpolate smoothly between bins (cosine)
            const int i0 = jlimit (1, size / 2 - 2, (int) fb0);
            const float t = (float) jlimit (0.0, 1.0, fb0 - i0);
            const float w = 0.5f - 0.5f * std::cos (t * MathConstants<float>::pi);
            m = db[(size_t) i0] * (1.0f - w) + db[(size_t) i0 + 1] * w;
        }
        else
        {
            const int b0 = jlimit (1, size / 2 - 1, (int) fb0);
            const int b1 = jlimit (b0, size / 2 - 1, (int) fb1);
            for (int b = b0; b <= b1; ++b) m = jmax (m, db[(size_t) b]);
        }
        m += 3.0f * std::log2 (f0 / 1000.0f);                       // +3 dB/oct display tilt
        const float y = jmap (jlimit (minDb, maxDb, m), minDb, maxDb, r.getBottom(), r.getY());
        if (! started) { p.startNewSubPath (x, closed ? r.getBottom() : y); if (closed) p.lineTo (x, y); started = true; }
        else p.lineTo (x, y);
    }
    if (closed) { p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); }
    return p;
}

void SpectrumAnalyzer::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff141b33), r.getX(), r.getY(), Colour (0xff070a14), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), r.getX(), r.getY(), Colours::transparentBlack, r.getX(), r.getY() + 10.0f, false));
    g.fillRoundedRectangle (r, 6.0f);

    auto plot = r.reduced (34.0f, 12.0f).withTrimmedBottom (10.0f);
    const float minDb = -90.0f, maxDb = 6.0f;

    // grid
    g.setFont (Theme::font (10.0f, false));
    for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        const float x = plot.getX() + std::log (f / 20.0f) / std::log (1000.0f) * plot.getWidth();
        g.setColour (Colour (0xff8fa6ff).withAlpha (0.08f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (Theme::dim);
        g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f), (int) x - 20, (int) plot.getBottom() + 2, 40, 12, Justification::centred);
    }
    for (float d = 0.0f; d >= minDb; d -= 12.0f)
    {
        const float y = jmap (d, minDb, maxDb, plot.getBottom(), plot.getY());
        g.setColour (Colour (0xff8fa6ff).withAlpha (d == 0.0f ? 0.16f : 0.06f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (Theme::dim);
        g.drawText (String ((int) d), (int) r.getX() + 2, (int) y - 6, 28, 12, Justification::centredRight);
    }

    // history layers (oldest first): dark, translucent rainbow "trails"
    for (int k = 0; k < numLayers; ++k)
    {
        const auto& h = history[(size_t) ((histIdx + k) % numLayers)];
        const float age = (float) (k + 1) / (float) numLayers;                // 0.1 = oldest, 1.0 = newest
        g.setGradientFill (rainbow (plot, 0.05f + 0.20f * age, 0.35f + 0.25f * age));
        g.fillPath (makePath (h, plot, true));
        g.setColour (Colours::black.withAlpha (0.25f));
        g.strokePath (makePath (h, plot, false), PathStrokeType (0.8f));
    }

    // current output: full rainbow fill
    auto fillPath = makePath (dbOut, plot, true);
    g.setGradientFill (rainbow (plot, 0.92f, 1.0f));
    g.fillPath (fillPath);
    {
        // depth: darken towards the floor
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (fillPath);
        g.setGradientFill (ColourGradient (Colours::transparentBlack, 0.0f, plot.getY() + plot.getHeight() * 0.35f,
                                           Colours::black.withAlpha (0.45f), 0.0f, plot.getBottom(), false));
        g.fillRect (plot);
    }
    g.setGradientFill (rainbow (plot, 1.0f, 1.35f));
    g.strokePath (makePath (dbOut, plot, false), PathStrokeType (1.3f));

    // input: white line
    g.setColour (Colours::white.withAlpha (0.75f));
    g.strokePath (makePath (dbIn, plot, false), PathStrokeType (1.2f));

    // strongest peak read-out
    {
        const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
        int best = -1; float bestDb = -200.0f;
        for (int b = 2; b < size / 2; ++b)
        {
            const float f = (float) (b * sr / size);
            if (f < 20.0f || f > 20000.0f) continue;
            const float d = dbOut[(size_t) b] + 3.0f * std::log2 (f / 1000.0f);
            if (d > bestDb) { bestDb = d; best = b; }
        }
        if (best > 0 && bestDb > minDb + 6.0f)
        {
            const float f = (float) (best * sr / size);
            const float x = plot.getX() + std::log (f / 20.0f) / std::log (1000.0f) * plot.getWidth();
            const float y = jmap (jlimit (minDb, maxDb, bestDb), minDb, maxDb, plot.getBottom(), plot.getY());
            const String txt = (f >= 1000.0f ? String (f / 1000.0f, 2) + " kHz" : String (roundToInt (f)) + " Hz")
                               + "   " + String (dbOut[(size_t) best], 1) + " dB";
            auto box = Rectangle<float> (128.0f, 18.0f).withPosition (jlimit (plot.getX(), plot.getRight() - 128.0f, x + 30.0f), plot.getY() + 14.0f);
            g.setColour (Colours::white.withAlpha (0.6f));
            g.drawLine (x, y, box.getX(), box.getCentreY(), 1.0f);
            g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ x, y }));
            g.setColour (Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (Colours::white.withAlpha (0.85f));
            g.setFont (Theme::font (10.5f));
            g.drawText (txt, box, Justification::centred);
        }
    }

    g.setFont (Theme::font (10.0f));
    g.setColour (Theme::dim);
    g.drawText ("+3 dB/oct", plot.removeFromBottom (14.0f).removeFromRight (80.0f), Justification::centredRight);

    // legend (top right)
    auto lg = Rectangle<float> (r.getRight() - 112.0f, r.getY() + 6.0f, 100.0f, 14.0f);
    g.setColour (Colours::white.withAlpha (0.75f));
    g.fillRect (lg.getX(), lg.getCentreY() - 1.0f, 14.0f, 2.0f);
    g.drawText ("IN", lg.withTrimmedLeft (18.0f), Justification::centredLeft);
    g.setGradientFill (rainbow (Rectangle<float> (lg.getX() + 44.0f, 0, 18.0f, 1), 1.0f, 1.0f));
    g.fillRect (lg.getX() + 44.0f, lg.getCentreY() - 2.0f, 18.0f, 4.0f);
    g.setColour (Colours::white.withAlpha (0.75f));
    g.drawText ("OUT", lg.withTrimmedLeft (66.0f), Justification::centredLeft);
}
