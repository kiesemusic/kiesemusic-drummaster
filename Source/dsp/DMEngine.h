// KieseMusic Drummaster – ADAPTIVE DRUM DYNAMICS ENGINE (nach "Adaptive Drum Dynamics Engine", KieseMusic)
//
//  Analyse auf mehreren Ebenen, komprimiert wird als EINE musikalische Einheit (stereo-gekoppelt):
//   - 5 Detektoren: Fast Peak, Short RMS, Long RMS, Transienten-Sicherheit, Crest Factor (+ Schlagdichte)
//   - adaptiver Sidechain-EQ: Sub-lastige Kicks und Dauer-Becken lösen nicht überproportional aus
//   - adaptive Ratio/Knee: leichte Überschreitung sanft, mittlere deutlich, extreme Ausreißer kontrolliert
//   - adaptiver Attack + Transient Protection (PUNCH): Anschlag bleibt stehen, Körper wird verdichtet
//   - Multi-Stage-Release (Fast/Medium/Slow), gewichtet nach Dichte, Dauer der Gain Reduction und Bassanteil
//   - Anti-Pumping: begrenzt die Regelgeschwindigkeit, solange Becken durchklingen
//   - Cymbal Protect: nutzt die getrennten Stems – HiHat/Becken bekommen nur einen Teil der Gain Reduction
//   - DENSITY: zweite, langsame Verdichtungsstufe für die durchschnittliche Energie
//   - Harmonic Engine (CHARACTER): Clean, VCA, FET, Tube, Tape, Crush – 2x Oversampling, Drive folgt der GR
//   - MIX: phasen- und latenzrichtige Parallelkompression
//  Alle adaptiven Größen sind selbst geglättet und begrenzt (sonst wird der Kompressor unruhig).
#pragma once
#include "DMCommon.h"
#include "DMStems.h"

namespace dm
{
enum Character { chClean = 0, chVCA, chFET, chTube, chTape, chCrush, kNumCharacters };
inline const char* characterName (int c) { static const char* n[] = { "CLEAN", "VCA", "FET", "TUBE", "TAPE", "CRUSH" }; return n[c]; }

struct EngineParams
{
    double compress = 0.0;     // 0..1   Intensität der Hauptkompression
    double punch    = 0.5;     // 0..1   Schutz der Transienten
    double glue     = 0.5;     // 0..1   zeitliche Kopplung (mehr = ruhigeres, langsameres Release)
    double density  = 0.0;     // 0..1   Verdichtung der durchschnittlichen Energie
    double attackMs = 0.0;     // 0 = AUTO, sonst 0.1..50 ms
    double releaseMs= 0.0;     // 0 = AUTO, sonst 15..800 ms
    int    character= chClean;
    double drive    = 0.3;     // 0..1   Stärke der Harmonic Engine
    double mix      = 1.0;     // 0..1
    bool transientProtect = true, cymbalProtect = true, antiPump = true, adaptiveSC = true, stereoLock = true;
};

class DrumEngine
{
public:
    void prepare (double fs_)
    {
        fs = fs_;
        la = std::max (1, (int) std::lround (0.002 * fs));          // 2 ms Vorlauf für die Transienten-Erkennung
        for (auto& d : stemDelay) { d[0].prepare (la + 8); d[1].prepare (la + 8); }
        wetDelay[0].prepare (Oversampler2x::kLatency + 8); wetDelay[1].prepare (Oversampler2x::kLatency + 8);
        dryDelay[0].prepare (la + Oversampler2x::kLatency + 8); dryDelay[1].prepare (la + Oversampler2x::kLatency + 8);

        peakEnv.set (fs, 0.05, 10.0);
        rmsShortC = timeCoef (10.0, fs); rmsLongC = timeCoef (300.0, fs); refC = timeCoef (3000.0, fs);
        tcFast.set (fs, 0.5, 20.0); tcSlow.set (fs, 15.0, 120.0);
        lfC = timeCoef (300.0, fs); hfC = timeCoef (400.0, fs); hfPeak.set (fs, 0.5, 60.0);
        densC = timeCoef (1500.0, fs);
        relF = timeCoef (40.0, fs); relM = timeCoef (120.0, fs); relS = timeCoef (500.0, fs);
        adaptC = timeCoef (150.0, fs);
        dens.prepare (fs);
        for (auto* s : { &sCompress, &sPunch, &sGlue, &sDensity, &sMix, &sDrive }) s->prepare (fs, 30.0);
        lfBand.lowPass (fs, 100.0); hfBand.highPass (fs, 6000.0);
        tubeLp.lowPass (2.0 * fs, 14000.0); tapeLp.lowPass (2.0 * fs, 11000.0);
        reset();
    }

    void reset()
    {
        for (auto& d : stemDelay) { d[0].reset(); d[1].reset(); }
        for (auto& d : wetDelay) d.reset();
        for (auto& d : dryDelay) d.reset();
        os.reset();
        peakEnv.reset(); tcFast.reset(); tcSlow.reset(); hfPeak.reset();
        pShort = pLong = pRef = 1e-9; lfPow = hfPow = allPow = 1e-9;
        grF = grM = grS = grOut = 0.0; grL = grR = 0.0;
        rate = 0.0; lastOnset = -100000; n = 0; tcPrev = 0.0;
        wS = 0.6; wL = 0.25; wP = 0.15; attNow = 10.0; wFast = 0.3; wSlow = 0.3;
        grHold = 0.0;
        dens.reset();
        for (auto* b : { &scHp0, &scHp1, &scShelf0, &scShelf1, &lfBand, &hfBand, &tubeLp, &tapeLp }) b->reset();
        scFreq = scShelf = -1.0;
        first = true;
        meterGr = meterDensity = 0.0;
    }

    int latencySamples() const { return la + Oversampler2x::kLatency; }

    void setParams (const EngineParams& p)
    {
        prm = p;
        sCompress.target = p.compress; sPunch.target = p.punch; sGlue.target = p.glue;
        sDensity.target = p.density; sMix.target = p.mix; sDrive.target = p.drive;
        if (first) { for (auto* s : { &sCompress, &sPunch, &sGlue, &sDensity, &sMix, &sDrive }) s->snap (s->target); first = false; }
    }

    // Meter
    double meterGr = 0.0, meterDensity = 0.0;

    // stems: 6 Stereo-Stems (Summe = Bus). Ausgang: komprimierte, gemischte Summe (latenz: la + 31)
    inline void process (const double (&sL)[kNumStems], const double (&sR)[kNumStems], double& outL, double& outR)
    {
        const double compress = sCompress.next(), punch = sPunch.next(), glue = sGlue.next();
        const double density = sDensity.next(), mix = sMix.next(), drive = sDrive.next();

        double xL = 0.0, xR = 0.0;
        for (int s = 0; s < kNumStems; ++s) { xL += sL[s]; xR += sR[s]; }

        // ---- 1) Analyse ---------------------------------------------------------
        // Spektral: Bassanteil (Sub/Kick) und anhaltende Höhenenergie (Becken)
        const double mono = 0.5 * (xL + xR);
        const double lf = lfBand.process (mono, 0), hf = hfBand.process (mono, 0);
        lfPow += lfC * (lf * lf - lfPow); hfPow += hfC * (hf * hf - hfPow); allPow += lfC * (mono * mono - allPow);
        const double lfDom = std::clamp (lfPow / (allPow + 1e-12) * 1.5, 0.0, 1.0);
        const double hfPk = hfPeak.process (std::abs (hf));
        // Becken-Kontinuität: Höhen-RMS nahe an der Höhen-Spitze = gleichmäßiges Rauschen statt Einzelschlag
        const double hfCont = std::clamp ((std::sqrt (hfPow) / (hfPk + 1e-9) - 0.25) / 0.45, 0.0, 1.0)
                              * std::clamp (hfPow / (allPow + 1e-12) * 20.0, 0.0, 1.0);

        // adaptiver Sidechain-EQ (alle 64 Samples nachgeführt)
        if ((n & 63) == 0)
        {
            const double f = prm.adaptiveSC ? 45.0 + 85.0 * lfDom : 60.0;
            const double sh = prm.adaptiveSC ? -7.0 * hfCont : 0.0;
            if (std::abs (f - scFreq) > 1.0) { scFreq = f; scHp0.highPass (fs, f); scHp1.highPass (fs, f); }
            if (std::abs (sh - scShelf) > 0.2) { scShelf = sh; scShelf0.highShelf (fs, 5000.0, sh); scShelf1.highShelf (fs, 5000.0, sh); }
        }
        const double scL = scShelf0.process (scHp0.process (xL, 0), 0);
        const double scR = scShelf1.process (scHp1.process (xR, 0), 0);

        // Detektoren
        const double pk = peakEnv.process (std::max (std::abs (scL), std::abs (scR)));
        const double pw = 0.5 * (scL * scL + scR * scR);
        pShort += rmsShortC * (pw - pShort); pLong += rmsLongC * (pw - pLong); pRef += refC * (pw - pRef);
        const double peakDb = gainToDb (pk + 1e-9), shortDb = 10.0 * std::log10 (pShort + 1e-18), longDb = 10.0 * std::log10 (pLong + 1e-18);
        const double refDb = 10.0 * std::log10 (pRef + 1e-18);
        const double crest = peakDb - longDb;
        const double scm = 0.5 * (std::abs (scL) + std::abs (scR));
        const double tc = std::clamp ((gainToDb (tcFast.process (scm) + 1e-9) - gainToDb (tcSlow.process (scm) + 1e-9)) / 9.0, 0.0, 1.0);

        // Schlagdichte (Anschläge pro Sekunde)
        rate *= 1.0 - densC;
        if (tcPrev < 0.5 && tc >= 0.5 && n - lastOnset > (long) (0.03 * fs)) { rate += 1.0; lastOnset = n; }
        tcPrev = tc;
        const double hitsPerSec = rate * densC * fs;
        const double densN = std::clamp (hitsPerSec / 8.0, 0.0, 1.0);
        const double crestN = std::clamp ((crest - 6.0) / 12.0, 0.0, 1.0);

        // ---- 2) adaptive Gewichtung und Zeitkonstanten (selbst geglättet) -------
        const double wPt = 0.10 + 0.15 * (1.0 - densN) * crestN;
        const double wLt = 0.15 + 0.35 * densN;
        wP += adaptC * (wPt - wP); wL += adaptC * (wLt - wL); wS = 1.0 - wP - wL;
        const double level = wS * shortDb + wL * longDb + wP * peakDb;

        double attT = 4.0 + 26.0 * (1.0 - densN) * crestN;              // Einzelschlag: Transiente erhalten
        if (prm.attackMs > 0.0) attT = prm.attackMs;
        attNow += adaptC * (attT - attNow);

        // ---- 3) Kennlinie: progressive Ratio, Soft-Knee, Range -------------------
        const double thr = refDb + 9.0 - 21.0 * compress;               // Schwelle läuft mit dem Song mit
        const double over = level - thr;
        double target = 0.0;
        if (compress > 0.0)
        {
            const double r1 = 1.5 + 1.5 * compress, r2 = 3.0 + 3.0 * compress, r3 = 8.0 + 12.0 * compress;
            auto seg = [] (double x, double r) { return x * (1.0 - 1.0 / r); };
            const double knee = 8.0;
            double o = over;
            if (o > -knee * 0.5 && o < knee * 0.5) o = (o + knee * 0.5) * (o + knee * 0.5) / (2.0 * knee);   // weicher Einstieg
            else if (o <= -knee * 0.5) o = 0.0;
            target = seg (std::min (o, 6.0), r1) + seg (std::clamp (o - 6.0, 0.0, 8.0), r2) + seg (std::max (0.0, o - 14.0), r3);
            target = std::min (target, 2.0 + 13.0 * compress);         // Range
        }

        // Transient Protection (PUNCH): während eines erkannten Anschlags weniger Gain Reduction
        if (prm.transientProtect && compress > 0.0)
        {
            const double fastSequence = std::clamp ((densN - 0.6) / 0.4, 0.0, 1.0);   // Blastbeat: kürzerer Schutz
            target *= 1.0 - punch * tc * (1.0 - 0.6 * fastSequence);
        }

        // ---- 4) Multi-Stage-Release ----------------------------------------------
        const double att = timeCoef (attNow, fs);
        auto follow = [&] (double& g, double rel) { g += (target > g ? att : rel) * (target - g); };
        double gr;
        if (prm.releaseMs > 0.0)
        {
            follow (grM, timeCoef (prm.releaseMs, fs));
            gr = grM;
        }
        else
        {
            follow (grF, relF); follow (grM, relM); follow (grS, relS);
            grHold += timeCoef (target > 3.0 ? 300.0 : 150.0, fs) * ((target > 3.0 ? 1.0 : 0.0) - grHold);   // lang anhaltende GR
            const double wSlowT = std::clamp (0.15 + 0.5 * glue + 0.35 * densN + 0.2 * grHold, 0.0, 0.95);
            const double wFastT = (1.0 - wSlowT) * (1.0 - densN) * (1.0 - 0.7 * lfDom);  // nie der Kick-Welle folgen
            wSlow += adaptC * (wSlowT - wSlow); wFast += adaptC * (wFastT - wFast);
            const double wMed = std::max (0.0, 1.0 - wSlow - wFast);
            gr = wFast * grF + wMed * grM + wSlow * grS;
        }

        // ---- 5) Anti-Pumping: bei durchklingenden Becken keine schnellen Sprünge ----
        if (prm.antiPump)
        {
            const double maxStep = (0.35 - 0.27 * hfCont) * 1000.0 / fs;   // dB pro Sample
            gr = std::clamp (gr, grOut - maxStep * 3.0, grOut + maxStep);  // Erholung langsamer als Zugriff
        }
        grOut = gr;

        // Stereo: gekoppelt (Standard) oder halb gekoppelt
        double gainL = dbToGain (-grOut), gainR = gainL;
        if (! prm.stereoLock && compress > 0.0)
        {
            const double dl = gainToDb (std::abs (scL) + 1e-9) - gainToDb (std::abs (scR) + 1e-9);
            gainL = dbToGain (-grOut * std::clamp (1.0 + 0.15 * dl / 6.0, 0.7, 1.3));
            gainR = dbToGain (-grOut * std::clamp (1.0 - 0.15 * dl / 6.0, 0.7, 1.3));
        }

        // ---- 6) DENSITY: langsame Verdichtung der durchschnittlichen Energie ----------
        const double gD = density > 0.0 ? dens.process (xL * gainL, xR * gainR, density, refDb) : 1.0;
        meterDensity = dens.grDb;

        // ---- 7) Anwenden auf die (verzögerten) Stems, Cymbal Protect --------------
        double wetL = 0.0, wetR = 0.0, dL = 0.0, dR = 0.0;
        const double gLt = gainL * gD, gRt = gainR * gD;
        const double protect = prm.cymbalProtect ? 0.75 : 0.0;
        for (int s = 0; s < kNumStems; ++s)
        {
            stemDelay[(size_t) s][0].push (sL[s]); stemDelay[(size_t) s][1].push (sR[s]);
            const double a = stemDelay[(size_t) s][0].readInt (la), b = stemDelay[(size_t) s][1].readInt (la);
            dL += a; dR += b;
            const bool cym = (s == kHihat || s == kOverheads);
            const double gl = cym ? 1.0 - (1.0 - gLt) * (1.0 - protect) : gLt;
            const double gr2 = cym ? 1.0 - (1.0 - gRt) * (1.0 - protect) : gRt;
            wetL += a * gl; wetR += b * gr2;
        }
        meterGr = grOut;

        // ---- 8) Harmonic Engine (2x Oversampling; Clean = nur gleiche Latenz) -------
        const int ch = prm.character;
        if (ch == chClean)
        {
            wetDelay[0].push (wetL); wetDelay[1].push (wetR);
            wetL = wetDelay[0].readInt (Oversampler2x::kLatency); wetR = wetDelay[1].readInt (Oversampler2x::kLatency);
            os.process (0.0, 0, [] (double v) { return v; }); os.process (0.0, 1, [] (double v) { return v; });
        }
        else
        {
            const double k = drive * (1.0 + 0.08 * grOut);              // mehr Kompression -> etwas mehr Charakter
            const double norm = 0.25 / std::max (1e-6, std::abs (rawShape (ch, 0.25, k)));   // -12 dBFS bleibt gleich laut
            wetL = os.process (wetL, 0, [&] (double v) { return post (ch, rawShape (ch, v, k) * norm, 0); });
            wetR = os.process (wetR, 1, [&] (double v) { return post (ch, rawShape (ch, v, k) * norm, 1); });
        }

        // ---- 9) MIX (trockener Zweig exakt gleich verzögert) ----------------------
        dryDelay[0].push (dL); dryDelay[1].push (dR);   // dL/dR sind schon um la verzögert
        const double dryL = dryDelay[0].readInt (Oversampler2x::kLatency), dryR = dryDelay[1].readInt (Oversampler2x::kLatency);
        outL = dryL + mix * (wetL - dryL);
        outR = dryR + mix * (wetR - dryR);
        ++n;
    }

private:
    // Sättigungskennlinien (im doppelten Takt). k = Drive (0..~1.5). Kleine Signale bleiben ~gleich laut.
    static inline double rawShape (int ch, double x, double k)
    {
        switch (ch)
        {
            case chVCA:  { const double g = 1.0 + 1.5 * k; return std::tanh (x * g) / g; }                         // straff, wenig Obertöne
            case chFET:  { const double g = 1.5 + 5.0 * k; return std::atan (x * g) / g; }                         // aggressiv, ungerade Obertöne
            case chTube: { const double g = 1.0 + 3.0 * k, b = 0.18; return (std::tanh (g * (x + b)) - std::tanh (g * b)) / g; }   // gerade Obertöne
            case chTape: { const double g = 1.0 + 2.5 * k; const double v = x * g; return v / (1.0 + std::abs (v)) / g; }          // weiche Spitzen
            case chCrush:{ const double g = 4.0 + 14.0 * k; return std::clamp (std::tanh (x * g) * 1.2, -1.0, 1.0) / g; }         // extrem dicht, dreckig
            default: return x;
        }
    }
    inline double post (int ch, double y, int c)
    {
        if (ch == chTube) return tubeLp.process (y, c);      // etwas runder in den Höhen
        if (ch == chTape) return tapeLp.process (y, c);      // Band-typischer Höhenabfall
        return y;
    }

    // DENSITY: sanfte, langsame Verdichtung (RMS 50 ms, Ratio 2, Range bis 6 dB)
    struct DensityStage
    {
        double c = 0.001, att = 0.001, rel = 0.0001, p = 1e-9, grDb = 0.0;
        void prepare (double fs) { c = timeCoef (50.0, fs); att = timeCoef (40.0, fs); rel = timeCoef (300.0, fs); }
        void reset() { p = 1e-9; grDb = 0.0; }
        double process (double l, double r, double amount, double refDb)
        {
            p += c * (0.5 * (l * l + r * r) - p);
            const double lev = 10.0 * std::log10 (p + 1e-18);
            const double thr = refDb - 2.0 - 6.0 * amount;
            const double target = std::min (std::max (0.0, lev - thr) * 0.5, 6.0 * amount);
            grDb += (target > grDb ? att : rel) * (target - grDb);
            return dbToGain (-grDb);
        }
    };

    double fs = 48000.0;
    int la = 96;
    EngineParams prm;
    bool first = true;
    long n = 0, lastOnset = -100000;

    std::array<std::array<DelayLine, 2>, kNumStems> stemDelay;
    DelayLine wetDelay[2], dryDelay[2];
    Oversampler2x os;

    EnvFollower peakEnv, tcFast, tcSlow, hfPeak;
    double rmsShortC = 0, rmsLongC = 0, refC = 0, pShort = 1e-9, pLong = 1e-9, pRef = 1e-9;
    double lfC = 0, hfC = 0, lfPow = 1e-9, hfPow = 1e-9, allPow = 1e-9;
    double densC = 0, rate = 0, tcPrev = 0;
    double relF = 0, relM = 0, relS = 0, adaptC = 0;
    double grF = 0, grM = 0, grS = 0, grOut = 0, grL = 0, grR = 0, grHold = 0;
    double wS = 0.6, wL = 0.25, wP = 0.15, attNow = 10, wFast = 0.3, wSlow = 0.3;
    double scFreq = -1, scShelf = -1;
    Biquad scHp0, scHp1, scShelf0, scShelf1, lfBand, hfBand, tubeLp, tapeLp;
    DensityStage dens;
    Smooth sCompress, sPunch, sGlue, sDensity, sMix, sDrive;
};
} // namespace dm
