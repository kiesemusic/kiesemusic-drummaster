// KieseMusic Drummaster – gemeinsame DSP-Bausteine (Oversampling, Glättung, Hüllkurven)
#pragma once
#include "KMDsp.h"

namespace dm
{
using namespace km;

//==============================================================================
// Bessel I0 für das Kaiser-Fenster
inline double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < 1.0e-12 * sum) break;
    }
    return sum;
}

//==============================================================================
// 2x-Oversampling mit linearphasigem Halbband-FIR (63 Taps).
// Hin und zurück ergibt das exakt 31 Samples Verzögerung (ganzzahlig) -> der trockene Zweig
// wird einfach um 31 Samples verzögert und passt phasengenau zum übersampelten Zweig.
class Oversampler2x
{
public:
    static constexpr int kTaps = 63;
    static constexpr int kLatency = (kTaps - 1) / 2;   // in Basis-Samples (31)

    Oversampler2x()
    {
        const double beta = 8.0, centre = (kTaps - 1) * 0.5;
        double sum = 0.0;
        for (int i = 0; i < kTaps; ++i)
        {
            const double n = i - centre;
            const double sinc = n == 0.0 ? 0.5 : std::sin (kPi * 0.5 * n) / (kPi * n);
            const double r = 2.0 * i / (kTaps - 1) - 1.0;
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            h[(size_t) i] = sinc * w;
            sum += h[(size_t) i];
        }
        for (auto& c : h) c /= sum;
        reset();
    }

    void reset() { for (auto& b : up) b.fill (0.0); for (auto& b : dn) b.fill (0.0); upPos.fill (0); dnPos.fill (0); }

    // Ein Basis-Sample rein, Funktion f wird zweimal im doppelten Takt aufgerufen, ein Basis-Sample raus
    template <typename Fn>
    inline double process (double x, int ch, Fn&& f)
    {
        const double y0 = f (upStep (2.0 * x, ch));
        dnPush (y0, ch);
        const double out = dnFilter (ch);
        const double y1 = f (upStep (0.0, ch));
        dnPush (y1, ch);
        return out;
    }

private:
    inline double upStep (double v, int ch)
    {
        auto& b = up[(size_t) ch]; int& p = upPos[(size_t) ch];
        b[(size_t) p] = v;
        double acc = 0.0;
        int idx = p;
        for (int k = 0; k < kTaps; ++k) { acc += h[(size_t) k] * b[(size_t) idx]; idx = idx == 0 ? kTaps - 1 : idx - 1; }
        p = p + 1 == kTaps ? 0 : p + 1;
        return acc;
    }
    inline void dnPush (double v, int ch)
    {
        auto& b = dn[(size_t) ch]; int& p = dnPos[(size_t) ch];
        b[(size_t) p] = v;
        p = p + 1 == kTaps ? 0 : p + 1;
    }
    inline double dnFilter (int ch) const
    {
        const auto& b = dn[(size_t) ch];
        int idx = dnPos[(size_t) ch] == 0 ? kTaps - 1 : dnPos[(size_t) ch] - 1;   // neuester Wert
        double acc = 0.0;
        for (int k = 0; k < kTaps; ++k) { acc += h[(size_t) k] * b[(size_t) idx]; idx = idx == 0 ? kTaps - 1 : idx - 1; }
        return acc;
    }

    std::array<double, kTaps> h {};
    std::array<std::array<double, kTaps>, 2> up {}, dn {};
    std::array<int, 2> upPos {}, dnPos {};
};

//==============================================================================
// Glättung eines Parameters; rastet exakt auf dem Ziel ein (wichtig für bitgenaues Neutral)
struct Smooth
{
    double v = 0.0, target = 0.0, c = 0.01;
    void prepare (double fs, double ms) { c = timeCoef (ms, fs); }
    void snap (double x) { v = target = x; }
    inline double next() { v += c * (target - v); if (std::abs (target - v) < 1.0e-7) v = target; return v; }
};

// Hüllkurve mit getrenntem Attack/Release (linear)
struct EnvFollower
{
    double a = 0.1, r = 0.001, e = 0.0;
    void set (double fs, double attMs, double relMs) { a = timeCoef (attMs, fs); r = timeCoef (relMs, fs); }
    void reset() { e = 0.0; }
    inline double process (double x) { e += (x > e ? a : r) * (x - e); return e; }
};

} // namespace dm
