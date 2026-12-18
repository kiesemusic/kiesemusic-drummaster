// KieseMusic Drummaster – kleine, JUCE-freie FFT (radix-2, komplex, double)
#pragma once
#include <cmath>
#include <complex>
#include <vector>

namespace dm
{
class FFT
{
public:
    using C = std::complex<double>;

    explicit FFT (int order = 10) { init (order); }

    void init (int order)
    {
        n = 1 << order;
        rev.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b);
            rev[(size_t) i] = r;
        }
        tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * 3.14159265358979323846 * i / n);
    }

    int size() const { return n; }

    // In-place; inverse ohne 1/N-Skalierung
    void perform (C* d, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (d[i], d[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    const C w = tw[(size_t) (j * step)];
                    const double wr = w.real(), wi = inverse ? -w.imag() : w.imag();
                    const C b = d[i + j + half];
                    const double vr = b.real() * wr - b.imag() * wi, vi = b.real() * wi + b.imag() * wr;   // ohne __muldc3
                    const C u = d[i + j];
                    d[i + j] = C (u.real() + vr, u.imag() + vi);
                    d[i + j + half] = C (u.real() - vr, u.imag() - vi);
                }
        }
    }

private:
    int n = 0;
    std::vector<int> rev;
    std::vector<C> tw;
};
} // namespace dm
