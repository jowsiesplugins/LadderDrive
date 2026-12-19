#pragma once
// Real-time version of the analysis model (C reference): same maths, but stateful and block-based.
#include <cmath>
#include <array>
#include <algorithm>

namespace ldsp
{
struct Params
{
    double preHpfHz = 20, shelfHz = 300, shelfDb = 10, driveDb = 20, bias = 0.05;
    double fcHz = 12000, res = 0.05, ladderDrive = 1, toneDb = 0, toneHz = 1500;
    double postLpfHz = 9000, postHpfHz = 20, outDb = -30, sat2Db = -10;
    double poleMix = 0, eqHz = 2500, eqDb = 0, eqQ = 0.7;   // v0.3: 2/4-pole ladder blend, presence EQ
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double run (double x)
    {
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    {   // coefficients only; state kept so parameter changes don't click
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    void lowShelf (double fs, double f0, double db)
    {
        double A = std::pow (10.0, db / 40.0), w = 2 * M_PI * f0 / fs, c = std::cos (w), s = std::sin (w);
        double sq = 2 * std::sqrt (A) * (s / 2 * std::sqrt (2.0));
        set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
             (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void highShelf (double fs, double f0, double db)
    {
        double A = std::pow (10.0, db / 40.0), w = 2 * M_PI * f0 / fs, c = std::cos (w), s = std::sin (w);
        double sq = 2 * std::sqrt (A) * (s / 2 * std::sqrt (2.0));
        set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
             (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
    void peak (double fs, double f0, double db, double q)
    {
        double A = std::pow (10.0, db / 40.0), w = 2 * M_PI * f0 / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lp1 (double fs, double f0) { double K = std::tan (M_PI * std::min (f0, 0.49 * fs) / fs); set (K, K, 0, 1 + K, K - 1, 0); }
    void hp1 (double fs, double f0) { double K = std::tan (M_PI * f0 / fs); set (1, -1, 0, 1 + K, K - 1, 0); }
};

class Processor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const int M = taps - 1;
        nnz = 0;
        for (int n = 0; n < taps; ++n)
        {
            double t = n - M / 2.0;
            double sinc = (t == 0) ? 0.5 : std::sin (M_PI * t / 2) / (M_PI * t);
            double w = 0.42 - 0.5 * std::cos (2 * M_PI * n / M) + 0.08 * std::cos (4 * M_PI * n / M);
            hb[n] = sinc * w;
            if (std::abs (hb[n]) > 1e-12) nz[nnz++] = n;
        }
        reset();
        setParams (p);
    }

    void reset()
    {
        s1 = s2 = s3 = s4 = 0;
        up.fill (0); dn.fill (0); ui = di = 0;
        for (auto* f : { &hpfIn, &shelf, &tone, &lpfOut, &hpfOut, &peq }) f->z1 = f->z2 = 0;
    }

    void setParams (const Params& np)
    {
        p = np;
        hpfIn.hp1 (fs, p.preHpfHz);
        shelf.lowShelf (fs, p.shelfHz, p.shelfDb);
        tone.highShelf (fs, p.toneHz, p.toneDb);
        lpfOut.lp1 (fs, p.postLpfHz);
        hpfOut.hp1 (fs, p.postHpfHz);
        peq.peak (fs, p.eqHz, p.eqDb, p.eqQ);
        drive = std::pow (10.0, p.driveDb / 20.0);
        tb = std::tanh (p.bias);
        double fc = std::min (p.fcHz, 0.45 * 2 * fs);
        g = 1.0 - std::exp (-2 * M_PI * fc / (2 * fs));
        sat2 = std::pow (10.0, p.sat2Db / 20.0);
        outGain = std::pow (10.0, p.outDb / 20.0);
    }

    // Latency in samples at the host rate (halfband up + down).
    int latency() const { return (taps - 1) / 2; }

    inline float processSample (float x)
    {
        double v = shelf.run (hpfIn.run (x));
        double acc = 0;
        for (int ph = 0; ph < 2; ++ph)
        {
            up[ui] = ph == 0 ? 2 * v : 0.0;
            double u = 0;
            for (int j = 0; j < nnz; ++j) { int t = nz[j], idx = ui - t; if (idx < 0) idx += taps; u += hb[t] * up[idx]; }
            ui = (ui + 1) % taps;

            double o = std::tanh (drive * u + p.bias) - tb;
            double vt = std::max (p.ladderDrive, 1e-6);
            double in = vt * o - 4.0 * p.res * s4;
            double t0 = std::tanh (in), t1 = std::tanh (s1), t2 = std::tanh (s2), t3 = std::tanh (s3);
            s1 += g * (t0 - t1);
            s2 += g * (t1 - t2);
            s3 += g * (t2 - t3);
            s4 += g * (t3 - std::tanh (s4));
            double l = ((1.0 - p.poleMix) * s4 + p.poleMix * s2) * (1.0 + p.res) / vt;
            double q = std::tanh (sat2 * l) / sat2;

            dn[di] = q;
            if (ph == 1)
                for (int j = 0; j < nnz; ++j) { int t = nz[j], idx = di - t; if (idx < 0) idx += taps; acc += hb[t] * dn[idx]; }
            di = (di + 1) % taps;
        }
        double w = hpfOut.run (lpfOut.run (peq.run (tone.run (acc))));
        return (float) (outGain * w);
    }

private:
    static constexpr int taps = 47;
    double fs = 48000;
    Params p;
    std::array<double, taps> hb {}, up {}, dn {};
    std::array<int, taps> nz {};
    int nnz = 0, ui = 0, di = 0;
    Biquad hpfIn, shelf, tone, lpfOut, hpfOut, peq;
    double drive = 1, tb = 0, g = 0.5, sat2 = 1, outGain = 1;
    double s1 = 0, s2 = 0, s3 = 0, s4 = 0;
};
} // namespace ldsp
