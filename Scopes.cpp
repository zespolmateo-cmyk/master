#include "Scopes.h"

using namespace juce;

namespace
{
    // ---- colour maps ------------------------------------------------------------
    std::vector<Colour> makeLut (std::initializer_list<std::pair<double, uint32>> stops)
    {
        auto it = stops.begin();
        ColourGradient g (Colour (it->second), 0, 0, Colour ((stops.end() - 1)->second), 255, 0, false);
        for (auto& s : stops) g.addColour (s.first, Colour (s.second));
        std::vector<Colour> lut (256);
        for (int i = 0; i < 256; ++i) lut[(size_t) i] = g.getColourAtPosition ((double) i / 255.0);
        return lut;
    }

    const std::vector<Colour>& heatLut()
    {
        static const auto lut = makeLut ({ { 0.0, 0xff05060d }, { 0.18, 0xff15104a }, { 0.38, 0xff5b14a0 }, { 0.55, 0xffc72f6e },
                                           { 0.72, 0xffff7a2f }, { 0.88, 0xffffd35a }, { 1.0, 0xfffff8d8 } });
        return lut;
    }

    const std::vector<Colour>& rainbowLut()
    {
        static const auto lut = makeLut ({ { 0.0, 0xffff2d3a }, { 0.10, 0xffff5a1f }, { 0.22, 0xffff9d0a }, { 0.34, 0xffffd60a },
                                           { 0.46, 0xffb6e61e }, { 0.56, 0xff3ddc55 }, { 0.68, 0xff22e3c8 }, { 0.80, 0xff2fa8ff },
                                           { 0.90, 0xff5c6bff }, { 1.0, 0xffb45cff } });
        return lut;
    }

    float freqToNorm (float f) { return std::log (jmax (20.0f, f) / 20.0f) / std::log (1000.0f); }

    void scopeBackground (Graphics& g, Rectangle<float> r)
    {
        g.setGradientFill (ColourGradient (Colour (0xff141b33), r.getX(), r.getY(), Colour (0xff070a14), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), r.getX(), r.getY(), Colours::transparentBlack, r.getX(), r.getY() + 10.0f, false));
        g.fillRoundedRectangle (r, 6.0f);
    }

    const Colour gridCol = Colour (0xff8fa6ff);

    void drawDensityImage (Image& img, const std::vector<float>& d, int w, int h, const std::vector<Colour>* rowCol, Colour single)
    {
        if (! img.isValid() || img.getWidth() != w || img.getHeight() != h) img = Image (Image::ARGB, w, h, true);
        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            const Colour base = rowCol != nullptr ? (*rowCol)[(size_t) y] : single;
            for (int x = 0; x < w; ++x)
            {
                const float v = d[(size_t) (y * w + x)];
                const float a = 1.0f - std::exp (-2.8f * v);                        // perceptual brightness
                const float hot = jlimit (0.0f, 0.85f, (v - 1.6f) * 0.35f);         // dense areas glow towards white
                bd.setPixelColour (x, y, base.interpolatedWith (Colours::white, hot).withAlpha (a));
            }
        }
    }
}

//==============================================================================
ScopeData::ScopeData (MateoMasteringAudioProcessor& p, bool inputSide) : proc (p), input (inputSide)
{
    l.assign ((size_t) N, 0.0f);
    r.assign ((size_t) N, 0.0f);
}

void ScopeData::pull()
{
    auto& f = input ? proc.fifoStIn : proc.fifoSt;
    auto& srcL = input ? proc.fifoStInL : proc.fifoStL;
    auto& srcR = input ? proc.fifoStInR : proc.fifoStR;
    const int ready = f.getNumReady();
    fresh = 0;
    if (ready <= 0) return;
    int s1, n1, s2, n2;
    f.prepareToRead (ready, s1, n1, s2, n2);
    auto copy = [&] (int start, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            l[(size_t) pos] = srcL[(size_t) (start + i)];
            r[(size_t) pos] = srcR[(size_t) (start + i)];
            pos = (pos + 1) % N;
        }
    };
    copy (s1, n1); copy (s2, n2);
    f.finishedRead (n1 + n2);
    fresh = jmin (N, n1 + n2);
}

FFTBlock::FFTBlock()
{
    work.assign ((size_t) size * 2 + 2, 0.0f);
    mags.assign ((size_t) size / 2, 0.0f);
}

void FFTBlock::load (const ScopeData& d, int which)
{
    for (int i = 0; i < size; ++i)
    {
        const int ago = size - 1 - i;
        work[(size_t) i] = which == 0 ? d.L (ago) : (which == 1 ? d.R (ago) : 0.5f * (d.L (ago) + d.R (ago)));
    }
    std::fill (work.begin() + size, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) size);
}

const std::vector<float>& FFTBlock::magnitudes (const ScopeData& d, int which)
{
    load (d, which);
    fft.performFrequencyOnlyForwardTransform (work.data());
    const float norm = 4.0f / (float) size;
    for (int b = 0; b < size / 2; ++b) mags[(size_t) b] = work[(size_t) b] * norm;
    return mags;
}

const std::vector<float>& FFTBlock::complexSpectrum (const ScopeData& d, int which)
{
    load (d, which);
    fft.performRealOnlyForwardTransform (work.data(), true);
    return work;
}

//==============================================================================
// Waveform oscilloscope
//==============================================================================
void WaveformScope::tick (ScopeData& d)
{
    sr = d.sampleRate();
    // trigger on a rising zero crossing of the mid signal for a stable picture
    int k = W - 1;
    for (int a = W - 1; a < W - 1 + 1500; ++a)
    {
        const float older = d.L (a + 1) + d.R (a + 1), newer = d.L (a) + d.R (a);
        if (older < 0.0f && newer >= 0.0f) { k = a; break; }
    }
    for (int i = 0; i < W; ++i) { wl[(size_t) i] = d.L (k - i); wr[(size_t) i] = d.R (k - i); }
    repaint();
}

void WaveformScope::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    scopeBackground (g, r);
    auto plot = r.reduced (12.0f, 26.0f).withTrimmedTop (4.0f);

    g.setColour (gridCol.withAlpha (0.07f));
    for (int i = 1; i < 8; ++i) g.drawVerticalLine ((int) (plot.getX() + plot.getWidth() * (float) i / 8.0f), plot.getY(), plot.getBottom());
    for (float lv : { -0.5f, 0.5f }) g.drawHorizontalLine ((int) (plot.getCentreY() - lv * plot.getHeight() * 0.5f), plot.getX(), plot.getRight());
    g.setColour (gridCol.withAlpha (0.18f));
    g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());

    auto draw = [&] (const std::vector<float>& s, Colour c)
    {
        Path p;
        const int w = jmax (1, (int) plot.getWidth());
        for (int x = 0; x < w; ++x)
        {
            const int i0 = x * W / w, i1 = jmax (i0 + 1, (x + 1) * W / w);
            float mn = 1e9f, mx = -1e9f;
            for (int i = i0; i < i1 && i < W; ++i) { mn = jmin (mn, s[(size_t) i]); mx = jmax (mx, s[(size_t) i]); }
            const float y1 = plot.getCentreY() - jlimit (-1.0f, 1.0f, mx) * plot.getHeight() * 0.5f;
            const float y2 = plot.getCentreY() - jlimit (-1.0f, 1.0f, mn) * plot.getHeight() * 0.5f;
            if (x == 0) p.startNewSubPath (plot.getX(), y1);
            p.lineTo (plot.getX() + (float) x, y1);
            if (y2 - y1 > 1.0f) p.lineTo (plot.getX() + (float) x, y2);
        }
        g.setColour (c.withAlpha (0.18f));
        g.strokePath (p, PathStrokeType (4.0f));
        g.setColour (c);
        g.strokePath (p, PathStrokeType (1.3f));
    };
    draw (wr, Theme::colour.withAlpha (0.85f));
    draw (wl, Theme::teal);

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::teal);
    g.drawText ("L", (int) r.getRight() - 64, (int) r.getY() + 6, 20, 14, Justification::centred);
    g.setColour (Theme::colour);
    g.drawText ("R", (int) r.getRight() - 44, (int) r.getY() + 6, 20, 14, Justification::centred);
    g.setColour (Theme::dim);
    g.drawText (String (roundToInt (1000.0 * W / sr)) + " ms", plot.toNearestInt().removeFromBottom (14).translated (0, 18), Justification::centredRight);
}

//==============================================================================
// Vectorscope (goniometer)
//==============================================================================
void VectorScope::resized()
{
    dw = jmax (8, getWidth() / 2);
    dh = jmax (8, getHeight() / 2);
    density.assign ((size_t) (dw * dh), 0.0f);
}

void VectorScope::tick (ScopeData& d)
{
    for (auto& v : density) v *= 0.84f;
    const float cx = dw * 0.5f, cy = (dh - 10) * 0.5f;
    const float scale = 0.46f * (float) jmin (dw, dh - 10);
    const int n = jmin (d.fresh, 4096);
    for (int i = 0; i < n; ++i)
    {
        const float l = d.L (i), r = d.R (i);
        const int x = (int) (cx + (r - l) * 0.5f * scale);   // 0 dBFS reaches the outer circle
        const int y = (int) (cy - (l + r) * 0.5f * scale);
        if (x >= 1 && x < dw - 1 && y >= 1 && y < dh - 1)
        {
            float* p = &density[(size_t) (y * dw + x)];
            p[0] += 0.55f; p[-1] += 0.18f; p[1] += 0.18f; p[-dw] += 0.18f; p[dw] += 0.18f;
        }
    }
    corr = d.proc.correlation.load();
    drawDensityImage (img, density, dw, dh, nullptr, Theme::teal);
    repaint();
}

void VectorScope::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    scopeBackground (g, r);
    const float side = jmin (r.getWidth(), r.getHeight() - 20.0f) * 0.92f;
    const auto c = Point<float> (r.getCentreX(), r.getY() + (r.getHeight() - 20.0f) * 0.5f);
    const float rad = side * 0.5f;

    g.setColour (gridCol.withAlpha (0.10f));
    g.drawEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c), 1.0f);
    g.drawEllipse (Rectangle<float> (rad, rad).withCentre (c), 1.0f);
    g.setColour (gridCol.withAlpha (0.16f));
    g.drawLine (c.x, c.y - rad, c.x, c.y + rad, 1.0f);
    g.drawLine (c.x - rad, c.y, c.x + rad, c.y, 1.0f);
    g.setColour (gridCol.withAlpha (0.08f));
    g.drawLine (c.x - rad * 0.707f, c.y - rad * 0.707f, c.x + rad * 0.707f, c.y + rad * 0.707f, 1.0f);
    g.drawLine (c.x + rad * 0.707f, c.y - rad * 0.707f, c.x - rad * 0.707f, c.y + rad * 0.707f, 1.0f);

    if (img.isValid())
    {
        Graphics::ScopedSaveState ss (g);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (img, r.withTrimmedBottom (0.0f).withHeight ((float) dh * 2.0f).withWidth ((float) dw * 2.0f));
    }

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::dim);
    g.drawText ("M", Rectangle<float> (20, 14).withCentre ({ c.x, c.y - rad - 2.0f }), Justification::centred);
    g.drawText ("L", Rectangle<float> (20, 14).withCentre ({ c.x - rad * 0.74f, c.y - rad * 0.74f }), Justification::centred);
    g.drawText ("R", Rectangle<float> (20, 14).withCentre ({ c.x + rad * 0.74f, c.y - rad * 0.74f }), Justification::centred);
    g.drawText ("+S", Rectangle<float> (24, 14).withCentre ({ c.x - rad - 8.0f, c.y }), Justification::centred);
    g.drawText ("-S", Rectangle<float> (24, 14).withCentre ({ c.x + rad + 8.0f, c.y }), Justification::centred);

    // correlation bar
    auto bar = Rectangle<float> (r.getCentreX() - side * 0.45f, r.getBottom() - 16.0f, side * 0.9f, 6.0f);
    g.setColour (Theme::well);
    g.fillRoundedRectangle (bar, 3.0f);
    const float px = bar.getX() + (corr + 1.0f) * 0.5f * bar.getWidth();
    g.setColour ((corr < 0 ? Theme::clipper : Theme::teal).withAlpha (0.85f));
    g.fillRect (Rectangle<float> (jmin (px, bar.getCentreX()), bar.getY(), std::abs (px - bar.getCentreX()), bar.getHeight()));
    g.setColour (Colours::white);
    g.fillRect (px - 1.0f, bar.getY() - 2.0f, 2.0f, bar.getHeight() + 4.0f);
    g.setColour (Theme::dim);
    g.setFont (Theme::font (9.5f, false));
    g.drawText ("-1", bar.withX (bar.getX() - 20.0f).withWidth (16.0f).expanded (0, 4), Justification::centredRight);
    g.drawText ("+1", bar.withX (bar.getRight() + 4.0f).withWidth (16.0f).expanded (0, 4), Justification::centredLeft);
}

//==============================================================================
// Spectrogram (scrolling, time -> right)
//==============================================================================
void Spectrogram::resized()
{
    plot = getLocalBounds().reduced (8).withTrimmedLeft (30).withTrimmedTop (22);
    img = Image (Image::RGB, jmax (8, plot.getWidth()), jmax (8, plot.getHeight()), true);
}

void Spectrogram::tick (ScopeData& d)
{
    if (! img.isValid() || d.fresh <= 0) return;
    const auto& m = fft.magnitudes (d, 2);
    const double sr = d.sampleRate();
    const int w = img.getWidth(), h = img.getHeight();
    const int step = 2;
    img.moveImageSection (0, 0, step, 0, w - step, h);

    const auto& lut = heatLut();
    Image::BitmapData bd (img, Image::BitmapData::readWrite);
    for (int y = 0; y < h; ++y)
    {
        const float norm = 1.0f - (float) y / (float) (h - 1);
        const double f = 20.0 * std::pow (1000.0, norm);
        const double fb = f / sr * FFTBlock::size;
        const int i0 = jlimit (1, FFTBlock::size / 2 - 2, (int) fb);
        const float t = (float) jlimit (0.0, 1.0, fb - i0);
        float mag = m[(size_t) i0] * (1.0f - t) + m[(size_t) i0 + 1] * t;
        // use the max over the covered bins at high frequencies
        const double fbNext = 20.0 * std::pow (1000.0, 1.0f - (float) (y - 1) / (float) (h - 1)) / sr * FFTBlock::size;
        for (int b = i0 + 1; b < jmin ((int) fbNext, FFTBlock::size / 2); ++b) mag = jmax (mag, m[(size_t) b]);
        const float db = Decibels::gainToDecibels (mag, -140.0f) + 3.0f * std::log2 ((float) f / 1000.0f);
        const int idx = jlimit (0, 255, (int) jmap (db, -100.0f, 0.0f, 0.0f, 255.0f));
        for (int x = w - step; x < w; ++x) bd.setPixelColour (x, y, lut[(size_t) idx]);
    }
    repaint();
}

void Spectrogram::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    scopeBackground (g, r);
    g.setOpacity (1.0f);
    if (img.isValid()) g.drawImageAt (img, plot.getX(), plot.getY());

    g.setFont (Theme::font (9.5f, false));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float y = (float) plot.getBottom() - freqToNorm (f) * (float) plot.getHeight();
        g.setColour (Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine ((int) y, (float) plot.getX(), (float) plot.getX() + 6.0f);
        g.setColour (Theme::dim);
        g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f), (int) r.getX() + 4, (int) y - 6, 30, 12, Justification::centredLeft);
    }
    g.setFont (Theme::font (10.0f));
    g.drawText ("time  >", plot.removeFromTop (14).translated (0, -16), Justification::centredRight);
}

//==============================================================================
// Nebula: spatial spectrogram (stereo position vs. frequency, with persistence)
//==============================================================================
void NebulaScope::resized()
{
    plot = getLocalBounds().reduced (8).withTrimmedLeft (30).withTrimmedTop (22).withTrimmedBottom (14);
    dw = jmax (8, plot.getWidth() / 2);
    dh = jmax (8, plot.getHeight() / 2);
    density.assign ((size_t) (dw * dh), 0.0f);
    rowColour.resize ((size_t) dh);
    const auto& lut = rainbowLut();
    for (int y = 0; y < dh; ++y)
        rowColour[(size_t) y] = lut[(size_t) jlimit (0, 255, (int) (255.0f * (1.0f - (float) y / (float) (dh - 1))))];
}

void NebulaScope::tick (ScopeData& d)
{
    for (auto& v : density) v *= 0.86f;
    if (d.fresh > 0)
    {
        const auto& XL = fftL.complexSpectrum (d, 0);
        const auto& XR = fftR.complexSpectrum (d, 1);
        const double sr = d.sampleRate();
        const float norm = 4.0f / (float) FFTBlock::size;
        for (int b = 2; b < FFTBlock::size / 2; ++b)
        {
            const float f = (float) (b * sr / FFTBlock::size);
            if (f < 20.0f || f > 20000.0f) continue;
            const float mL = std::hypot (XL[(size_t) (2 * b)], XL[(size_t) (2 * b + 1)]);
            const float mR = std::hypot (XR[(size_t) (2 * b)], XR[(size_t) (2 * b + 1)]);
            const float sum = mL + mR;
            if (sum < 1.0e-9f) continue;
            const float pan = (mR - mL) / sum;
            const float db = Decibels::gainToDecibels (sum * 0.5f * norm, -140.0f) + 3.0f * std::log2 (f / 1000.0f);
            const float inten = jlimit (0.0f, 1.0f, (db + 90.0f) / 70.0f);
            if (inten <= 0.0f) continue;
            const int x = jlimit (0, dw - 1, (int) ((pan * 0.5f + 0.5f) * (float) (dw - 1)));
            const float fNext = (float) ((b + 1) * sr / FFTBlock::size);
            const int y0 = jlimit (0, dh - 1, (int) ((1.0f - freqToNorm (fNext)) * (float) (dh - 1)));
            const int y1 = jlimit (0, dh - 1, (int) ((1.0f - freqToNorm (f)) * (float) (dh - 1)));
            const float add = inten * 1.6f / (float) (y1 - y0 + 1) + inten * 0.25f;
            for (int y = y0; y <= y1; ++y)
                for (int dx = -3; dx <= 3; ++dx)
                {
                    const int xx = x + dx;
                    if (xx < 0 || xx >= dw) continue;
                    static constexpr float k[] = { 0.08f, 0.25f, 0.6f, 1.0f, 0.6f, 0.25f, 0.08f };
                    density[(size_t) (y * dw + xx)] += add * k[dx + 3];
                }
        }
    }
    drawDensityImage (img, density, dw, dh, &rowColour, Colours::white);
    repaint();
}

void NebulaScope::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    scopeBackground (g, r);

    g.setColour (gridCol.withAlpha (0.07f));
    for (int i = 1; i < 4; ++i) g.drawVerticalLine (plot.getX() + plot.getWidth() * i / 4, (float) plot.getY(), (float) plot.getBottom());
    g.setColour (gridCol.withAlpha (0.18f));
    g.drawVerticalLine (plot.getCentreX(), (float) plot.getY(), (float) plot.getBottom());

    if (img.isValid())
    {
        Graphics::ScopedSaveState ss (g);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (img, plot.toFloat());
    }

    g.setFont (Theme::font (9.5f, false));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float y = (float) plot.getBottom() - freqToNorm (f) * (float) plot.getHeight();
        g.setColour (gridCol.withAlpha (0.06f));
        g.drawHorizontalLine ((int) y, (float) plot.getX(), (float) plot.getRight());
        g.setColour (Theme::dim);
        g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f), (int) r.getX() + 4, (int) y - 6, 30, 12, Justification::centredLeft);
    }
    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::dim);
    auto lab = plot.withY (plot.getBottom() + 1).withHeight (13);
    g.drawText ("L", lab, Justification::centredLeft);
    g.drawText ("C", lab, Justification::centred);
    g.drawText ("R", lab, Justification::centredRight);
}


//==============================================================================
// Stereo field: width per frequency band, coloured by correlation
//==============================================================================
void StereoField::analyse (ScopeData& d, FFTBlock& fl, FFTBlock& fr, float* width, float* corr, float* level)
{
    const auto& XL = fl.complexSpectrum (d, 0);
    const auto& XR = fr.complexSpectrum (d, 1);
    const double sr = d.sampleRate();
    double eM[bands] {}, eS[bands] {}, cLR[bands] {}, eL[bands] {}, eR[bands] {};
    for (int b = 1; b < FFTBlock::size / 2; ++b)
    {
        const float f = (float) (b * sr / FFTBlock::size);
        if (f < 20.0f || f > 20000.0f) continue;
        const int k = jlimit (0, bands - 1, (int) (freqToNorm (f) * bands));
        const double lr = XL[(size_t) (2 * b)], li = XL[(size_t) (2 * b + 1)];
        const double rr = XR[(size_t) (2 * b)], ri = XR[(size_t) (2 * b + 1)];
        const double mr = 0.5 * (lr + rr), mi = 0.5 * (li + ri), sr2 = 0.5 * (lr - rr), si = 0.5 * (li - ri);
        eM[k] += mr * mr + mi * mi;  eS[k] += sr2 * sr2 + si * si;
        cLR[k] += lr * rr + li * ri; eL[k] += lr * lr + li * li; eR[k] += rr * rr + ri * ri;
    }
    const double norm = 4.0 / FFTBlock::size;
    for (int k = 0; k < bands; ++k)
    {
        const double tot = eM[k] + eS[k];
        const float lvl = Decibels::gainToDecibels ((float) (std::sqrt (tot) * norm), -140.0f);
        const float w = tot > 1e-14 ? (float) std::sqrt (eS[k] / tot) : 0.0f;          // 0 = mono, 0.71 = wide, 1 = out of phase
        const float c = (eL[k] * eR[k]) > 1e-20 ? (float) (cLR[k] / std::sqrt (eL[k] * eR[k])) : 1.0f;
        const float gate = jlimit (0.0f, 1.0f, (lvl + 90.0f) / 20.0f);                  // fade out silent bands
        width[k] = width[k] * 0.75f + 0.25f * w * gate;
        corr[k]  = corr[k]  * 0.75f + 0.25f * c;
        level[k] = level[k] * 0.75f + 0.25f * gate;
    }
}

void StereoField::tick (ScopeData& d)
{
    if (d.fresh > 0) analyse (d, oL, oR, wOut, cOut, lvOut);
    if (in.fresh > 0) analyse (in, iL, iR, wIn, cIn, lvIn);
    corrTotal = d.proc.correlation.load();
    monoBass = d.proc.apvts.getRawParameterValue (PID::spcMonoBass)->load() > 0.5f
            && d.proc.apvts.getRawParameterValue (PID::spcOn)->load() > 0.5f;
    monoHz = d.proc.apvts.getRawParameterValue (PID::spcMonoHz)->load();
    repaint();
}

void StereoField::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    scopeBackground (g, r);
    const bool vertical = r.getHeight() * 1.3f > r.getWidth();      // tall pane: frequency upwards; wide pane: frequency to the right

    const bool compact = r.getHeight() < 190.0f;
    auto area = r.reduced (10.0f).withTrimmedTop (compact ? 24.0f : 22.0f);
    auto corrArea = area.removeFromBottom (compact ? 16.0f : 34.0f);
    auto info = compact ? Rectangle<float> (r.getRight() - 170.0f, r.getY() + 6.0f, 160.0f, 14.0f) : area.removeFromBottom (16.0f);
    auto plot = vertical ? area.withTrimmedLeft (30.0f).withTrimmedTop (16.0f) : area.withTrimmedLeft (22.0f).withTrimmedBottom (14.0f);

    // geometry helpers: t = frequency position 0..1, s = spread -1..1
    auto pt = [&] (float t, float sp)
    {
        return vertical ? Point<float> (plot.getCentreX() + sp * plot.getWidth() * 0.5f, plot.getBottom() - t * plot.getHeight())
                        : Point<float> (plot.getX() + t * plot.getWidth(), plot.getCentreY() - sp * plot.getHeight() * 0.5f);
    };

    // grid + labels
    g.setFont (Theme::font (9.5f, false));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float t = freqToNorm (f);
        g.setColour (gridCol.withAlpha (0.06f));
        g.drawLine (Line<float> (pt (t, -1.0f), pt (t, 1.0f)), 1.0f);
        g.setColour (Theme::dim);
        const String txt = f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f);
        if (vertical) g.drawText (txt, (int) r.getX() + 6, (int) pt (t, 0).y - 6, 28, 12, Justification::centredLeft);
        else          g.drawText (txt, (int) pt (t, 0).x - 15, (int) plot.getBottom() + 1, 30, 12, Justification::centred);
    }
    g.setColour (gridCol.withAlpha (0.08f));
    g.drawLine (Line<float> (pt (0, -0.71f), pt (1, -0.71f)), 1.0f);
    g.drawLine (Line<float> (pt (0, 0.71f), pt (1, 0.71f)), 1.0f);

    g.setFont (Theme::font (12.0f));
    if (vertical)
    {
        g.setColour (Theme::multiband); g.drawText ("L", Rectangle<float> (pt (1, -0.9f).x - 10.0f, plot.getY() - 18.0f, 20.0f, 14.0f), Justification::centred);
        g.setColour (Theme::text);      g.drawText ("C", Rectangle<float> (pt (1, 0).x - 10.0f, plot.getY() - 18.0f, 20.0f, 14.0f), Justification::centred);
        g.setColour (Theme::multiband); g.drawText ("R", Rectangle<float> (pt (1, 0.9f).x - 10.0f, plot.getY() - 18.0f, 20.0f, 14.0f), Justification::centred);
    }
    else
    {
        g.setColour (Theme::multiband); g.drawText ("L", (int) r.getX() + 6, (int) pt (0, 0.85f).y - 7, 14, 14, Justification::centred);
        g.setColour (Theme::text);      g.drawText ("C", (int) r.getX() + 6, (int) pt (0, 0).y - 7, 14, 14, Justification::centred);
        g.setColour (Theme::multiband); g.drawText ("R", (int) r.getX() + 6, (int) pt (0, -0.85f).y - 7, 14, 14, Justification::centred);
    }

    // shape builder (smooth, symmetric)
    auto shape = [&] (const float* w, bool closed)
    {
        Path p;
        std::vector<Point<float>> left, right;
        for (int k = 0; k < bands; ++k)
        {
            const float t = ((float) k + 0.5f) / (float) bands;
            const float hw = jlimit (0.004f, 1.0f, w[k] * 1.15f);
            left.push_back (pt (t, -hw));
            right.push_back (pt (t, hw));
        }
        auto addSmooth = [&p] (const std::vector<Point<float>>& pts, bool start)
        {
            if (start) p.startNewSubPath (pts.front()); else p.lineTo (pts.front());
            for (size_t i = 1; i + 1 < pts.size(); ++i)
                p.quadraticTo (pts[i], (pts[i] + pts[i + 1]) * 0.5f);
            p.lineTo (pts.back());
        };
        addSmooth (left, true);
        if (closed)
        {
            std::reverse (right.begin(), right.end());
            addSmooth (right, false);
            p.closeSubPath();
        }
        else
        {
            addSmooth (right, true);
        }
        return p;
    };

    // input (outline)
    g.setColour (Colours::white.withAlpha (0.35f));
    {
        Path in = shape (wIn, false);
        const float dashes[] = { 4.0f, 3.0f };
        Path dashed;
        PathStrokeType (1.0f).createDashedStroke (dashed, in, dashes, 2);
        g.fillPath (dashed);
    }

    // output (filled, coloured per band by correlation: blue = healthy, red = phase problems)
    auto out = shape (wOut, true);
    {
        ColourGradient fill (Theme::multiband, pt (0, 0), Theme::multiband, pt (1, 0), false);
        ColourGradient line = fill;
        for (int k = 0; k < bands; ++k)
        {
            const float t = ((float) k + 0.5f) / (float) bands;
            const float bad = jlimit (0.0f, 1.0f, (0.25f - cOut[k]) / 0.5f) * jlimit (0.0f, 1.0f, lvOut[k] * 2.0f);
            const Colour c = Theme::multiband.interpolatedWith (Theme::clipper, bad);
            fill.addColour (t, c.withAlpha (0.32f));
            line.addColour (t, c.brighter (0.3f));
        }
        g.setGradientFill (fill);
        g.fillPath (out);
        g.setGradientFill (line);
        g.strokePath (out, PathStrokeType (1.6f));
    }

    // centre line
    g.setColour (Theme::multiband.withAlpha (0.8f));
    g.drawLine (Line<float> (pt (0, 0), pt (1, 0)), 1.5f);

    // mono-bass marker
    if (monoBass)
    {
        const float t = freqToNorm (monoHz);
        g.setColour (Theme::space.withAlpha (0.12f));
        if (vertical) g.fillRect (Rectangle<float> (plot.getX(), pt (t, 0).y, plot.getWidth(), plot.getBottom() - pt (t, 0).y));
        else          g.fillRect (Rectangle<float> (plot.getX(), plot.getY(), pt (t, 0).x - plot.getX(), plot.getHeight()));
        g.setColour (Theme::space.withAlpha (0.7f));
        g.drawLine (Line<float> (pt (t, -1.0f), pt (t, 1.0f)), 1.0f);
    }

    // info row
    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::dim);
    if (! compact) g.drawText ("IN - - -  /  OUT", info, Justification::centredLeft);
    g.setColour (monoBass ? Theme::space : Theme::dim.withAlpha (0.5f));
    g.drawText (monoBass ? "MONO < " + String (roundToInt (monoHz)) + " Hz" : "MONO BASS OFF", info, Justification::centredRight);

    // correlation
    auto box = corrArea.reduced (0.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (box, 5.0f, 1.0f);
    g.setFont (Theme::font (9.5f));
    g.setColour (Theme::dim.brighter (0.2f));
    if (! compact) g.drawText ("CORRELATION", box.removeFromTop (13.0f), Justification::centred);
    else           g.drawText ("CORR", box.removeFromLeft (40.0f), Justification::centred);
    auto bar = (compact ? box.reduced (26.0f, 0.0f).withSizeKeepingCentre (box.getWidth() - 60.0f, 5.0f)
                        : box.reduced (26.0f, 4.0f).withHeight (5.0f));
    g.setColour (Colour (0xff3a404a));
    g.fillRoundedRectangle (bar, 2.5f);
    const float px = bar.getX() + (corrTotal + 1.0f) * 0.5f * bar.getWidth();
    g.setColour (corrTotal < 0 ? Theme::clipper : Theme::teal);
    g.fillRoundedRectangle (Rectangle<float> (jmin (px, bar.getCentreX()), bar.getY(), std::abs (px - bar.getCentreX()), bar.getHeight()), 2.5f);
    g.setColour (Colours::white);
    g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre ({ px, bar.getCentreY() }));
    g.setColour (Colours::white.withAlpha (0.6f));
    g.fillRect (bar.getCentreX() - 0.5f, bar.getY() - 3.0f, 1.0f, bar.getHeight() + 6.0f);
    g.setFont (Theme::font (9.0f, false));
    g.setColour (Theme::dim);
    g.drawText ("-1", Rectangle<float> (bar.getX() - 24.0f, bar.getY() - 5.0f, 20.0f, 14.0f), Justification::centredRight);
    g.drawText ("+1", Rectangle<float> (bar.getRight() + 4.0f, bar.getY() - 5.0f, 20.0f, 14.0f), Justification::centredLeft);
    if (! compact) g.drawText (String (corrTotal, 2), Rectangle<float> (bar.getCentreX() - 20.0f, bar.getBottom() + 1.0f, 40.0f, 10.0f), Justification::centred);
}

//==============================================================================
// Levels: peak / RMS / true peak per channel + loudness tiles
//==============================================================================
LevelsView::LevelsView (MateoMasteringAudioProcessor& p) : proc (p)
{
    reset.setColour (TextButton::buttonOnColourId, Theme::teal);
    reset.onClick = [this]
    {
        proc.resetMetersRequest = true;
        for (int c = 0; c < 2; ++c) { pkHold[c] = tpHold[c] = -100.0f; }
    };
    addAndMakeVisible (reset);
}

void LevelsView::resized()
{
    reset.setBounds (getWidth() - 74, 4, 66, 20);
}

void LevelsView::tick (ScopeData&)
{
    for (int c = 0; c < 2; ++c)
    {
        const float p = proc.levelPeak[c].exchange (0.0f), t = proc.levelTp[c].exchange (0.0f);
        pk[c] = jmax (p, pk[c] * 0.88f);
        tp[c] = jmax (t, tp[c] * 0.88f);
        rms[c] = proc.rms[c].load();
        pkHold[c] = jmax (pkHold[c], mdsp::gainToDb (p));
        tpHold[c] = jmax (tpHold[c], mdsp::gainToDb (t));
    }
    repaint();
}

void LevelsView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    scopeBackground (g, r);
    auto area = r.reduced (12.0f).withTrimmedTop (18.0f);
    const bool wide = area.getWidth() > 520.0f;
    auto bars = wide ? area.removeFromLeft (area.getWidth() * 0.55f) : area.removeFromTop (area.getHeight() * 0.55f);
    auto tiles = area.reduced (wide ? 10.0f : 0.0f, wide ? 0.0f : 6.0f);

    // ---- bars ----
    struct Row { const char* name; float db; float hold; Colour c; };
    const Row rows[] = {
        { "PEAK L", mdsp::gainToDb (pk[0]), pkHold[0], Theme::teal },   { "PEAK R", mdsp::gainToDb (pk[1]), pkHold[1], Theme::teal },
        { "RMS L",  mdsp::gainToDb (rms[0]), -200.0f, Theme::multiband }, { "RMS R",  mdsp::gainToDb (rms[1]), -200.0f, Theme::multiband },
        { "TP L",   mdsp::gainToDb (tp[0]), tpHold[0], Theme::limiter }, { "TP R",   mdsp::gainToDb (tp[1]), tpHold[1], Theme::limiter } };
    const float rowH = bars.getHeight() / 6.0f;
    const float minDb = -60.0f, maxDb = 3.0f;
    for (auto& row : rows)
    {
        auto rr = bars.removeFromTop (rowH).reduced (0.0f, jmax (1.0f, rowH * 0.18f));
        auto label = rr.removeFromLeft (52.0f);
        auto value = rr.removeFromRight (wide ? 96.0f : 80.0f);
        g.setFont (Theme::font (jlimit (9.0f, 12.0f, rowH * 0.45f)));
        g.setColour (Theme::dim.brighter (0.2f));
        g.drawText (row.name, label, Justification::centredLeft);

        g.setColour (Theme::well);
        g.fillRoundedRectangle (rr, 3.0f);
        const float n = jlimit (0.0f, 1.0f, (row.db - minDb) / (maxDb - minDb));
        auto lit = rr.withWidth (rr.getWidth() * n);
        ColourGradient grad (row.c.withAlpha (0.55f), rr.getX(), 0.0f, row.c, rr.getRight(), 0.0f, false);
        grad.addColour ((double) ((-6.0f - minDb) / (maxDb - minDb)), row.c);
        grad.addColour ((double) ((-1.0f - minDb) / (maxDb - minDb)), Colour (0xffffc94a));
        grad.addColour ((double) ((0.0f - minDb) / (maxDb - minDb)), Colour (0xffff4d5e));
        g.setGradientFill (grad);
        g.fillRoundedRectangle (lit, 3.0f);
        if (row.hold > -199.0f)
        {
            const float hx = rr.getX() + rr.getWidth() * jlimit (0.0f, 1.0f, (row.hold - minDb) / (maxDb - minDb));
            g.setColour (Colours::white.withAlpha (0.9f));
            g.fillRect (hx - 1.0f, rr.getY(), 2.0f, rr.getHeight());
        }
        // 0 dB mark
        const float zx = rr.getX() + rr.getWidth() * ((0.0f - minDb) / (maxDb - minDb));
        g.setColour (Colours::white.withAlpha (0.25f));
        g.drawVerticalLine ((int) zx, rr.getY() - 2.0f, rr.getBottom() + 2.0f);

        g.setFont (Theme::font (jlimit (9.0f, 12.5f, rowH * 0.48f)));
        g.setColour (Theme::text);
        auto fmt = [] (float v) { return v <= -99.0f ? String ("--") : String (v, 1); };
        g.drawText (row.hold > -199.0f ? fmt (row.db) + "  (" + fmt (row.hold) + ")" : fmt (row.db), value, Justification::centredRight);
    }

    // ---- loudness tiles ----
    const float I = proc.loudness.integrated.load(), S = proc.loudness.shortTerm.load(), M = proc.loudness.momentary.load();
    const float tpMax = proc.truePeakMax.load();
    const float crest = mdsp::gainToDb (jmax (pk[0], pk[1])) - mdsp::gainToDb (jmax (rms[0], rms[1]));
    auto f1 = [] (float v) { return v <= -99.0f ? String ("--") : String (v, 1); };
    struct Tile { const char* name; String val; const char* unit; Colour c; };
    const Tile t[] = {
        { "MOMENTARY", f1 (M), "LUFS", Theme::teal },  { "SHORT-TERM", f1 (S), "LUFS", Theme::teal },
        { "INTEGRATED", f1 (I), "LUFS", Theme::multiband },
        { "LOUDNESS RANGE", String (proc.loudness.lra.load(), 1), "LU", Theme::space },
        { "TRUE PEAK MAX", f1 (tpMax), "dBTP", tpMax > -1.0f ? Theme::clipper : Theme::limiter },
        { "PLR", (I > -99.0f && tpMax > -99.0f) ? String (tpMax - I, 1) : String ("--"), "LU", Theme::meq },
        { "CREST", (crest > 0 && crest < 60) ? String (crest, 1) : String ("--"), "dB", Theme::colour } };
    const int cols = tiles.getWidth() > 360.0f ? 3 : 2;
    const int rowsN = (7 + cols - 1) / cols;
    const float tw = tiles.getWidth() / (float) cols, th = tiles.getHeight() / (float) rowsN;
    for (int i = 0; i < 7; ++i)
    {
        auto tr = Rectangle<float> (tiles.getX() + (float) (i % cols) * tw, tiles.getY() + (float) (i / cols) * th, tw, th).reduced (3.0f);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (tr, 5.0f);
        g.setColour (t[i].c.withAlpha (0.35f));
        g.drawRoundedRectangle (tr, 5.0f, 1.0f);
        auto top = tr.removeFromTop (jmin (16.0f, tr.getHeight() * 0.3f));
        g.setFont (Theme::font (jlimit (8.0f, 10.5f, th * 0.18f)));
        g.setColour (Theme::dim.brighter (0.2f));
        g.drawText (t[i].name, top, Justification::centred);
        g.setFont (Theme::font (jlimit (11.0f, 24.0f, th * 0.42f)));
        g.setColour (t[i].c);
        g.drawText (t[i].val, tr.removeFromTop (tr.getHeight() * 0.68f), Justification::centred);
        g.setFont (Theme::font (jlimit (8.0f, 10.0f, th * 0.16f), false));
        g.setColour (Theme::dim);
        g.drawText (t[i].unit, tr, Justification::centredTop);
    }
}

//==============================================================================
// Analyzer hub
//==============================================================================
static const char* viewNames[] = { "RTA SPECTRUM", "SPECTROGRAM", "NEBULA (SPATIAL)", "WAVEFORM", "VECTORSCOPE", "LEVELS & LOUDNESS", "STEREO FIELD" };

AnalyzerHub::AnalyzerHub (MateoMasteringAudioProcessor& p) : proc (p), data (p), dataIn (p, true), rta (p), levels (p), stereo (dataIn)
{
    for (int v = 0; v < numViews; ++v) addChildComponent (view (v));

    auto& st = proc.apvts.state;
    layout = jlimit (1, 4, (int) st.getProperty ("anLayout", 3));
    for (int i = 0; i < 4; ++i) paneView[i] = jlimit (0, numViews - 1, (int) st.getProperty ("anView" + String (i), paneView[i]));
    expanded = (bool) st.getProperty ("anExpanded", false);

    for (int i = 1; i <= 4; ++i)
    {
        auto* b = layoutButtons.add (new TextButton (String (i)));
        b->setColour (TextButton::buttonOnColourId, Theme::teal);
        b->setTooltip (i == 1 ? "1 view" : String (i) + " views");
        b->onClick = [this, i] { setLayout (i); };
        addAndMakeVisible (b);
    }
    for (auto* b : { &expandBtn, &freezeBtn })
    {
        b->setClickingTogglesState (true);
        b->setColour (TextButton::buttonOnColourId, Theme::teal);
        addAndMakeVisible (*b);
    }
    expandBtn.setToggleState (expanded, dontSendNotification);
    expandBtn.setButtonText (expanded ? "COLLAPSE" : "EXPAND");
    expandBtn.onClick = [this]
    {
        expanded = expandBtn.getToggleState();
        expandBtn.setButtonText (expanded ? "COLLAPSE" : "EXPAND");
        save();
        if (onExpandChanged) onExpandChanged();
    };
    freezeBtn.onClick = [this] { frozen = freezeBtn.getToggleState(); rta.freeze = frozen; };

    for (int i = 0; i < 4; ++i)
    {
        auto& c = selectors[i];
        for (int v = 0; v < numViews; ++v) c.addItem (viewNames[v], v + 1);
        c.setSelectedId (paneView[i] + 1, dontSendNotification);
        c.onChange = [this, i] { setPaneView (i, selectors[i].getSelectedId() - 1); };
        addChildComponent (c);
    }
    setLayout (layout);
}

Component* AnalyzerHub::view (int v)
{
    switch (v)
    {
        case vRTA:         return &rta;
        case vSpectrogram: return &spectrogram;
        case vNebula:      return &nebula;
        case vWave:        return &wave;
        case vVector:      return &vector;
        case vStereo:      return &stereo;
        default:           return &levels;
    }
}

void AnalyzerHub::setLayout (int panes)
{
    layout = jlimit (1, 4, panes);
    for (int i = 0; i < 4; ++i) layoutButtons[i]->setToggleState (i + 1 == layout, dontSendNotification);
    save();
    resized();
}

void AnalyzerHub::setPaneView (int pane, int v)
{
    if (v < 0 || v >= numViews) return;
    // each view exists once: if another visible pane already shows it, swap
    for (int i = 0; i < layout; ++i)
        if (i != pane && paneView[i] == v)
        {
            paneView[i] = paneView[pane];
            selectors[i].setSelectedId (paneView[i] + 1, dontSendNotification);
        }
    paneView[pane] = v;
    save();
    resized();
}

void AnalyzerHub::save()
{
    auto& st = proc.apvts.state;
    st.setProperty ("anLayout", layout, nullptr);
    st.setProperty ("anExpanded", expanded, nullptr);
    for (int i = 0; i < 4; ++i) st.setProperty ("anView" + String (i), paneView[i], nullptr);
}

void AnalyzerHub::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (26);
    expandBtn.setBounds (bar.removeFromRight (92));
    bar.removeFromRight (6);
    freezeBtn.setBounds (bar.removeFromRight (78));
    bar.removeFromRight (16);
    for (int i = 3; i >= 0; --i) { layoutButtons[i]->setBounds (bar.removeFromRight (28)); bar.removeFromRight (3); }
    r.removeFromTop (6);

    // pane rectangles for the chosen layout
    Rectangle<int> panes[4];
    const int gap = 6;
    switch (layout)
    {
        case 1: panes[0] = r; break;
        case 2: { auto a = r; panes[0] = a.removeFromLeft ((a.getWidth() - gap) / 2); a.removeFromLeft (gap); panes[1] = a; break; }
        case 3:
        {
            auto a = r;
            panes[0] = a.removeFromLeft ((int) (a.getWidth() * 0.58f)); a.removeFromLeft (gap);
            panes[1] = a.removeFromTop ((a.getHeight() - gap) / 2); a.removeFromTop (gap); panes[2] = a;
            break;
        }
        default:
        {
            auto a = r;
            auto top = a.removeFromTop ((a.getHeight() - gap) / 2); a.removeFromTop (gap);
            panes[0] = top.removeFromLeft ((top.getWidth() - gap) / 2); top.removeFromLeft (gap); panes[1] = top;
            panes[2] = a.removeFromLeft ((a.getWidth() - gap) / 2); a.removeFromLeft (gap); panes[3] = a;
            break;
        }
    }

    // make sure the visible panes show distinct views
    for (int i = 0; i < layout; ++i)
        for (int j = 0; j < i; ++j)
            if (paneView[i] == paneView[j])
                for (int v = 0; v < numViews; ++v)
                {
                    bool used = false;
                    for (int k = 0; k < layout; ++k) if (k != i && paneView[k] == v) used = true;
                    if (! used) { paneView[i] = v; selectors[i].setSelectedId (v + 1, dontSendNotification); break; }
                }

    for (int v = 0; v < numViews; ++v) view (v)->setVisible (false);
    for (int i = 0; i < 4; ++i)
    {
        const bool on = i < layout;
        selectors[i].setVisible (on);
        if (! on) continue;
        auto* comp = view (paneView[i]);
        comp->setBounds (panes[i]);
        comp->setVisible (true);
        selectors[i].setBounds (panes[i].getX() + 6, panes[i].getY() + 4, jmin (150, panes[i].getWidth() - 12), 20);
        selectors[i].toFront (false);
    }
    repaint();
}

void AnalyzerHub::paint (Graphics& g)
{
    drawPlate (g, getLocalBounds().toFloat().reduced (1.0f));
    g.setFont (Theme::font (13.0f));
    g.setColour (Theme::text);
    g.drawText ("ANALYZER", 22, 14, 120, 18, Justification::centredLeft);
    g.setFont (Theme::font (10.5f, false));
    g.setColour (Theme::dim);
    g.drawText ("LAYOUT", layoutButtons[0]->getX() - 56, 14, 50, 18, Justification::centredRight);
}

void AnalyzerHub::tick()
{
    data.pull();
    dataIn.pull();
    if (frozen) { rta.update(); return; }
    rta.update();
    ScopeView* views[] = { &spectrogram, &nebula, &wave, &vector, &levels, &stereo };
    for (auto* v : views)
        if (v->isVisible()) v->tick (data);
}
