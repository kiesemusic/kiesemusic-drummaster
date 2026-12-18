// KieseMusic Drummaster – PEAK CONTROL (übersampelter Soft-Clipper + Lookahead-Limiter) und AUTO-GAIN
#pragma once
#include "DMCommon.h"

namespace dm
{
// Separate Peak-Control-Stufe: fängt nur problematische Spitzen, keine dauerhafte Lautheitsanhebung
class PeakControl
{
public:
    void prepare (double fs_)
    {
        fs = fs_;
        look = std::max (1, (int) std::lround (0.0015 * fs));
        dly[0].prepare (look + 8); dly[1].prepare (look + 8);
        minG.prepare (look + 1);
        box.assign ((size_t) look, 1.0);
        reset();
    }
    void reset() { dly[0].reset(); dly[1].reset(); minG.reset(); std::fill (box.begin(), box.end(), 1.0); boxSum = look; boxPos = 0; env = 1.0; os.reset(); grDb = 0.0; }
    int latencySamples() const { return Oversampler2x::kLatency + look; }

    // clipDb: maximale Spitzenreduktion des Soft-Clippers (0 = aus), ceilingDb: Limiter-Decke
    inline void process (double& l, double& r, double clipDb, double ceilingDb, bool limiterOn)
    {
        const double ceil = dbToGain (ceilingDb);
        if (clipDb > 0.0)
        {
            // Knie: beginnt clipDb unter der Decke, sättigt weich bis zur Decke
            const double kneeStart = ceil * dbToGain (-clipDb);
            auto clip = [kneeStart, ceil] (double v)
            {
                const double a = std::abs (v);
                if (a <= kneeStart) return v;
                const double span = ceil - kneeStart;
                return std::copysign (kneeStart + span * std::tanh ((a - kneeStart) / span), v);
            };
            l = os.process (l, 0, clip); r = os.process (r, 1, clip);
        }
        else
        {
            // gleiche Latenz auch ohne Clipper
            os.process (0.0, 0, [] (double v) { return v; }); os.process (0.0, 1, [] (double v) { return v; });
            l = osDly (0, l); r = osDly (1, r);
        }
        dly[0].push (l); dly[1].push (r);
        double yl = dly[0].readInt (look), yr = dly[1].readInt (look);
        if (limiterOn)
        {
            const double peak = std::max (std::abs (l), std::abs (r));
            const double g = peak > ceil ? ceil / peak : 1.0;
            const double gm = minG.process (g);
            boxSum += gm - box[(size_t) boxPos]; box[(size_t) boxPos] = gm; boxPos = (boxPos + 1) % look;
            const double gs = std::min (1.0, boxSum / look);
            env = gs < env ? gs : env + 0.0015 * (gs - env);
            if (env > gs) env = gs;
            yl = std::clamp (yl * env, -ceil, ceil); yr = std::clamp (yr * env, -ceil, ceil);
            grDb = std::max (grDb, -gainToDb (env));
        }
        l = yl; r = yr;
    }
    double grDb = 0.0;   // vom Aufrufer nach dem Lesen zurücksetzen

private:
    double osDly (int c, double v)
    {
        if (osd[c].empty()) osd[c].assign ((size_t) Oversampler2x::kLatency, 0.0);
        auto& b = osd[c]; int& p = osdPos[c];
        const double out = b[(size_t) p]; b[(size_t) p] = v; p = (p + 1) % (int) b.size();
        return out;
    }
    double fs = 48000.0;
    int look = 72, boxPos = 0;
    DelayLine dly[2];
    SlidingMin minG;
    std::vector<double> box;
    double boxSum = 72, env = 1.0;
    Oversampler2x os;
    std::vector<double> osd[2]; int osdPos[2] { 0, 0 };
};

// Langsame Lautheitsanpassung (grob K-gewichtet) an den Eingang
class AutoGain
{
public:
    void prepare (double fs_)
    {
        fs = fs_; c = timeCoef (1500.0, fs); sm.prepare (fs, 300.0);
        for (auto* b : { &h0, &h1, &s0, &s1 }) b->reset();
        h0.highPass (fs, 60.0); h1.highPass (fs, 60.0); s0.highShelf (fs, 1700.0, 4.0); s1.highShelf (fs, 1700.0, 4.0);
        reset();
    }
    void reset() { pr = po = 1e-9; g = 1.0; for (auto* b : { &h0, &h1, &s0, &s1 }) b->reset(); sm.snap (0.0); }
    // ref = Eingang (bereits latenzgleich), wird nicht verändert
    inline void process (double refL, double refR, double& l, double& r, bool on)
    {
        const double a = 0.5 * (s0.process (h0.process (refL, 0), 0) + s0.process (h0.process (refR, 1), 1));
        const double b = 0.5 * (s1.process (h1.process (l, 0), 0) + s1.process (h1.process (r, 1), 1));
        pr += c * (a * a - pr); po += c * (b * b - po);
        const double target = std::clamp (std::sqrt ((pr + 1e-14) / (po + 1e-14)), 0.25, 4.0);
        g += 0.0005 * (target - g);
        if (std::abs (target - g) < 1e-9) g = target;
        sm.target = on ? 1.0 : 0.0;
        const double k = 1.0 + sm.next() * (g - 1.0);
        l *= k; r *= k;
        db = gainToDb (k);
    }
    double db = 0.0;
private:
    double fs = 48000.0, c = 0.001, pr = 1e-9, po = 1e-9, g = 1.0;
    Smooth sm;
    Biquad h0, h1, s0, s1;
};
} // namespace dm
