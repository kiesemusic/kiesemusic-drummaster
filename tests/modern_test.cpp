// Test MODERN: Ausrichtung, Lautheit und Velocity-Wahl
#include "../Source/dsp/DMModern.h"
#include <cstdio>
#include <fstream>
#include <random>
using namespace dm;

static std::vector<float> loadF32 (const std::string& p)
{ std::ifstream f (p, std::ios::binary); f.seekg (0, std::ios::end); size_t n = (size_t) f.tellg() / 4; f.seekg (0); std::vector<float> v (n); f.read ((char*) v.data(), (std::streamsize) n * 4); return v; }

static std::vector<SampleLayer> loadBank (const std::string& name)
{
    static const int vel[] = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 127 };
    std::vector<SampleLayer> b;
    for (int v : vel)
    {
        char fn[256]; std::snprintf (fn, sizeof fn, "/home/claude/samples/sliced/%s_v%03d.f32", name.c_str(), v);
        auto st = loadF32 (fn); SampleLayer l; l.velocity = v;
        for (size_t i = 0; i + 1 < st.size(); i += 2) { l.L.push_back (st[i]); l.R.push_back (st[i + 1]); l.mono.push_back (0.5f * (st[i] + st[i + 1])); }
        b.push_back (std::move (l));
    }
    return b;
}

int main()
{
    const double fs = 48000.0;
    for (std::string inst : { "kick", "snare" })
    {
        auto bank = loadBank (inst);
        // "Original": dieselben Layer, aber umgefärbt (Tiefpass + Allpass) und mit krummen Verzögerungen -> realistischer Test
        const size_t n = (size_t) (16 * fs);
        std::vector<double> L (n, 0.0), R (n, 0.0);
        std::mt19937 rng (7); std::uniform_int_distribution<int> jit (0, 97);
        std::vector<size_t> onsets; std::vector<int> trueVel;
        const int pattern[] = { 12, 8, 10, 5, 11, 3, 12, 7 };
        for (int h = 0; h < 30; ++h)
        {
            size_t t0 = (size_t) (0.5 * fs * h) + (size_t) jit (rng);
            const auto& lay = bank[(size_t) pattern[h % 8]];
            onsets.push_back (t0); trueVel.push_back (lay.velocity);
            Biquad lp, ap; lp.lowPass (fs, inst == "kick" ? 3000 : 7000); ap.peak (fs, inst == "kick" ? 90 : 250, 1.5, 4.0);
            for (size_t i = 0; i < lay.L.size() && t0 + i < n; ++i) { L[t0 + i] += ap.process (lp.process (lay.L[i], 0), 0) * 0.7; R[t0 + i] += ap.process (lp.process (lay.R[i], 1), 1) * 0.7; }
        }
        std::printf ("\n== %s\n", inst.c_str());
        for (double m : { 0.0, 0.5, 1.0 })
        {
            ModernLayer ml; ml.prepare (fs, inst == "kick" ? 65 : 60); ml.setLayers (bank);
            const int D = ml.latencySamples();
            std::vector<double> oL (n, 0.0);
            std::vector<int> vels; std::vector<float> lags, corrs;
            int lastHits = 0;
            for (size_t i = 0; i < n; ++i)
            {
                double l = L[i], r = R[i]; ml.process (l, r, m);
                if (i >= (size_t) D) oL[i - (size_t) D] = l;
                if (ml.hits.load() != lastHits) { lastHits = ml.hits.load(); vels.push_back (ml.lastVelocity.load()); lags.push_back (ml.lastLagMs.load()); corrs.push_back (ml.lastCorr.load()); }
            }
            // Pegel je Schlag (0..100 ms) gegenüber Original
            double worst = 0, sumd = 0; int cnt = 0;
            for (size_t h = 1; h < onsets.size(); ++h)
            {
                double eo = 0, ei = 0;
                for (size_t i = onsets[h]; i < onsets[h] + (size_t) (0.1 * fs) && i < n; ++i) { eo += oL[i] * oL[i]; ei += L[i] * L[i]; }
                const double d = 10 * std::log10 (eo / ei); sumd += d; ++cnt; if (std::abs (d) > std::abs (worst)) worst = d;
            }
            std::printf ("  MODERN %3.0f %%: Pegel ggü. Original Ø %+.2f dB, schlimmster Schlag %+.2f dB, erkannte Schläge %zu/%zu\n", m * 100, sumd / cnt, worst, vels.size(), onsets.size());
            if (m == 1.0)
            {
                std::printf ("  Velocity echt -> gewählt: ");
                for (size_t i = 0; i < std::min<size_t> (8, vels.size()); ++i) std::printf ("%d->%d  ", trueVel[i], vels[i]);
                double cs = 0; for (float c : corrs) cs += c;
                std::printf ("\n  Ø Korrelation nach Ausrichtung %.2f, Lags (ms): ", cs / corrs.size());
                for (size_t i = 0; i < std::min<size_t> (8, lags.size()); ++i) std::printf ("%.2f ", lags[i]);
                std::printf ("\n");
            }
        }
    }
}
