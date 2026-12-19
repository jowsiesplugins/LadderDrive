// LadderDrive DSP unit tests. No JUCE needed: they test the drive model (Source/DriveModel.h) and the level constants.
// Build + run:  cmake -B build-tests -DLD_TESTS=ON -DLD_TESTS_ONLY=ON && cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
// Regenerate the golden sound fingerprints (ONLY after an intended sound change):  ladderdrive_tests --write-golden > tests/golden.h
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include "FittedParams.h"            // fittedGlobals (includes DriveModel.h)
#include "LevelConstants.h"

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (!(cond)) { ++failures; std::printf ("FAIL %s:%d: ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-30)); }
static constexpr double SR = 48000.0;

// deterministic test signals
static std::vector<float> saw (double hz, double peakDb, double sec)
{ std::vector<float> v ((size_t) (SR * sec)); const double a = std::pow (10.0, peakDb / 20.0);
  for (size_t i = 0; i < v.size(); ++i) { double ph = std::fmod (i * hz / SR, 1.0); v[i] = (float) (a * (2.0 * ph - 1.0)); } return v; }
static std::vector<float> noise (double peakDb, double sec, uint32_t seed = 12345)
{ std::vector<float> v ((size_t) (SR * sec)); const double a = std::pow (10.0, peakDb / 20.0);
  for (auto& s : v) { seed = seed * 1664525u + 1013904223u; s = (float) (a * ((seed >> 8) * (2.0 / 16777216.0) - 1.0)); } return v; }
static std::vector<float> mix (std::vector<float> a, const std::vector<float>& b) { for (size_t i = 0; i < a.size() && i < b.size(); ++i) a[i] += b[i]; return a; }

static ldm::Knobs defaults()
{ ldm::Knobs k { 0.5, 1.0, (double) ld::toneNeutral, ld::modelOutputKnob, false, false, false }; return k; }

static std::vector<float> render (const ldm::Knobs& k, const std::vector<float>& x, double sr = SR)
{ ldm::Processor p; p.prepare (sr); p.set (fittedGlobals, k);
  std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = p.processSample (x[i]); return y; }

struct Stats { double rms, peak, diffRms, lowRms; };
static Stats stats (const std::vector<float>& y, size_t skip)
{ double s = 0, pk = 0, d = 0, lo = 0, lp = 0; float prev = y[skip]; const double c = 1.0 - std::exp (-2.0 * M_PI * 200.0 / SR); size_t n = 0;
  for (size_t i = 0; i < y.size(); ++i) { lp += c * (y[i] - lp); if (i < skip) continue;
    s += (double) y[i] * y[i]; pk = std::max (pk, (double) std::fabs (y[i])); d += (double) (y[i] - prev) * (y[i] - prev); prev = y[i]; lo += lp * lp; ++n; }
  return { db (std::sqrt (s / n)), db (pk), db (std::sqrt (d / n)), db (std::sqrt (lo / n)) }; }
static bool finiteAll (const std::vector<float>& y) { for (float v : y) if (! std::isfinite (v)) return false; return true; }

// ---- golden sound fingerprints: catch any unintended change of the sound ----
struct Case { const char* name; std::function<ldm::Knobs()> knobs; double inDb = -12.0; };
static std::vector<Case> goldenCases()
{ return {
    { "default",        [] { return defaults(); } },
    { "gain0",          [] { auto k = defaults(); k.gain = 0.0; return k; } },
    { "gain100",        [] { auto k = defaults(); k.gain = 1.0; return k; } },
    { "filter30_peak",  [] { auto k = defaults(); k.filter = 0.3; k.peak = true; return k; } },
    { "filter60",       [] { auto k = defaults(); k.filter = 0.6; return k; } },
    { "tone_lp",        [] { auto k = defaults(); k.tone = 0.2; return k; } },
    { "tone_hp",        [] { auto k = defaults(); k.tone = 1.0; return k; } },
    { "drive",          [] { auto k = defaults(); k.drive = true; return k; } },
    { "bright",         [] { auto k = defaults(); k.bright = true; return k; } },
    { "lfo_sine_2hz",   [] { auto k = defaults(); k.filter = 0.6; k.lfoHz = 2.0; k.lfoWave = 0; k.lfoFilter = 0.5; return k; } },
    { "lfo_square_tone",[] { auto k = defaults(); k.lfoHz = 5.0; k.lfoWave = 3; k.lfoTone = 0.6; return k; } },
    // quiet input (-40 dBFS): the drive stages are not yet saturated, so these catch changes the loud cases can hide
    { "q_default",      [] { return defaults(); }, -40.0 },
    { "q_gain100",      [] { auto k = defaults(); k.gain = 1.0; return k; }, -40.0 },
    { "q_gain0",        [] { auto k = defaults(); k.gain = 0.0; return k; }, -40.0 },
    { "q_filter40_peak",[] { auto k = defaults(); k.filter = 0.4; k.peak = true; return k; }, -40.0 },
    { "q_tone_hp",      [] { auto k = defaults(); k.tone = 1.0; return k; }, -40.0 },
    { "q_drive",        [] { auto k = defaults(); k.drive = true; return k; }, -40.0 },
    { "q_bright",       [] { auto k = defaults(); k.bright = true; return k; }, -40.0 } }; }
static std::vector<float> goldenInput (double inDb = -12.0) { return mix (saw (110.0, inDb, 0.5), noise (inDb - 12.0, 0.5)); }

#include "golden.h"   // const GoldenRow golden[] = { {"name", rms, peak, diffRms, lowRms}, ... }

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "--write-golden")
    {   std::printf ("// Generated by ladderdrive_tests --write-golden. Sound fingerprints of the model (dB). Regenerate only after an intended sound change.\n");
        std::printf ("struct GoldenRow { const char* name; double rms, peak, diffRms, lowRms; };\nstatic const GoldenRow golden[] = {\n");
        for (auto& c : goldenCases()) { auto s = stats (render (c.knobs(), goldenInput (c.inDb)), 4800); std::printf ("    { \"%s\", %.4f, %.4f, %.4f, %.4f },\n", c.name, s.rms, s.peak, s.diffRms, s.lowRms); }
        std::printf ("};\n"); return 0; }

    // 1. Sound unchanged (golden fingerprints, 0.05 dB tolerance)
    {   auto cases = goldenCases();
        CHECK (sizeof (golden) / sizeof (golden[0]) == cases.size(), "golden.h has %zu rows, expected %zu", sizeof (golden) / sizeof (golden[0]), cases.size());
        for (size_t i = 0; i < cases.size() && i < sizeof (golden) / sizeof (golden[0]); ++i)
        {   auto s = stats (render (cases[i].knobs(), goldenInput (cases[i].inDb)), 4800); const auto& g = golden[i]; const double t = 0.05;
            CHECK (std::strcmp (g.name, cases[i].name) == 0, "golden row %zu is %s, expected %s", i, g.name, cases[i].name);
            CHECK (std::fabs (s.rms - g.rms) < t && std::fabs (s.peak - g.peak) < t && std::fabs (s.diffRms - g.diffRms) < t && std::fabs (s.lowRms - g.lowRms) < t,
                   "sound changed in '%s': rms %.3f/%.3f peak %.3f/%.3f diff %.3f/%.3f low %.3f/%.3f", cases[i].name,
                   s.rms, g.rms, s.peak, g.peak, s.diffRms, g.diffRms, s.lowRms, g.lowRms); } }

    // 2. Output level at the plug-in's defaults (Input Trim at its default, Output 0 dB):
    //    a line-level synth at -3 .. -24 dBFS peak comes out between about -20 and -5 dBFS, never a jump scare
    for (double in : { -3.0, -12.0, -24.0 })
    {   auto y = render (defaults(), saw (110.0, in + ld::trimDefaultDb, 1.0)); double pk = stats (y, 24000).peak + ld::makeupDb;
        CHECK (pk > -20.0 && pk < -5.0, "default level: saw at %.0f dBFS -> %.1f dBFS peak (expected -20 .. -5)", in, pk); }
    for (double in : { -3.0, -12.0 })
    {   auto y = render (defaults(), noise (in + ld::trimDefaultDb, 1.0)); double pk = stats (y, 24000).peak + ld::makeupDb;
        CHECK (pk > -18.0 && pk < -5.0, "default level: noise at %.0f dBFS -> %.1f dBFS peak (expected -18 .. -5)", in, pk); }
    CHECK (ld::trimDefaultDb == (float) ld::linePadDb, "default Input Trim should sit on the LINE mark");

    // 3. Never above 0 dBFS at Output 0 dB, over all switches and the knob extremes
    {   auto x = noise (-3.0, 0.5); double worst = -999; std::string where;
        for (double g : { 0.0, 0.5, 1.0 }) for (double f : { 0.2, 0.5, 0.8, 1.0 }) for (double t : { 0.0, 0.5, 0.8, 1.0 })
        for (int dr = 0; dr < 2; ++dr) for (int pkS = 0; pkS < 2; ++pkS) for (int br = 0; br < 2; ++br)
        {   ldm::Knobs k { g, f, t, ld::modelOutputKnob, dr != 0, pkS != 0, br != 0 };
            auto y = render (k, x); double pk = stats (y, 12000).peak + ld::makeupDb;
            CHECK (finiteAll (y), "NaN/Inf at gain %.2f filter %.2f tone %.2f drive %d peak %d bright %d", g, f, t, dr, pkS, br);
            if (pk > worst) { worst = pk; char b[128]; std::snprintf (b, sizeof b, "gain %.2f filter %.2f tone %.2f drive %d peak %d bright %d", g, f, t, dr, pkS, br); where = b; } }
        CHECK (worst < 0.0, "output reaches %.2f dBFS at %s (must stay below 0 at Output 0 dB)", worst, where.c_str()); }

    // 4. Silence in -> silence out (no self-oscillation, no denormal noise), DC in -> finite
    {   std::vector<float> z ((size_t) SR, 0.0f);
        for (double f : { 0.0, 0.3, 1.0 }) { auto k = defaults(); k.filter = f; k.peak = true; auto y = render (k, z);
            CHECK (finiteAll (y) && stats (y, 24000).peak < -120.0, "silence in gives %.1f dBFS out at filter %.1f + peak", stats (y, 24000).peak, f); }
        std::vector<float> dc ((size_t) SR, 0.5f); auto y = render (defaults(), dc);
        CHECK (finiteAll (y), "DC input gives NaN/Inf"); }

    // 5. Sample rates: works and stays finite from 44.1 to 192 kHz; latency as documented
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {   std::vector<float> x ((size_t) (sr / 4)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.5 * std::sin (2 * M_PI * 220.0 * i / sr));
        ldm::Processor p; p.prepare (sr); p.set (fittedGlobals, defaults()); bool ok = true; double pk = 0;
        for (float v : x) { float o = p.processSample (v); ok &= std::isfinite (o); pk = std::max (pk, (double) std::fabs (o)); }
        CHECK (ok && pk > 0, "sample rate %.0f: finite %d, peak %.3g", sr, (int) ok, pk);
        CHECK (p.latency() == 3 || p.latency() == 5, "sample rate %.0f: latency %d samples (expected 3 or 5)", sr, p.latency()); }

    // 6. LFO: every wave, rate extremes and full amounts stay finite; amount 0 is identical to LFO off
    {   auto x = goldenInput();
        for (int w = 0; w < 4; ++w) for (double hz : { ld::lfoRateDefault * 0.0 + 0.05, 1.0, 20.0 })
        {   auto k = defaults(); k.lfoHz = hz; k.lfoWave = w; k.lfoFilter = 1.0; k.lfoTone = 1.0;
            CHECK (finiteAll (render (k, x)), "LFO wave %d at %.2f Hz gives NaN/Inf", w, hz); }
        auto k = defaults(); auto off = render (k, x); k.lfoHz = 3.0; k.lfoFilter = 0.0; k.lfoTone = 0.0; auto zero = render (k, x);
        double md = 0; for (size_t i = 0; i < off.size(); ++i) md = std::max (md, (double) std::fabs (off[i] - zero[i]));
        CHECK (md < 1e-6, "LFO with zero amounts changes the sound (max diff %.3g)", md); }

    // 7. Level constants stay consistent with the panel
    CHECK (ld::trimLo < 0 && ld::trimHi > 0 && ld::linePos > 0 && ld::linePos < ld::trimZeroPos, "trim range/marks inconsistent");
    CHECK (ld::outLo < 0 && ld::outHi > 0, "output range inconsistent");

    std::printf ("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
