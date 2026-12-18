// KieseMusic Drummaster – MODERN: Sample-Layering auf Kick und Snare
//
// Ablauf je Instrument (arbeitet auf dem getrennten Kick- bzw. Snare-Stem):
//   1. Anschlag im Stem erkennen (schnelle vs. langsame Hüllkurve).
//   2. 30 ms des Originals mitschneiden (der Ausgang läuft 42 ms verzögert -> genug Vorlauf).
//   3. Anschlagsstärke relativ zu den lautesten Schlägen des Songs -> passender Velocity-Layer (10…127).
//   4. Phasenkorrektur: Kreuzkorrelation Sample <-> Original über ±4 ms, inkl. Polarität.
//      Das Sample startet sample-genau dort, wo es am besten zum Original passt -> keine Auslöschung.
//   5. Lautheit: Sample-Pegel = Pegel des Originalschlags.
//   6. Überblendung mit MODERN (0…1): Original * (1-m) + Sample * m, normiert über die gemessene
//      Korrelation, damit die Summe bei jeder Reglerstellung gleich laut bleibt.
#pragma once
#include "KMDsp.h"
#include <array>
#include <atomic>
#include <vector>

namespace dm
{
using namespace km;

struct SampleLayer
{
    int velocity = 127;
    std::vector<float> L, R;     // bereits auf die Arbeits-Samplerate umgerechnet
    std::vector<float> mono;     // für die Korrelation
    double relDb = 0.0;          // Pegel relativ zum lautesten Layer (wird berechnet)
};

// Einfache, saubere Umrechnung der Samplerate (kubisch, Hermite)
inline std::vector<float> resampleHermite (const std::vector<float>& in, double ratio)
{
    if (std::abs (ratio - 1.0) < 1e-9) return in;
    const size_t outLen = (size_t) std::floor ((double) in.size() * ratio);
    std::vector<float> out (outLen);
    auto at = [&] (long i) -> double { return i < 0 || i >= (long) in.size() ? 0.0 : in[(size_t) i]; };
    for (size_t n = 0; n < outLen; ++n)
    {
        const double pos = (double) n / ratio;
        const long i = (long) std::floor (pos);
        const double t = pos - (double) i;
        const double y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const double c0 = y1, c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        out[n] = (float) (((c3 * t + c2) * t + c1) * t + c0);
    }
    return out;
}

class ModernLayer
{
public:
    // minGapMs: kürzester Abstand zwischen zwei Schlägen (Kick ~ 45 ms für Doublebass)
    // splitHz: nur der Bereich unterhalb wird überblendet; darüber bleibt das Original unangetastet
    // (dort steckt im getrennten Stem oft HiHat/Becken – das soll nicht mit leiser werden)
    void prepare (double sampleRate, double minGapMs, double splitHz = 20000.0)
    {
        fs = sampleRate;
        split = splitHz < fs * 0.45;
        if (split) { for (auto* b : { &lpA, &lpB, &slA, &slB }) b->lowPass (fs, splitHz); }
        D = (int) std::lround (0.042 * fs);
        pre = (int) std::lround (0.005 * fs);
        capLen = (int) std::lround (0.030 * fs);
        maxLag = (int) std::lround (0.004 * fs);
        minGap = (int) std::lround (minGapMs * 0.001 * fs);
        delay[0].prepare (D + 8); delay[1].prepare (D + 8);
        hist.assign ((size_t) (pre + capLen + 64), 0.0f);
        envHist.assign ((size_t) std::max (2, (int) std::lround (0.008 * fs)), 0.0); envPos = 0;
        fastEnv.set (fs, 0.1, 40.0); slowEnv.set (fs, 15.0, 350.0);
        peakDecay = std::exp (-1.0 / (25.0 * fs));    // lautester Schlag "vergisst" langsam (~25 s)
        mSmooth.prepare (fs, 30.0);
        reset();
    }

    void reset()
    {
        delay[0].reset(); delay[1].reset();
        for (auto* b : { &lpA, &lpB, &slA, &slB }) b->reset();
        std::fill (hist.begin(), hist.end(), 0.0f); histPos = 0;
        std::fill (envHist.begin(), envHist.end(), 0.0); envPos = 0;
        fastEnv.reset(); slowEnv.reset();
        n = 0; lastOnset = -1000000; capturing = -1;
        for (auto& v : voices) v.active = false;
        songPeak = 0.0; rho = 1.0;
        mSmooth.snap (0.0);
    }

    int latencySamples() const { return D; }

    void setLayers (std::vector<SampleLayer> l)
    {
        layers = std::move (l);
        // Pegel der ersten 25 ms je Layer, relativ zum lautesten
        double top = -200.0;
        for (auto& x : layers)
        {
            double e = 0.0; const int len = std::min ((int) x.mono.size(), (int) (0.025 * fs));
            for (int i = 0; i < len; ++i) e += (double) x.mono[(size_t) i] * x.mono[(size_t) i];
            x.relDb = 10.0 * std::log10 (e / std::max (1, len) + 1e-20);
            top = std::max (top, x.relDb);
        }
        for (auto& x : layers) x.relDb -= top;
    }
    bool hasLayers() const { return ! layers.empty(); }

    // Anzeige/Debug
    std::atomic<int> lastVelocity { 0 };
    std::atomic<float> lastLagMs { 0.0f }, lastCorr { 0.0f };
    std::atomic<int> hits { 0 };

    // ein Stereo-Sample des Stems rein, ersetzt/geschichtet raus (32 ms verzögert)
    inline void process (double& l, double& r, double modern)
    {
        mSmooth.target = clamp01 (modern);
        const double m = mSmooth.next();

        // --- Erkennung auf dem unverzögerten Stem ---
        const double mono = 0.5 * (l + r);
        hist[(size_t) histPos] = (float) mono;
        histPos = (histPos + 1) % (int) hist.size();
        const double a = std::abs (mono);
        const double f = fastEnv.process (a), s = slowEnv.process (a);
        songPeak *= peakDecay;
        // Anschlag = schneller Anstieg der Hüllkurve gegenüber ~8 ms vorher (funktioniert auch im Ausklang des letzten Schlags)
        envHist[(size_t) envPos] = f; envPos = (envPos + 1) % (int) envHist.size();
        const double fOld = envHist[(size_t) envPos];
        (void) s;
        if (capturing < 0 && n - lastOnset > minGap && f > 2.1 * fOld + 1e-5 && f > songPeak * 0.05)
        {
            capturing = capLen;                     // 20 ms weiter mitschneiden, dann entscheiden
            onsetN = n;
            lastOnset = n;
        }
        if (capturing >= 0 && --capturing < 0) analyseHit();

        // --- Ausgang (verzögert) ---
        delay[0].push (l); delay[1].push (r);
        double dl = delay[0].readInt (D), dr = delay[1].readInt (D);
        double vl = 0.0, vr = 0.0;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            if (n >= v.startN)
            {
                const long i = n - v.startN;
                const auto& L = layers[(size_t) v.layer];
                if (i >= (long) L.L.size()) { v.active = false; continue; }
                double g = v.gain;
                if (v.fadeOut >= 0) { g *= (double) v.fadeOut / v.fadeLen; if (--v.fadeOut < 0) { v.active = false; continue; } }
                vl += L.L[(size_t) i] * g; vr += L.R[(size_t) i] * g;
            }
        }
        ++n;
        // Original aufteilen (komplementär: lo + hi = Original exakt)
        double loL = dl, loR = dr, hiL = 0.0, hiR = 0.0;
        if (split)
        {
            loL = lpB.process (lpA.process (dl, 0), 0); loR = lpB.process (lpA.process (dr, 1), 1);
            hiL = dl - loL; hiR = dr - loR;
            vl = slB.process (slA.process (vl, 0), 0); vr = slB.process (slA.process (vr, 1), 1);
        }
        if (m <= 0.0) { l = dl; r = dr; return; }                 // MODERN aus: bitgenau das Original
        const double wa = 1.0 - m, wb = m;
        const double norm = 1.0 / std::sqrt (std::max (0.25, wa * wa + wb * wb + 2.0 * wa * wb * rho));
        l = (loL * wa + vl * wb) * norm + hiL;
        r = (loR * wa + vr * wb) * norm + hiR;
    }

private:
    struct Voice { bool active = false; int layer = 0; long startN = 0; double gain = 1.0; int fadeOut = -1, fadeLen = 1; };

    void analyseHit()
    {
        if (layers.empty()) return;
        // Mitschnitt: ab "pre" vor dem Anschlag, Länge pre + capLen
        const int len = pre + capLen;
        std::vector<double> cap ((size_t) len);
        const int hsz = (int) hist.size();
        // der neueste Wert liegt bei histPos-1 und entspricht n-1; onsetN - pre liegt len Samples davor
        const long startN = onsetN - pre;
        for (int i = 0; i < len; ++i)
        {
            const long age = (n - 1) - (startN + i);
            const int idx = ((histPos - 1 - (int) age) % hsz + hsz) % hsz;
            cap[(size_t) i] = hist[(size_t) idx];
        }
        double capE = 0.0; for (double v : cap) capE += v * v;
        const double capRms = std::sqrt (capE / len);
        songPeak = std::max (songPeak, capRms);

        // Anschlagsstärke relativ zum lautesten Schlag -> der Layer, dessen Pegelabstand zum lautesten Layer
        // am besten passt (nutzt die echte Lautstärkekurve der Samples)
        const double relDb = gainToDb (capRms + 1e-12) - gainToDb (songPeak + 1e-12);
        int best = (int) layers.size() - 1; double bestD = 1e9;
        for (size_t i = 0; i < layers.size(); ++i)
        {
            const double d = std::abs (layers[i].relDb - relDb) + 0.002 * (127 - layers[i].velocity);   // bei Gleichstand den lauteren
            if (d < bestD) { bestD = d; best = (int) i; }
        }
        const auto& lay = layers[(size_t) best];

        // Phasenkorrektur: Lag und Polarität mit maximaler (normierter) Korrelation
        double bestC = 0.0; int bestLag = 0;
        const int sLen = std::min ((int) lay.mono.size(), len);
        double sE = 0.0; for (int i = 0; i < sLen; ++i) sE += (double) lay.mono[(size_t) i] * lay.mono[(size_t) i];
        for (int lag = -maxLag; lag <= maxLag; ++lag)
        {
            double c = 0.0, xe = 0.0;
            for (int i = 0; i < sLen; ++i)
            {
                const int j = i + lag + pre;           // Sample-Start bei Anschlag+lag
                const double x = (j >= 0 && j < len) ? cap[(size_t) j] : 0.0;
                c += x * lay.mono[(size_t) i]; xe += x * x;
            }
            const double nc = c / std::sqrt (xe * sE + 1e-30);
            if (std::abs (nc) > std::abs (bestC)) { bestC = nc; bestLag = lag; }
        }
        const double polarity = bestC < 0.0 ? -1.0 : 1.0;

        // Lautheit: gleiche Energie wie das Original im selben Fenster
        double se = 0.0, xe2 = 0.0;
        for (int i = 0; i < sLen; ++i)
        {
            const int j = i + bestLag + pre;
            if (j < 0 || j >= len) continue;
            se += (double) lay.mono[(size_t) i] * lay.mono[(size_t) i]; xe2 += cap[(size_t) j] * cap[(size_t) j];
        }
        const double gain = std::sqrt (xe2 / (se + 1e-30)) * polarity;

        // Stimme planen: startet im verzögerten Ausgang genau am ausgerichteten Punkt
        const long startOut = onsetN + bestLag + D;
        for (auto& v : voices) if (v.active && v.fadeOut < 0) { v.fadeLen = (int) (0.012 * fs); v.fadeOut = v.fadeLen; }
        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.active) { slot = &v; break; }
        if (slot == nullptr) slot = &voices[0];
        *slot = Voice { true, best, std::max (startOut, n), gain, -1, 1 };

        rho = 0.7 * rho + 0.3 * std::clamp (std::abs (bestC), 0.0, 1.0);
        lastVelocity = lay.velocity; lastLagMs = (float) (bestLag * 1000.0 / fs); lastCorr = (float) std::abs (bestC);
        ++hits;
    }

    struct Env
    {
        double a = 0.1, r = 0.001, e = 0.0;
        void set (double fs_, double attMs, double relMs) { a = timeCoef (attMs, fs_); r = timeCoef (relMs, fs_); }
        void reset() { e = 0.0; }
        double process (double x) { e += (x > e ? a : r) * (x - e); return e; }
    };
    struct Sm
    {
        double v = 0.0, target = 0.0, c = 0.01;
        void prepare (double fs_, double ms) { c = timeCoef (ms, fs_); }
        void snap (double x) { v = target = x; }
        double next() { v += c * (target - v); if (std::abs (target - v) < 1e-6) v = target; return v; }
    };

    double fs = 48000.0;
    int D = 1536, pre = 240, capLen = 960, maxLag = 192, minGap = 2000;
    DelayLine delay[2];
    std::vector<float> hist; int histPos = 0;
    std::vector<double> envHist; int envPos = 0;
    Env fastEnv, slowEnv;
    double peakDecay = 0.99999, songPeak = 0.0, rho = 1.0;
    long n = 0, lastOnset = -1000000, onsetN = 0;
    int capturing = -1;
    std::vector<SampleLayer> layers;
    std::array<Voice, 4> voices {};
    Sm mSmooth;
    bool split = false;
    Biquad lpA, lpB, slA, slB;
};

} // namespace dm
