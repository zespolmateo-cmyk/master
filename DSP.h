#pragma once
// Mateo Mastering Procesor - DSP building blocks and processing modules.
// All modules process stereo (L,R) blocks at the oversampled rate.

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <cmath>
#include <complex>
#include <atomic>
#include <algorithm>

namespace mdsp
{
constexpr double kTwoPi = 6.283185307179586;
constexpr double kSqrtHalf = 0.7071067811865476;

inline float dbToGain (float db) noexcept   { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept    { return 20.0f * std::log10 (g + 1.0e-9f); }

//==============================================================================
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] {}, z2[2] {};

    inline float process (int c, float xf) noexcept
    {
        const double x = xf;
        const double y = b0 * x + z1[c];
        z1[c] = b1 * x - a1 * y + z2[c];
        z2[c] = b2 * x - a2 * y;
        return (float) y;
    }

    void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }
    void identity() noexcept { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
    }

    static double w (double sr, double f) noexcept { return kTwoPi * std::min (f, sr * 0.48) / sr; }

    void peak (double sr, double f, double q, double db) noexcept
    {
        const double A = std::pow (10.0, db / 40.0), w0 = w (sr, f), c = std::cos (w0), al = std::sin (w0) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double sr, double f, double q, double db) noexcept
    {
        const double A = std::pow (10.0, db / 40.0), w0 = w (sr, f), c = std::cos (w0), al = std::sin (w0) / (2 * q);
        const double k = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + k), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - k),
             (A + 1) + (A - 1) * c + k, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - k);
    }
    void highShelf (double sr, double f, double q, double db) noexcept
    {
        const double A = std::pow (10.0, db / 40.0), w0 = w (sr, f), c = std::cos (w0), al = std::sin (w0) / (2 * q);
        const double k = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
             (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
    }
    void lowpass (double sr, double f, double q) noexcept
    {
        const double w0 = w (sr, f), c = std::cos (w0), al = std::sin (w0) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass (double sr, double f, double q) noexcept
    {
        const double w0 = w (sr, f), c = std::cos (w0), al = std::sin (w0) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void allpass (double sr, double f, double q) noexcept
    {
        const double w0 = w (sr, f), c = std::cos (w0), al = std::sin (w0) / (2 * q);
        set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al);
    }

    /** Magnitude in dB at frequency f (used by the editor to draw curves). */
    double magnitudeDb (double sr, double f) const noexcept
    {
        const double ww = kTwoPi * f / sr;
        const std::complex<double> z1c = std::polar (1.0, -ww), z2c = std::polar (1.0, -2 * ww);
        const auto num = b0 + b1 * z1c + b2 * z2c;
        const auto den = 1.0 + a1 * z1c + a2 * z2c;
        return 20.0 * std::log10 (std::abs (num / den) + 1e-12);
    }
};

/** Linkwitz-Riley 4th-order crossover (LP + HP sum to an all-pass). */
struct LR4
{
    Biquad lp1, lp2, hp1, hp2;
    void set (double sr, double f) noexcept
    {
        lp1.lowpass (sr, f, kSqrtHalf);  lp2.lowpass (sr, f, kSqrtHalf);
        hp1.highpass (sr, f, kSqrtHalf); hp2.highpass (sr, f, kSqrtHalf);
    }
    void reset() noexcept { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
    inline void split (int c, float x, float& lo, float& hi) noexcept
    {
        lo = lp2.process (c, lp1.process (c, x));
        hi = hp2.process (c, hp1.process (c, x));
    }
};

struct Env
{
    float a = 0, r = 0, v = 0;
    void set (double sr, double atkMs, double relMs) noexcept
    {
        a = (float) std::exp (-1.0 / (atkMs * 0.001 * sr));
        r = (float) std::exp (-1.0 / (relMs * 0.001 * sr));
    }
    inline float process (float x) noexcept
    {
        x = std::abs (x);
        v = x > v ? a * v + (1 - a) * x : r * v + (1 - r) * x;
        return v;
    }
    void reset() noexcept { v = 0; }
};

/** Smooths a parameter per processing chunk and reports when coefficients must be recomputed. */
struct Param
{
    float cur = 0, target = 0, lastSet = 1.0e9f;
    void snap (float v) noexcept { cur = target = v; lastSet = 1.0e9f; }
    bool step (float t, float k = 0.3f) noexcept
    {
        target = t;
        cur += (target - cur) * k;
        if (std::abs (cur - target) < 1.0e-4f) cur = target;
        if (std::abs (cur - lastSet) > 1.0e-4f) { lastSet = cur; return true; }
        return false;
    }
};

inline float softKneeGR (float over, float ratio, float knee) noexcept
{
    const float slope = 1.0f - 1.0f / ratio;
    if (over <= -knee * 0.5f) return 0.0f;
    if (over >= knee * 0.5f)  return over * slope;
    const float t = over + knee * 0.5f;
    return slope * t * t / (2.0f * knee);
}

//==============================================================================
// LOW END: low cut, bass weight shelf, low-band "grip" compression + harmonics
//==============================================================================
struct LowEnd
{
    double sr = 96000;
    Biquad hpA, hpB, shelf;
    LR4 xo;
    Env env;
    Param pCut, pWeight;
    int lastSlope = -1, lastFreqIdx = -1;
    std::atomic<float> grMeter { 0 };

    void prepare (double s) { sr = s; xo.set (sr, 150.0); env.set (sr, 6.0, 110.0); reset(); }
    void reset() { hpA.reset(); hpB.reset(); shelf.reset(); xo.reset(); env.reset(); lastSlope = lastFreqIdx = -1; pCut.snap (30); pWeight.snap (0); }

    void process (float* L, float* R, int n, float cutHz, int slope, float weightDb, int freqIdx, float grip, float harm)
    {
        static constexpr float freqs[] = { 85.0f, 125.0f, 200.0f };
        if (pCut.step (cutHz) || slope != lastSlope)
        {
            if (slope == 1) hpA.highpass (sr, pCut.cur, kSqrtHalf);
            else            { hpA.highpass (sr, pCut.cur, 0.5412); hpB.highpass (sr, pCut.cur, 1.3066); }
            if (slope != lastSlope) { hpA.reset(); hpB.reset(); }
            lastSlope = slope;
        }
        if (pWeight.step (weightDb) || freqIdx != lastFreqIdx)
        {
            shelf.lowShelf (sr, freqs[juce::jlimit (0, 2, freqIdx)], 0.8, pWeight.cur);
            lastFreqIdx = freqIdx;
        }

        const float ratio = 1.0f + 3.0f * grip;
        const float makeup = grip * 3.0f;
        const float k = 1.0f + 4.0f * harm;
        const float harmComp = dbToGain (harm * 2.5f);
        float gr = 0;

        for (int i = 0; i < n; ++i)
        {
            float lo[2], hi[2];
            float* ch[2] = { L, R };
            for (int c = 0; c < 2; ++c)
            {
                float x = ch[c][i];
                if (slope > 0) x = hpA.process (c, x);
                if (slope == 2) x = hpB.process (c, x);
                x = shelf.process (c, x);
                xo.split (c, x, lo[c], hi[c]);
            }

            const float lvl = gainToDb (env.process (std::max (std::abs (lo[0]), std::abs (lo[1]))));
            const float g = grip > 0.001f ? softKneeGR (lvl + 24.0f, ratio, 6.0f) : 0.0f;
            gr = std::max (gr, g);
            const float gain = dbToGain (makeup - g);

            for (int c = 0; c < 2; ++c)
            {
                float l = lo[c] * gain;
                if (harm > 0.001f) l = std::tanh (k * l) / k * harmComp;
                ch[c][i] = l + hi[c];
            }
        }
        grMeter = std::max (grMeter.load(), gr);
    }
};

//==============================================================================
// MULTIBAND: 4-band compressor / expander
//==============================================================================
struct Multiband
{
    double sr = 96000;
    LR4 x1, x2, x3;
    Biquad apLowPath, apHighPath;   // phase compensation
    Env env[4];
    std::atomic<float> grMeter[4] { {0}, {0}, {0}, {0} };

    void prepare (double s)
    {
        sr = s;
        x1.set (sr, 120.0); x2.set (sr, 1000.0); x3.set (sr, 5000.0);
        apLowPath.allpass (sr, 5000.0, kSqrtHalf);
        apHighPath.allpass (sr, 120.0, kSqrtHalf);
        env[0].set (sr, 15, 220); env[1].set (sr, 10, 160); env[2].set (sr, 5, 110); env[3].set (sr, 3, 80);
        reset();
    }
    void reset() { x1.reset(); x2.reset(); x3.reset(); apLowPath.reset(); apHighPath.reset(); for (auto& e : env) e.reset(); }

    static float bandGainDb (float lvl, float a) noexcept
    {
        if (a > 0.0f)
            return a * 3.0f - softKneeGR (lvl + 24.0f, 1.0f + 3.0f * a, 6.0f);
        if (a < 0.0f)
        {
            const float under = -36.0f - lvl;
            return under > 0.0f ? -std::min (24.0f, under * -a * 1.5f) : 0.0f;
        }
        return 0.0f;
    }

    void process (float* L, float* R, int n, const float amt[4], float inDb, float outDb)
    {
        const float gin = dbToGain (inDb), gout = dbToGain (outDb);
        float gr[4] {};
        float* ch[2] = { L, R };

        for (int i = 0; i < n; ++i)
        {
            float b[4][2];
            for (int c = 0; c < 2; ++c)
            {
                float lo, hi;
                x2.split (c, ch[c][i] * gin, lo, hi);
                lo = apLowPath.process (c, lo);
                hi = apHighPath.process (c, hi);
                x1.split (c, lo, b[0][c], b[1][c]);
                x3.split (c, hi, b[2][c], b[3][c]);
            }
            float sum[2] { 0, 0 };
            for (int k = 0; k < 4; ++k)
            {
                const float lvl = gainToDb (env[k].process (std::max (std::abs (b[k][0]), std::abs (b[k][1]))));
                const float gdb = bandGainDb (lvl, amt[k]);
                gr[k] = std::max (gr[k], amt[k] > 0 ? std::max (0.0f, amt[k] * 3.0f - gdb) : -gdb);
                const float g = dbToGain (gdb);
                sum[0] += b[k][0] * g; sum[1] += b[k][1] * g;
            }
            L[i] = sum[0] * gout; R[i] = sum[1] * gout;
        }
        for (int k = 0; k < 4; ++k) grMeter[k] = std::max (grMeter[k].load(), gr[k]);
    }
};

//==============================================================================
// COLOUR: saturation (tube / tape / iron) with low/high drive tilt
//==============================================================================
struct Colour
{
    double sr = 96000;
    Biquad preLo, preHi, postLo, postHi, tapeBump, tapeLp, dc;
    Param pLo, pHi;
    int lastIps = -1;

    void prepare (double s) { sr = s; dc.highpass (sr, 8.0, kSqrtHalf); reset(); }
    void reset()
    {
        for (auto* b : { &preLo, &preHi, &postLo, &postHi, &tapeBump, &tapeLp, &dc }) b->reset();
        pLo.snap (0); pHi.snap (0); lastIps = -1;
    }

    void process (float* L, float* R, int n, float drive, int mode, float loDrive, float hiDrive,
                  float bias, int ips, float mix, float outDb)
    {
        if (pLo.step (loDrive))
        {
            preLo.lowShelf (sr, 200.0, 0.7, pLo.cur * 12.0);
            postLo.lowShelf (sr, 200.0, 0.7, -pLo.cur * 12.0);
        }
        if (pHi.step (hiDrive))
        {
            preHi.highShelf (sr, 4000.0, 0.7, pHi.cur * 12.0);
            postHi.highShelf (sr, 4000.0, 0.7, -pHi.cur * 12.0);
        }
        if (ips != lastIps)
        {
            tapeBump.peak (sr, ips == 0 ? 60.0 : 100.0, 1.0, ips == 0 ? 1.6 : 1.0);
            tapeLp.lowpass (sr, ips == 0 ? 15000.0 : 21000.0, kSqrtHalf);
            lastIps = ips;
        }

        const float g = dbToGain (drive * 24.0f);
        const float b = juce::jlimit (-0.5f, 0.5f, 0.12f + bias * 0.35f);
        const float tb = std::tanh (b);
        const float slope0 = 1.0f - tb * tb;    // small-signal gain of tanh(x+b)
        const float gout = dbToGain (outDb);
        float* ch[2] = { L, R };

        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                const float dry = ch[c][i];
                float s = preHi.process (c, preLo.process (c, dry)) * g;

                switch (mode)
                {
                    case 0:  s = (std::tanh (s + b) - tb) / slope0; break;                        // tube
                    case 1:  s = 0.63662f * std::atan (1.5708f * s); break;                       // tape
                    default: s = std::abs (s) < 1.5f ? s - s * s * s / 6.75f : (s > 0 ? 1.0f : -1.0f); // iron
                }
                s /= g;
                s = postHi.process (c, postLo.process (c, s));
                if (mode == 1) s = tapeLp.process (c, tapeBump.process (c, s));
                s = dc.process (c, s);
                ch[c][i] = (dry * (1.0f - mix) + s * mix) * gout;
            }
    }
};

//==============================================================================
// MEQ: bass shelf, body bell, air shelf, tilt
//==============================================================================
struct MEQ
{
    double sr = 96000;
    Biquad bass, body, air, tiltLo, tiltHi;
    Param pBass, pBody, pAir, pTilt, pLowHz, pHighHz;
    int lastQ = -1;

    void prepare (double s) { sr = s; reset(); }
    void reset()
    {
        for (auto* b : { &bass, &body, &air, &tiltLo, &tiltHi }) b->reset();
        for (auto* p : { &pBass, &pBody, &pAir, &pTilt }) p->snap (0);
        pLowHz.snap (80); pHighHz.snap (10000); lastQ = -1;
    }

    static constexpr double bodyQ (int i) { return i == 0 ? 0.5 : (i == 1 ? 0.9 : 1.6); }

    void updateCoefficients (double s, Biquad& b1, Biquad& b2, Biquad& b3, Biquad& t1, Biquad& t2,
                             float bassDb, float bodyDb, float airDb, float tilt, float lowHz, float highHz, int q) const
    {
        b1.lowShelf (s, lowHz, 0.7, bassDb);
        b2.peak (s, 300.0, bodyQ (q), bodyDb);
        b3.highShelf (s, highHz, 0.7, airDb);
        t1.lowShelf (s, 1000.0, 0.5, -tilt * 0.5);
        t2.highShelf (s, 1000.0, 0.5, tilt * 0.5);
    }

    void process (float* L, float* R, int n, float bassDb, float bodyDb, float airDb, float tilt, float lowHz, float highHz, int q)
    {
        bool ch = false;
        ch |= pBass.step (bassDb); ch |= pBody.step (bodyDb); ch |= pAir.step (airDb);
        ch |= pTilt.step (tilt); ch |= pLowHz.step (lowHz); ch |= pHighHz.step (highHz);
        if (ch || q != lastQ)
        {
            updateCoefficients (sr, bass, body, air, tiltLo, tiltHi, pBass.cur, pBody.cur, pAir.cur, pTilt.cur, pLowHz.cur, pHighHz.cur, q);
            lastQ = q;
        }
        float* chs[2] = { L, R };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                chs[c][i] = tiltHi.process (c, tiltLo.process (c, air.process (c, body.process (c, bass.process (c, chs[c][i])))));
    }
};

//==============================================================================
// PUNCH: parallel "impact" compression with focus EQ
//==============================================================================
struct Punch
{
    double sr = 96000;
    Biquad hp, fLow, fPres;
    Env env;
    Param pFocus;
    std::atomic<float> grMeter { 0 };

    void prepare (double s) { sr = s; hp.highpass (sr, 35.0, kSqrtHalf); env.set (sr, 8.0, 90.0); reset(); }
    void reset() { hp.reset(); fLow.reset(); fPres.reset(); env.reset(); pFocus.snap (0); fLow.identity(); fPres.identity(); pFocus.lastSet = 1e9f; }

    void process (float* L, float* R, int n, float amount, float focus, float intensity)
    {
        if (pFocus.step (focus))
        {
            fLow.peak (sr, 90.0, 0.8, std::max (0.0f, -pFocus.cur) * 9.0);
            fPres.peak (sr, 2500.0, 0.7, std::max (0.0f, pFocus.cur) * 9.0);
        }
        const float thr = -18.0f - intensity * 18.0f;
        const float ratio = 4.0f + 12.0f * intensity;
        const float makeup = -thr * (1.0f - 1.0f / ratio) * 0.6f;
        const float wet = amount * 0.5f;
        const float norm = 1.0f / (1.0f + amount * 0.3f);
        float gr = 0;

        for (int i = 0; i < n; ++i)
        {
            float p[2];
            p[0] = fPres.process (0, fLow.process (0, hp.process (0, L[i])));
            p[1] = fPres.process (1, fLow.process (1, hp.process (1, R[i])));
            const float lvl = gainToDb (env.process (std::max (std::abs (p[0]), std::abs (p[1]))));
            const float g = softKneeGR (lvl - thr, ratio, 4.0f);
            gr = std::max (gr, g);
            const float gain = dbToGain (makeup - g) * wet;
            L[i] = (L[i] + p[0] * gain) * norm;
            R[i] = (R[i] + p[1] * gain) * norm;
        }
        grMeter = std::max (grMeter.load(), gr);
    }
};

//==============================================================================
// DETAIL: 3-band transient shaper + smoothing
//==============================================================================
struct Detail
{
    double sr = 96000;
    LR4 x1, x2;
    Biquad ap1;
    Env fast[3], slow[3];

    void prepare (double s)
    {
        sr = s;
        x1.set (sr, 200.0); x2.set (sr, 3000.0); ap1.allpass (sr, 200.0, kSqrtHalf);
        for (int k = 0; k < 3; ++k) { fast[k].set (sr, 0.5, 30.0); slow[k].set (sr, 20.0, 200.0); }
        reset();
    }
    void reset() { x1.reset(); x2.reset(); ap1.reset(); for (int k = 0; k < 3; ++k) { fast[k].reset(); slow[k].reset(); } }

    void process (float* L, float* R, int n, const float amt[3], float smoothLo, float smoothHi)
    {
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            float b[3][2];
            for (int c = 0; c < 2; ++c)
            {
                float lo, hi;
                x2.split (c, ch[c][i], lo, hi);
                x1.split (c, lo, b[0][c], b[1][c]);
                b[2][c] = ap1.process (c, hi);
            }
            float sum[2] { 0, 0 };
            for (int k = 0; k < 3; ++k)
            {
                const float x = std::max (std::abs (b[k][0]), std::abs (b[k][1]));
                const float f = gainToDb (fast[k].process (x)), s = gainToDb (slow[k].process (x));
                float gdb = amt[k] * juce::jlimit (0.0f, 15.0f, f - s) * 0.8f;
                const float sm = k == 0 ? smoothLo : (k == 2 ? smoothHi : 0.0f);
                if (sm > 0.0f) gdb -= std::min (8.0f, std::max (0.0f, s + 30.0f) * sm * 0.35f);
                const float g = dbToGain (gdb);
                sum[0] += b[k][0] * g; sum[1] += b[k][1] * g;
            }
            L[i] = sum[0]; R[i] = sum[1];
        }
    }
};

//==============================================================================
// SPACE: stereo width, halo (side air), mono bass
//==============================================================================
struct Space
{
    double sr = 96000;
    LR4 xo;
    Biquad halo;
    Param pHalo, pMonoHz;

    void prepare (double s) { sr = s; reset(); }
    void reset() { xo.reset(); halo.reset(); pHalo.snap (0); pMonoHz.snap (120); xo.set (sr, 120.0); halo.identity(); pHalo.lastSet = 1e9f; }

    void process (float* L, float* R, int n, float width, float haloAmt, bool monoBass, float monoHz)
    {
        if (pHalo.step (haloAmt)) halo.highShelf (sr, 6000.0, 0.7, pHalo.cur * 6.0);
        if (pMonoHz.step (monoHz)) xo.set (sr, pMonoHz.cur);

        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            float s = 0.5f * (L[i] - R[i]);
            if (monoBass) { float lo, hi; xo.split (0, s, lo, hi); s = hi; }
            s = halo.process (0, s * width);
            L[i] = m + s; R[i] = m - s;
        }
    }
};

//==============================================================================
// CLIPPER
//==============================================================================
struct Clipper
{
    Biquad dc;
    std::atomic<float> grMeter { 0 };
    void prepare (double sr) { dc.highpass (sr, 6.0, kSqrtHalf); dc.reset(); }
    void reset() { dc.reset(); }

    void process (float* L, float* R, int n, float driveDb, bool hard, bool colour, float outDb)
    {
        const float g = dbToGain (driveDb), go = dbToGain (outDb);
        float maxRed = 1.0f;
        float* ch[2] = { L, R };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                float x = ch[c][i] * g;
                if (colour) x = dc.process (c, x + 0.06f * x * std::abs (x) * (x > 0 ? 1.0f : 0.5f));
                const float ax = std::abs (x);
                float y;
                if (hard) y = juce::jlimit (-1.0f, 1.0f, x);
                else      y = ax < 0.75f ? x : std::copysign (0.75f + 0.25f * std::tanh ((ax - 0.75f) / 0.25f), x);
                if (ax > 1.0e-6f) maxRed = std::min (maxRed, std::abs (y) / ax);
                ch[c][i] = y * go;
            }
        grMeter = std::max (grMeter.load(), -gainToDb (maxRed));
    }
};

//==============================================================================
// True-peak detector: 4x polyphase windowed-sinc interpolation (16 taps, 8 samples latency)
//==============================================================================
struct TruePeakDetector
{
    static constexpr int taps = 16, latency = 8;
    float h[3][taps] {};
    float hist[2][taps] {};
    int pos = 0;

    TruePeakDetector()
    {
        for (int k = 1; k <= 3; ++k)
        {
            double sum = 0;
            for (int j = 0; j < taps; ++j)
            {
                const double a = 8.0 - k / 4.0 - j;
                const double sinc = std::abs (a) < 1e-9 ? 1.0 : std::sin (3.141592653589793 * a) / (3.141592653589793 * a);
                const double win = 0.5 + 0.5 * std::cos (3.141592653589793 * a / 8.5);
                h[k - 1][j] = (float) (sinc * win);
                sum += sinc * win;
            }
            for (int j = 0; j < taps; ++j) h[k - 1][j] = (float) (h[k - 1][j] / sum);
        }
    }

    void reset() noexcept { for (auto& c : hist) for (auto& v : c) v = 0.0f; pos = 0; }

    /** Push one sample per channel. Returns the delayed (by 8) sample in 'delayed' and the 4x peak around it. */
    inline float push (int c, float x, float& delayed, bool interpolate) noexcept
    {
        hist[c][pos] = x;
        delayed = hist[c][(pos - latency + taps) % taps];
        float pk = std::abs (delayed);
        if (interpolate)
            for (int k = 0; k < 3; ++k)
            {
                float acc = 0;
                for (int j = 0; j < taps; ++j) acc += h[k][j] * hist[c][(pos - j + taps) % taps];
                pk = std::max (pk, std::abs (acc));
            }
        return pk;
    }
    void advance() noexcept { pos = (pos + 1) % taps; }
};

//==============================================================================
// LIMITER: look-ahead brick wall (min-hold + release + box smoothing), 3 engines
//==============================================================================
struct Limiter
{
    double sr = 96000;
    int Lmax = 1, L = 1, algo = -1;
    std::vector<float> delay[2];
    int dPos = 0;

    // monotonic deque for sliding minimum (per channel)
    std::vector<float> dqVal[2];
    std::vector<long long> dqIdx[2];
    int dqHead[2] {}, dqTail[2] {};
    long long sampleIdx = 0;

    std::vector<float> box[2];
    double boxSum[2] {};
    int boxPos = 0;

    std::vector<float> gDelay[2];
    int gPos = 0;

    float rel[2] { 1, 1 };
    TruePeakDetector tpd;
    static constexpr int extra = 8;    // keeps gain flat across the true-peak interpolation span
    float relCoef = 0.999f, relCoefSlow = 0.9999f;
    std::atomic<float> grMeter { 0 };

    void prepare (double s, int lookaheadMaxSamples)
    {
        sr = s; Lmax = lookaheadMaxSamples;
        for (int c = 0; c < 2; ++c)
        {
            delay[c].assign ((size_t) (Lmax + extra), 0.0f);
            dqVal[c].assign ((size_t) (Lmax + 2 * extra + 4), 1.0f);
            dqIdx[c].assign ((size_t) (Lmax + 2 * extra + 4), 0);
            box[c].assign ((size_t) Lmax, 1.0f);
            gDelay[c].assign ((size_t) Lmax, 1.0f);
        }
        algo = -1;
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (delay[c].begin(), delay[c].end(), 0.0f);
            std::fill (box[c].begin(), box[c].end(), 1.0f);
            std::fill (gDelay[c].begin(), gDelay[c].end(), 1.0f);
            dqHead[c] = dqTail[c] = 0;
            boxSum[c] = (double) L;
            rel[c] = 1.0f;
        }
        dPos = boxPos = gPos = 0; sampleIdx = 0;
        tpd.reset();
    }

    void setAlgorithm (int a)
    {
        if (a == algo) return;
        algo = a;
        const double ms = a == 0 ? 5.0 : (a == 1 ? 1.0 : 3.0);       // clean / fast / dense
        L = juce::jlimit (1, Lmax, (int) std::round (ms * 0.001 * sr));
        reset();
    }

    inline float slidingMin (int c, float v) noexcept
    {
        auto& vals = dqVal[c]; auto& idx = dqIdx[c];
        const int cap = (int) vals.size();
        int& h = dqHead[c]; int& t = dqTail[c];
        while (t != h && vals[(size_t) ((t - 1 + cap) % cap)] >= v) t = (t - 1 + cap) % cap;
        vals[(size_t) t] = v; idx[(size_t) t] = sampleIdx; t = (t + 1) % cap;
        while (idx[(size_t) h] <= sampleIdx - (L + 2 * extra)) h = (h + 1) % cap;   // hold covers +/- extra around peaks
        return vals[(size_t) h];
    }

    void process (float* Lc, float* Rc, int n, float preDb, float releaseMs, float ceilingDb, bool truePeak, float link)
    {
        const float pre = dbToGain (preDb);
        const float ceil = dbToGain (ceilingDb - (truePeak ? 0.05f : 0.0f));
        const float relScale = algo == 1 ? 0.6f : (algo == 2 ? 0.35f : 1.0f);
        relCoef     = (float) std::exp (-1.0 / (releaseMs * relScale * 0.001 * sr));
        relCoefSlow = (float) std::exp (-1.0 / (releaseMs * 4.0 * 0.001 * sr));
        float minG = 1.0f;
        float* ch[2] = { Lc, Rc };
        const int gD = Lmax - L;    // align gain to fixed audio delay

        for (int i = 0; i < n; ++i)
        {
            float x[2], t[2];
            for (int c = 0; c < 2; ++c)
            {
                const float ax = tpd.push (c, ch[c][i] * pre, x[c], truePeak);
                t[c] = ax > ceil ? ceil / ax : 1.0f;
            }
            tpd.advance();
            const float tm = std::min (t[0], t[1]);
            float g[2];
            for (int c = 0; c < 2; ++c)
            {
                const float tl = link * tm + (1.0f - link) * t[c];
                const float h = slidingMin (c, tl);
                // release: instant attack, smooth recovery (dense = dual stage)
                if (h < rel[c]) rel[c] = h;
                else if (algo == 2) rel[c] = h - (h - rel[c]) * (rel[c] < 0.7f ? relCoef : relCoefSlow);
                else rel[c] = h - (h - rel[c]) * relCoef;
                // box smoothing
                boxSum[c] += rel[c] - box[c][(size_t) boxPos];
                box[c][(size_t) boxPos] = rel[c];
                g[c] = (float) (boxSum[c] / (double) L);
            }
            boxPos = (boxPos + 1) % L;
            ++sampleIdx;

            for (int c = 0; c < 2; ++c)
            {
                float gg = g[c];
                if (gD > 0)
                {
                    const float out = gDelay[c][(size_t) gPos];
                    gDelay[c][(size_t) gPos] = gg;
                    gg = out;
                }
                const float delayed = delay[c][(size_t) dPos];
                delay[c][(size_t) dPos] = x[c];
                const float y = juce::jlimit (-ceil, ceil, delayed * gg);
                ch[c][i] = y;
                minG = std::min (minG, gg);
            }
            if (gD > 0) gPos = (gPos + 1) % gD;
            dPos = (dPos + 1) % (Lmax - 1 + extra);
        }
        grMeter = std::max (grMeter.load(), -gainToDb (minG));
    }
};

//==============================================================================
// Loudness (ITU-R BS.1770 / EBU R128): momentary, short-term, integrated
//==============================================================================
struct Loudness
{
    Biquad shelf, hp;
    int blockLen = 4800, pos = 0;
    double acc = 0;
    std::array<double, 30> ring {};
    int ringCount = 0, ringIdx = 0;
    std::vector<double> histE, histN, histS, histSE;   // integrated + short-term (LRA) histograms
    std::atomic<float> momentary { -100 }, shortTerm { -100 }, integrated { -100 }, lra { 0 };

    void prepare (double sr)
    {
        shelf.highShelf (sr, 1681.974450955533, 0.7071752369554196, 3.999843853973347);
        hp.highpass (sr, 38.13547087602444, 0.5003270373238773);
        blockLen = (int) std::round (sr * 0.1);
        histE.assign (1000, 0.0); histN.assign (1000, 0.0);
        histS.assign (1000, 0.0); histSE.assign (1000, 0.0);
        reset();
    }

    void reset()
    {
        shelf.reset(); hp.reset(); pos = 0; acc = 0; ring.fill (0); ringCount = ringIdx = 0;
        std::fill (histE.begin(), histE.end(), 0.0); std::fill (histN.begin(), histN.end(), 0.0);
        std::fill (histS.begin(), histS.end(), 0.0); std::fill (histSE.begin(), histSE.end(), 0.0);
        momentary = -100; shortTerm = -100; integrated = -100; lra = 0;
    }

    static float lufs (double e) { return e > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (e)) : -100.0f; }

    void process (const float* L, const float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double l = hp.process (0, shelf.process (0, L[i]));
            const double r = hp.process (1, shelf.process (1, R != nullptr ? R[i] : L[i]));
            acc += l * l + r * r;
            if (++pos >= blockLen) { pushBlock (acc / blockLen); acc = 0; pos = 0; }
        }
    }

    void pushBlock (double e)
    {
        ring[(size_t) ringIdx] = e; ringIdx = (ringIdx + 1) % 30; ringCount = std::min (30, ringCount + 1);
        auto meanLast = [this] (int k)
        {
            k = std::min (k, ringCount); double s = 0;
            for (int j = 1; j <= k; ++j) s += ring[(size_t) ((ringIdx - j + 30) % 30)];
            return k > 0 ? s / k : 0.0;
        };
        const double m = meanLast (4);
        momentary = lufs (m);
        shortTerm = lufs (meanLast (30));

        // loudness range (EBU Tech 3342): short-term values, abs gate -70, rel gate -20 LU, 10th..95th percentile
        if (ringCount >= 30)
        {
            const double se = meanLast (30);
            const float sl = lufs (se);
            if (sl > -70.0f)
            {
                const int bin = juce::jlimit (0, 999, (int) ((sl + 70.0f) * 10.0f));
                histS[(size_t) bin] += 1.0; histSE[(size_t) bin] += se;
            }
            double tn = 0, te = 0;
            for (int b = 0; b < 1000; ++b) { tn += histS[(size_t) b]; te += histSE[(size_t) b]; }
            if (tn > 0)
            {
                const float rel = lufs (te / tn) - 20.0f;
                const int start = juce::jlimit (0, 999, (int) std::ceil ((rel + 70.0f) * 10.0f));
                double cnt = 0;
                for (int b = start; b < 1000; ++b) cnt += histS[(size_t) b];
                if (cnt > 0)
                {
                    double acc = 0; int p10 = -1, p95 = -1;
                    for (int b = start; b < 1000; ++b)
                    {
                        acc += histS[(size_t) b];
                        if (p10 < 0 && acc >= 0.10 * cnt) p10 = b;
                        if (p95 < 0 && acc >= 0.95 * cnt) { p95 = b; break; }
                    }
                    if (p10 >= 0 && p95 >= 0) lra = (float) (p95 - p10) * 0.1f;
                }
            }
        }

        if (ringCount >= 4)
        {
            const float lm = lufs (m);
            if (lm > -70.0f)
            {
                const int bin = juce::jlimit (0, 999, (int) ((lm + 70.0f) * 10.0f));
                histE[(size_t) bin] += m; histN[(size_t) bin] += 1.0;
            }
            double se = 0, sn = 0;
            for (int b = 0; b < 1000; ++b) { se += histE[(size_t) b]; sn += histN[(size_t) b]; }
            if (sn > 0)
            {
                const float rel = lufs (se / sn) - 10.0f;
                const int startBin = juce::jlimit (0, 999, (int) std::ceil ((rel + 70.0f) * 10.0f));
                double e2 = 0, n2 = 0;
                for (int b = startBin; b < 1000; ++b) { e2 += histE[(size_t) b]; n2 += histN[(size_t) b]; }
                if (n2 > 0) integrated = lufs (e2 / n2);
            }
        }
    }
};
} // namespace mdsp
