#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout MateoMasteringAudioProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> l;

    auto fmt = [] (int dec, String suffix, bool plus)
    {
        return AudioParameterFloatAttributes().withLabel (suffix).withStringFromValueFunction (
            [dec, suffix, plus] (float x, int)
            {
                const String num = dec == 0 ? String (roundToInt (x)) : String (x, dec);
                return (plus && x > 0.004f ? "+" : "") + num + (suffix.isEmpty() ? "" : " " + suffix);
            });
    };
    auto hz = AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float x, int)
        { return x >= 1000.0f ? String (x / 1000.0f, 1) + " kHz" : String (roundToInt (x)) + " Hz"; });

    auto F = [&] (const char* id, const char* name, float lo, float hi, float def, AudioParameterFloatAttributes a, float centre = 0.0f)
    {
        NormalisableRange<float> r (lo, hi, 0.01f);
        if (centre != 0.0f) r.setSkewForCentre (centre);
        l.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, a));
    };
    auto B = [&] (const char* id, const char* name, bool def) { l.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto C = [&] (const char* id, const char* name, StringArray items, int def) { l.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };

    // global
    F (PID::inGain,  "Input",  -12, 12, 0, fmt (1, "dB", true));
    F (PID::outGain, "Output", -12, 12, 0, fmt (1, "dB", true));
    F (PID::mix,     "Master Mix", 0, 100, 100, fmt (0, "%", false));
    B (PID::bypass,  "Bypass", false);
    StringArray orders;
    for (int i = 0; i < 24; ++i)
    {
        auto pm = permFromIndex (i);
        orders.add (String (reorderName (pm[0])) + " > " + reorderName (pm[1]) + " > " + reorderName (pm[2]) + " > " + reorderName (pm[3]));
    }
    C (PID::order, "Chain Order", orders, 0);

    // low end
    B (PID::lowOn, "Low End On", true);
    C (PID::lowSlope, "Low Cut Slope", { "OFF", "12", "24" }, 0);
    F (PID::lowCut, "Low Cut", 15, 60, 30, hz);
    F (PID::bassWeight, "Bass Weight", -6, 6, 0, fmt (1, "dB", true));
    C (PID::bassFreq, "Bass Freq", { "85", "125", "200" }, 1);
    F (PID::grip, "Grip", 0, 100, 0, fmt (0, "%", false));
    F (PID::harm, "Harmonics", 0, 100, 0, fmt (0, "%", false));

    // multiband x
    B (PID::dynOn, "Multiband On", true);
    F (PID::dynB0, "Multiband Low",    -100, 100, 0, fmt (0, "", true));
    F (PID::dynB1, "Multiband Lo Mid", -100, 100, 0, fmt (0, "", true));
    F (PID::dynB2, "Multiband Hi Mid", -100, 100, 0, fmt (0, "", true));
    F (PID::dynB3, "Multiband High",   -100, 100, 0, fmt (0, "", true));
    F (PID::dynIn,  "Multiband In Trim",  -12, 12, 0, fmt (1, "dB", true));
    F (PID::dynOut, "Multiband Out Trim", -12, 12, 0, fmt (1, "dB", true));

    // colour
    B (PID::colOn, "Colour On", true);
    F (PID::colDrive, "Colour", 0, 100, 0, fmt (0, "%", false));
    C (PID::colMode, "Colour Mode", { "TUBE", "TAPE", "IRON" }, 0);
    F (PID::colLo, "Lo Drive", 0, 100, 0, fmt (0, "%", false));
    F (PID::colHi, "Hi Drive", 0, 100, 0, fmt (0, "%", false));
    F (PID::colBias, "Bias", -100, 100, 0, fmt (0, "%", true));
    C (PID::colIps, "Tape Speed", { "15 IPS", "30 IPS" }, 1);
    F (PID::colMix, "Colour Mix", 0, 100, 100, fmt (0, "%", false));
    F (PID::colOut, "Colour Out", -12, 12, 0, fmt (1, "dB", true));

    // meq
    B (PID::eqOn, "MEQ On", true);
    F (PID::eqBass, "Bass", -12, 12, 0, fmt (1, "dB", true));
    F (PID::eqBody, "Body", -12, 12, 0, fmt (1, "dB", true));
    F (PID::eqAir,  "Air",  -12, 12, 0, fmt (1, "dB", true));
    F (PID::eqLowHz, "Low Hz", 20, 300, 80, hz, 80);
    F (PID::eqTilt, "Tilt", -6, 6, 0, fmt (1, "dB", true));
    F (PID::eqHighHz, "High Hz", 4000, 20000, 10000, hz, 10000);
    C (PID::eqBodyQ, "Body Q", { "WIDE", "NORMAL", "NARROW" }, 1);

    // punch
    B (PID::punOn, "Punch On", true);
    F (PID::punAmount, "Punch", 0, 200, 0, fmt (0, "%", false));
    F (PID::punFocus, "Focus", -100, 100, 0, fmt (0, "%", true));
    F (PID::punInt, "Intensity", 0, 100, 50, fmt (0, "%", false));

    // detail
    B (PID::detOn, "Detail On", true);
    F (PID::detLow,  "Detail Low",  -100, 100, 0, fmt (0, "%", true));
    F (PID::detMid,  "Detail Mid",  -100, 100, 0, fmt (0, "%", true));
    F (PID::detHigh, "Detail High", -100, 100, 0, fmt (0, "%", true));
    F (PID::detSmLo, "Smooth Low",  0, 100, 0, fmt (0, "%", false));
    F (PID::detSmHi, "Smooth High", 0, 100, 0, fmt (0, "%", false));

    // space
    B (PID::spcOn, "Space On", true);
    F (PID::spcWidth, "Width", 0, 200, 100, fmt (0, "%", false));
    F (PID::spcHalo, "Halo", 0, 100, 0, fmt (0, "%", false));
    B (PID::spcMonoBass, "Mono Bass", false);
    F (PID::spcMonoHz, "Mono Below", 40, 300, 120, hz, 120);
    B (PID::spcMonoCheck, "Mono Check", false);

    // clipper
    B (PID::clpOn, "Clipper On", true);
    F (PID::clpDrive, "Clip Drive", 0, 12, 0, fmt (1, "dB", true));
    C (PID::clpMode, "Clip Mode", { "SOFT", "HARD" }, 0);
    C (PID::clpChar, "Clip Character", { "CLEAN", "COLOR" }, 0);
    F (PID::clpOut, "Clip Out", -12, 6, 0, fmt (1, "dB", true));

    // limiter
    B (PID::limOn, "Limiter On", true);
    F (PID::limGain, "Limiter Gain", 0, 24, 0, fmt (1, "dB", true));
    F (PID::limRelease, "Release", 10, 1000, 120, fmt (0, "ms", false), 120);
    F (PID::limCeiling, "Ceiling", -12, 0, -1, fmt (1, "dB", false));
    C (PID::limAlgo, "Limiter Engine", { "CLEAN", "FAST", "DENSE" }, 0);
    B (PID::limTP, "True Peak", true);
    F (PID::limLink, "L/R Link", 0, 100, 50, fmt (0, "%", false));

    return { l.begin(), l.end() };
}

//==============================================================================
MateoMasteringAudioProcessor::MateoMasteringAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MateoMastering", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            p[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());

    for (int c = 0; c < 2; ++c) { peak[c] = 0.0f; rms[c] = 0.0f; }
    fifoOutBuf.assign (16384, 0.0f);
    fifoInBuf.assign (16384, 0.0f);
    for (auto* v : { &fifoStL, &fifoStR, &fifoStInL, &fifoStInR }) v->assign (32768, 0.0f);
    for (int c = 0; c < 2; ++c) { levelPeak[c] = 0.0f; levelTp[c] = 0.0f; }
}

bool MateoMasteringAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && (layouts.getMainInputChannelSet() == AudioChannelSet::stereo()
            || layouts.getMainInputChannelSet() == AudioChannelSet::mono());
}

void MateoMasteringAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseRate = sampleRate;
    osRate = sampleRate * 2.0;
    const int maxBlock = jmax (1, samplesPerBlock);

    os = std::make_unique<dsp::Oversampling<float>> (2, 1, dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);   // linear phase
    os->initProcessing ((size_t) maxBlock);

    // limiter runs at the base rate (after down-sampling) with 4x true-peak detection
    const int K = (int) std::ceil (0.005 * baseRate);
    const int Lmax = K + 1;

    lowEnd.prepare (osRate); multiband.prepare (osRate); colour.prepare (osRate); meq.prepare (osRate);
    punch.prepare (osRate); detail.prepare (osRate); space.prepare (osRate); clipper.prepare (osRate);
    limiter.prepare (baseRate, Lmax);
    meterTp.reset();
    loudness.prepare (baseRate);

    latency = roundToInt (os->getLatencyInSamples()) + K + mdsp::TruePeakDetector::latency + mdsp::Limiter::extra;
    setLatencySamples (latency);

    dryBuf.setSize (2, maxBlock);
    tpBuf.setSize (2, maxBlock);
    for (auto& d : dryDelay) d.assign ((size_t) jmax (1, latency), 0.0f);
    dryPos = 0;

    for (auto* s : { &inSm, &outSm, &mixSm, &bypassSm }) s->reset (sampleRate, 0.05);
    inSm.setCurrentAndTargetValue (mdsp::dbToGain (v (PID::inGain)));
    outSm.setCurrentAndTargetValue (mdsp::dbToGain (v (PID::outGain)));
    mixSm.setCurrentAndTargetValue (v (PID::mix) * 0.01f);
    bypassSm.setCurrentAndTargetValue (v (PID::bypass) > 0.5f ? 1.0f : 0.0f);

    recMax = (int) std::ceil (sampleRate * 15.0);
    if ((int) recL.size() != recMax) { recMode = 0; recL.assign ((size_t) recMax, 0.0f); recR.assign ((size_t) recMax, 0.0f); recCount = 0; }

    corrCoef = (float) std::exp (-1.0 / (0.3 * sampleRate));
    rmsCoef  = (float) std::exp (-1.0 / (0.3 * sampleRate));
    corrLR = corrLL = corrRR = 0; rmsAcc[0] = rmsAcc[1] = 0;
    truePeakMax = -100.0f;
}

void MateoMasteringAudioProcessor::pushFifo (AbstractFifo& f, std::vector<float>& buf, const float* L, const float* R, int n)
{
    int s1, n1, s2, n2;
    f.prepareToWrite (n, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) buf[(size_t) (s1 + i)] = 0.5f * (L[i] + R[i]);
    for (int i = 0; i < n2; ++i) buf[(size_t) (s2 + i)] = 0.5f * (L[n1 + i] + R[n1 + i]);
    f.finishedWrite (n1 + n2);
}

void MateoMasteringAudioProcessor::pushStereo (AbstractFifo& f, std::vector<float>& bl, std::vector<float>& br, const float* L, const float* R, int n)
{
    int s1, n1, s2, n2;
    f.prepareToWrite (n, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) { bl[(size_t) (s1 + i)] = L[i];      br[(size_t) (s1 + i)] = R[i]; }
    for (int i = 0; i < n2; ++i) { bl[(size_t) (s2 + i)] = L[n1 + i]; br[(size_t) (s2 + i)] = R[n1 + i]; }
    f.finishedWrite (n1 + n2);
}

void MateoMasteringAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || os == nullptr) return;
    if (n > dryBuf.getNumSamples()) { dryBuf.setSize (2, n, false, false, true); tpBuf.setSize (2, n, false, false, true); }

    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    if (resetMetersRequest.exchange (false))
    {
        loudness.reset(); truePeakMax = -100.0f;
    }

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // ---- Auto Learn recorder (raw plugin input) ----
    if (recMode.load() != 0 && recMax > 0)
    {
        int c = recCount.load();
        for (int i = 0; i < n; ++i)
        {
            if (recWaitSignal.load() && ! recStarted.load())
            {
                if (jmax (std::abs (L[i]), std::abs (R[i])) < 0.001f) continue;   // wait for signal (-60 dBFS)
                recStarted = true;
            }
            if (c >= recMax) { recMode = 0; break; }
            recL[(size_t) c] = L[i]; recR[(size_t) c] = R[i]; ++c;
        }
        recCount = c;
    }

    // ---- input gain ----
    inSm.setTargetValue (mdsp::dbToGain (v (PID::inGain)));
    for (int i = 0; i < n; ++i) { const float g = inSm.getNextValue(); L[i] *= g; R[i] *= g; }
    pushFifo (fifoIn, fifoInBuf, L, R, n);
    pushStereo (fifoStIn, fifoStInL, fifoStInR, L, R, n);

    // ---- latency-aligned dry copy (for master mix and bypass) ----
    for (int c = 0; c < 2; ++c)
    {
        const float* src = buffer.getReadPointer (c);
        float* d = dryBuf.getWritePointer (c);
        auto& dl = dryDelay[c];
        int pos = dryPos;
        for (int i = 0; i < n; ++i)
        {
            d[i] = dl[(size_t) pos];
            dl[(size_t) pos] = src[i];
            if (++pos >= (int) dl.size()) pos = 0;
        }
    }
    dryPos = (dryPos + n) % (int) dryDelay[0].size();

    // ---- read parameters once per block ----
    const auto order = permFromIndex ((int) v (PID::order));
    const bool on[9] = { v (PID::lowOn) > 0.5f, v (PID::dynOn) > 0.5f, v (PID::colOn) > 0.5f, v (PID::eqOn) > 0.5f,
                         v (PID::punOn) > 0.5f, v (PID::detOn) > 0.5f, v (PID::spcOn) > 0.5f, v (PID::clpOn) > 0.5f, v (PID::limOn) > 0.5f };
    const float dynAmt[4] = { v (PID::dynB0) * 0.01f, v (PID::dynB1) * 0.01f, v (PID::dynB2) * 0.01f, v (PID::dynB3) * 0.01f };
    const float detAmt[3] = { v (PID::detLow) * 0.01f, v (PID::detMid) * 0.01f, v (PID::detHigh) * 0.01f };
    limiter.setAlgorithm ((int) v (PID::limAlgo));

    // ---- oversampled processing ----
    dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), 2, (size_t) n);
    auto up = os->processSamplesUp (block);
    float* oL = up.getChannelPointer (0);
    float* oR = up.getChannelPointer (1);
    const int on2 = (int) up.getNumSamples();

    for (int start = 0; start < on2; start += 32)
    {
        const int len = jmin (32, on2 - start);
        float* a = oL + start; float* b = oR + start;

        if (on[0]) lowEnd.process (a, b, len, v (PID::lowCut), (int) v (PID::lowSlope), v (PID::bassWeight), (int) v (PID::bassFreq),
                                   v (PID::grip) * 0.01f, v (PID::harm) * 0.01f);

        for (int m : order)
        {
            switch (m)
            {
                case kMultiband:   if (on[1]) multiband.process (a, b, len, dynAmt, v (PID::dynIn), v (PID::dynOut)); break;
                case kColour: if (on[2]) colour.process (a, b, len, v (PID::colDrive) * 0.01f, (int) v (PID::colMode), v (PID::colLo) * 0.01f,
                                                          v (PID::colHi) * 0.01f, v (PID::colBias) * 0.01f, (int) v (PID::colIps),
                                                          v (PID::colMix) * 0.01f, v (PID::colOut)); break;
                case kMeq:    if (on[3]) meq.process (a, b, len, v (PID::eqBass), v (PID::eqBody), v (PID::eqAir), v (PID::eqTilt),
                                                      v (PID::eqLowHz), v (PID::eqHighHz), (int) v (PID::eqBodyQ)); break;
                case kPunch: if (on[4]) punch.process (a, b, len, v (PID::punAmount) * 0.01f, v (PID::punFocus) * 0.01f, v (PID::punInt) * 0.01f); break;
                default: break;
            }
        }

        if (on[5]) detail.process (a, b, len, detAmt, v (PID::detSmLo) * 0.01f, v (PID::detSmHi) * 0.01f);
        if (on[6]) space.process (a, b, len, v (PID::spcWidth) * 0.01f, v (PID::spcHalo) * 0.01f, v (PID::spcMonoBass) > 0.5f, v (PID::spcMonoHz));
        if (on[7]) clipper.process (a, b, len, v (PID::clpDrive), (int) v (PID::clpMode) == 1, (int) v (PID::clpChar) == 1, v (PID::clpOut));
    }
    os->processSamplesDown (block);

    // ---- limiter at the base rate (true-peak aware) ----
    if (on[8]) limiter.process (L, R, n, v (PID::limGain), v (PID::limRelease), v (PID::limCeiling), v (PID::limTP) > 0.5f, v (PID::limLink) * 0.01f);
    else       limiter.process (L, R, n, 0.0f, 100.0f, 24.0f, false, 0.0f);   // keeps latency constant

    // ---- master mix, bypass, output gain, mono check ----
    mixSm.setTargetValue (v (PID::mix) * 0.01f);
    bypassSm.setTargetValue (v (PID::bypass) > 0.5f ? 1.0f : 0.0f);
    outSm.setTargetValue (mdsp::dbToGain (v (PID::outGain)));
    const bool monoCheck = on[6] && v (PID::spcMonoCheck) > 0.5f;
    const float* dL = dryBuf.getReadPointer (0);
    const float* dR = dryBuf.getReadPointer (1);

    for (int i = 0; i < n; ++i)
    {
        const float m = mixSm.getNextValue(), byp = bypassSm.getNextValue(), og = outSm.getNextValue();
        float l = (dL[i] * (1.0f - m) + L[i] * m) * og;
        float r = (dR[i] * (1.0f - m) + R[i] * m) * og;
        l = l * (1.0f - byp) + dL[i] * byp;
        r = r * (1.0f - byp) + dR[i] * byp;
        if (monoCheck) { const float mm = 0.5f * (l + r); l = r = mm; }
        L[i] = l; R[i] = r;
    }

    // ---- Auto Learn: reference preview replaces the output ----
    if (refPlay.load())
    {
        const SpinLock::ScopedTryLockType lock (refLock);
        if (lock.isLocked() && ! refL.empty())
        {
            int pos = refPos.load();
            const int st = jlimit (0, (int) refL.size() - 1, refStart.load());
            const int en = jlimit (st + 1, (int) refL.size(), refEnd.load());
            for (int i = 0; i < n; ++i)
            {
                if (pos >= en || pos < st)
                {
                    if (refLoop.load() || pos < st) pos = st;
                    else { refPlay = false; for (int j = i; j < n; ++j) L[j] = R[j] = 0.0f; break; }
                }
                L[i] = refL[(size_t) pos]; R[i] = refR[(size_t) pos]; ++pos;
            }
            refPos = pos;
        }
    }

    // ---- meters ----
    loudness.process (L, R, n);
    pushFifo (fifoOut, fifoOutBuf, L, R, n);
    pushStereo (fifoSt, fifoStL, fifoStR, L, R, n);

    float pk[2] = { 0, 0 };
    for (int i = 0; i < n; ++i)
    {
        pk[0] = jmax (pk[0], std::abs (L[i])); pk[1] = jmax (pk[1], std::abs (R[i]));
        rmsAcc[0] = rmsCoef * rmsAcc[0] + (1 - rmsCoef) * L[i] * L[i];
        rmsAcc[1] = rmsCoef * rmsAcc[1] + (1 - rmsCoef) * R[i] * R[i];
        corrLR = corrCoef * corrLR + (1 - corrCoef) * L[i] * R[i];
        corrLL = corrCoef * corrLL + (1 - corrCoef) * L[i] * L[i];
        corrRR = corrCoef * corrRR + (1 - corrCoef) * R[i] * R[i];
    }
    for (int c = 0; c < 2; ++c)
    {
        if (pk[c] > peak[c].load()) peak[c] = pk[c];
        if (pk[c] > levelPeak[c].load()) levelPeak[c] = pk[c];
        rms[c] = std::sqrt (rmsAcc[c]);
    }
    const float den = std::sqrt (corrLL * corrRR);
    correlation = den > 1.0e-9f ? jlimit (-1.0f, 1.0f, corrLR / den) : 1.0f;

    // true peak (4x interpolation)
    float tpc[2] = { 0, 0 }, dummy = 0;
    for (int i = 0; i < n; ++i)
    {
        tpc[0] = jmax (tpc[0], meterTp.push (0, L[i], dummy, true));
        tpc[1] = jmax (tpc[1], meterTp.push (1, R[i], dummy, true));
        meterTp.advance();
    }
    for (int c = 0; c < 2; ++c) if (tpc[c] > levelTp[c].load()) levelTp[c] = tpc[c];
    const float tp = jmax (tpc[0], tpc[1]);
    const float tpDb = mdsp::gainToDb (tp);
    if (tpDb > truePeakMax.load()) truePeakMax = tpDb;
}

//==============================================================================
void MateoMasteringAudioProcessor::resetAllParameters()
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            if (r->getParameterID() != PID::order)
            {
                r->beginChangeGesture();
                r->setValueNotifyingHost (r->getDefaultValue());
                r->endChangeGesture();
            }
}

void MateoMasteringAudioProcessor::moveModule (int module, int direction)
{
    auto perm = permFromIndex ((int) v (PID::order));
    const auto it = std::find (perm.begin(), perm.end(), module);
    const int pos = (int) std::distance (perm.begin(), it);
    const int np = pos + direction;
    if (np < 0 || np > 3) return;
    std::swap (perm[(size_t) pos], perm[(size_t) np]);

    auto* prm = apvts.getParameter (PID::order);
    prm->beginChangeGesture();
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) indexFromPerm (perm)));
    prm->endChangeGesture();
}

//==============================================================================
// Auto Learn helpers, A/B, undo / redo
//==============================================================================
void MateoMasteringAudioProcessor::startRecording (int mode, bool waitForSignal)
{
    recMode = 0;
    recCount = 0;
    recStarted = false;
    recWaitSignal = waitForSignal;
    recMode = mode;
}

void MateoMasteringAudioProcessor::setPreviewAudio (const AudioBuffer<float>& b)
{
    refPlay = false;
    const SpinLock::ScopedLockType lock (refLock);
    refL.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    refR.assign (b.getReadPointer (jmin (1, b.getNumChannels() - 1)), b.getReadPointer (jmin (1, b.getNumChannels() - 1)) + b.getNumSamples());
    refStart = 0; refEnd = b.getNumSamples(); refPos = 0;
}

void MateoMasteringAudioProcessor::restoreState (const ValueTree& t)
{
    if (! t.isValid()) return;
    auto copy = t.createCopy();
    // keep the analyzer layout (view settings are not part of A/B)
    for (auto* prop : { "anLayout", "anExpanded", "anView0", "anView1", "anView2", "anView3" })
        if (apvts.state.hasProperty (prop)) copy.setProperty (prop, apvts.state.getProperty (prop), nullptr);
    apvts.replaceState (copy);
}

MateoMasteringAudioProcessor::Snapshot MateoMasteringAudioProcessor::makeSnapshot()
{
    return { captureState(), slots[0].createCopy(), slots[1].createCopy(), activeSlot };
}

void MateoMasteringAudioProcessor::loadSnapshot (const Snapshot& s)
{
    slots[0] = s.a; slots[1] = s.b; activeSlot = s.active;
    restoreState (s.current);
}

void MateoMasteringAudioProcessor::selectSlot (int s)
{
    s = jlimit (0, 1, s);
    if (s == activeSlot) return;
    slots[activeSlot] = captureState();
    if (! slots[s].isValid()) slots[s] = captureState();
    activeSlot = s;
    restoreState (slots[s]);
}

void MateoMasteringAudioProcessor::copyActiveToOther()
{
    undoStack.push_back (makeSnapshot()); redoStack.clear();
    slots[1 - activeSlot] = captureState();
}

void MateoMasteringAudioProcessor::applyProposalToB (const ValueTree& proposal)
{
    undoStack.push_back (makeSnapshot()); redoStack.clear();
    slots[0] = activeSlot == 0 ? captureState() : slots[0];
    if (! slots[0].isValid()) slots[0] = captureState();
    slots[1] = proposal.createCopy();
    activeSlot = 1;
    restoreState (proposal);
}

void MateoMasteringAudioProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (makeSnapshot());
    auto s = undoStack.back(); undoStack.pop_back();
    loadSnapshot (s);
}

void MateoMasteringAudioProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (makeSnapshot());
    auto s = redoStack.back(); redoStack.pop_back();
    loadSnapshot (s);
}

void MateoMasteringAudioProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void MateoMasteringAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* MateoMasteringAudioProcessor::createEditor()
{
    return new MateoMasteringAudioProcessorEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MateoMasteringAudioProcessor();
}
