#include "Learn.h"

using namespace juce;

namespace learn
{
//==============================================================================
// Analysis
//==============================================================================
Features analyse (const AudioBuffer<float>& b, double sr, const std::atomic<bool>* cancel)
{
    Features f;
    const int n = b.getNumSamples();
    constexpr int order = 12, N = 1 << order, hop = N / 2;
    if (n < jmax (N, (int) sr) || b.getNumChannels() == 0) return f;

    const float* L = b.getReadPointer (0);
    const float* R = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    f.seconds = n / sr;

    // ---- long-term spectrum + mid/side energy ---------------------------------------
    dsp::FFT fft (order);
    dsp::WindowingFunction<float> win ((size_t) N, dsp::WindowingFunction<float>::hann);
    std::vector<float> wl ((size_t) N * 2), wr ((size_t) N * 2);
    std::vector<double> pM ((size_t) N / 2, 0.0), pS ((size_t) N / 2, 0.0);
    int frames = 0;
    for (int start = 0; start + N <= n; start += hop)
    {
        if (cancel != nullptr && cancel->load()) return f;
        std::fill (wl.begin(), wl.end(), 0.0f);
        std::fill (wr.begin(), wr.end(), 0.0f);
        std::copy (L + start, L + start + N, wl.begin());
        std::copy (R + start, R + start + N, wr.begin());
        win.multiplyWithWindowingTable (wl.data(), (size_t) N);
        win.multiplyWithWindowingTable (wr.data(), (size_t) N);
        fft.performRealOnlyForwardTransform (wl.data(), true);
        fft.performRealOnlyForwardTransform (wr.data(), true);
        for (int k = 1; k < N / 2; ++k)
        {
            const double lr = wl[(size_t) (2 * k)], li = wl[(size_t) (2 * k + 1)], rr = wr[(size_t) (2 * k)], ri = wr[(size_t) (2 * k + 1)];
            const double mr = 0.5 * (lr + rr), mi = 0.5 * (li + ri), sr2 = 0.5 * (lr - rr), si = 0.5 * (li - ri);
            pM[(size_t) k] += mr * mr + mi * mi;
            pS[(size_t) k] += sr2 * sr2 + si * si;
        }
        ++frames;
    }
    if (frames == 0) return f;

    auto binOf = [&] (double hz) { return jlimit (1, N / 2 - 1, (int) std::round (hz / sr * N)); };
    for (int k = 0; k < numBands; ++k)
    {
        const double c = bandCentre (k);
        const int b0 = binOf (c * std::pow (2.0, -1.0 / 6.0)), b1 = jmax (b0, binOf (c * std::pow (2.0, 1.0 / 6.0)));
        double e = 0;
        for (int i = b0; i <= b1; ++i) e += pM[(size_t) i] + pS[(size_t) i];
        f.ltas[(size_t) k] = (float) (10.0 * std::log10 (e / (double) (b1 - b0 + 1) / frames + 1e-20));
    }
    auto ratio = [&] (double lo, double hi)
    {
        double m = 0, s = 0;
        for (int i = binOf (lo); i <= binOf (hi); ++i) { m += pM[(size_t) i]; s += pS[(size_t) i]; }
        return m > 1e-20 ? (float) (s / m) : 0.0f;
    };
    f.sideLow = ratio (30.0, 150.0);
    f.sideMid = ratio (150.0, 8000.0);
    f.sideHigh = ratio (6000.0, 16000.0);

    // ---- loudness + true peak --------------------------------------------------------
    mdsp::Loudness loud;
    loud.prepare (sr);
    const int chunk = (int) (sr * 0.1);
    for (int i = 0; i < n; i += chunk)
    {
        if (cancel != nullptr && cancel->load()) return f;
        loud.process (L + i, R + i, jmin (chunk, n - i));
        if (i > sr * 3.0) f.shortMax = jmax (f.shortMax, loud.shortTerm.load());
    }
    f.integrated = loud.integrated.load();

    mdsp::TruePeakDetector tpd;
    float tp = 0.0f, dummy = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        tp = jmax (tp, tpd.push (0, L[i], dummy, true));
        tp = jmax (tp, tpd.push (1, R[i], dummy, true));
        tpd.advance();
    }
    f.truePeak = mdsp::gainToDb (tp);
    f.plr = f.integrated > -70.0f ? f.truePeak - f.integrated : 0.0f;

    // ---- crest factor per band (95th percentile of 10 ms peaks vs. RMS) ----------------
    mdsp::LR4 x1, x2, x3;
    x1.set (sr, 120.0); x2.set (sr, 1000.0); x3.set (sr, 5000.0);
    const int blk = jmax (1, (int) (sr * 0.01));
    std::vector<float> peaks[4];
    double sumSq[4] {};
    float blockPeak[4] {};
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        float lo, hi, bnd[4];
        x2.split (0, m, lo, hi);
        x1.split (0, lo, bnd[0], bnd[1]);
        x3.split (0, hi, bnd[2], bnd[3]);
        for (int k = 0; k < 4; ++k)
        {
            sumSq[k] += (double) bnd[k] * bnd[k];
            blockPeak[k] = jmax (blockPeak[k], std::abs (bnd[k]));
        }
        if ((i + 1) % blk == 0)
            for (int k = 0; k < 4; ++k) { peaks[k].push_back (blockPeak[k]); blockPeak[k] = 0.0f; }
    }
    for (int k = 0; k < 4; ++k)
    {
        auto& v = peaks[k];
        if (v.empty()) continue;
        const size_t idx = (size_t) (v.size() * 0.95);
        std::nth_element (v.begin(), v.begin() + (long) jmin (idx, v.size() - 1), v.end());
        const float p95 = v[jmin (idx, v.size() - 1)];
        const float rms = (float) std::sqrt (sumSq[k] / n);
        f.crest[(size_t) k] = rms > 1e-7f ? mdsp::gainToDb (p95) - mdsp::gainToDb (rms) : 0.0f;
    }

    f.valid = f.integrated > -70.0f;
    return f;
}

Range<int> loudestRegion (const AudioBuffer<float>& b, double sr, double seconds)
{
    const int n = b.getNumSamples();
    const int W = jmin (n, (int) (seconds * sr));
    if (n <= W || W <= 0) return { 0, n };
    const int blk = jmax (1, (int) (sr * 0.25));
    const int numBlk = n / blk;
    std::vector<double> e ((size_t) numBlk, 0.0);
    const float* L = b.getReadPointer (0);
    const float* R = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    for (int i = 0; i < numBlk * blk; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        e[(size_t) (i / blk)] += (double) m * m;
    }
    const int wb = jmax (1, W / blk);
    double sum = 0, best = -1;
    int bestStart = 0;
    for (int i = 0; i < numBlk; ++i)
    {
        sum += e[(size_t) i];
        if (i >= wb) sum -= e[(size_t) (i - wb)];
        if (i >= wb - 1 && sum > best) { best = sum; bestStart = (i - wb + 1) * blk; }
    }
    bestStart = jlimit (0, n - W, bestStart);
    return { bestStart, bestStart + W };
}

AudioBuffer<float> slice (const AudioBuffer<float>& b, Range<int> r)
{
    r = r.getIntersectionWith ({ 0, b.getNumSamples() });
    AudioBuffer<float> out (2, jmax (0, r.getLength()));
    for (int c = 0; c < 2; ++c)
        out.copyFrom (c, 0, b, jmin (c, b.getNumChannels() - 1), r.getStart(), r.getLength());
    return out;
}

AudioBuffer<float> loadAudioFile (const File& file, double targetSr, String& error)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr) { error = "Unsupported or unreadable file (use WAV or AIFF)."; return {}; }

    const int maxLen = (int) std::min ((int64) reader->lengthInSamples, (int64) (reader->sampleRate * 600.0));
    if (maxLen < (int) reader->sampleRate) { error = "File is shorter than 1 second."; return {}; }

    AudioBuffer<float> raw ((int) jmax (1u, jmin (2u, reader->numChannels)), maxLen);
    reader->read (&raw, 0, maxLen, 0, true, true);

    AudioBuffer<float> st (2, maxLen);
    st.copyFrom (0, 0, raw, 0, 0, maxLen);
    st.copyFrom (1, 0, raw, raw.getNumChannels() > 1 ? 1 : 0, 0, maxLen);

    if (std::abs (reader->sampleRate - targetSr) < 0.5) return st;

    const double ratio = reader->sampleRate / targetSr;
    const int outLen = (int) (maxLen / ratio) - 4;
    AudioBuffer<float> out (2, jmax (1, outLen));
    for (int c = 0; c < 2; ++c)
    {
        LagrangeInterpolator interp;
        interp.process (ratio, st.getReadPointer (c), out.getWritePointer (c), outLen);
    }
    return out;
}

//==============================================================================
// Proposal
//==============================================================================
float getParam (const ValueTree& state, const String& id)
{
    for (auto c : state)
        if (c.hasType ("PARAM") && c.getProperty ("id").toString() == id)
            return (float) c.getProperty ("value");
    return 0.0f;
}

void setParam (ValueTree& state, const String& id, float value)
{
    for (auto c : state)
        if (c.hasType ("PARAM") && c.getProperty ("id").toString() == id)
        {
            c.setProperty ("value", value, nullptr);
            return;
        }
    ValueTree p ("PARAM");
    p.setProperty ("id", id, nullptr);
    p.setProperty ("value", value, nullptr);
    state.appendChild (p, nullptr);
}

static String sdb (float v, int dec = 1) { return (v > 0.04f ? "+" : "") + String (v, dec) + " dB"; }

Proposal buildProposal (const ValueTree& current, const Features& mix, const Features* ref, const Options& o)
{
    Proposal p;
    p.state = current.createCopy();
    auto& st = p.state;
    const float s = jlimit (0.0f, 1.0f, o.strength);

    // learn always works on an audible, processed signal
    setParam (st, PID::bypass, 0.0f);
    setParam (st, PID::spcMonoCheck, 0.0f);
    if (getParam (st, PID::mix) < 1.0f) setParam (st, PID::mix, 100.0f);

    auto inRange = [] (int k, float lo, float hi) { const float c = bandCentre (k); return c >= lo && c <= hi; };
    auto avg = [&] (const std::array<float, numBands>& a, float lo, float hi)
    {
        float sum = 0; int cnt = 0;
        for (int k = 0; k < numBands; ++k) if (inRange (k, lo, hi)) { sum += a[(size_t) k]; ++cnt; }
        return cnt > 0 ? sum / (float) cnt : 0.0f;
    };
    auto slopePerOct = [&] (const std::array<float, numBands>& a, float lo, float hi)
    {
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int cnt = 0;
        for (int k = 0; k < numBands; ++k)
            if (inRange (k, lo, hi))
            {
                const double x = std::log2 (bandCentre (k) / 1000.0), y = a[(size_t) k];
                sx += x; sy += y; sxx += x * x; sxy += x * y; ++cnt;
            }
        const double den = cnt * sxx - sx * sx;
        return den > 1e-9 ? (float) ((cnt * sxy - sx * sy) / den) : 0.0f;
    };

    // ---- TONE -------------------------------------------------------------------------
    if (o.tone)
    {
        std::array<float, numBands> diff {};
        if (ref != nullptr)
        {
            const float mRef = avg (ref->ltas, 100.0f, 5000.0f), mMix = avg (mix.ltas, 100.0f, 5000.0f);
            for (int k = 0; k < numBands; ++k) diff[(size_t) k] = (ref->ltas[(size_t) k] - mRef) - (mix.ltas[(size_t) k] - mMix);
        }
        else
        {
            // no reference: gently steer the overall balance towards a typical mastered slope (-4.5 dB/oct)
            const float mixSlope = slopePerOct (mix.ltas, 60.0f, 12000.0f);
            const float corr = (-4.5f - mixSlope) * 0.5f;
            for (int k = 0; k < numBands; ++k) diff[(size_t) k] = corr * (float) std::log2 (bandCentre (k) / 1000.0f);
        }
        std::array<float, numBands> sm = diff;
        for (int k = 1; k < numBands - 1; ++k) sm[(size_t) k] = (diff[(size_t) (k - 1)] + diff[(size_t) k] + diff[(size_t) (k + 1)]) / 3.0f;

        const float tiltOct = slopePerOct (sm, 150.0f, 6000.0f);
        std::array<float, numBands> res {};
        for (int k = 0; k < numBands; ++k) res[(size_t) k] = sm[(size_t) k] - tiltOct * (float) std::log2 (bandCentre (k) / 1000.0f);

        const float tilt = jlimit (-4.0f, 4.0f, tiltOct * 4.0f) * s;
        const float bass = ref != nullptr ? jlimit (-6.0f, 6.0f, avg (res, 40.0f, 100.0f)) * s : 0.0f;
        const float body = ref != nullptr ? jlimit (-4.0f, 4.0f, avg (res, 200.0f, 450.0f)) * s : 0.0f;
        const float air  = ref != nullptr ? jlimit (-6.0f, 6.0f, avg (res, 8000.0f, 16000.0f)) * s : 0.0f;

        setParam (st, PID::eqOn, 1.0f);
        setParam (st, PID::eqBass, bass); setParam (st, PID::eqBody, body); setParam (st, PID::eqAir, air); setParam (st, PID::eqTilt, tilt);
        setParam (st, PID::eqLowHz, 90.0f); setParam (st, PID::eqHighHz, 10000.0f);
        p.summary.add ("MEQ   Bass " + sdb (bass) + "   Body " + sdb (body) + "   Air " + sdb (air) + "   Tilt " + sdb (tilt));
    }

    // ---- DYNAMICS ---------------------------------------------------------------------
    if (o.dynamics)
    {
        float amt[4];
        for (int b = 0; b < 4; ++b)
        {
            float d;
            if (ref != nullptr) d = jlimit (-60.0f, 80.0f, (mix.crest[(size_t) b] - ref->crest[(size_t) b]) * 12.0f);
            else                d = jlimit (0.0f, 30.0f, (mix.plr - 13.0f) * 6.0f);
            amt[b] = d * s;
        }
        setParam (st, PID::dynOn, 1.0f);
        setParam (st, PID::dynB0, amt[0]); setParam (st, PID::dynB1, amt[1]); setParam (st, PID::dynB2, amt[2]); setParam (st, PID::dynB3, amt[3]);
        auto a = [] (float v) { return (v > 0.5f ? "+" : "") + String (roundToInt (v)); };
        p.summary.add ("MULTIBAND   Low " + a (amt[0]) + "   Lo Mid " + a (amt[1]) + "   Hi Mid " + a (amt[2]) + "   High " + a (amt[3])
                       + "   (+ comp / - exp)");
    }

    // ---- WIDTH ------------------------------------------------------------------------
    if (o.width)
    {
        float width = 100.0f;
        if (ref != nullptr && mix.sideMid > 1.0e-4f)
            width = 100.0f + (jlimit (60.0f, 160.0f, 100.0f * std::sqrt (ref->sideMid / mix.sideMid)) - 100.0f) * s;
        const bool monoBass = (ref == nullptr || ref->sideLow < 0.06f) && mix.sideLow > 0.08f;
        float halo = 0.0f;
        if (ref != nullptr && mix.sideHigh > 1.0e-4f && ref->sideHigh > mix.sideHigh * 1.25f)
            halo = jlimit (0.0f, 60.0f, (ref->sideHigh / mix.sideHigh - 1.0f) * 60.0f) * s;

        setParam (st, PID::spcOn, 1.0f);
        setParam (st, PID::spcWidth, width);
        setParam (st, PID::spcHalo, halo);
        if (monoBass) { setParam (st, PID::spcMonoBass, 1.0f); setParam (st, PID::spcMonoHz, 120.0f); }
        p.summary.add ("SPACE   Width " + String (roundToInt (width)) + " %   Halo " + String (roundToInt (halo)) + " %"
                       + (monoBass ? "   Mono bass < 120 Hz" : ""));
    }

    // ---- LEVEL ------------------------------------------------------------------------
    if (o.level && mix.integrated > -70.0f)
    {
        const float goal = (ref != nullptr && ref->valid) ? ref->integrated : -11.0f;
        const float target = mix.integrated + (goal - mix.integrated) * s;
        const float delta = target - mix.integrated;
        setParam (st, PID::limOn, 1.0f);
        setParam (st, PID::limTP, 1.0f);
        setParam (st, PID::limCeiling, -1.0f);
        setParam (st, PID::limAlgo, (ref != nullptr && ref->plr < 8.5f) ? 2.0f : 0.0f);
        setParam (st, PID::limGain, jlimit (0.0f, 18.0f, delta));
        if (delta < 0.0f) setParam (st, PID::outGain, jlimit (-12.0f, 0.0f, delta));
        p.targetLufs = target;
        p.levelMatch = true;
        p.summary.add ("LIMITER   Gain " + sdb (jlimit (0.0f, 18.0f, delta)) + "   Ceiling -1.0 dBTP   Engine "
                       + String ((ref != nullptr && ref->plr < 8.5f) ? "DENSE" : "CLEAN") + "   Target " + String (target, 1) + " LUFS");
    }
    return p;
}

//==============================================================================
// Background job
//==============================================================================
LearnJob::LearnJob (MateoMasteringAudioProcessor& o, AudioBuffer<float> mix, AudioBuffer<float> reference,
                    bool hr, double rate, ValueTree cur, Options op)
    : Thread ("Mateo Learn"), offline (o), mixAudio (std::move (mix)), refAudio (std::move (reference)),
      haveRef (hr), sr (rate), current (cur.createCopy()), opts (op)
{
}

bool LearnJob::overBudget() const
{
    return (Time::getMillisecondCounterHiRes() - startMs) / 1000.0 > budgetSeconds;
}

bool LearnJob::verify (const ValueTree& state, float& lufs, float& tp)
{
    for (auto c : state)
        if (c.hasType ("PARAM"))
            if (auto* prm = offline.apvts.getParameter (c.getProperty ("id").toString()))
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) c.getProperty ("value")));

    offline.prepareToPlay (sr, 512);
    AudioBuffer<float> work (2, 512);
    MidiBuffer midi;
    const int n = mixAudio.getNumSamples();
    for (int i = 0; i < n; i += 512)
    {
        if (threadShouldExit() || cancelFlag.load() || overBudget()) return false;
        const int len = jmin (512, n - i);
        work.setSize (2, len, false, false, true);
        for (int c = 0; c < 2; ++c) work.copyFrom (c, 0, mixAudio, c, i, len);
        offline.processBlock (work, midi);
    }
    lufs = offline.loudness.integrated.load();
    tp = offline.truePeakMax.load();
    return true;
}

void LearnJob::run()
{
    startMs = Time::getMillisecondCounterHiRes();
    auto fail = [this] (const String& msg, bool wasCancel)
    {
        message = msg; cancelled = wasCancel; success = false; finished = true;
    };

    const auto mixF = analyse (mixAudio, sr, &cancelFlag);
    if (cancelFlag.load() || threadShouldExit()) { fail ("Cancelled. Your current settings are unchanged.", true); return; }
    if (! mixF.valid) { fail ("Your mix is too short or too quiet to analyse.", false); return; }

    Features refF;
    if (haveRef)
    {
        refF = analyse (refAudio, sr, &cancelFlag);
        if (cancelFlag.load() || threadShouldExit()) { fail ("Cancelled. Your current settings are unchanged.", true); return; }
        if (! refF.valid) { fail ("The reference is too short or too quiet to analyse.", false); return; }
    }

    auto proposal = buildProposal (current, mixF, haveRef ? &refF : nullptr, opts);

    // verify in the processing engine; refine the limiter gain towards the loudness target
    ValueTree verified;
    float lufs = -100.0f, tp = -100.0f;
    for (int iter = 0; iter < 6; ++iter)
    {
        if (! verify (proposal.state, lufs, tp)) break;
        verified = proposal.state.createCopy();
        measuredLufs = lufs; measuredTp = tp;
        if (! proposal.levelMatch) break;

        const float err = proposal.targetLufs - lufs;
        if (std::abs (err) < 0.4f) break;
        float gain = getParam (proposal.state, PID::limGain), out = getParam (proposal.state, PID::outGain);
        if (err > 0.0f)
        {
            if (gain >= 17.99f) break;
            gain = jlimit (0.0f, 18.0f, gain + err);
        }
        else if (gain > 0.01f) gain = jmax (0.0f, gain + err);
        else out = jlimit (-12.0f, 0.0f, out + err);
        setParam (proposal.state, PID::limGain, gain);
        setParam (proposal.state, PID::outGain, out);
    }

    if (cancelFlag.load() || threadShouldExit()) { fail ("Cancelled. Your current settings are unchanged.", true); return; }
    if (! verified.isValid())
    {
        fail ("The 10 s budget was used up before a suggestion could be verified. Nothing was proposed.", false);
        return;
    }

    result = proposal;
    result.state = verified;
    if (result.levelMatch)
    {
        const float g = getParam (verified, PID::limGain);
        for (auto& line : result.summary)
            if (line.startsWith ("LIMITER"))
                line = "LIMITER   Gain " + sdb (g) + "   Ceiling -1.0 dBTP   Engine "
                     + String ((int) getParam (verified, PID::limAlgo) == 2 ? "DENSE" : "CLEAN")
                     + "   Target " + String (result.targetLufs, 1) + " LUFS";
    }
    result.summary.add ("VERIFIED   " + String (measuredLufs, 1) + " LUFS integrated,  " + String (measuredTp, 1) + " dBTP"
                        + (result.levelMatch && std::abs (result.targetLufs - measuredLufs) > 0.6f ? "   (target limited by headroom)" : ""));
    message = haveRef ? "Suggestion ready. Listen and adjust." : "Suggestion ready (no reference: starting point from your mix).";
    success = true;
    finished = true;
}
} // namespace learn

//==============================================================================
// WaveOverview
//==============================================================================
void WaveOverview::setAudio (const AudioBuffer<float>* b)
{
    peaks.clear();
    numSamples = 0;
    if (b != nullptr && b->getNumSamples() > 0)
    {
        numSamples = b->getNumSamples();
        const int buckets = 1200;
        peaks.assign ((size_t) buckets, 0.0f);
        for (int i = 0; i < numSamples; ++i)
        {
            const int k = (int) ((int64) i * buckets / numSamples);
            const float v = jmax (std::abs (b->getSample (0, i)), std::abs (b->getSample (jmin (1, b->getNumChannels() - 1), i)));
            peaks[(size_t) k] = jmax (peaks[(size_t) k], v);
        }
    }
    region = { 0, numSamples };
    repaint();
}

int WaveOverview::xToSample (float x) const
{
    return jlimit (0, numSamples, (int) ((double) (x - 4.0f) / jmax (1.0f, (float) getWidth() - 8.0f) * numSamples));
}

void WaveOverview::mouseDown (const MouseEvent& e)
{
    if (! editable || numSamples == 0) return;
    dragStart = xToSample ((float) e.x);
    region = { dragStart, dragStart };
    repaint();
}

void WaveOverview::mouseDrag (const MouseEvent& e)
{
    if (! editable || numSamples == 0) return;
    const int s = xToSample ((float) e.x);
    region = { jmin (dragStart, s), jmax (dragStart, s) };
    repaint();
}

void WaveOverview::mouseUp (const MouseEvent&)
{
    if (! editable || numSamples == 0) return;
    if (region.getLength() < 4800) region = { 0, numSamples };     // a click selects everything
    if (onRegionChanged) onRegionChanged();
    repaint();
}

void WaveOverview::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::well);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    if (peaks.empty()) return;

    auto plot = r.reduced (4.0f, 4.0f);
    auto sx = [&] (int s) { return plot.getX() + (float) s / (float) numSamples * plot.getWidth(); };

    // region
    if (region.getLength() > 0)
    {
        auto reg = Rectangle<float> (sx (region.getStart()), plot.getY(), sx (region.getEnd()) - sx (region.getStart()), plot.getHeight());
        g.setColour (colour.withAlpha (0.16f));
        g.fillRect (reg);
        g.setColour (colour.withAlpha (0.8f));
        g.drawVerticalLine ((int) reg.getX(), reg.getY(), reg.getBottom());
        g.drawVerticalLine ((int) reg.getRight() - 1, reg.getY(), reg.getBottom());
    }

    // waveform
    const int w = (int) plot.getWidth();
    for (int x = 0; x < w; ++x)
    {
        const int k0 = x * (int) peaks.size() / w, k1 = jmax (k0 + 1, (x + 1) * (int) peaks.size() / w);
        float pk = 0;
        for (int k = k0; k < k1 && k < (int) peaks.size(); ++k) pk = jmax (pk, peaks[(size_t) k]);
        const int s = (int) ((int64) x * numSamples / w);
        const bool inReg = s >= region.getStart() && s < region.getEnd();
        g.setColour ((inReg ? colour : Theme::dim).withAlpha (inReg ? 0.9f : 0.45f));
        const float h = jmin (1.0f, pk) * plot.getHeight() * 0.5f;
        g.drawVerticalLine ((int) plot.getX() + x, plot.getCentreY() - h, plot.getCentreY() + h + 1.0f);
    }

    if (playhead >= 0)
    {
        g.setColour (Colours::white);
        g.drawVerticalLine ((int) sx (playhead), plot.getY(), plot.getBottom());
    }
}

//==============================================================================
// DropZone
//==============================================================================
void DropZone::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (hover ? Theme::teal.withAlpha (0.12f) : Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r, 6.0f);
    Path border;
    border.addRoundedRectangle (r, 6.0f);
    const float dash[] = { 5.0f, 4.0f };
    Path dashed;
    PathStrokeType (1.0f).createDashedStroke (dashed, border, dash, 2);
    g.setColour (hover ? Theme::teal : Theme::edge.brighter (0.4f));
    g.fillPath (dashed);
    g.setFont (Theme::font (11.5f));
    g.setColour (loadedName.isNotEmpty() ? Theme::text : Theme::dim);
    g.drawText (loadedName.isNotEmpty() ? loadedName : text, r.reduced (10.0f, 0.0f), Justification::centred, true);
}

void DropZone::mouseUp (const MouseEvent&)
{
    chooser = std::make_unique<FileChooser> ("Select audio (WAV or AIFF)", File(), "*.wav;*.wave;*.aif;*.aiff;*.flac");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile() && onFile) onFile (f);
    });
}

void DropZone::filesDropped (const StringArray& files, int, int)
{
    hover = false;
    repaint();
    if (! files.isEmpty() && onFile) onFile (File (files[0]));
}

//==============================================================================
// LearnPanel
//==============================================================================
LearnPanel::LearnPanel (MateoMasteringAudioProcessor& p) : proc (p)
{
    for (Component* c : { (Component*) &refDrop, (Component*) &mixDrop, (Component*) &refWave, (Component*) &mixWave,
                          (Component*) &closeBtn, (Component*) &recRefBtn, (Component*) &recMixBtn, (Component*) &autoRegionBtn,
                          (Component*) &useRefBtn, (Component*) &backBtn, (Component*) &playBtn, (Component*) &pauseBtn,
                          (Component*) &stopBtn, (Component*) &loopBtn, (Component*) &clearRefBtn, (Component*) &toneBtn,
                          (Component*) &dynBtn, (Component*) &widthBtn, (Component*) &levelBtn, (Component*) &runBtn,
                          (Component*) &cancelBtn, (Component*) &tryBtn, (Component*) &tweakBtn, (Component*) &matchSlider })
        addAndMakeVisible (c);

    for (auto* b : { &closeBtn, &recRefBtn, &recMixBtn, &autoRegionBtn, &useRefBtn, &backBtn, &playBtn, &pauseBtn, &stopBtn,
                     &loopBtn, &clearRefBtn, &toneBtn, &dynBtn, &widthBtn, &levelBtn, &runBtn, &cancelBtn, &tryBtn, &tweakBtn })
        b->setColour (TextButton::buttonOnColourId, Theme::teal);
    recRefBtn.setColour (TextButton::buttonOnColourId, Theme::clipper);
    recMixBtn.setColour (TextButton::buttonOnColourId, Theme::clipper);

    for (auto* b : { &toneBtn, &dynBtn, &widthBtn, &levelBtn, &loopBtn })
    {
        b->setClickingTogglesState (true);
        b->setToggleState (true, dontSendNotification);
    }
    toneBtn.onClick  = [this] { options.tone = toneBtn.getToggleState(); };
    dynBtn.onClick   = [this] { options.dynamics = dynBtn.getToggleState(); };
    widthBtn.onClick = [this] { options.width = widthBtn.getToggleState(); };
    levelBtn.onClick = [this] { options.level = levelBtn.getToggleState(); };
    loopBtn.onClick  = [this] { proc.refLoop = loopBtn.getToggleState(); };

    matchSlider.setSliderStyle (Slider::LinearHorizontal);
    matchSlider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    matchSlider.setRange (0.0, 100.0, 1.0);
    matchSlider.setValue (85.0, dontSendNotification);
    matchSlider.setColour (Slider::trackColourId, Theme::teal);
    matchSlider.onValueChange = [this] { options.strength = (float) matchSlider.getValue() / 100.0f; repaint(); };

    refDrop.onFile = [this] (const File& f) { loadFile (true, f); };
    mixDrop.onFile = [this] (const File& f) { loadFile (false, f); };
    refWave.onRegionChanged = [this] { proc.refStart = refWave.getRegion().getStart(); proc.refEnd = refWave.getRegion().getEnd(); };
    mixWave.editable = false;
    mixWave.colour = Theme::multiband;

    closeBtn.onClick = [this]
    {
        if (phase == Phase::analysing) cancelMatch();
        if (recording != 0) { proc.stopRecording(); recording = 0; }
        proc.refPlay = false;
        stopTimer();
        setVisible (false);
        if (onClose) onClose();
    };
    recRefBtn.onClick = [this] { toggleRecord (1); };
    recMixBtn.onClick = [this] { toggleRecord (2); };
    autoRegionBtn.onClick = [this]
    {
        refWave.setRegion (learn::loudestRegion (refAudio, sr()));
        refWave.onRegionChanged();
    };
    useRefBtn.onClick = [this]
    {
        if (! refConfirmed || editingRegion)
        {
            confirmedRegion = refWave.getRegion();
            refConfirmed = true; editingRegion = false; refWave.editable = false;
        }
        else
        {
            editingRegion = true; refWave.editable = true;
        }
        updateButtons();
    };
    backBtn.onClick = [this]
    {
        refWave.setRegion (confirmedRegion);
        refWave.onRegionChanged();
        editingRegion = false; refWave.editable = false;
        updateButtons();
    };
    playBtn.onClick = [this]
    {
        const auto r = refWave.getRegion();
        proc.refStart = r.getStart(); proc.refEnd = r.getEnd();
        if (proc.refPos.load() < r.getStart() || proc.refPos.load() >= r.getEnd()) proc.refPos = r.getStart();
        proc.refPlay = true;
    };
    pauseBtn.onClick = [this] { proc.refPlay = false; };
    stopBtn.onClick  = [this] { proc.refPlay = false; proc.refPos = refWave.getRegion().getStart(); };
    clearRefBtn.onClick = [this]
    {
        proc.refPlay = false;
        haveRef = false; refConfirmed = false; editingRegion = false;
        refAudio.setSize (2, 0);
        proc.setPreviewAudio (AudioBuffer<float> (2, 1));
        refWave.setAudio (nullptr);
        refDrop.loadedName = {};
        refDrop.repaint();
        updateButtons();
    };
    runBtn.onClick = [this] { startMatch(); };
    cancelBtn.onClick = [this] { cancelMatch(); };
    tryBtn.onClick = [this] { apply(); };
    tweakBtn.onClick = [this] { closeBtn.onClick(); };

    updateButtons();
}

LearnPanel::~LearnPanel()
{
    stopTimer();
    if (job != nullptr) { job->cancelFlag = true; job.reset(); }
    offline.reset();
    proc.refPlay = false;
}

void LearnPanel::open()
{
    statusNote = {};
    if (proc.apvts.getRawParameterValue (PID::bypass)->load() > 0.5f
        || proc.apvts.getRawParameterValue (PID::spcMonoCheck)->load() > 0.5f
        || proc.apvts.getRawParameterValue (PID::mix)->load() < 1.0f)
        statusNote = "Tip: switch off BYPASS and MONO CHECK and set MASTER MIX above 0 before you learn.";
    if (phase == Phase::applied || phase == Phase::cancelled || phase == Phase::failed) phase = Phase::idle;
    setVisible (true);
    toFront (true);
    startTimerHz (20);
    updateButtons();
    repaint();
}

void LearnPanel::loadFile (bool reference, const File& f)
{
    String err;
    auto b = learn::loadAudioFile (f, sr(), err);
    if (b.getNumSamples() == 0) { statusNote = f.getFileName() + ": " + err; repaint(); return; }
    if (reference) setReference (std::move (b), f.getFileName());
    else           setMix (std::move (b), f.getFileName());
}

void LearnPanel::setReference (AudioBuffer<float> b, const String& name)
{
    refAudio = std::move (b);
    haveRef = true; refConfirmed = false; editingRegion = false;
    refName = name;
    refDrop.loadedName = name + "   (" + String (refAudio.getNumSamples() / sr(), 1) + " s)";
    refDrop.repaint();
    proc.setPreviewAudio (refAudio);
    refWave.setAudio (&refAudio);
    refWave.editable = true;
    refWave.setRegion (learn::loudestRegion (refAudio, sr()));
    refWave.onRegionChanged();
    phase = Phase::idle;
    updateButtons();
}

void LearnPanel::setMix (AudioBuffer<float> b, const String& name)
{
    mixAudio = std::move (b);
    haveMix = true;
    mixName = name;
    mixRegion = learn::loudestRegion (mixAudio, sr());
    mixDrop.loadedName = name + "   (" + String (mixAudio.getNumSamples() / sr(), 1) + " s,  analysing the loudest "
                       + String (mixRegion.getLength() / sr(), 1) + " s)";
    mixDrop.repaint();
    mixWave.setAudio (&mixAudio);
    mixWave.setRegion (mixRegion);
    phase = Phase::idle;
    updateButtons();
}

void LearnPanel::toggleRecord (int target)
{
    if (recording == target) { proc.stopRecording(); finishRecording(); return; }
    if (recording != 0) { proc.stopRecording(); finishRecording(); }
    proc.refPlay = false;
    proc.startRecording (target, target == 2);       // your mix waits for signal
    recording = target;
    statusNote = target == 1 ? "Recording the plugin input as reference: play it in your DAW."
                             : "Recording your mix (up to 15 s): press play in your DAW. Waiting for signal...";
    updateButtons();
    repaint();
}

void LearnPanel::finishRecording()
{
    const int target = recording;
    recording = 0;
    const int count = jmin (proc.recCount.load(), (int) proc.recL.size());
    if (count < (int) sr())
    {
        statusNote = "Recording too short (needs at least 1 s). Nothing was kept.";
        updateButtons(); repaint();
        return;
    }
    AudioBuffer<float> b (2, count);
    b.copyFrom (0, 0, proc.recL.data(), count);
    b.copyFrom (1, 0, proc.recR.data(), count);
    const String name = "Recorded  " + String (count / sr(), 1) + " s";
    statusNote = {};
    if (target == 1) setReference (std::move (b), name);
    else             setMix (std::move (b), name);
    repaint();
}

void LearnPanel::startMatch()
{
    if (! haveMix || phase == Phase::analysing || recording != 0) return;
    if (haveRef && (! refConfirmed || editingRegion))
    {
        confirmedRegion = refWave.getRegion();
        refConfirmed = true; editingRegion = false; refWave.editable = false;
    }
    proc.refPlay = false;

    offline = std::make_unique<MateoMasteringAudioProcessor>();
    offline->setPlayConfigDetails (2, 2, sr(), 512);

    job = std::make_unique<learn::LearnJob> (*offline, learn::slice (mixAudio, mixRegion),
                                             haveRef ? learn::slice (refAudio, confirmedRegion) : AudioBuffer<float> (2, 0),
                                             haveRef, sr(), proc.captureState(), options);
    phase = Phase::analysing;
    statusNote = "Comparing suggestions. Your current settings are unchanged.";
    shownElapsed = 0.0f;
    matchStartMs = Time::getMillisecondCounterHiRes();
    job->startThread();
    updateButtons();
    repaint();
}

void LearnPanel::cancelMatch()
{
    if (job != nullptr) job->cancelFlag = true;
}

void LearnPanel::apply()
{
    if (phase != Phase::ready || ! result.state.isValid()) return;
    proc.applyProposalToB (result.state);
    phase = Phase::applied;
    statusNote = "Applied in B. Your previous settings are kept in A. Compare with A / B, use UNDO to revert, or TWEAK.";
    updateButtons();
    repaint();
}

void LearnPanel::timerCallback()
{
    // recording progress
    if (recording != 0)
    {
        if (proc.recMode.load() == 0) finishRecording();
        updateButtons();
    }

    // job progress
    if (job != nullptr)
    {
        if (! job->finished.load())
        {
            shownElapsed = jmin ((float) learn::LearnJob::budgetSeconds, (float) ((Time::getMillisecondCounterHiRes() - matchStartMs) / 1000.0));
        }
        else
        {
            job->stopThread (2000);
            shownElapsed = jmin ((float) learn::LearnJob::budgetSeconds, (float) ((Time::getMillisecondCounterHiRes() - matchStartMs) / 1000.0));
            if (job->cancelled.load())    { phase = Phase::cancelled; statusNote = job->message; }
            else if (job->success.load()) { phase = Phase::ready; result = job->result; statusNote = job->message; }
            else                          { phase = Phase::failed; statusNote = job->message; }
            job.reset();
            offline.reset();
            updateButtons();
        }
    }

    refWave.playhead = proc.refPlay.load() ? proc.refPos.load() : -1;
    refWave.repaint();
    repaint (box().withTrimmedTop (500));
}

void LearnPanel::updateButtons()
{
    for (Component* c : { (Component*) &refWave, (Component*) &autoRegionBtn, (Component*) &useRefBtn, (Component*) &playBtn,
                          (Component*) &pauseBtn, (Component*) &stopBtn, (Component*) &loopBtn, (Component*) &clearRefBtn })
        c->setVisible (haveRef);
    mixWave.setVisible (haveMix);
    useRefBtn.setButtonText ((! refConfirmed || editingRegion) ? "USE REFERENCE" : "EDIT REGION");
    useRefBtn.setToggleState (refConfirmed && ! editingRegion, dontSendNotification);
    backBtn.setVisible (haveRef && refConfirmed && editingRegion);
    autoRegionBtn.setEnabled (! refConfirmed || editingRegion);

    const float recSec = proc.recCount.load() / (float) sr();
    auto recText = [&] (int t, const String& idle)
    {
        if (recording != t) return idle;
        if (t == 2 && ! proc.recStarted.load()) return String ("WAITING FOR SIGNAL...  STOP");
        return "STOP   " + String (recSec, 1) + " / 15 s";
    };
    recRefBtn.setButtonText (recText (1, "RECORD REFERENCE AUDIO"));
    recMixBtn.setButtonText (recText (2, "RECORD YOUR MIX  15 s"));
    recRefBtn.setToggleState (recording == 1, dontSendNotification);
    recMixBtn.setToggleState (recording == 2, dontSendNotification);

    const bool busy = phase == Phase::analysing;
    runBtn.setButtonText (haveRef ? "MATCH" : "SUGGEST SETTINGS");
    runBtn.setEnabled (haveMix && ! busy && recording == 0);
    cancelBtn.setVisible (busy);
    tryBtn.setVisible (phase == Phase::ready);
    tweakBtn.setVisible (phase == Phase::applied);
    for (auto* b : { &recRefBtn, &recMixBtn, &toneBtn, &dynBtn, &widthBtn, &levelBtn }) b->setEnabled (! busy);
    matchSlider.setEnabled (! busy);
    repaint();
}

Rectangle<int> LearnPanel::box() const
{
    return getLocalBounds().withSizeKeepingCentre (880, 800).translated (0, 10);
}

void LearnPanel::resized()
{
    auto b = box();
    const int x = b.getX() + 26, w = b.getWidth() - 52;
    closeBtn.setBounds (b.getRight() - 26 - 90, b.getY() + 18, 90, 28);

    // 01 reference
    refDrop.setBounds (x, b.getY() + 92, w - 230, 46);
    recRefBtn.setBounds (x + w - 220, b.getY() + 92, 220, 46);
    refWave.setBounds (x, b.getY() + 160, w, 62);
    {
        auto row = Rectangle<int> (x, b.getY() + 228, w, 26);
        autoRegionBtn.setBounds (row.removeFromLeft (110)); row.removeFromLeft (6);
        useRefBtn.setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
        backBtn.setBounds (row.removeFromLeft (70));
        clearRefBtn.setBounds (row.removeFromRight (70)); row.removeFromRight (18);
        loopBtn.setBounds (row.removeFromRight (64)); row.removeFromRight (6);
        stopBtn.setBounds (row.removeFromRight (64)); row.removeFromRight (6);
        pauseBtn.setBounds (row.removeFromRight (70)); row.removeFromRight (6);
        playBtn.setBounds (row.removeFromRight (64));
    }

    // 02 your mix
    mixDrop.setBounds (x, b.getY() + 300, w - 230, 46);
    recMixBtn.setBounds (x + w - 220, b.getY() + 300, 220, 46);
    mixWave.setBounds (x, b.getY() + 368, w, 40);

    // options
    matchSlider.setBounds (x + 70, b.getY() + 430, 220, 24);
    {
        auto row = Rectangle<int> (x + 360, b.getY() + 429, w - 360, 26);
        for (auto* t : { &toneBtn, &dynBtn, &widthBtn, &levelBtn }) { t->setBounds (row.removeFromLeft (110)); row.removeFromLeft (8); }
    }

    // bottom
    runBtn.setBounds (x, b.getBottom() - 54, 200, 34);
    cancelBtn.setBounds (x + w - 140, b.getBottom() - 54, 140, 34);
    tryBtn.setBounds (x + w - 210, b.getBottom() - 54, 210, 34);
    tweakBtn.setBounds (x + w - 140, b.getBottom() - 54, 140, 34);
}

void LearnPanel::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.62f));
    auto b = box();
    drawPlate (g, b.toFloat(), 10.0f);
    const int x = b.getX() + 26, w = b.getWidth() - 52;

    g.setFont (Theme::font (24.0f));
    g.setColour (Theme::text);
    g.drawText ("AUTO LEARN", x, b.getY() + 16, 300, 32, Justification::centredLeft);
    g.setFont (Theme::font (11.0f, false));
    g.setColour (Theme::dim);
    g.drawText ("prepare  -  compare  -  apply in B", x + 190, b.getY() + 22, 300, 20, Justification::centredLeft);

    auto section = [&] (int y, const String& num, const String& title, const String& sub)
    {
        g.setFont (Theme::font (13.0f));
        g.setColour (Theme::teal);
        g.drawText (num, x, y, 30, 18, Justification::centredLeft);
        g.setColour (Theme::text);
        g.drawText (title, x + 30, y, 500, 18, Justification::centredLeft);
        g.setFont (Theme::font (10.5f, false));
        g.setColour (Theme::dim);
        g.drawText (sub, x + 30, y + 16, 600, 14, Justification::centredLeft);
    };
    section (b.getY() + 58, "01", "REFERENCE  /  THE SOUND TO MATCH",
             "Optional. WAV or AIFF, or record up to 15 s of the plugin input. Pick a representative region and press USE REFERENCE.");
    section (b.getY() + 266, "02", "YOUR MIX  /  THE TRACK TO PROCESS",
             "Unprocessed mix. WAV or AIFF (the loudest 15 s are analysed), or record 15 s while your DAW plays.");

    if (haveRef)
    {
        const auto r = refWave.getRegion();
        g.setFont (Theme::font (10.5f, false));
        g.setColour (Theme::dim);
        g.drawText ("Region " + String (r.getStart() / sr(), 1) + " - " + String (r.getEnd() / sr(), 1) + " s  ("
                    + String (r.getLength() / sr(), 1) + " s)" + (refConfirmed && ! editingRegion ? "   CONFIRMED" : "   drag on the waveform to select"),
                    x, b.getY() + 142, w, 16, Justification::centredRight);
    }

    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawHorizontalLine (b.getY() + 418, (float) x, (float) (x + w));

    g.setFont (Theme::font (11.5f));
    g.setColour (Theme::text);
    g.drawText ("MATCH", x, b.getY() + 431, 60, 22, Justification::centredLeft);
    g.setColour (Theme::teal);
    g.drawText (String (roundToInt (matchSlider.getValue())) + " %", x + 296, b.getY() + 431, 50, 22, Justification::centredLeft);

    // disclaimer
    auto disc = Rectangle<int> (x, b.getY() + 470, w, 50);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (disc);
    g.setColour (Theme::dim.withAlpha (0.6f));
    g.drawRect (disc, 1);
    g.setColour (Theme::teal);
    g.fillRect (disc.getX(), disc.getY(), 3, disc.getHeight());
    g.setFont (Theme::font (14.0f));
    g.setColour (Theme::text);
    g.drawText ("THIS IS NOT AUTOMATIC MASTERING", disc.removeFromTop (28), Justification::centred);
    g.setFont (Theme::font (10.5f, false));
    g.setColour (Theme::dim.brighter (0.2f));
    g.drawText ("Suggestions depend on your mix and reference. A starting point: listen and adjust.", disc, Justification::centredTop);

    // status
    int y = b.getY() + 534;
    String title;
    Colour tc = Theme::teal;
    switch (phase)
    {
        case Phase::idle:      title = haveMix ? "READY" : "LOAD OR RECORD YOUR MIX"; tc = Theme::dim.brighter (0.3f); break;
        case Phase::analysing: title = "ANALYSING YOUR AUDIO..."; break;
        case Phase::ready:     title = "SUGGESTION READY"; break;
        case Phase::applied:   title = "APPLIED IN B"; tc = Theme::lowEnd; break;
        case Phase::cancelled: title = "CANCELLED"; tc = Theme::colour; break;
        case Phase::failed:    title = "NO SUGGESTION"; tc = Theme::clipper; break;
    }
    g.setFont (Theme::font (17.0f));
    g.setColour (tc);
    g.drawText (title, x, y, w, 24, Justification::centredLeft);

    if (phase == Phase::analysing || phase == Phase::ready || phase == Phase::applied)
    {
        g.setFont (Theme::font (30.0f));
        g.setColour (Theme::text);
        g.drawText (String (shownElapsed, 1) + " s / 10 s", x, y + 26, 400, 38, Justification::centredLeft);
        auto bar = Rectangle<float> ((float) x, (float) y + 70.0f, (float) w, 6.0f);
        g.setColour (Theme::well);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (Theme::teal);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, shownElapsed / 10.0f)), 3.0f);
        y += 82;
    }
    else y += 30;

    g.setFont (Theme::font (11.0f, false));
    g.setColour (Theme::dim.brighter (0.25f));
    if (statusNote.isNotEmpty()) { g.drawText (statusNote, x, y, w, 16, Justification::centredLeft); y += 20; }

    if (phase == Phase::ready || phase == Phase::applied)
    {
        g.setFont (Theme::font (11.5f));
        for (auto& line : result.summary)
        {
            const bool verified = line.startsWith ("VERIFIED");
            g.setColour (verified ? Theme::teal : Theme::text);
            g.drawText (line, x + 8, y, w - 8, 17, Justification::centredLeft);
            y += 18;
        }
    }
}
