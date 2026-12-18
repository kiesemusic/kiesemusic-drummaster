// Offline-Test der kompletten Kette:  g++ -O2 -std=c++17 tests/dsp_test.cpp -o dsp_test && ./dsp_test [drums.f32 ...]
// Eingangsdateien: rohe Float32-Stereo-Daten, 48 kHz. Optional: DM_SAMPLES=<Ordner mit kick_vXXX.f32/snare_vXXX.f32>
#include "../Source/dsp/DMPresets.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace dm;

static std::vector<float> loadF32 (const std::string& p)
{ std::ifstream f (p, std::ios::binary); if (! f) return {}; f.seekg (0, std::ios::end); size_t n = (size_t) f.tellg() / 4; f.seekg (0); std::vector<float> v (n); f.read ((char*) v.data(), (std::streamsize) n * 4); return v; }

static std::vector<SampleLayer> loadBank (const std::string& dir, const std::string& name)
{
    std::vector<SampleLayer> b;
    for (int v : { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 127 })
    {
        char fn[64]; std::snprintf (fn, sizeof fn, "/%s_v%03d.f32", name.c_str(), v);
        auto st = loadF32 (dir + fn); if (st.empty()) return {};
        SampleLayer l; l.velocity = v;
        for (size_t i = 0; i + 1 < st.size(); i += 2) { l.L.push_back (st[i]); l.R.push_back (st[i + 1]); }
        b.push_back (std::move (l));
    }
    return b;
}

static std::vector<float> synthDrums (double fs, int seconds)
{
    std::vector<float> v ((size_t) (fs * seconds) * 2, 0.0f);
    Noise nz;
    for (int beat = 0; beat < seconds * 4; ++beat)
    {
        const int start = (int) (beat * fs * 0.25);
        const bool kick = beat % 2 == 0;
        for (int i = 0; i < (int) (fs * 0.25) && start + i < (int) (v.size() / 2); ++i)
        {
            const double t = i / fs;
            double s = kick ? std::sin (2 * kPi * (50 + 120 * std::exp (-t * 40)) * t) * std::exp (-t * 12) * 0.8
                            : nz.next() * std::exp (-t * 25) * 0.5 + std::sin (2 * kPi * 190 * t) * std::exp (-t * 30) * 0.3;
            s += nz.next() * std::exp (-t * 60) * 0.05;   // HiHat
            v[(size_t) (start + i) * 2] += (float) s; v[(size_t) (start + i) * 2 + 1] += (float) (s * 0.95);
        }
    }
    return v;
}

static int fails = 0;
#define CHECK(c, msg) do { if (! (c)) { std::printf ("  FEHLER: %s\n", msg); ++fails; } else std::printf ("  ok: %s\n", msg); } while (0)

static double grAvg = 0, grMax = 0;
static std::vector<float> run (DrumChain& c, const std::vector<float>& in, const ChainParams& p, double* ms = nullptr)
{
    const int n = (int) (in.size() / 2);
    std::vector<float> L (n), R (n), out (in.size());
    for (int i = 0; i < n; ++i) { L[i] = in[2 * i]; R[i] = in[2 * i + 1]; }
    c.reset(); grAvg = 0; grMax = 0; int grN = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < n; pos += 512)
    {
        const int len = std::min (512, n - pos);
        float* ch[2] = { L.data() + pos, R.data() + pos };
        c.setParams (p); c.process (ch, 2, len);
        if (pos > 48000 * 2) { grAvg += c.meterGr(); grMax = std::max (grMax, c.meterGr()); ++grN; }
    }
    grAvg /= std::max (1, grN);
    if (ms) *ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    for (int i = 0; i < n; ++i) { out[2 * i] = L[i]; out[2 * i + 1] = R[i]; }
    return out;
}

int main (int argc, char** argv)
{
    const double fs = 48000.0;
    DrumChain chain;
    if (const char* dir = std::getenv ("DM_SAMPLES")) chain.setSampleBanks (loadBank (dir, "kick"), loadBank (dir, "snare"), 48000.0);
    chain.prepare (fs);
    const int lat = chain.latencySamples();
    std::printf ("Gesamtlatenz: %d Samples (%.1f ms)\n", lat, lat * 1000.0 / fs);

    std::vector<std::pair<std::string, std::vector<float>>> inputs { { "Synth-Drums", synthDrums (fs, 8) } };
    for (int a = 1; a < argc; ++a) inputs.push_back ({ argv[a], loadF32 (argv[a]) });

    for (auto& [name, in] : inputs)
    {
        std::printf ("\n== %s\n", name.c_str());
        {   // Null-Test: alles neutral, Limiter aus
            ChainParams p; p.limiter = false; p.autoGain = false;
            auto out = run (chain, in, p);
            double maxErr = 0, pk = 0;
            for (size_t i = 0; i + (size_t) lat * 2 < in.size(); ++i) { maxErr = std::max (maxErr, (double) std::abs (out[i + (size_t) lat * 2] - in[i])); pk = std::max (pk, (double) std::abs (in[i])); }
            std::printf ("  Null-Test: max. Abweichung %.2e (%.0f dB unter Spitze)\n", maxErr, 20 * std::log10 (pk / (maxErr + 1e-30)));
            CHECK (maxErr < 1e-5, "Neutral = Eingang (Null-Test)");
        }
        for (auto& pr : factoryPresets())
        {
            double ms = 0; auto out = run (chain, in, pr.p, &ms);
            double pk = 0; bool finite = true;
            for (size_t i = (size_t) fs * 2; i < out.size(); ++i) { if (! std::isfinite (out[i])) finite = false; pk = std::max (pk, (double) std::abs (out[i])); }
            std::printf ("  %-14s Peak %6.2f dBFS  CPU %5.1f %%  GR Ø %.1f / max %.1f dB\n", pr.name, gainToDb (pk), ms / (in.size() / 2 / fs * 10.0), grAvg, grMax);
            if (! finite) { std::printf ("  FEHLER: NaN/Inf\n"); ++fails; }
            if (pr.p.limiter && pk > dbToGain (pr.p.ceilingDb) + 1e-4) { std::printf ("  FEHLER: Ceiling überschritten\n"); ++fails; }
        }
        // Extrem: alle Regler auf Anschlag, jeder Character
        for (int c = 0; c < kNumCharacters; ++c)
        {
            ChainParams p; p.eng.compress = 1; p.eng.punch = 1; p.eng.glue = 1; p.eng.density = 1; p.eng.character = c; p.eng.drive = 1; p.eng.mix = 1;
            p.modern = 1; p.tone = 1; p.lowShelfDb = 12; p.highShelfDb = 12; p.sub = 1; p.tight = 1; p.clipDb = 6;
            auto out = run (chain, in, p); bool finite = true; double pk = 0;
            for (float x : out) { if (! std::isfinite (x)) finite = false; pk = std::max (pk, (double) std::abs (x)); }
            if (! finite || pk > dbToGain (p.ceilingDb) + 1e-4) { std::printf ("  FEHLER: Extremwerte (%s)\n", characterName (c)); ++fails; }
        }
        std::printf ("  ok: Extremwerte aller 6 Characters stabil\n");
    }
    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "ALLES OK" : "FEHLER", fails);
    return fails == 0 ? 0 : 1;
}
