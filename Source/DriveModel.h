#pragma once
// LadderDrive v0.5: real-time version of the v5 analysis model (C reference) (same maths, same order, same tables).
// Knob laws are tables measured from 152 recordings (11 clock positions each, linear in between).
#include <cmath>
#include <array>
#include <algorithm>
#include <cstdint>
#include "DspBasics.h"   // ldsp::Biquad

namespace ldm
{
enum Idx
{
    PRE_HPF_HZ, SHELF_HZ, SHELF_DB, DRIVE_SW_DB, BIAS, LADDER_DRIVE, POLE_MIX,
    RES_LO, RES_HI, PEAK_FC_RATIO, PEAK_OUT_DB, TONE_LP_HZ, TONE_HP_HZ, TONE_FLOOR_DB,
    FET_DB, FET_BIAS, EQ_HZ, EQ_DB, EQ_Q, POST_LPF_HZ, POST_HPF_HZ, OUT_DB, SAT2_DB, M2, M3, M4, CLIP_P, OTA_ASYM, FET_ASYM,
    GAIN_TAB, FC_TAB = GAIN_TAB + 11, TONE_TAB = FC_TAB + 11, OUT_TAB = TONE_TAB + 11,
    PK_TAB = OUT_TAB + 11, RES_TAB = PK_TAB + 11,
    BIAS_DU = RES_TAB + 11, OASYM_DU, MID_LPF_HZ,
    OPEN_FROM, OPEN_FC_HZ, OPEN_LPF_HZ, OS4, COUNT   // v0.6.2: open voicing at fully open Filter; 4x core   // v0.6.1: Drive-up operating point, low-pass before the FET stage   // v0.6: Peak cutoff shift + resonance per Filter hour
};
using Globals = std::array<double, COUNT>;
struct Knobs { double gain, filter, tone, output; bool drive, peak; bool bright = false;   // v0.6.2: BRIGHT switch
               double lfoHz = 0; int lfoWave = 0; double lfoFilter = 0, lfoTone = 0;
               bool lfoKnob = true; };   // v0.6.6: true = the LFO turns the Filter/Tone knob (sweep kept inside 0..100 %); false = v0.6.5 (cutoff in octaves)   // v0.6.3 LFO: Hz, 0 sine 1 tri 2 S&H 3 square, amounts 0..1

// v0.6.3 LFO constants (identical in lab/dsp5.js)
constexpr double lfoOct = 3.0, lfoToneSpan = 0.5, lfoFmax = 20000.0;
constexpr int lfoNumDivs = 12;
inline const char* lfoDivName (int i) { static const char* n[lfoNumDivs] = { "4 bars", "2 bars", "1 bar", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" }; return n[std::clamp (i, 0, lfoNumDivs - 1)]; }
inline double lfoDivBeats (int i) { static const double b[lfoNumDivs] = { 16, 8, 4, 2, 4.0 / 3, 1, 2.0 / 3, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 }; return b[std::clamp (i, 0, lfoNumDivs - 1)]; }
inline int lfoDiv (double p) { return std::clamp ((int) std::lround (p * (lfoNumDivs - 1)), 0, lfoNumDivs - 1); }
constexpr double lfoFreeMin = 0.05, lfoFreeMax = 20.0;   // v0.6.5: musical LFO range (was up to 20 kHz); 1 Hz at the centre
inline double lfoHz (double p, bool sync, double bpm)   // free: 0 at the left end, then 0.05 .. 20 Hz (log)
{
    if (sync) return (bpm > 0 ? bpm : 120.0) / 60.0 / lfoDivBeats (lfoDiv (p));
    return p <= 0.0005 ? 0.0 : lfoFreeMin * std::pow (lfoFreeMax / lfoFreeMin, p);
}

// v0.6: stability limit of the zero-delay-feedback ladder (bilinear one-poles, g = tan(pi fc / fs)).
// Find the -180 degree loop frequency; k = 1 / (4 |loop gain|) there. Resonance is kept below it with a soft knee.
inline double ladLoop (const double* g, double w, double* mag)
{
    double ph = 0, m = 1;
    for (int i = 0; i < 4; ++i)
    {
        const double nr = g[i] * (1 + std::cos (w)), ni = -g[i] * std::sin (w);
        const double dr = (1 + g[i]) - (1 - g[i]) * std::cos (w), di = (1 - g[i]) * std::sin (w);
        ph += std::atan2 (ni, nr) - std::atan2 (di, dr); m *= std::sqrt (nr * nr + ni * ni) / std::sqrt (dr * dr + di * di);
    }
    if (mag != nullptr) *mag = m;
    return ph;
}
inline double safeRes (double res, const double* g)
{
    if (res <= 0) return 0;
    double lo = 0, hi = M_PI;
    for (int it = 0; it < 32; ++it) { const double mid = 0.5 * (lo + hi); if (ladLoop (g, mid, nullptr) > -M_PI) lo = mid; else hi = mid; }
    double m = 1; ladLoop (g, 0.5 * (lo + hi), &m);
    const double km = 1 / (4 * m), a = 0.8, c = 0.95;
    double r = res / km;
    if (r > a) r = a + (c - a) * std::tanh ((r - a) / (c - a));
    return r * km;
}

inline double ftanh (double x)   // rational tanh, |err| < 2e-4: identical to the fitting code
{
    if (x > 4.97) return 1.0;
    if (x < -4.97) return -1.0;
    const double x2 = x * x;
    return x * (135135 + x2 * (17325 + x2 * (378 + x2))) / (135135 + x2 * (62370 + x2 * (3150 + 28 * x2)));
}

inline double clipp (double x, double p) { const double a = std::abs (x); return x / std::pow (1 + std::pow (a, p), 1 / p); }
inline double asym (double x, double a) { return x < 0 ? x * (1 + a) : x; }
// asymmetric clipping: same small-signal slope on both sides, the negative side saturates at 1/(1+a)
inline double aclipp (double x, double p, double a) { return x < 0 ? clipp (x * (1 + a), p) / (1 + a) : clipp (x, p); }
inline double aftanh (double x, double a) { return x < 0 ? ftanh (x * (1 + a)) / (1 + a) : ftanh (x); }
inline double sg (double v) { return std::abs (v) < 1e-4 ? 1 - v * v / 3 : ftanh (v) / v; }   // tanh(v)/v

inline double interp11 (const double* tab, double pos)
{
    const double p = std::clamp (pos, 0.0, 1.0) * 10.0;
    const int i = (int) p;
    if (i >= 10) return tab[10];
    const double f = p - i;
    return tab[i] * (1 - f) + tab[i + 1] * f;
}

// v0.6.4: minimum-phase oversampling. Polyphase IIR half-band (two chains of first-order allpasses at the low rate;
// elliptic design, 8 coefficients, transition 0.04: flat to 20 kHz at 48 kHz, >= 93 dB alias rejection).
// Replaces the linear-phase FIR half-bands (29 samples latency) with ~5 samples, like the analog pedal: no pre-ringing.
struct HalfBand
{
    static constexpr int N = 4;   // allpasses per branch
    static constexpr double co[2 * N] = { 0.04063346092419326, 0.1505051290226746, 0.30075705599187408, 0.46077450496145061,
                                          0.6095243148961883, 0.73850384111885725, 0.84922381039206607, 0.9497427837050002 };
    double x1[2][N] {}, y1[2][N] {};
    void reset() { for (auto& b : x1) for (auto& v : b) v = 0; for (auto& b : y1) for (auto& v : b) v = 0; }
    inline double branch (int b, double x)   // b = 0: even coefficients, b = 1: odd coefficients
    {
        for (int i = 0; i < N; ++i)
        {
            const double a = co[2 * i + b], y = a * (x - y1[b][i]) + x1[b][i];
            x1[b][i] = x; y1[b][i] = y; x = y;
        }
        return x;
    }
    inline void up (double x, double& h0, double& h1) { h0 = branch (0, x); h1 = branch (1, x); }      // 1 sample in -> 2 out
    inline double down (double h0, double h1) { return 0.5 * (branch (0, h1) + branch (1, h0)); }   // 2 samples in -> 1 out
};

class Processor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        z1 = z2 = z3 = z4 = e0 = y1 = y2 = y3 = y4 = 0; hbUp.reset(); hbDn.reset(); hbUp4.reset(); hbDn4.reset();
        for (auto* b : { &hpfIn, &shelf, &tlp, &thp, &peq, &lpfOut, &hpfOut, &lpfMid, &tlp2, &thp2, &mid2 }) b->z1 = b->z2 = 0;
    }
    int latency() const { return os4 ? 5 : 3; }   // v0.6.4 group delay of the IIR half-bands at low frequencies, rounded

    void set (const Globals& G, const Knobs& k)
    {
        const double driveDb = interp11 (&G[GAIN_TAB], k.gain) + (k.drive ? G[DRIVE_SW_DB] : 0.0);
        const double lf = interp11 (&G[FC_TAB], k.filter);
        double fc = std::pow (2.0, lf), res = 0;
        double outDb = G[OUT_DB] + interp11 (&G[OUT_TAB], k.output) - G[OUT_TAB + 2];
        double openU = 0;   // v0.6.2 open voicing: towards fully open Filter the ladder opens further and the post low-pass fades
        if (k.bright && G[OPEN_FROM] > 0 && G[OPEN_FROM] < 1)   // BRIGHT: open voicing from OPEN_FROM (3 o'clock) to fully open
        {
            const double u = std::clamp ((k.filter - G[OPEN_FROM]) / (1 - G[OPEN_FROM]), 0.0, 1.0); openU = u * u * (3 - 2 * u);
            fc *= std::pow (G[OPEN_FC_HZ] / fc > 1 ? G[OPEN_FC_HZ] / fc : 1.0, openU);
        }
        if (k.peak)
        {
            res = std::max (interp11 (&G[RES_TAB], k.filter), 0.0);
            fc *= G[PEAK_FC_RATIO] * std::pow (2.0, interp11 (&G[PK_TAB], k.filter));
            outDb += G[PEAK_OUT_DB];
        }
        t = std::clamp (interp11 (&G[TONE_TAB], k.tone), 0.0, 1.0);
        hpfIn.hp1 (fs, G[PRE_HPF_HZ]); shelf.lowShelf (fs, G[SHELF_HZ], G[SHELF_DB]);
        tlp.lp1 (fs, G[TONE_LP_HZ]); thp.hp1 (fs, G[TONE_HP_HZ]); peq.peak (fs, G[EQ_HZ], G[EQ_DB] * (1 - openU), G[EQ_Q]);
        lpfOut.lp1 (fs, openU > 0 ? G[POST_LPF_HZ] * std::pow (G[OPEN_LPF_HZ] / G[POST_LPF_HZ], openU) : G[POST_LPF_HZ]); hpfOut.hp1 (fs, G[POST_HPF_HZ]);
        os4 = G[OS4] > 0.5;
        tlp2.lp1 (2 * fs, G[TONE_LP_HZ]); thp2.hp1 (2 * fs, G[TONE_HP_HZ]);
        midOn = G[MID_LPF_HZ] > 0 && G[MID_LPF_HZ] < 0.45 * fs; if (midOn) lpfMid.lp1 (fs, G[MID_LPF_HZ]);
        mid2.lp1 (2 * fs, midOn ? G[MID_LPF_HZ] : 0.49 * 2 * fs);
        drive = std::pow (10.0, driveDb / 20); bias = G[BIAS] + (k.drive ? G[BIAS_DU] : 0.0); cp = G[CLIP_P];
        oa = G[OTA_ASYM] + (k.drive ? G[OASYM_DU] : 0.0); fa = G[FET_ASYM]; tb = aclipp (bias, cp, oa);
        const double fsi = (os4 ? 4 : 2) * fs;
        auto gOf = [fsi] (double f) { return std::tan (M_PI * std::min (f, 0.49 * fsi) / fsi); };   // v0.6 prewarped TPT
        g1 = gOf (fc); g2 = gOf (fc * std::pow (2.0, G[M2])); g3 = gOf (fc * std::pow (2.0, G[M3])); g4 = gOf (fc * std::pow (2.0, G[M4]));
        { const double gg[4] = { g1, g2, g3, g4 }; kRes = safeRes (res, gg); }
        vt = std::max (G[LADDER_DRIVE], 1e-6); pm = G[POLE_MIX]; floorG = std::pow (10.0, G[TONE_FLOOR_DB] / 20);
        fet = std::pow (10.0, G[FET_DB] / 20); fb = G[FET_BIAS]; ftb = aftanh (fb, fa);
        sat2 = std::pow (10.0, G[SAT2_DB] / 20); out = std::pow (10.0, outDb / 20);
        // v0.6.3 LFO (runs at the core rate)
        const double hz = std::max (k.lfoHz, 0.0);
        linc = std::min (hz, 0.45 * fsi) / fsi; lwave = k.lfoWave;
        fdep = hz > 0 ? lfoOct * std::clamp (k.lfoFilter, 0.0, 1.0) : 0.0;
        tdep = hz > 0 ? lfoToneSpan * std::clamp (k.lfoTone, 0.0, 1.0) : 0.0;
        if (! (hz > 0)) lv = lvs = 0;
        lslew = 1.0 - std::exp (-1.0 / (0.003 * fsi));   // v0.6.5: 3 ms time constant at the core rate
        this->fsi = fsi; fc1 = fc; fc2 = fc * std::pow (2.0, G[M2]); fc3 = fc * std::pow (2.0, G[M3]); fc4 = fc * std::pow (2.0, G[M4]);
        mcap = std::max (1.0, lfoFmax / fc); toneK = k.tone; for (int i = 0; i < 11; ++i) toneTab[(size_t) i] = G[TONE_TAB + i];
        // v0.6.6 knob mode: Amount 100 % sweeps the whole knob range; the sweep is shifted to stay inside 0..1
        knobMode = k.lfoKnob;
        if (knobMode)
        {
            const double hf = 0.5 * std::clamp (k.lfoFilter, 0.0, 1.0), ht = 0.5 * std::clamp (k.lfoTone, 0.0, 1.0);
            fdep = hz > 0 ? hf : 0.0; tdep = hz > 0 ? ht : 0.0;
            fCen = std::clamp (k.filter, hf, 1.0 - hf); toneK = std::clamp (k.tone, ht, 1.0 - ht);
            for (int i = 0; i < 65; ++i)   // log2 of the ladder cutoff along the Filter knob, with BRIGHT and PEAK as set
            {
                const double pk = i / 64.0; double f = std::pow (2.0, interp11 (&G[FC_TAB], pk));
                if (k.bright && G[OPEN_FROM] > 0 && G[OPEN_FROM] < 1)
                {
                    const double u = std::clamp ((pk - G[OPEN_FROM]) / (1 - G[OPEN_FROM]), 0.0, 1.0), ou = u * u * (3 - 2 * u);
                    f *= std::pow (G[OPEN_FC_HZ] / f > 1 ? G[OPEN_FC_HZ] / f : 1.0, ou);
                }
                if (k.peak) f *= G[PEAK_FC_RATIO] * std::pow (2.0, interp11 (&G[PK_TAB], pk));
                fcTab[(size_t) i] = std::log2 (f);
            }
            r2 = std::pow (2.0, G[M2]); r3 = std::pow (2.0, G[M3]); r4 = std::pow (2.0, G[M4]);
        }
        bg1 = g1; bg2 = g2; bg3 = g3; bg4 = g4; bt = t;
        if (knobMode && fdep > 0 && res > 0)   // v0.6.6: resonance kept stable along the knob sweep
        {
            for (int j = 0; j <= 8; ++j)
            {
                const double f = std::pow (2.0, fcAt (fCen + fdep * (j / 4.0 - 1.0)));
                const double gg[4] = { gOf (f), gOf (f * r2), gOf (f * r3), gOf (f * r4) }; kRes = std::min (kRes, safeRes (res, gg));
            }
        }
        else if (fdep > 0 && res > 0)   // resonance kept stable over the whole modulation range
        {
            const double ms[2] = { std::pow (2.0, -fdep), std::min (std::pow (2.0, fdep), mcap) };
            for (double m : ms) { const double gg[4] = { gOf (fc * m), gOf (fc2 * m), gOf (fc3 * m), gOf (fc4 * m) }; kRes = std::min (kRes, safeRes (res, gg)); }
        }
    }
    void setLfoPhase (double ph) { lph = ph - std::floor (ph); }   // tempo sync: lock to the host position
    double lfoPhase() const { return lph; }

    inline void lfoStep()   // v0.6.3: one LFO step per core sample; cutoff in octaves, Tone in knob turns
    {
        lph += linc;
        if (lph >= 1) { lph -= std::floor (lph); lseed ^= lseed << 13; lseed ^= lseed >> 17; lseed ^= lseed << 5; lrnd = lseed / 2147483648.0 - 1; }
        lv = lwave == 0 ? std::sin (2 * M_PI * lph) : lwave == 1 ? (lph < 0.25 ? 4 * lph : lph < 0.75 ? 2 - 4 * lph : 4 * lph - 4) : lwave == 2 ? lrnd : (lph < 0.5 ? 1.0 : -1.0);
        if (lwave >= 2) { lvs += lslew * (lv - lvs); lv = lvs; } else lvs = lv;   // v0.6.5: ~3 ms glide on the S&H and square jumps (no clicks)
        if (fdep > 0 && knobMode)   // v0.6.6: the LFO turns the Filter knob
        {
            const double f = std::exp2 (fcAt (fCen + fdep * lv)), tq = M_PI / fsi, fmx = 0.49 * fsi;
            g1 = std::tan (tq * std::min (f, fmx)); g2 = std::tan (tq * std::min (f * r2, fmx));
            g3 = std::tan (tq * std::min (f * r3, fmx)); g4 = std::tan (tq * std::min (f * r4, fmx));
        }
        else if (fdep > 0)
        {
            double m = std::pow (2.0, fdep * lv); if (m > mcap) m = mcap;
            const double tq = M_PI / fsi, fmx = 0.49 * fsi;
            g1 = std::tan (tq * std::min (fc1 * m, fmx)); g2 = std::tan (tq * std::min (fc2 * m, fmx));
            g3 = std::tan (tq * std::min (fc3 * m, fmx)); g4 = std::tan (tq * std::min (fc4 * m, fmx));
        }
        if (tdep > 0) t = std::clamp (interp11 (toneTab.data(), toneK + tdep * lv), 0.0, 1.0);
    }

    inline double core (double u)   // OTA + zero-delay-feedback ladder + post-ladder saturation at the internal rate
    {
            if (linc > 0) lfoStep();
            const double o = aclipp (drive * u + bias, cp, oa) - tb;   // OTA (asymmetric, adjustable knee)
            // v0.6 zero-delay-feedback ladder: tanh = sg(v) v with sg from the previous sample, stages + feedback solved exactly
            const double xin = vt * o;
            const double a0 = sg (e0), a1 = sg (y1), a2 = sg (y2), a3 = sg (y3), a4 = sg (y4);
            const double d1 = 1 + g1 * a1, d2 = 1 + g2 * a2, d3 = 1 + g3 * a3, d4 = 1 + g4 * a4;
            const double A1 = g1 * a0 / d1, B1 = z1 / d1, A2 = g2 * a1 / d2, B2 = z2 / d2;
            const double A3 = g3 * a2 / d3, B3 = z3 / d3, A4 = g4 * a3 / d4, B4 = z4 / d4;
            const double A = A1 * A2 * A3 * A4, B = ((B1 * A2 + B2) * A3 + B3) * A4 + B4;
            const double y4n = (A * xin + B) / (1 + 4 * kRes * A), in = xin - 4 * kRes * y4n;
            const double y1n = A1 * in + B1, y2n = A2 * y1n + B2, y3n = A3 * y2n + B3;
            z1 = 2 * y1n - z1; z2 = 2 * y2n - z2; z3 = 2 * y3n - z3; z4 = 2 * y4n - z4;
            e0 = in; y1 = y1n; y2 = y2n; y3 = y3n; y4 = y4n;
            const double l = ((1.0 - pm) * y4n + pm * y2n) / vt;
            return ftanh (sat2 * l) / sat2;
    }

    inline float processSample (float x)
    {
        const double v = shelf.run (hpfIn.run (x));
        double uu[2], hh[2];
        hbUp.up (v, uu[0], uu[1]);                    // 2x up (minimum-phase half-band)
        for (int ph = 0; ph < 2; ++ph)
        {
            double s2out;
            if (! os4) s2out = core (uu[ph]);
            else   // inner 2x: 2fs -> 4fs, core at 4fs, back to 2fs
            {
                double q0, q1; hbUp4.up (uu[ph], q0, q1);
                const double c0 = core (q0), c1 = core (q1);
                s2out = hbDn4.down (c0, c1);
                const double lp2 = tlp2.run (s2out), hp2 = thp2.run (s2out) + floorG * lp2;   // tone, mid low-pass, FET at 2fs
                double w2 = (1 - t) * lp2 + t * hp2; if (midOn) w2 = mid2.run (w2);
                s2out = -(aftanh (-fet * w2 + fb, fa) - ftb) / fet;
            }
            hh[ph] = s2out;
        }
        const double acc = hbDn.down (hh[0], hh[1]);   // 2x down
        double w = acc;
        if (! os4)
        {
            const double lpv = tlp.run (acc), hpv = thp.run (acc) + floorG * lpv;
            w = (1 - t) * lpv + t * hpv;                     // Tone: lowpass <-> highpass with shelf
            if (midOn) w = lpfMid.run (w);
            w = -(aftanh (-fet * w + fb, fa) - ftb) / fet;   // FET colour stage (asymmetric; v0.5.1 mirrored: H2 sign as the pedal)
        }
        return (float) (out * hpfOut.run (lpfOut.run (peq.run (w))));
    }

private:
    HalfBand hbUp, hbDn, hbUp4, hbDn4;   // v0.6.4
    bool os4 = false;
    double linc = 0, fdep = 0, tdep = 0, mcap = 1, fsi = 96000, fc1 = 1000, fc2 = 1000, fc3 = 1000, fc4 = 1000, toneK = 0.5, bg1 = 0, bg2 = 0, bg3 = 0, bg4 = 0, bt = 0.5;
    double lph = 0, lv = 0, lvs = 0, lslew = 1, lrnd = 0;
    bool knobMode = true; double fCen = 1, r2 = 1, r3 = 1, r4 = 1; std::array<double, 65> fcTab {};   // v0.6.6
    double fcAt (double p) const { const double x = std::clamp (p, 0.0, 1.0) * 64; const int i = std::min ((int) x, 63); return fcTab[(size_t) i] + (x - i) * (fcTab[(size_t) i + 1] - fcTab[(size_t) i]); } uint32_t lseed = 0x9E3779B9u; int lwave = 0; std::array<double, 11> toneTab {};
    ldsp::Biquad tlp2, thp2, mid2;
    double fs = 48000;
    ldsp::Biquad hpfIn, shelf, tlp, thp, peq, lpfOut, hpfOut, lpfMid;
    bool midOn = false;
    double drive = 1, bias = 0, tb = 0, g1 = 0.5, g2 = 0.5, g3 = 0.5, g4 = 0.5, kRes = 0, vt = 1, pm = 0, floorG = 0.1, t = 0.5;
    double fet = 0.3, fb = 0, ftb = 0, cp = 2.5, oa = 0, fa = 0, sat2 = 1, out = 1, z1 = 0, z2 = 0, z3 = 0, z4 = 0, e0 = 0, y1 = 0, y2 = 0, y3 = 0, y4 = 0;
};
} // namespace ldm
