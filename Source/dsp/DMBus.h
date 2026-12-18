// KieseMusic Drummaster – Summen-Kette (JUCE-frei, offline testbar)
//
// Reihenfolge:  PUNCH-Transient -> TONE -> LOW-END -> GLUE -> PARALLEL -> SMASH -> AUTO-GAIN -> OUTPUT -> LIMITER
//
// Grundsatz: Steht alles auf neutral, ist der Ausgang bitgenau der Eingang – nur um die feste
// Latenz (SMASH-Oversampling + Limiter-Lookahead) verzögert. Jedes Modul springt bei 0 komplett raus.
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

//==============================================================================
// Kompressor-Kern (Gain-Reduktion im dB-Bereich, Soft-Knee), wird von GLUE, PARALLEL und SMASH genutzt
class CompCore
{
public:
    void prepare (double fs_) { fs = fs_; reset(); }
    void reset() { grDb = 0.0; }
    void setTimes (double attMs, double relMs) { att = timeCoef (attMs, fs); rel = timeCoef (relMs, fs); }
    void setCurve (double thrDb, double ratio, double kneeDb) { thr = thrDb; slope = 1.0 - 1.0 / std::max (1.0, ratio); knee = kneeDb; }

    // liefert Gain-Reduktion in dB (>= 0)
    inline double process (double level)
    {
        const double x = gainToDb (level);
        const double over = x - thr;
        double target = 0.0;
        if (knee > 0.0 && std::abs (over) <= knee * 0.5)
            target = slope * (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
        else if (over > 0.0)
            target = slope * over;
        grDb += (target > grDb ? att : rel) * (target - grDb);
        return grDb;
    }
    double current() const { return grDb; }

private:
    double fs = 48000.0, att = 0.1, rel = 0.001, thr = 0.0, slope = 0.75, knee = 6.0, grDb = 0.0;
};

//==============================================================================
struct BusParams
{
    double punch      = 0.0;   // 0..1   Makro
    double tone       = 0.0;   // -1..1  dunkel <-> hell
    double lowShelfDb = 0.0;   // -12..12 (90 Hz)
    double highShelfDb= 0.0;   // -12..12 (10 kHz)
    double sub        = 0.0;   // 0..1
    double tight      = 0.0;   // 0..1
    double lowFreq    = 60.0;  // 40..120 Hz
    double glue       = 0.0;   // 0..1
    double glueAttMs  = 10.0;
    double glueRelMs  = 300.0;
    double glueRatio  = 4.0;
    double glueScHp   = 90.0;
    double parDrive   = 0.5;   // 0..1
    double parMix     = 0.0;   // 0..1
    double smash      = 0.0;   // 0..1
    double ceilingDb  = -0.3;
    double outputDb   = 0.0;
    bool   autoGain   = true;
    bool   limiter    = true;
};

// Wohin das PUNCH-Makro die Regler schiebt (Phase 1: Transient auf der Summe;
// ab Phase 2 wandert der Transient-Anteil auf Kick und Snare)
struct PunchMap
{
    double transient, glue, parMix, smash;
    static PunchMap from (const BusParams& p)
    {
        const double k = clamp01 (p.punch);
        PunchMap m;
        m.transient = k;                                          // bis +8 dB Anschlag
        m.glue      = clamp01 (p.glue + 0.45 * k);
        m.parMix    = clamp01 (p.parMix + 0.55 * k);
        m.smash     = clamp01 (p.smash + 0.6 * clamp01 ((k - 0.7) / 0.3));
        return m;
    }
};

//==============================================================================
class DrumBus
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        lookahead = std::max (1, (int) std::lround (0.0015 * fs));
        dryDelay[0].prepare (Oversampler2x::kLatency + 8);
        dryDelay[1].prepare (Oversampler2x::kLatency + 8);
        refDelay[0].prepare (Oversampler2x::kLatency + 8);
        refDelay[1].prepare (Oversampler2x::kLatency + 8);
        limDelay[0].prepare (lookahead + 8);
        limDelay[1].prepare (lookahead + 8);
        limMin.prepare (lookahead + 1);
        boxBuf.assign ((size_t) lookahead, 1.0);

        for (auto* s : { &sTrans, &sTone, &sLowS, &sHighS, &sSub, &sTight, &sGlue, &sParMix, &sParDrive, &sSmash, &sOut, &sAuto })
            s->prepare (fs, 25.0);

        trFast.set (fs, 0.5, 30.0);  trSlow.set (fs, 25.0, 180.0);
        tiFast.set (fs, 2.0, 40.0);  tiSlow.set (fs, 25.0, 300.0);
        subEnv.set (fs, 1.0, 60.0);

        glue.prepare (fs); par.prepare (fs); smashComp.prepare (fs);
        par.setTimes (0.4, 90.0);       par.setCurve (-34.0, 20.0, 6.0);
        smashComp.setTimes (0.08, 55.0); smashComp.setCurve (-38.0, 50.0, 3.0);

        // grob K-gewichtet (wie Lautheitsmessung): Bässe zählen weniger, Präsenz etwas mehr
        agRefFilt.highPass (fs, 60.0); agOutFilt.highPass (fs, 60.0);
        agRefShelf.highShelf (fs, 1700.0, 4.0); agOutShelf.highShelf (fs, 1700.0, 4.0);
        agCoef = timeCoef (1500.0, fs);

        lastTone = lastLowS = lastHighS = lastLowF = lastScHp = -999.0;
        reset();
    }

    void reset()
    {
        for (auto& d : dryDelay) d.reset();
        for (auto& d : refDelay) d.reset();
        for (auto& d : limDelay) d.reset();
        limMin.reset();
        std::fill (boxBuf.begin(), boxBuf.end(), 1.0);
        boxSum = (double) lookahead; boxPos = 0; limEnv = 1.0;
        os.reset();
        trFast.reset(); trSlow.reset(); tiFast.reset(); tiSlow.reset(); subEnv.reset();
        glue.reset(); par.reset(); smashComp.reset();
        for (auto* b : { &toneLo, &toneHi, &shelfLo, &shelfHi, &tightLp, &subLp1, &subLp2, &subLp3, &subLp4, &glueHp, &agRefFilt, &agOutFilt })
            b->reset();
        subState = 1.0; subPrev = 0.0; subArmed = true;
        agRef = agOut = 1.0e-6; agGain = 1.0;
        grGlue = grSmash = grLim = 0.0;
        first = true;
    }

    int latencySamples() const { return Oversampler2x::kLatency + lookahead; }

    // Meter (Gain-Reduktion in dB, letzter Block)
    double grGlue = 0.0, grSmash = 0.0, grLim = 0.0, autoGainDb = 0.0;

    void setParams (const BusParams& p)
    {
        prm = p;
        const auto m = PunchMap::from (p);
        sTrans.target = m.transient; sGlue.target = m.glue; sParMix.target = m.parMix; sSmash.target = m.smash;
        sTone.target = p.tone; sLowS.target = p.lowShelfDb; sHighS.target = p.highShelfDb;
        sSub.target = p.sub; sTight.target = p.tight; sParDrive.target = p.parDrive;
        sOut.target = p.outputDb; sAuto.target = p.autoGain ? 1.0 : 0.0;
        glue.setTimes (p.glueAttMs, p.glueRelMs);

        if (first)
        {
            for (auto* s : { &sTrans, &sTone, &sLowS, &sHighS, &sSub, &sTight, &sGlue, &sParMix, &sParDrive, &sSmash, &sOut, &sAuto })
                s->snap (s->target);
            first = false;
        }
        if (p.lowFreq != lastLowF)
        {
            lastLowF = p.lowFreq;
            subLp1.lowPass (fs, p.lowFreq * 1.6); subLp2.lowPass (fs, p.lowFreq * 1.6);
            subLp3.lowPass (fs, p.lowFreq);       subLp4.lowPass (fs, p.lowFreq);
            tightLp.lowPass (fs, std::max (120.0, p.lowFreq * 2.5));
        }
        if (p.glueScHp != lastScHp) { lastScHp = p.glueScHp; glueHp.highPass (fs, p.glueScHp); }
    }

    // In-place, 1 oder 2 Kanäle
    void process (float* const* ch, int numCh, int n)
    {
        numCh = std::min (numCh, 2);
        if (numCh <= 0) return;
        double mGlue = 0.0, mSmash = 0.0, mLim = 0.0;

        for (int i = 0; i < n; ++i)
        {
            double x[2];
            x[0] = ch[0][i];
            x[1] = numCh > 1 ? ch[1][i] : x[0];

            // Referenz für AUTO-GAIN: Eingang, um die SMASH-Latenz verzögert
            double ref[2];
            for (int c = 0; c < 2; ++c) { refDelay[c].push (x[c]); ref[c] = refDelay[c].readInt (Oversampler2x::kLatency); }

            // ---- PUNCH-Transient (Summe) -----------------------------------
            const double trAmt = sTrans.next();
            {
                const double det = 0.5 * (std::abs (x[0]) + std::abs (x[1]));
                const double f = trFast.process (det), s = trSlow.process (det);
                if (trAmt > 0.0)
                {
                    const double diff = std::clamp (gainToDb (f + 1e-9) - gainToDb (s + 1e-9), 0.0, 12.0);
                    const double g = dbToGain (trAmt * 8.0 * (diff / 12.0) * 1.6);
                    x[0] *= g; x[1] *= g;
                }
            }

            // ---- TONE -------------------------------------------------------
            const double tone = sTone.next(), lowS = sLowS.next(), highS = sHighS.next();
            if (tone != 0.0 || lowS != 0.0 || highS != 0.0)
            {
                updateTone (tone, lowS, highS, i);
                for (int c = 0; c < 2; ++c)
                    x[c] = shelfHi.process (shelfLo.process (toneHi.process (toneLo.process (x[c], c), c), c), c);
            }

            // ---- LOW-END: TIGHT + SUB -----------------------------------------
            const double tight = sTight.next(), sub = sSub.next();
            {
                const double mono = 0.5 * (x[0] + x[1]);
                if (tight > 0.0)
                {
                    double lo[2] = { tightLp.process (x[0], 0), tightLp.process (x[1], 1) };
                    const double det = 0.5 * (std::abs (lo[0]) + std::abs (lo[1]));
                    const double f = tiFast.process (det), s = tiSlow.process (det);
                    const double sus = std::clamp ((gainToDb (s + 1e-9) - gainToDb (f + 1e-9)) / 10.0, 0.0, 1.0);
                    const double cut = tight * (0.35 + 0.6 * sus);      // etwas Grund-Straffung + Sustain weg
                    x[0] -= cut * lo[0]; x[1] -= cut * lo[1];
                }
                if (sub > 0.0)
                {
                    const double l = subLp2.process (subLp1.process (mono, 0), 0);
                    const double e = subEnv.process (std::abs (l));
                    // Oktav-Teiler: bei jedem positiven Nulldurchgang (mit Hysterese) umschalten
                    const double hyst = 0.02 * e;
                    if (subArmed && subPrev <= hyst && l > hyst) { subState = -subState; subArmed = false; }
                    if (l < -hyst) subArmed = true;
                    subPrev = l;
                    const double s = subLp4.process (subLp3.process (subState * e, 0), 0);
                    const double add = s * sub * 2.2;
                    x[0] += add; x[1] += add;
                }
            }

            // ---- GLUE -------------------------------------------------------
            const double gAmt = sGlue.next();
            if (gAmt > 0.0)
            {
                glue.setCurve (-30.0 * gAmt, prm.glueRatio, 6.0);
                const double sc = std::max (std::abs (glueHp.process (x[0], 0)), std::abs (glueHp.process (x[1], 1)));
                const double gr = glue.process (sc);
                const double makeup = 30.0 * gAmt * (1.0 - 1.0 / prm.glueRatio) * 0.35;
                const double g = dbToGain (makeup - gr);
                x[0] *= g; x[1] *= g;
                mGlue = std::max (mGlue, gr);
            }

            // ---- PARALLEL (New York) ------------------------------------------
            const double pMix = sParMix.next(), pDrive = sParDrive.next();
            if (pMix > 0.0)
            {
                const double inG = dbToGain (12.0 * pDrive);
                const double gr = par.process (std::max (std::abs (x[0]), std::abs (x[1])) * inG);
                const double g = inG * dbToGain (16.0 - gr);
                for (int c = 0; c < 2; ++c)
                {
                    const double p = std::tanh (x[c] * g * 0.9) / 0.9;
                    x[c] = x[c] * (1.0 - 0.3 * pMix) + p * pMix * 0.6;
                }
            }

            // ---- SMASH (2x Oversampling, trockener Zweig latenzgleich) ----------
            const double sAmt = sSmash.next();
            {
                double dry[2];
                for (int c = 0; c < 2; ++c) { dryDelay[c].push (x[c]); dry[c] = dryDelay[c].readInt (Oversampler2x::kLatency); }
                if (sAmt > 0.0)
                {
                    const double gr = smashComp.process (std::max (std::abs (x[0]), std::abs (x[1])));
                    mSmash = std::max (mSmash, gr);
                    const double pre = dbToGain (30.0 - gr);
                    const double drive = 1.0 + 4.0 * sAmt;
                    for (int c = 0; c < 2; ++c)
                    {
                        const double w = os.process (x[c] * pre, c, [drive] (double v) { return std::tanh (v * drive) / drive; });
                        x[c] = dry[c] * (1.0 - 0.5 * sAmt) + w * sAmt * 0.9;
                    }
                }
                else
                {
                    // Oversampler weiterlaufen lassen, damit beim Einschalten kein alter Rest auftaucht
                    for (int c = 0; c < 2; ++c) { os.process (0.0, c, [] (double v) { return v; }); x[c] = dry[c]; }
                }
            }

            // ---- AUTO-GAIN (gleiche Lautheit wie der Eingang) -----------------
            const double agAmt = sAuto.next();
            {
                const double r = 0.5 * (agRefShelf.process (agRefFilt.process (ref[0], 0), 0) + agRefShelf.process (agRefFilt.process (ref[1], 1), 1));
                const double o = 0.5 * (agOutShelf.process (agOutFilt.process (x[0], 0), 0) + agOutShelf.process (agOutFilt.process (x[1], 1), 1));
                agRef += agCoef * (r * r - agRef);
                agOut += agCoef * (o * o - agOut);
                const double target = std::clamp (std::sqrt ((agRef + 1e-12) / (agOut + 1e-12)), 0.25, 4.0);
                agGain += 0.0005 * (target - agGain);
                if (std::abs (target - agGain) < 1.0e-9) agGain = target;
                const double g = 1.0 + agAmt * (agGain - 1.0);
                const double out = dbToGain (sOut.next());
                x[0] *= g * out; x[1] *= g * out;
            }

            // ---- LIMITER (Lookahead, garantiert unter der Ceiling) -------------
            {
                double y[2];
                for (int c = 0; c < 2; ++c) { limDelay[c].push (x[c]); y[c] = limDelay[c].readInt (lookahead); }
                if (prm.limiter)
                {
                    const double ceil = dbToGain (prm.ceilingDb);
                    const double peak = std::max (std::abs (x[0]), std::abs (x[1]));
                    const double g = peak > ceil ? ceil / peak : 1.0;
                    const double gm = limMin.process (g);
                    boxSum += gm - boxBuf[(size_t) boxPos];
                    boxBuf[(size_t) boxPos] = gm;
                    boxPos = boxPos + 1 == lookahead ? 0 : boxPos + 1;
                    const double gs = std::min (1.0, boxSum / (double) lookahead);
                    limEnv = gs < limEnv ? gs : limEnv + 0.0015 * (gs - limEnv);
                    if (limEnv > gs) limEnv = gs;
                    for (int c = 0; c < 2; ++c) y[c] = std::clamp (y[c] * limEnv, -ceil, ceil);
                    mLim = std::max (mLim, -gainToDb (limEnv));
                }
                ch[0][i] = (float) y[0];
                if (numCh > 1) ch[1][i] = (float) y[1];
            }
        }
        grGlue = mGlue; grSmash = mSmash; grLim = mLim;
        autoGainDb = gainToDb (1.0 + sAuto.v * (agGain - 1.0));
    }

private:
    void updateTone (double tone, double lowS, double highS, int i)
    {
        // nur bei Änderung neu berechnen, während einer Regler-Fahrt höchstens alle 32 Samples
        if (tone == lastTone && lowS == lastLowS && highS == lastHighS) return;
        if ((i & 31) != 0 && lastTone > -998.0) return;
        lastTone = tone; lastLowS = lowS; lastHighS = highS;
        toneLo.lowShelf (fs, 300.0, -4.5 * tone);
        toneHi.highShelf (fs, 3000.0, 4.5 * tone);
        shelfLo.lowShelf (fs, 90.0, lowS);
        shelfHi.highShelf (fs, 10000.0, highS);
    }

    double fs = 48000.0;
    BusParams prm;
    bool first = true;

    Smooth sTrans, sTone, sLowS, sHighS, sSub, sTight, sGlue, sParMix, sParDrive, sSmash, sOut, sAuto;
    EnvFollower trFast, trSlow, tiFast, tiSlow, subEnv;
    Biquad toneLo, toneHi, shelfLo, shelfHi, tightLp, subLp1, subLp2, subLp3, subLp4, glueHp, agRefFilt, agOutFilt, agRefShelf, agOutShelf;
    double lastTone = -999, lastLowS = -999, lastHighS = -999, lastLowF = -999, lastScHp = -999;
    double subState = 1.0, subPrev = 0.0; bool subArmed = true;

    CompCore glue, par, smashComp;
    Oversampler2x os;
    DelayLine dryDelay[2], refDelay[2], limDelay[2];

    double agRef = 1e-6, agOut = 1e-6, agGain = 1.0, agCoef = 0.001;

    int lookahead = 72;
    SlidingMin limMin;
    std::vector<double> boxBuf;
    double boxSum = 72.0, limEnv = 1.0;
    int boxPos = 0;
};

} // namespace dm
