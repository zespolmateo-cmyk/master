#include "PluginEditor.h"

using namespace juce;

static void caption (Graphics& g, Rectangle<int> r, const String& t, Colour c = Theme::dim)
{
    g.setFont (Theme::font (11.0f));
    g.setColour (c);
    g.drawText (t, r, Justification::centred);
}

//==============================================================================
// ModulePanel
//==============================================================================
ModulePanel::ModulePanel (APVTS& s, const String& t, const String& sub, Colour a, const char* onParam, bool reorder)
    : accent (a), title (t), subtitle (sub), power (a), reorderable (reorder)
{
    addAndMakeVisible (power);
    power.setClickingTogglesState (true);
    powerAtt = std::make_unique<APVTS::ButtonAttachment> (s, onParam, power);
    power.onStateChange = [this] { repaint(); };

    if (reorderable)
    {
        for (auto* b : { &left, &right })
        {
            b->setColour (TextButton::buttonOnColourId, accent);
            addAndMakeVisible (*b);
        }
        left.setTooltip ("Move earlier in the chain");
        right.setTooltip ("Move later in the chain");
        left.onClick  = [this] { if (onMove) onMove (-1); };
        right.onClick = [this] { if (onMove) onMove (+1); };
    }
}

void ModulePanel::resized()
{
    power.setBounds (10, 10, 26, 26);
    if (reorderable)
    {
        right.setBounds (getWidth() - 32, 8, 22, 19);
        left.setBounds (getWidth() - 56, 8, 22, 19);
    }
}

void ModulePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    drawPlate (g, r);

    // accent strip
    g.setColour (accent);
    g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 1.0f, r.getWidth() - 20.0f, 2.5f, 1.25f);
    g.setColour (accent.withAlpha (0.15f));
    g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 1.0f, r.getWidth() - 20.0f, 8.0f, 3.0f);

    // title shrinks if needed so it never runs under the reorder arrows
    const int titleW = (reorderable ? getWidth() - 60 : getWidth() - 14) - 42;
    float fh = 15.5f;
    while (fh > 11.0f && GlyphArrangement::getStringWidth (Theme::font (fh), title) > (float) titleW) fh -= 0.5f;
    g.setFont (Theme::font (fh));
    g.setColour (Theme::text);
    g.drawText (title, 42, 9, titleW, 18, Justification::centredLeft);
    g.setFont (Theme::font (10.5f, false));
    g.setColour (accent.withAlpha (0.85f));
    g.drawText (subtitle, 42, 26, getWidth() - 74, 14, Justification::centredLeft);

    if (reorderable && slot > 0)
    {
        auto badge = Rectangle<float> (16.0f, 16.0f).withCentre ({ (float) getWidth() - 21.0f, 37.0f });
        g.setColour (accent.withAlpha (0.2f));
        g.fillEllipse (badge);
        g.setColour (accent);
        g.drawEllipse (badge, 1.0f);
        g.setFont (Theme::font (10.0f));
        g.drawText (String (slot), badge, Justification::centred);
    }

    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawHorizontalLine (46, r.getX() + 8.0f, r.getRight() - 8.0f);
    g.setColour (Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine (47, r.getX() + 8.0f, r.getRight() - 8.0f);
}

void ModulePanel::paintOverChildren (Graphics& g)
{
    if (! power.getToggleState())
    {
        g.setColour (Theme::panelBot.withAlpha (0.6f));
        g.fillRoundedRectangle (content().toFloat().expanded (6.0f), 6.0f);
    }
}

//==============================================================================
// LOW END
//==============================================================================
LowEndPanel::LowEndPanel (APVTS& s)
    : ModulePanel (s, "LOW END", "Low cut / weight / grip", Theme::lowEnd, PID::lowOn, false),
      cut (s, PID::lowCut, "LOW CUT", Theme::lowEnd), weight (s, PID::bassWeight, "BASS", Theme::lowEnd, true),
      grip (s, PID::grip, "GRIP", Theme::lowEnd), harm (s, PID::harm, "HARMONICS", Theme::lowEnd),
      slope (s, PID::lowSlope, { "OFF", "12", "24" }, Theme::lowEnd, "LOW CUT dB/oct"),
      freq (s, PID::bassFreq, { "85", "125", "200" }, Theme::lowEnd, "BASS Hz")
{
    for (Component* c : { (Component*) &cut, (Component*) &weight, (Component*) &grip, (Component*) &harm,
                          (Component*) &slope, (Component*) &freq, (Component*) &grMeter })
        addAndMakeVisible (c);
    grMeter.horizontal = true;
}

void LowEndPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    auto row = r.removeFromTop (126);
    cut.setBounds (row.removeFromLeft (row.getWidth() / 2));
    weight.setBounds (row);
    r.removeFromTop (4);
    slope.setBounds (r.removeFromTop (40).reduced (4, 0));
    r.removeFromTop (6);
    freq.setBounds (r.removeFromTop (40).reduced (4, 0));
    r.removeFromTop (12);
    row = r.removeFromTop (126);
    grip.setBounds (row.removeFromLeft (row.getWidth() / 2));
    harm.setBounds (row);
    r.removeFromTop (12);
    grMeter.setBounds (r.removeFromTop (34));
}

//==============================================================================
// MULTIBAND
//==============================================================================
MultibandPanel::MultibandPanel (APVTS& s)
    : ModulePanel (s, "MULTIBAND", "4-band comp / expand", Theme::multiband, PID::dynOn, true),
      inTrim (s, PID::dynIn, "IN TRIM", Theme::multiband, true), outTrim (s, PID::dynOut, "OUT TRIM", Theme::multiband, true)
{
    const char* ids[] = { PID::dynB0, PID::dynB1, PID::dynB2, PID::dynB3 };
    const char* names[] = { "LOW", "LO MID", "HI MID", "HIGH" };
    for (int i = 0; i < 4; ++i)
    {
        bands[i] = std::make_unique<Fader> (s, ids[i], names[i], Theme::multiband, true, true);
        gr[i] = std::make_unique<MeterBar> ("", Theme::multiband, 0.0f, 12.0f, true, false);
        addAndMakeVisible (*bands[i]);
        addAndMakeVisible (*gr[i]);
    }
    addAndMakeVisible (inTrim);
    addAndMakeVisible (outTrim);
}

void MultibandPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    auto row = r.removeFromTop (92);
    inTrim.setBounds (row.removeFromLeft (row.getWidth() / 2));
    outTrim.setBounds (row);
    r.removeFromTop (10);
    auto fr = r.removeFromTop (252);
    const int w = fr.getWidth() / 4;
    for (int i = 0; i < 4; ++i) bands[i]->setBounds (fr.removeFromLeft (w));
    r.removeFromTop (8);
    auto gr0 = r.removeFromTop (64);
    for (int i = 0; i < 4; ++i) gr[i]->setBounds (gr0.removeFromLeft (w).reduced (9, 0));
}

void MultibandPanel::paint (Graphics& g)
{
    ModulePanel::paint (g);
    auto r = content();
    caption (g, r.withTrimmedTop (92 + 10 + 252 + 8 + 64 + 4).removeFromTop (14), "GR dB   (+ comp / - exp)");
}

//==============================================================================
// COLOUR
//==============================================================================
ColourPanel::ColourPanel (APVTS& s)
    : ModulePanel (s, "COLOUR", "Saturation", Theme::colour, PID::colOn, true),
      mode (s, PID::colMode, { "TUBE", "TAPE", "IRON" }, Theme::colour),
      ips (s, PID::colIps, { "15 IPS", "30 IPS" }, Theme::colour),
      drive (s, PID::colDrive, "COLOUR", Theme::colour), lo (s, PID::colLo, "LO DRIVE", Theme::colour),
      hi (s, PID::colHi, "HI DRIVE", Theme::colour),
      bias (s, PID::colBias, "BIAS", Theme::colour, false, true), mix (s, PID::colMix, "MIX DRY/WET", Theme::colour, false),
      out (s, PID::colOut, "OUT TRIM", Theme::colour, false, true)
{
    for (Component* c : { (Component*) &mode, (Component*) &ips, (Component*) &drive, (Component*) &lo, (Component*) &hi,
                          (Component*) &bias, (Component*) &mix, (Component*) &out })
        addAndMakeVisible (c);
}

void ColourPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    mode.setBounds (r.removeFromTop (26));
    r.removeFromTop (6);
    drive.setBounds (r.removeFromTop (136));
    auto row = r.removeFromTop (100);
    lo.setBounds (row.removeFromLeft (row.getWidth() / 2));
    hi.setBounds (row);
    r.removeFromTop (6);
    bias.setBounds (r.removeFromTop (38));
    r.removeFromTop (6);
    ips.setBounds (r.removeFromTop (24).reduced (14, 0));
    r.removeFromTop (8);
    mix.setBounds (r.removeFromTop (38));
    r.removeFromTop (4);
    out.setBounds (r.removeFromTop (38));
}

//==============================================================================
// MEQ
//==============================================================================
bool MeqCurve::checkChanged()
{
    float h = 0;
    int k = 1;
    for (auto* id : { PID::eqBass, PID::eqBody, PID::eqAir, PID::eqLowHz, PID::eqTilt, PID::eqHighHz, PID::eqBodyQ, PID::eqOn })
        h += apvts.getRawParameterValue (id)->load() * (float) (k++ * 7.31f);
    if (h != lastHash) { lastHash = h; return true; }
    return false;
}

void MeqCurve::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::well);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r.expanded (1.0f), 6.0f, 1.0f);
    auto plot = r.reduced (6.0f, 8.0f);

    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
    for (float f : { 100.0f, 1000.0f, 10000.0f })
        g.drawVerticalLine ((int) (plot.getX() + std::log (f / 20.0f) / std::log (1000.0f) * plot.getWidth()), plot.getY(), plot.getBottom());

    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    mdsp::Biquad b1, b2, b3, t1, t2;
    mdsp::MEQ meq;
    const double sr = 48000.0;
    meq.updateCoefficients (sr, b1, b2, b3, t1, t2, v (PID::eqBass), v (PID::eqBody), v (PID::eqAir), v (PID::eqTilt),
                            v (PID::eqLowHz), v (PID::eqHighHz), (int) v (PID::eqBodyQ));
    const bool on = v (PID::eqOn) > 0.5f;

    Path p;
    for (float x = 0.0f; x <= plot.getWidth(); x += 2.0f)
    {
        const double f = 20.0 * std::pow (1000.0, x / plot.getWidth());
        double db = b1.magnitudeDb (sr, f) + b2.magnitudeDb (sr, f) + b3.magnitudeDb (sr, f) + t1.magnitudeDb (sr, f) + t2.magnitudeDb (sr, f);
        if (! on) db = 0.0;
        const float y = jmap ((float) jlimit (-14.0, 14.0, db), -14.0f, 14.0f, plot.getBottom(), plot.getY());
        if (x == 0.0f) p.startNewSubPath (plot.getX() + x, y); else p.lineTo (plot.getX() + x, y);
    }
    Path fill (p);
    fill.lineTo (plot.getRight(), plot.getCentreY());
    fill.lineTo (plot.getX(), plot.getCentreY());
    fill.closeSubPath();
    g.setColour (Theme::meq.withAlpha (0.15f));
    g.fillPath (fill);
    g.setColour (Theme::meq.withAlpha (0.3f));
    g.strokePath (p, PathStrokeType (5.0f));
    g.setColour (Theme::meq);
    g.strokePath (p, PathStrokeType (1.8f));
}

MeqPanel::MeqPanel (APVTS& s)
    : ModulePanel (s, "MEQ", "Bass / body / air", Theme::meq, PID::eqOn, true),
      curve (s),
      bodyQ (s, PID::eqBodyQ, { "WIDE", "NORM", "NARR" }, Theme::meq, "BODY Q"),
      bass (s, PID::eqBass, "BASS", Theme::meq, true), body (s, PID::eqBody, "BODY", Theme::meq, true),
      air (s, PID::eqAir, "AIR", Theme::meq, true), lowHz (s, PID::eqLowHz, "LOW Hz", Theme::meq),
      tilt (s, PID::eqTilt, "TILT", Theme::meq, true), highHz (s, PID::eqHighHz, "HIGH Hz", Theme::meq)
{
    for (Component* c : { (Component*) &curve, (Component*) &bodyQ, (Component*) &bass, (Component*) &body, (Component*) &air,
                          (Component*) &lowHz, (Component*) &tilt, (Component*) &highHz })
        addAndMakeVisible (c);
}

void MeqPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    bodyQ.setBounds (r.removeFromTop (40));
    r.removeFromTop (8);
    auto row = r.removeFromTop (104);
    const int w = row.getWidth() / 3;
    bass.setBounds (row.removeFromLeft (w)); body.setBounds (row.removeFromLeft (w)); air.setBounds (row);
    r.removeFromTop (8);
    row = r.removeFromTop (104);
    lowHz.setBounds (row.removeFromLeft (w)); tilt.setBounds (row.removeFromLeft (w)); highHz.setBounds (row);
    r.removeFromTop (18);
    curve.setBounds (r.removeFromTop (130));
}

//==============================================================================
// PUNCH
//==============================================================================
PunchPanel::PunchPanel (APVTS& s)
    : ModulePanel (s, "PUNCH", "Parallel impact", Theme::punch, PID::punOn, true),
      amount (s, PID::punAmount, "PUNCH", Theme::punch),
      focus (s, PID::punFocus, "FOCUS", Theme::punch, false, true),
      intensity (s, PID::punInt, "INTENSITY", Theme::punch, false)
{
    for (Component* c : { (Component*) &amount, (Component*) &focus, (Component*) &intensity, (Component*) &impact })
        addAndMakeVisible (c);
    impact.horizontal = true;
}

void PunchPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    r.removeFromTop (6);
    amount.setBounds (r.removeFromTop (196));
    r.removeFromTop (18);
    focus.setBounds (r.removeFromTop (40));
    r.removeFromTop (12);
    intensity.setBounds (r.removeFromTop (40));
    r.removeFromTop (30);
    impact.setBounds (r.removeFromTop (34));
}

//==============================================================================
// DETAIL
//==============================================================================
DetailPanel::DetailPanel (APVTS& s)
    : ModulePanel (s, "DETAIL", "Transient shaper", Theme::detail, PID::detOn, false),
      low (s, PID::detLow, "LOW", Theme::detail, true), mid (s, PID::detMid, "MID", Theme::detail, true),
      high (s, PID::detHigh, "HIGH", Theme::detail, true),
      smLo (s, PID::detSmLo, "SMOOTH LO", Theme::detail), smHi (s, PID::detSmHi, "SMOOTH HI", Theme::detail)
{
    for (Component* c : { (Component*) &low, (Component*) &mid, (Component*) &high, (Component*) &smLo, (Component*) &smHi })
        addAndMakeVisible (c);
}

void DetailPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    auto row = r.removeFromTop (116);
    low.setBounds (row.removeFromLeft (row.getWidth() / 2));
    mid.setBounds (row);
    high.setBounds (r.removeFromTop (116).withSizeKeepingCentre (r.getWidth() / 2, 116));
    r.removeFromTop (34);
    row = r.removeFromTop (116);
    smLo.setBounds (row.removeFromLeft (row.getWidth() / 2));
    smHi.setBounds (row);
}

void DetailPanel::paint (Graphics& g)
{
    ModulePanel::paint (g);
    auto r = content().withTrimmedTop (232).removeFromTop (34);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawHorizontalLine (r.getCentreY(), (float) r.getX() + 4.0f, (float) r.getRight() - 4.0f);
    auto t = r.withSizeKeepingCentre (70, 16);
    g.setColour (Theme::panelBot);
    g.fillRect (t);
    caption (g, t, "SMOOTH", Theme::detail);
}

//==============================================================================
// SPACE
//==============================================================================
SpacePanel::SpacePanel (APVTS& s)
    : ModulePanel (s, "SPACE", "Width & mono bass", Theme::space, PID::spcOn, false),
      width (s, PID::spcWidth, "WIDTH", Theme::space), halo (s, PID::spcHalo, "HALO", Theme::space),
      monoHz (s, PID::spcMonoHz, "BELOW Hz", Theme::space),
      monoBass (s, PID::spcMonoBass, "MONO BASS", Theme::space), monoCheck (s, PID::spcMonoCheck, "MONO CHECK", Theme::space)
{
    for (Component* c : { (Component*) &width, (Component*) &halo, (Component*) &monoHz, (Component*) &monoBass, (Component*) &monoCheck })
        addAndMakeVisible (c);
}

void SpacePanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    auto row = r.removeFromTop (126);
    width.setBounds (row.removeFromLeft (row.getWidth() / 2));
    halo.setBounds (row);
    r.removeFromTop (22);
    monoBass.setBounds (r.removeFromTop (28).reduced (12, 0));
    r.removeFromTop (8);
    monoHz.setBounds (r.removeFromTop (126).withSizeKeepingCentre (90, 126));
    r.removeFromTop (22);
    monoCheck.setBounds (r.removeFromTop (28).reduced (12, 0));
}

//==============================================================================
// CLIPPER & LIMITER
//==============================================================================
ClipperPanel::ClipperPanel (APVTS& s)
    : ModulePanel (s, "CLIPPER", "Soft / hard, 0 dB ceiling", Theme::clipper, PID::clpOn, false),
      drive (s, PID::clpDrive, "PRE DRIVE", Theme::clipper), out (s, PID::clpOut, "OUT TRIM", Theme::clipper, true),
      mode (s, PID::clpMode, { "SOFT", "HARD" }, Theme::clipper), character (s, PID::clpChar, { "CLEAN", "COLOR" }, Theme::clipper)
{
    for (Component* c : { (Component*) &drive, (Component*) &out, (Component*) &mode, (Component*) &character, (Component*) &gr })
        addAndMakeVisible (c);
    gr.horizontal = true;
}

void ClipperPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    auto row = r.removeFromTop (92);
    drive.setBounds (row.removeFromLeft (row.getWidth() / 2));
    out.setBounds (row);
    r.removeFromTop (2);
    row = r.removeFromTop (24);
    mode.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0));
    character.setBounds (row.reduced (2, 0));
    r.removeFromTop (4);
    gr.setBounds (r.removeFromTop (30));
}

LimiterPanel::LimiterPanel (APVTS& s)
    : ModulePanel (s, "LIMITER", "Look-ahead, 3 engines", Theme::limiter, PID::limOn, false),
      gain (s, PID::limGain, "GAIN", Theme::limiter), release (s, PID::limRelease, "RELEASE", Theme::limiter),
      ceiling (s, PID::limCeiling, "CEILING", Theme::limiter),
      algo (s, PID::limAlgo, { "CLEAN", "FAST", "DENSE" }, Theme::limiter),
      tp (s, PID::limTP, "TP", Theme::limiter), link (s, PID::limLink, "L/R LINK", Theme::limiter, false)
{
    for (Component* c : { (Component*) &gain, (Component*) &release, (Component*) &ceiling, (Component*) &algo,
                          (Component*) &tp, (Component*) &link, (Component*) &gr })
        addAndMakeVisible (c);
    gr.horizontal = true;
}

void LimiterPanel::resized()
{
    ModulePanel::resized();
    auto r = content();
    auto row = r.removeFromTop (100);
    const int w = row.getWidth() / 3;
    gain.setBounds (row.removeFromLeft (w)); release.setBounds (row.removeFromLeft (w)); ceiling.setBounds (row);
    r.removeFromTop (6);
    algo.setBounds (r.removeFromTop (26));
    r.removeFromTop (10);
    row = r.removeFromTop (38);
    tp.setBounds (row.removeFromLeft (44).withSizeKeepingCentre (44, 26).translated (0, 6));
    row.removeFromLeft (6);
    link.setBounds (row);
    r.removeFromTop (12);
    gr.setBounds (r.removeFromTop (32));
}

//==============================================================================
// Meters panel
//==============================================================================
MetersPanel::MetersPanel (MateoMasteringAudioProcessor& p)
    : proc (p),
      input (p.apvts, PID::inGain, "INPUT", Theme::teal, true),
      mix (p.apvts, PID::mix, "MASTER MIX", Theme::teal),
      output (p.apvts, PID::outGain, "OUTPUT", Theme::teal, true)
{
    for (Component* c : { (Component*) &lufsM, (Component*) &lufsS, (Component*) &lufsI, (Component*) &grClip, (Component*) &grLim,
                          (Component*) &outL, (Component*) &outR, (Component*) &corr, (Component*) &input, (Component*) &mix,
                          (Component*) &output, (Component*) &resetMeters })
        addAndMakeVisible (c);
    resetMeters.setColour (TextButton::buttonOnColourId, Theme::teal);
    resetMeters.onClick = [this] { proc.resetMetersRequest = true; tpShown = -100.0f; };
}

void MetersPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    r.removeFromTop (24);
    auto knobs = r.removeFromRight (92);
    const int kh = knobs.getHeight() / 3;
    input.setBounds (knobs.removeFromTop (kh));
    mix.setBounds (knobs.removeFromTop (kh));
    output.setBounds (knobs);
    r.removeFromRight (10);

    corr.setBounds (r.removeFromBottom (42));
    r.removeFromBottom (8);

    lufsM.setBounds (r.removeFromLeft (44)); r.removeFromLeft (4);
    lufsS.setBounds (r.removeFromLeft (44)); r.removeFromLeft (4);
    lufsI.setBounds (r.removeFromLeft (44)); r.removeFromLeft (14);
    tpBox = r.removeFromLeft (104);
    resetMeters.setBounds (tpBox.withTrimmedTop (tpBox.getHeight() - 26).reduced (10, 0));
    r.removeFromLeft (14);
    grClip.setBounds (r.removeFromLeft (40)); r.removeFromLeft (4);
    grLim.setBounds (r.removeFromLeft (40)); r.removeFromLeft (14);
    outL.setBounds (r.removeFromLeft (40)); r.removeFromLeft (4);
    outR.setBounds (r.removeFromLeft (40));
}

void MetersPanel::paint (Graphics& g)
{
    drawPlate (g, getLocalBounds().toFloat().reduced (2.0f));
    g.setFont (Theme::font (13.0f));
    g.setColour (Theme::text);
    g.drawText ("LOUDNESS & METERS", 16, 10, 300, 18, Justification::centredLeft);
    g.setFont (Theme::font (10.0f, false));
    g.setColour (Theme::dim);
    g.drawText ("LUFS (EBU R128)", 16, 10, getWidth() - 130, 18, Justification::centredRight);

    // true-peak box
    auto b = tpBox.withTrimmedBottom (34).toFloat();
    g.setColour (Theme::well);
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (b.expanded (1.0f), 7.0f, 1.0f);
    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::dim);
    g.drawFittedText ("TRUE PEAK\nMAX dBTP", b.removeFromTop (40.0f).toNearestInt(), Justification::centred, 2);
    g.setFont (Theme::font (24.0f));
    g.setColour (tpShown > 0.0f ? Theme::clipper : (tpShown > -1.0f ? Colour (0xffffc94a) : Theme::teal));
    g.drawText (tpShown <= -99.0f ? String ("--") : (tpShown > 0 ? "+" : "") + String (tpShown, 1), b.toNearestInt(), Justification::centred);
}

void MetersPanel::update()
{
    auto fmtL = [] (float v) { return v <= -99.0f ? String ("--") : String (v, 1); };
    const float m = proc.loudness.momentary.load(), s = proc.loudness.shortTerm.load(), i = proc.loudness.integrated.load();
    lufsM.setValue (m, fmtL (m));
    lufsS.setValue (s, fmtL (s));
    lufsI.setValue (i, fmtL (i));

    const float tp = proc.truePeakMax.load();
    if (std::abs (tp - tpShown) > 0.05f) { tpShown = tp; repaint (tpBox); }

    shownClip = jmax (proc.clipper.grMeter.load(), shownClip * 0.85f);
    shownLim  = jmax (proc.limiter.grMeter.load(), shownLim * 0.85f);
    grClip.setValue (shownClip, String (shownClip, 1));
    grLim.setValue (shownLim, String (shownLim, 1));

    MeterBar* bars[2] = { &outL, &outR };
    for (int c = 0; c < 2; ++c)
    {
        const float pk = proc.peak[c].exchange (0.0f);
        shownPk[c] = jmax (pk, shownPk[c] * 0.88f);
        const float pkDb = mdsp::gainToDb (shownPk[c]);
        bars[c]->setValue (mdsp::gainToDb (proc.rms[c].load()), pkDb < -99.0f ? String ("--") : String (pkDb, 1), pkDb);
    }
    corr.setValue (proc.correlation.load());
}

//==============================================================================
// Main content
//==============================================================================
MainContent::MainContent (MateoMasteringAudioProcessor& p)
    : proc (p), hub (p), meters (p),
      lowEnd (p.apvts), multiband (p.apvts), colour (p.apvts), meq (p.apvts), punch (p.apvts),
      detail (p.apvts), space (p.apvts), clipper (p.apvts), limiter (p.apvts),
      learnPanel (p), bypass (p.apvts, PID::bypass, "BYPASS", Theme::clipper)
{
    for (Component* c : { (Component*) &hub, (Component*) &meters, (Component*) &lowEnd, (Component*) &multiband, (Component*) &colour,
                          (Component*) &meq, (Component*) &punch, (Component*) &detail, (Component*) &space, (Component*) &clipper,
                          (Component*) &limiter, (Component*) &resetAll, (Component*) &bypass })
        addAndMakeVisible (c);

    for (int m = 0; m < 4; ++m)
        reorderPanel (m)->onMove = [this, m] (int dir) { proc.moveModule (m, dir); };

    resetAll.setColour (TextButton::buttonOnColourId, Theme::teal);
    resetAll.onClick = [this] { proc.resetAllParameters(); };
    hub.onExpandChanged = [this] { resized(); };

    for (auto* b : { &learnBtn, &slotA, &slotB, &copyBtn, &undoBtn, &redoBtn })
    {
        b->setColour (TextButton::buttonOnColourId, Theme::teal);
        addAndMakeVisible (*b);
    }
    learnBtn.setColour (TextButton::buttonOnColourId, Theme::meq);
    learnBtn.setTooltip ("AUTO LEARN: suggest settings from your mix and an optional reference");
    learnBtn.onClick = [this] { learnPanel.setBounds (getLocalBounds()); learnPanel.open(); };
    slotA.onClick = [this] { proc.selectSlot (0); };
    slotB.onClick = [this] { proc.selectSlot (1); };
    copyBtn.onClick = [this] { proc.copyActiveToOther(); };
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    addChildComponent (learnPanel);
    learnPanel.onClose = [this] { repaint(); };

    setSize (W, H);
}

ModulePanel* MainContent::reorderPanel (int m)
{
    switch (m)
    {
        case kMultiband:   return &multiband;
        case kColour: return &colour;
        case kMeq:    return &meq;
        default:      return &punch;
    }
}

void MainContent::resized()
{
    resetAll.setBounds (W - 226, 14, 104, 30);
    learnBtn.setBounds (836, 14, 84, 30);
    slotA.setBounds (934, 14, 32, 30);
    slotB.setBounds (968, 14, 32, 30);
    copyBtn.setBounds (1004, 14, 58, 30);
    undoBtn.setBounds (1074, 14, 62, 30);
    redoBtn.setBounds (1138, 14, 62, 30);
    learnPanel.setBounds (getLocalBounds());
    bypass.setBounds (W - 112, 14, 100, 30);

    meters.setBounds (910, 66, 580, 312);

    int x = 10;
    const int y = 386, h = H - y - 10, gap = 6;
    lowEnd.setBounds (x, y, 166, h); x += 166 + gap;
    for (int i = 0; i < 4; ++i) { slotRect[i] = { x, y, 182, h }; x += 182 + gap; }
    detail.setBounds (x, y, 176, h); x += 176 + gap;
    space.setBounds (x, y, 166, h); x += 166 + gap;
    clipper.setBounds (x, y, W - 10 - x, 214);
    limiter.setBounds (x, y + 214 + gap, W - 10 - x, h - 214 - gap);

    const auto perm = permFromIndex ((int) proc.apvts.getRawParameterValue (PID::order)->load());
    for (int i = 0; i < 4; ++i)
    {
        auto* panel = reorderPanel (perm[(size_t) i]);
        panel->slot = i + 1;
        panel->setBounds (slotRect[i]);
        panel->repaint();
    }
    lastOrder = (int) proc.apvts.getRawParameterValue (PID::order)->load();

    // analyzer hub: normal size or expanded over the whole window
    if (hub.expanded) hub.setBounds (10, 66, W - 20, H - 76);
    else              hub.setBounds (10, 66, 890, 312);
    hub.toFront (false);
    if (learnPanel.isVisible()) learnPanel.toFront (false);
    repaint();
}

void MainContent::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff141a21), 0.0f, 0.0f, Theme::bg, 0.0f, (float) H, false));
    g.fillAll();

    // top bar
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (0, 0, W, 58);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (58, 0.0f, (float) W);

    g.setFont (Theme::font (28.0f));
    g.setColour (Theme::teal);
    g.drawText ("MATEO", 22, 8, 120, 30, Justification::centredLeft);
    g.setFont (Theme::font (11.5f));
    g.setColour (Theme::dim.brighter (0.3f));
    g.drawText ("M A S T E R I N G   P R O C E S O R", 23, 36, 260, 14, Justification::centredLeft);

    // signal flow
    const auto perm = permFromIndex ((int) proc.apvts.getRawParameterValue (PID::order)->load());
    StringArray names { "LOW END" };
    for (auto m : perm) names.add (reorderName (m));
    names.addArray ({ "DETAIL", "SPACE", "CLIPPER", "LIMITER" });
    g.setFont (Theme::font (11.0f));
    g.setColour (Theme::dim);
    g.drawText ("SIGNAL FLOW", 320, 12, 400, 14, Justification::centredLeft);
    g.setColour (Theme::text.withAlpha (0.85f));
    g.drawText (names.joinIntoString ("  >  "), 320, 28, 500, 16, Justification::centredLeft);

    g.setFont (Theme::font (10.0f));
    g.setColour (Theme::teal.withAlpha (0.7f));
    g.drawText ("2x OVERSAMPLING", 420, 12, 120, 14, Justification::centredLeft);

}

void MainContent::tick()
{
    hub.tick();
    meters.update();

    auto decay = [] (float& shown, std::atomic<float>& src) { shown = jmax (src.exchange (0.0f), shown * 0.85f); return shown; };
    lowEnd.grMeter.setValue (decay (shownGr[0], proc.lowEnd.grMeter), {});
    for (int k = 0; k < 4; ++k) multiband.gr[k]->setValue (decay (shownGr[1 + k], proc.multiband.grMeter[k]), {});
    punch.impact.setValue (decay (shownGr[5], proc.punch.grMeter), {});
    clipper.gr.setValue (decay (shownGr[6], proc.clipper.grMeter), {});
    limiter.gr.setValue (decay (shownGr[7], proc.limiter.grMeter), {});

    if (meq.curve.checkChanged()) meq.curve.repaint();

    slotA.setToggleState (proc.activeSlot == 0, dontSendNotification);
    slotB.setToggleState (proc.activeSlot == 1, dontSendNotification);
    copyBtn.setButtonText (proc.activeSlot == 0 ? "A > B" : "B > A");
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
    learnBtn.setToggleState (learnPanel.isVisible(), dontSendNotification);

    if ((int) proc.apvts.getRawParameterValue (PID::order)->load() != lastOrder)
        resized();
}

//==============================================================================
MateoMasteringAudioProcessorEditor::MateoMasteringAudioProcessorEditor (MateoMasteringAudioProcessor& p)
    : AudioProcessorEditor (&p), content (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    setResizable (true, true);
    setResizeLimits (750, 465, 2250, 1395);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) MainContent::W / (double) MainContent::H);
    setSize (1200, 744);
    startTimerHz (30);
}

MateoMasteringAudioProcessorEditor::~MateoMasteringAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MateoMasteringAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) MainContent::W;
    content.setTransform (AffineTransform::scale (s));
    content.setBounds (0, 0, MainContent::W, MainContent::H);
}
