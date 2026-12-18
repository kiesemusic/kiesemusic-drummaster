// KieseMusic – DSP-Grundbausteine (aus Vocal Push übernommen) (JUCE-frei)
#pragma once
#include <algorithm>
#include <cstdint>
#include <array>
#include <cmath>
#include <vector>
#include <string>
#include <atomic>
#include <new>

namespace km
{

constexpr double kPi = 3.14159265358979323846;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g)  { return 20.0 * std::log10 (std::max (g, 1.0e-7)); }
inline double clamp01 (double x)   { return std::clamp (x, 0.0, 1.0); }
inline double lerp (double a, double b, double t) { return a + (b - a) * t; }

// Koeffizient für One-Pole-Glättung mit Zeitkonstante ms
inline double timeCoef (double ms, double fs)
{
    return ms <= 0.0 ? 1.0 : 1.0 - std::exp (-1.0 / (0.001 * ms * fs));
}

//==============================================================================
// Biquad (RBJ Cookbook, TDF-II), bis zu 2 Kanäle
class Biquad
{
public:
    static constexpr int kMaxCh = 2;

    void highPass  (double fs, double f, double q = 0.7071) { set (fs, f, q, 0, T::HP); }
    void lowPass   (double fs, double f, double q = 0.7071) { set (fs, f, q, 0, T::LP); }
    void bandPass  (double fs, double f, double q)          { set (fs, f, q, 0, T::BP); }
    void peak      (double fs, double f, double q, double db) { set (fs, f, q, db, T::PK); }
    void lowShelf  (double fs, double f, double db)         { set (fs, f, 0.7071, db, T::LS); }
    void highShelf (double fs, double f, double db)         { set (fs, f, 0.7071, db, T::HS); }

    void reset() { for (auto& s : z) s = { 0.0, 0.0 }; }

    inline double process (double x, int ch)
    {
        auto& s = z[(size_t) ch];
        const double y = b0 * x + s[0];
        s[0] = b1 * x - a1 * y + s[1];
        s[1] = b2 * x - a2 * y;
        return y;
    }

private:
    enum class T { HP, LP, BP, PK, LS, HS };

    void set (double fs, double f, double q, double db, T t)
    {
        f = std::clamp (f, 10.0, 0.45 * fs);
        const double w0 = 2.0 * kPi * f / fs;
        const double cw = std::cos (w0), sw = std::sin (w0);
        double nb0 = 1, nb1 = 0, nb2 = 0, na0 = 1, na1 = 0, na2 = 0;

        if (t == T::LS || t == T::HS)
        {
            const double A = std::pow (10.0, db / 40.0);
            const double alpha = sw / 2.0 * std::sqrt (2.0);
            const double sA = 2.0 * std::sqrt (A) * alpha;
            if (t == T::LS)
            {
                nb0 =        A * ((A + 1) - (A - 1) * cw + sA);
                nb1 =  2.0 * A * ((A - 1) - (A + 1) * cw);
                nb2 =        A * ((A + 1) - (A - 1) * cw - sA);
                na0 =             (A + 1) + (A - 1) * cw + sA;
                na1 = -2.0 *     ((A - 1) + (A + 1) * cw);
                na2 =             (A + 1) + (A - 1) * cw - sA;
            }
            else
            {
                nb0 =        A * ((A + 1) + (A - 1) * cw + sA);
                nb1 = -2.0 * A * ((A - 1) + (A + 1) * cw);
                nb2 =        A * ((A + 1) + (A - 1) * cw - sA);
                na0 =             (A + 1) - (A - 1) * cw + sA;
                na1 =  2.0 *     ((A - 1) - (A + 1) * cw);
                na2 =             (A + 1) - (A - 1) * cw - sA;
            }
        }
        else
        {
            const double alpha = sw / (2.0 * q);
            switch (t)
            {
                case T::HP: nb0 = (1 + cw) / 2; nb1 = -(1 + cw); nb2 = (1 + cw) / 2; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
                case T::LP: nb0 = (1 - cw) / 2; nb1 =  (1 - cw); nb2 = (1 - cw) / 2; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
                case T::BP: nb0 = alpha; nb1 = 0; nb2 = -alpha; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
                case T::PK:
                {
                    const double A = std::pow (10.0, db / 40.0);
                    nb0 = 1 + alpha * A; nb1 = -2 * cw; nb2 = 1 - alpha * A;
                    na0 = 1 + alpha / A; na1 = -2 * cw; na2 = 1 - alpha / A;
                    break;
                }
                default: break;
            }
        }
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
    }

    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<std::array<double, 2>, kMaxCh> z {};
};

//==============================================================================
// Ringpuffer-Delay mit fraktionalem Lesen (kubisch)
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        pos = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
    // Verwaltungsdaten stimmig? (falsch nur, wenn der Speicher von außen überschrieben wurde)
    bool ok() const { return ! buf.empty() && (size_t) size == buf.size() && mask == size - 1 && pos >= 0 && pos <= mask; }
    std::string diag() const { return "size " + std::to_string (size) + " mask " + std::to_string (mask) + " pos " + std::to_string (pos) + " buf " + std::to_string (buf.size()); }

    // Ohne prepare() ist der Puffer leer: dann nichts tun statt ungültigen Speicher anzufassen
    inline void push (double x) { if (buf.empty()) return; buf[(size_t) pos] = (float) x; pos = (pos + 1) & mask; }

    // Delay in Samples (>= 1, nach push() aufrufen)
    inline double read (double d) const
    {
        d = std::clamp (d, 1.0, (double) (size - 4));
        const double rp = (double) pos - 1.0 - d;
        const int i = (int) std::floor (rp);
        const double f = rp - i;
        const double y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const double c1 = 0.5 * (y2 - y0);
        const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
        const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    inline double readInt (int d) const { return buf.empty() ? 0.0 : at (pos - 1 - d); }  // exakt d Samples Verzögerung

private:
    inline double at (int i) const { return buf[(size_t) (i & mask)]; }
    std::vector<float> buf;
    int size = 0, mask = 0, pos = 0;
};

//==============================================================================
// Gleitendes Minimum über ein festes Fenster (monotone Deque, O(1) amortisiert)
class SlidingMin
{
public:
    void prepare (int window)
    {
        win = std::max (1, window);
        cap = 1;
        while (cap < win + 2) cap <<= 1;
        vals.assign ((size_t) cap, 0.0);
        idx.assign ((size_t) cap, 0);
        reset();
    }
    void reset() { head = tail = 0; n = 0; }

    inline double process (double v)
    {
        if (vals.empty()) return v;   // ohne prepare() kein Fenster: Eingang unverändert durchreichen
        while (tail != head && vals[(size_t) ((tail - 1) & (cap - 1))] >= v)
            tail = (tail - 1) & (cap - 1);
        vals[(size_t) tail] = v; idx[(size_t) tail] = n; tail = (tail + 1) & (cap - 1);
        while (idx[(size_t) head] <= n - win) head = (head + 1) & (cap - 1);
        ++n;
        return vals[(size_t) head];
    }

private:
    std::vector<double> vals;
    std::vector<long long> idx;
    int win = 1, cap = 1, head = 0, tail = 0;
    long long n = 0;
};

//==============================================================================
// Weißes Rauschen (xorshift), -1..1
class Noise
{
public:
    explicit Noise (uint32_t seed = 0x9E3779B9u) : s (seed ? seed : 1u) {}
    inline double next()
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (double) s / 2147483648.0 - 1.0;
    }
    inline double uni() { return 0.5 * (next() + 1.0); }   // 0..1
private:
    uint32_t s;
};

//==============================================================================
// Linkwitz-Riley-Weiche 4. Ordnung (Summe = Allpass, phasengleich)
class LR4
{
public:
    void set (double fs, double f) { lp1.lowPass (fs, f); lp2.lowPass (fs, f); hp1.highPass (fs, f); hp2.highPass (fs, f); }
    void reset() { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
    inline void split (double x, int ch, double& lo, double& hi)
    {
        lo = lp2.process (lp1.process (x, ch), ch);
        hi = hp2.process (hp1.process (x, ch), ch);
    }
private:
    Biquad lp1, lp2, hp1, hp2;
};

//==============================================================================
// Langsame Pegelangleichung (Ausgang an Eingang), z. B. nach Sättigung
class AutoGain
{
public:
    void prepare (double fs) { c = timeCoef (300.0, fs); reset(); }
    void reset() { inP = outP = 1.0e-6; }
    inline double gain (double in, double out)
    {
        inP  += c * (in * in - inP);
        outP += c * (out * out - outP);
        const double g = std::sqrt ((inP + 1.0e-9) / (outP + 1.0e-9));
        return std::clamp (g, 0.25, 4.0);
    }
private:
    double c = 0.001, inP = 1.0e-6, outP = 1.0e-6;
};

} // namespace km
