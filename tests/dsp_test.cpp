// Offline-Test der Summen-Kette:  g++ -O2 -std=c++17 tests/dsp_test.cpp -o dsp_test && ./dsp_test [datei.f32 ...]
// Eingangsdateien: rohe Float32-Stereo-Daten, 48 kHz (z. B. ffmpeg -i in.mp3 -f f32le -ac 2 -ar 48000 out.f32)
#include "../Source/dsp/DMPresets.h"
#include <chrono>
#include <cstdio>
#include <fstream>

using namespace dm;

static std::vector<float> load (const char* path)
{
    std::ifstream f (path, std::ios::binary);
    std::vector<float> v;
    f.seekg (0, std::ios::end); const auto n = (size_t) f.tellg() / sizeof (float); f.seekg (0);
    v.resize (n); f.read ((char*) v.data(), (std::streamsize) (n * sizeof (float)));
    return v;
}

static std::vector<float> synthDrums (double fs, int seconds)
{
    std::vector<float> v ((size_t) (fs * seconds) * 2, 0.0f);
    Noise nz;
    for (int beat = 0; beat < seconds * 4; ++beat)
    {
        const int start = (int) (beat * fs * 0.25);
        const bool kick = beat % 2 == 0;
        for (int i = 0; i < (int) (fs * 0.2) && start + i < (int) (v.size() / 2); ++i)
        {
            const double t = i / fs;
            double s = kick ? std::sin (2 * kPi * (50 + 120 * std::exp (-t * 40)) * t) * std::exp (-t * 12) * 0.8
                            : nz.next() * std::exp (-t * 25) * 0.5 + std::sin (2 * kPi * 190 * t) * std::exp (-t * 30) * 0.3;
            v[(size_t) (start + i) * 2] += (float) s; v[(size_t) (start + i) * 2 + 1] += (float) (s * 0.95);
        }
    }
    return v;
}

struct Stats { double peak = 0, rms = 0; bool finite = true; };
static Stats stats (const std::vector<float>& v, size_t from = 0)
{
    Stats s; double acc = 0;
    for (size_t i = from; i < v.size(); ++i) { const double x = v[i]; if (! std::isfinite (x)) s.finite = false; s.peak = std::max (s.peak, std::abs (x)); acc += x * x; }
    s.rms = std::sqrt (acc / std::max<size_t> (1, v.size() - from));
    return s;
}

// verarbeitet in Blöcken (wie im Host) und liefert Ausgang
static std::vector<float> run (const std::vector<float>& in, const BusParams& p, double fs, double* msOut = nullptr, DrumBus* keep = nullptr)
{
    DrumBus bus; bus.prepare (fs); bus.setParams (p);
    const int n = (int) (in.size() / 2);
    std::vector<float> L (n), R (n), out (in.size());
    for (int i = 0; i < n; ++i) { L[i] = in[2 * i]; R[i] = in[2 * i + 1]; }
    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < n; pos += 256)
    {
        const int len = std::min (256, n - pos);
        float* ch[2] = { L.data() + pos, R.data() + pos };
        bus.setParams (p);
        bus.process (ch, 2, len);
    }
    const auto t1 = std::chrono::steady_clock::now();
    if (msOut) *msOut = std::chrono::duration<double, std::milli> (t1 - t0).count();
    for (int i = 0; i < n; ++i) { out[2 * i] = L[i]; out[2 * i + 1] = R[i]; }
    if (keep) *keep = bus;
    return out;
}

static int fails = 0;
#define CHECK(c, msg) do { if (! (c)) { std::printf ("  FEHLER: %s\n", msg); ++fails; } else std::printf ("  ok: %s\n", msg); } while (0)

int main (int argc, char** argv)
{
    const double fs = 48000.0;

    // 1) Oversampler: linearer Zweig muss exakt dem um 31 Samples verzögerten Eingang entsprechen
    {
        Oversampler2x os; double maxErr = 0;
        std::vector<double> x (4000);
        for (size_t i = 0; i < x.size(); ++i) x[i] = std::sin (2 * kPi * 1000.0 * i / fs) * 0.5 + std::sin (2 * kPi * 7000.0 * i / fs) * 0.3;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double y = os.process (x[i], 0, [] (double v) { return v; });
            if (i >= 200) maxErr = std::max (maxErr, std::abs (y - x[i - Oversampler2x::kLatency]));
        }
        std::printf ("Oversampler: max. Abweichung %.2e\n", maxErr);
        CHECK (maxErr < 2e-3, "Oversampler linearphasig, Latenz 31 Samples");
    }

    std::vector<std::pair<std::string, std::vector<float>>> inputs;
    inputs.push_back ({ "Synth-Drums", synthDrums (fs, 6) });
    for (int a = 1; a < argc; ++a) inputs.push_back ({ argv[a], load (argv[a]) });

    for (auto& [name, in] : inputs)
    {
        const auto si = stats (in);
        std::printf ("\n== %s  (%.1f s, Peak %.2f dBFS, RMS %.2f dBFS)\n", name.c_str(), in.size() / 2 / fs, gainToDb (si.peak), gainToDb (si.rms));

        // 2) Neutral = bitgenau (mit Latenz)
        {
            BusParams p; p.limiter = (si.peak < dbToGain (-0.3)); DrumBus probe; probe.prepare (fs);
            const int lat = probe.latencySamples();
            auto out = run (in, p, fs);
            size_t diff = 0;
            for (size_t i = 0; i + (size_t) lat * 2 < in.size(); ++i)
                if (out[i + (size_t) lat * 2] != in[i]) ++diff;
            std::printf ("  Latenz %d Samples (%.2f ms), abweichende Samples: %zu\n", lat, lat * 1000.0 / fs, diff);
            CHECK (diff == 0, "Neutral ist bitgenau (Null-Test)");
        }

        // 3) Presets + Extremwerte
        auto presets = factoryPresets();
        std::vector<Preset> all (presets.begin(), presets.end());
        Preset ext; ext.name = "EXTREM (alles 100 %)";
        ext.p.punch = 1; ext.p.tone = 1; ext.p.lowShelfDb = 12; ext.p.highShelfDb = 12; ext.p.sub = 1; ext.p.tight = 1;
        ext.p.glue = 1; ext.p.glueAttMs = 0.1; ext.p.glueRelMs = 50; ext.p.glueRatio = 10; ext.p.parDrive = 1; ext.p.parMix = 1; ext.p.smash = 1;
        all.push_back (ext);
        Preset noAg = ext; noAg.name = "EXTREM ohne Auto-Gain"; noAg.p.autoGain = false; all.push_back (noAg);
        Preset smashOnly; smashOnly.name = "nur SMASH 100"; smashOnly.p.smash = 1; all.push_back (smashOnly);
        Preset subOnly; subOnly.name = "nur SUB 100"; subOnly.p.sub = 1; all.push_back (subOnly);

        for (auto& pr : all)
        {
            double ms = 0; DrumBus b;
            auto out = run (in, pr.p, fs, &ms, &b);
            const auto so = stats (out, (size_t) fs);
            const double rt = ms / (in.size() / 2 / fs * 1000.0) * 100.0;
            std::printf ("  %-24s Peak %6.2f dBFS  RMS %6.2f dBFS  CPU %.2f %% Echtzeit\n", pr.name, gainToDb (so.peak), gainToDb (so.rms), rt);
            if (! so.finite) { std::printf ("  FEHLER: NaN/Inf\n"); ++fails; }
            if (pr.p.limiter && so.peak > dbToGain (pr.p.ceilingDb) + 1e-6) { std::printf ("  FEHLER: Ceiling überschritten\n"); ++fails; }
        }
    }
    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "ALLES OK" : "FEHLER", fails);
    return fails == 0 ? 0 : 1;
}
