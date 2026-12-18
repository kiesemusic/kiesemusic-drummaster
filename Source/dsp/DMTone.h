// KieseMusic Drummaster – TONE (Klangfarbe) und LOW-END (SUB + TIGHT)
#pragma once
#include "DMCommon.h"

namespace dm
{
// TONE: Kipp-EQ (dunkel <-> hell) + Bass-Shelf 90 Hz + Höhen-Shelf 10 kHz. Bei 0 komplett aus.
class ToneEQ
{
public:
    void prepare (double fs_) { fs = fs_; for (auto* s : { &sTone, &sLow, &sHigh }) s->prepare (fs, 25.0); last[0] = last[1] = last[2] = -999; reset(); first = true; }
    void reset() { for (auto* b : { &tLo, &tHi, &sLo, &sHi }) b->reset(); first = true; }
    void set (double tone, double lowDb, double highDb)
    {
        sTone.target = tone; sLow.target = lowDb; sHigh.target = highDb;
        if (first) { sTone.snap (tone); sLow.snap (lowDb); sHigh.snap (highDb); first = false; }
    }
    inline void process (double& l, double& r, int i)
    {
        const double t = sTone.next(), lo = sLow.next(), hi = sHigh.next();
        if (t == 0.0 && lo == 0.0 && hi == 0.0) return;
        if ((t != last[0] || lo != last[1] || hi != last[2]) && ((i & 31) == 0 || last[0] < -998))
        {
            last[0] = t; last[1] = lo; last[2] = hi;
            tLo.lowShelf (fs, 300.0, -4.5 * t); tHi.highShelf (fs, 3000.0, 4.5 * t);
            sLo.lowShelf (fs, 90.0, lo); sHi.highShelf (fs, 10000.0, hi);
        }
        l = sHi.process (sLo.process (tHi.process (tLo.process (l, 0), 0), 0), 0);
        r = sHi.process (sLo.process (tHi.process (tLo.process (r, 1), 1), 1), 1);
    }
private:
    double fs = 48000.0, last[3] {};
    bool first = true;
    Smooth sTone, sLow, sHigh;
    Biquad tLo, tHi, sLo, sHi;
};

// LOW-END: TIGHT (strafft den Bass dynamisch) + SUB (Oktav-Teiler, Unterton). Bei 0 komplett aus.
class LowEnd
{
public:
    void prepare (double fs_)
    {
        fs = fs_; sSub.prepare (fs, 25.0); sTight.prepare (fs, 25.0);
        tiFast.set (fs, 2.0, 40.0); tiSlow.set (fs, 25.0, 300.0); subEnv.set (fs, 1.0, 60.0);
        lastF = -1; first = true; reset();
    }
    void reset()
    {
        for (auto* b : { &tightLp, &lp1, &lp2, &lp3, &lp4 }) b->reset();
        tiFast.reset(); tiSlow.reset(); subEnv.reset();
        state = 1.0; prev = 0.0; armed = true; first = true;
    }
    void set (double sub, double tight, double freq)
    {
        sSub.target = sub; sTight.target = tight;
        if (first) { sSub.snap (sub); sTight.snap (tight); first = false; }
        if (freq != lastF)
        {
            lastF = freq;
            lp1.lowPass (fs, freq * 1.6); lp2.lowPass (fs, freq * 1.6); lp3.lowPass (fs, freq); lp4.lowPass (fs, freq);
            tightLp.lowPass (fs, std::max (120.0, freq * 2.5));
        }
    }
    inline void process (double& l, double& r)
    {
        const double tight = sTight.next(), sub = sSub.next();
        const double mono = 0.5 * (l + r);
        if (tight > 0.0)
        {
            const double lo0 = tightLp.process (l, 0), lo1 = tightLp.process (r, 1);
            const double det = 0.5 * (std::abs (lo0) + std::abs (lo1));
            const double f = tiFast.process (det), s = tiSlow.process (det);
            const double sus = std::clamp ((gainToDb (s + 1e-9) - gainToDb (f + 1e-9)) / 10.0, 0.0, 1.0);
            const double cut = tight * (0.35 + 0.6 * sus);
            l -= cut * lo0; r -= cut * lo1;
        }
        if (sub > 0.0)
        {
            const double x = lp2.process (lp1.process (mono, 0), 0);
            const double e = subEnv.process (std::abs (x));
            const double hyst = 0.02 * e;
            if (armed && prev <= hyst && x > hyst) { state = -state; armed = false; }
            if (x < -hyst) armed = true;
            prev = x;
            const double s = lp4.process (lp3.process (state * e, 0), 0) * sub * 2.2;
            l += s; r += s;
        }
    }
private:
    double fs = 48000.0, lastF = -1, state = 1.0, prev = 0.0;
    bool armed = true, first = true;
    Smooth sSub, sTight;
    EnvFollower tiFast, tiSlow, subEnv;
    Biquad tightLp, lp1, lp2, lp3, lp4;
};
} // namespace dm
