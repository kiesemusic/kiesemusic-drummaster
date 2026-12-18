// Test der Stem-Engine: Null-Test + Trennqualität auf einem synthetischen Mix mit bekannten Einzelspuren
#include "../Source/dsp/DMStems.h"
#include <cstdio>
#include <fstream>
#include <chrono>
using namespace dm;

static std::vector<float> loadMono (const char* p)
{ std::ifstream f (p, std::ios::binary); f.seekg (0, std::ios::end); size_t n = (size_t) f.tellg() / 4; f.seekg (0); std::vector<float> v (n); f.read ((char*) v.data(), (std::streamsize) n * 4); return v; }

int main (int argc, char** argv)
{
    const double fs = 48000.0; const int secs = 12; const size_t n = (size_t) (fs * secs);
    auto kickS = loadMono (argv[1]), snareS = loadMono (argv[2]);   // mono f32, 13 Layer à 2 s
    auto layer = [&] (const std::vector<float>& s, int v, size_t i) -> double { size_t idx = (size_t) (v * 2 * fs) + i; return idx < s.size() && i < (size_t) (1.5 * fs) ? s[idx] : 0.0; };

    std::array<std::vector<double>, kNumStems> truthL, truthR;
    for (auto& t : truthL) t.assign (n, 0.0);
    for (auto& t : truthR) t.assign (n, 0.0);
    Noise nz; const double beat = 0.5 * fs;   // 120 BPM
    for (int b = 0; b < secs * 2; ++b)
    {
        size_t t0 = (size_t) (b * beat);
        auto add = [&] (int stem, size_t start, size_t len, auto gen, double pan = 0.0)
        { for (size_t i = 0; i < len && start + i < n; ++i) { double v = gen (i); truthL[stem][start + i] += v * (1 - pan); truthR[stem][start + i] += v * (1 + pan); } };
        if (b % 2 == 0) add (kKick, t0, (size_t) (1.2 * fs), [&] (size_t i) { return layer (kickS, 8 + (b % 3), i) * 0.5; });
        if (b % 2 == 1) add (kSnare, t0, (size_t) (1.2 * fs), [&] (size_t i) { return layer (snareS, 9 + (b % 4), i) * 0.5; });
        for (int h = 0; h < 2; ++h) add (kHihat, t0 + (size_t) (h * beat / 2), (size_t) (0.08 * fs), [&] (size_t i) { double x = nz.next(); static double y = 0; y = x - 0.9 * y; return y * std::exp (-(double) i / (0.015 * fs)) * 0.08; }, 0.4);
        if (b % 8 == 0) add (kOverheads, t0, (size_t) (3.0 * fs), [&] (size_t i) { double x = nz.next(); static double y = 0, z = 0; y = x - 0.6 * z; z = x; return y * std::exp (-(double) i / (0.8 * fs)) * 0.05; }, -0.3);
        if (b % 8 == 7) for (int t = 0; t < 3; ++t) add (kToms, t0 + (size_t) (t * beat / 3), (size_t) (0.6 * fs), [&] (size_t i) { double f = 150 - t * 30; double tt = i / fs; return std::sin (2 * kPi * f * tt * (1 - 0.1 * tt)) * std::exp (-tt * 6) * 0.35; }, 0.5 - t * 0.4);
    }
    // Room: diffuser Nachhall von Kick + Snare (unkorrelierte Rauschimpulsantworten L/R)
    {
        const size_t irLen = (size_t) (0.7 * fs);
        std::vector<double> irL (irLen), irR (irLen);
        for (size_t i = 0; i < irLen; ++i) { double e = std::exp (-(double) i / (0.18 * fs)) * 0.012; irL[i] = nz.next() * e; irR[i] = nz.next() * e; }
        std::vector<double> dry (n);
        for (size_t i = 0; i < n; ++i) dry[i] = truthL[kKick][i] + truthL[kSnare][i];
        // grob (nur jedes 4. Sample der IR, skaliert) – reicht für einen Test-Raum
        for (size_t i = 0; i < n; ++i) if (dry[i] != 0.0)
            for (size_t j = 0; j < irLen && i + j < n; j += 4) { truthL[kRoom][i + j] += dry[i] * irL[j] * 4; truthR[kRoom][i + j] += dry[i] * irR[j] * 4; }
    }

    StemEngine se; se.prepare (fs); std::vector<double> dsh; se.dbgShares = &dsh;
    { std::vector<float> k1 (kickS.begin() + (size_t) (11 * 2 * fs), kickS.begin() + (size_t) (11 * 2 * fs + 0.3 * fs)); se.setTemplateFromAudio (StemEngine::cKick, k1.data(), (int) k1.size());
      std::vector<float> s1 (snareS.begin() + (size_t) (11 * 2 * fs), snareS.begin() + (size_t) (11 * 2 * fs + 0.3 * fs)); se.setTemplateFromAudio (StemEngine::cSnare, s1.data(), (int) s1.size()); }
    const int lat = se.latencySamples();
    std::array<std::vector<double>, kNumStems> estL, estR;
    for (auto& e : estL) e.assign (n, 0.0);
    for (auto& e : estR) e.assign (n, 0.0);
    double maxNull = 0.0, inPow = 0.0; double engMs = 0;
    for (size_t i = 0; i < n + (size_t) lat; ++i)
    {
        double l = 0, r = 0;
        if (i < n) for (int s = 0; s < kNumStems; ++s) { l += truthL[s][i]; r += truthR[s][i]; }
        double oL[kNumStems], oR[kNumStems];
        auto t0 = std::chrono::steady_clock::now(); se.process (l, r, oL, oR); engMs += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        if (i >= (size_t) lat)
        {
            size_t j = i - (size_t) lat; double sl = 0, sr = 0, il = 0, ir = 0;
            for (int s = 0; s < kNumStems; ++s) { estL[s][j] = oL[s]; estR[s][j] = oR[s]; sl += oL[s]; sr += oR[s]; il += truthL[s][j]; ir += truthR[s][j]; }
            maxNull = std::max (maxNull, std::max (std::abs (sl - il), std::abs (sr - ir)));
            inPow = std::max (inPow, std::abs (il));
        }
    }
    std::printf ("CPU Stem-Engine: %.1f %% Echtzeit\n", engMs / (secs * 10.0));
    std::printf ("Latenz %d Samples. Null-Test (Summe der Stems - Eingang): max %.2e (%.1f dB unter Spitze)\n", lat, maxNull, 20 * std::log10 (inPow / (maxNull + 1e-30)));

    std::printf ("Trennqualität (SDR, höher = besser; 0 dB = nichts getrennt):\n");
    for (int s = 0; s < kNumStems; ++s)
    {
        double sig = 0, err = 0, est = 0;
        for (size_t i = (size_t) fs; i < n; ++i) { sig += truthL[s][i] * truthL[s][i] + truthR[s][i] * truthR[s][i]; double e = estL[s][i] - truthL[s][i], f = estR[s][i] - truthR[s][i]; err += e * e + f * f; est += estL[s][i] * estL[s][i] + estR[s][i] * estR[s][i]; }
        std::printf ("  %-10s SDR %6.1f dB   (Energie echt %.1f dB, geschätzt %.1f dB)\n", stemName (s), 10 * std::log10 (sig / (err + 1e-30)), 10 * std::log10 (sig + 1e-30), 10 * std::log10 (est + 1e-30));
    }
    { std::ofstream f ("/tmp/shares.bin", std::ios::binary); f.write ((char*) dsh.data(), (std::streamsize) dsh.size() * 8); }
    // Selektivität: Energie eines Stems kurz nach den eigenen Schlägen vs. nach fremden Schlägen
    {
        auto winE = [&] (const std::vector<double>& v, std::vector<size_t> starts) { double e = 0; for (auto s0 : starts) for (size_t i = s0; i < s0 + (size_t) (0.08 * fs) && i < n; ++i) e += v[i] * v[i]; return e + 1e-30; };
        std::vector<size_t> kickT, snareT, hatT;
        for (int b = 2; b < secs * 2; ++b) { size_t t0 = (size_t) (b * beat); if (b % 8 == 0 || b % 8 == 7) continue; (b % 2 == 0 ? kickT : snareT).push_back (t0); hatT.push_back (t0 + (size_t) (beat / 2)); }
        std::vector<double> mix (n); for (size_t i = 0; i < n; ++i) for (int s = 0; s < kNumStems; ++s) mix[i] += truthL[s][i];
        auto sel = [&] (const std::vector<double>& v, auto& own, auto& other) { return 10 * std::log10 (winE (v, own) / winE (v, other)); };
        std::printf ("Selektivität (dB, eigene Schläge vs. fremde; Mix als Referenz):\n");
        std::printf ("  Mix:   Kick-vs-Snare %.1f   Snare-vs-Kick %.1f   Hat-vs-Kick %.1f\n", sel (mix, kickT, snareT), sel (mix, snareT, kickT), sel (mix, hatT, kickT));
        std::printf ("  Stems: KICK %.1f   SNARE %.1f   HIHAT %.1f\n", sel (estL[kKick], kickT, snareT), sel (estL[kSnare], snareT, kickT), sel (estL[kHihat], hatT, kickT));
    }
    if (argc > 3)
    {
        for (int s = 0; s < kNumStems; ++s)
        {
            std::ofstream f (std::string (argv[3]) + "/stem_" + stemName (s) + ".f32", std::ios::binary);
            for (size_t i = 0; i < n; ++i) { float a = (float) estL[s][i], b = (float) estR[s][i]; f.write ((char*) &a, 4); f.write ((char*) &b, 4); }
        }
    }
}
