// KieseMusic Drummaster – Stem-Engine FAST (DSP-Trennung der Drum-Summe in 6 Stems)
//
// Prinzip:
//   STFT (2048er-Fenster, 8-fache Überlappung). Für jeden Frame schätzt ein kleines NMF-Modell, wie viel
//   Kick / Snare / Toms / HiHat / Becken / Room gerade klingt. Daraus entstehen Masken pro Frequenz,
//   die sich IMMER exakt zu 1 addieren (Room = Rest). Alle Stems unverändert addiert = Eingangssumme.
//
//   Anschläge: Steigt in einem Oktavband die Leistung deutlich, wird ~27 ms gewartet und der gesamte
//   Leistungszuwachs auf die Instrument-Spektren zerlegt ("wer hat da gerade angeschlagen?").
//   Dafür läuft die Trennung 6 Frames hinter der Analyse her (Lookahead) – so sitzt die Entscheidung
//   schon auf dem allerersten Frame des Anschlags.
//   Schlag-Instrumente dürfen nur nach einem erkannten Anschlag ansteigen und klingen danach typisch ab.
//   Room ist der diffuse Rest (wenig Korrelation zwischen links und rechts, Ausklang).
//
//   LEARN: sammelt die Zuwachs-Spektren eindeutiger Kick-, Snare- und HiHat-Anschläge des Songs und
//   ersetzt damit die Start-Spektren.
#pragma once
#include "DMFFT.h"
#include "KMDsp.h"
#include <array>
#include <atomic>

namespace dm
{
using namespace km;

enum Stem { kKick = 0, kSnare, kToms, kHihat, kOverheads, kRoom, kNumStems };
inline const char* stemName (int s)
{
    static const char* n[] = { "KICK", "SNARE", "TOMS", "HIHAT", "OVERHEADS", "ROOM" };
    return n[s];
}

class StemEngine
{
public:
    static constexpr int kComps = 8;
    enum Comp { cKick, cSnare, cTomLo, cTomMid, cTomHi, cHihat, cCym, cRoom };
    static constexpr int kCompStem[kComps] = { kKick, kSnare, kToms, kToms, kToms, kHihat, kOverheads, kRoom };
    static constexpr int kLook = 9;                 // Lookahead in Frames (ein ganzes Fenster + 1)
    static constexpr int kClassify = 8;             // so viele Frames nach dem Anschlag wird entschieden
    static constexpr int kRing = kLook + 2;
    static constexpr int kBands = 10;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        order = fs > 60000.0 ? 12 : 11;
        N = 1 << order; hop = N / 8; bins = N / 2 + 1;
        fft.init (order);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));

        inBuf[0].assign ((size_t) N, 0.0); inBuf[1].assign ((size_t) N, 0.0);
        for (auto& s : outAcc) for (auto& c : s) c.assign ((size_t) N, 0.0);
        spec.assign ((size_t) N, {}); work.assign ((size_t) N, {});
        for (auto& f : ring) { f.L.assign ((size_t) bins, {}); f.R.assign ((size_t) bins, {}); f.V.assign ((size_t) bins, 0.0); f.coh.assign ((size_t) bins, 1.0); f.onset.fill (false); }
        sxx.assign ((size_t) bins, 1e-12); syy.assign ((size_t) bins, 1e-12); sxy.assign ((size_t) bins, {});
        for (auto& m : mask) m.assign ((size_t) bins, 0.0);
        bandOf.assign ((size_t) bins, -1);
        static constexpr double edges[kBands + 1] = { 30, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 16000, 1e9 };
        for (int k = 1; k < bins; ++k)
        {
            const double f = binHz (k);
            if (f < edges[0]) continue;
            int b = 0; while (b < kBands - 1 && f >= edges[b + 1]) ++b;
            bandOf[(size_t) k] = b;
        }
        lam.assign ((size_t) bins, 0.0); ratio.assign ((size_t) bins, 0.0); D.assign ((size_t) bins, 0.0);
        fw.assign ((size_t) bins, 1.0);
        for (int k = 0; k < bins; ++k) fw[(size_t) k] = 1.0 / std::sqrt (std::max (binHz (k), 30.0) / 1000.0);

        buildPriorTemplates();
        W = prior;
        for (int c = 0; c < kComps; ++c)
        {
            bandLimit[(size_t) c].assign ((size_t) bins, 1.0);
            const double fc = c == cKick ? 6000.0 : (c == cTomLo || c == cTomMid || c == cTomHi) ? 7000.0 : (c == cSnare ? 13000.0 : 1e9);
            for (int k = 0; k < bins; ++k) { const double r = binHz (k) / fc; bandLimit[(size_t) c][(size_t) k] = 1.0 / (1.0 + r * r * r * r); }
        }
        for (auto& l : learnAcc) l.assign ((size_t) bins, 0.0);
        reset();
    }

    void reset()
    {
        for (auto& b : inBuf) std::fill (b.begin(), b.end(), 0.0);
        for (auto& s : outAcc) for (auto& c : s) std::fill (c.begin(), c.end(), 0.0);
        for (auto& f : ring) { std::fill (f.V.begin(), f.V.end(), 0.0); f.onset.fill (false); std::fill (f.L.begin(), f.L.end(), FFT::C()); std::fill (f.R.begin(), f.R.end(), FFT::C()); }
        H.fill (0.0); grow.fill (0);
        inPos = outPos = fill = 0; frame = 0;
        pendingAge = -1; refractory = 0;
        longLevel = 1e-6;
        for (auto& s : hit) s = 0.0f;
    }

    int latencySamples() const { return N + kLook * hop; }

    inline void process (double l, double r, double (&outL)[kNumStems], double (&outR)[kNumStems])
    {
        inBuf[0][(size_t) inPos] = l; inBuf[1][(size_t) inPos] = r;
        inPos = (inPos + 1) % N;
        for (int s = 0; s < kNumStems; ++s)
        {
            outL[s] = outAcc[(size_t) s][0][(size_t) outPos] * 0.25;
            outR[s] = outAcc[(size_t) s][1][(size_t) outPos] * 0.25;
            outAcc[(size_t) s][0][(size_t) outPos] = 0.0; outAcc[(size_t) s][1][(size_t) outPos] = 0.0;
        }
        outPos = (outPos + 1) % N;
        if (++fill == hop) { fill = 0; processFrame(); }
    }

    // ---- LEARN ----------------------------------------------------------------
    void startLearn (double seconds = 12.0)
    {
        learnFrames = learnTotal = std::max (1, (int) (seconds * fs / hop));
        for (auto& l : learnAcc) std::fill (l.begin(), l.end(), 0.0);
        learnCount.fill (0);
    }
    float learnProgress() const { return learnTotal > 0 ? 1.0f - (float) learnFrames / (float) learnTotal : 1.0f; }
    bool learning() const { return learnFrames > 0; }
    bool hasLearned() const { return learned; }
    std::array<int, 3> learnHits() const { return learnCount; }

    std::vector<float> exportTemplates() const
    {
        std::vector<float> v; if (! learned) return v;
        v.push_back ((float) bins);
        for (int c : { (int) cKick, (int) cSnare, (int) cHihat }) for (int k = 0; k < bins; ++k) v.push_back ((float) W[(size_t) c][(size_t) k]);
        return v;
    }
    void importTemplates (const std::vector<float>& v)
    {
        if (v.empty() || (int) v[0] != bins || (int) v.size() != 1 + 3 * bins) return;
        for (int c : { (int) cKick, (int) cSnare, (int) cHihat }) if ((int) W[(size_t) c].size() != bins) return;   // noch nicht vorbereitet
        size_t i = 1;
        for (int c : { (int) cKick, (int) cSnare, (int) cHihat }) for (int k = 0; k < bins; ++k) W[(size_t) c][(size_t) k] = v[i++];
        learned = true;
    }
    void resetTemplates() { W = prior; learned = false; }

    // Start-Spektrum aus einem Einzelschlag (z. B. MODERN-Samples)
    void setTemplateFromAudio (int comp, const float* mono, int len)
    {
        std::vector<double> acc ((size_t) bins, 0.0);
        std::vector<FFT::C> buf ((size_t) N);
        const int maxLen = std::min (len, (int) (0.06 * fs));   // wie das Entscheidungsfenster: Anschlag + Körper
        int frames = 0;
        for (int start = 0; start <= maxLen; start += N / 8)
        {
            for (int i = 0; i < N; ++i) { const int j = start + i - N; buf[(size_t) i] = { (j >= 0 && j < len ? mono[j] : 0.0) * win[(size_t) i] * win[(size_t) i], 0.0 }; }
            fft.perform (buf.data(), false);
            for (int k = 0; k < bins; ++k) acc[(size_t) k] += std::abs (buf[(size_t) k]);
            ++frames;
        }
        if (frames == 0) return;
        normalise (acc);
        for (int k = 0; k < bins; ++k) acc[(size_t) k] = 0.85 * acc[(size_t) k] + 0.15 * prior[(size_t) comp][(size_t) k];
        normalise (acc);
        prior[(size_t) comp] = acc;
        if (! learned) W[(size_t) comp] = acc;
    }

    // Hit-LEDs (Oberfläche liest und lässt abklingen)
    std::array<std::atomic<float>, kNumStems> hit {};
    // Debug/Test
    std::vector<double>* dbgShares = nullptr;

private:
    struct Frame
    {
        std::vector<FFT::C> L, R;
        std::vector<double> V, coh;
        std::array<bool, kComps> onset {};
    };

    double binHz (int k) const { return k * fs / N; }
    static double gauss (double x, double mu, double sigma) { const double d = (x - mu) / sigma; return std::exp (-0.5 * d * d); }
    static void normalise (std::vector<double>& t) { double s = 0.0; for (double v : t) s += v; if (s > 0.0) for (auto& v : t) v /= s; }

    void buildPriorTemplates()
    {
        for (auto& t : prior) t.assign ((size_t) bins, 0.0);
        for (int k = 0; k < bins; ++k)
        {
            const double f = std::max (binHz (k), 10.0), lf = std::log2 (f);
            auto band = [lf] (double lo, double hi, double soft = 0.5)
            { return 1.0 / (1.0 + std::exp (-(lf - std::log2 (lo)) / (soft * 0.25))) / (1.0 + std::exp ((lf - std::log2 (hi)) / (soft * 0.25))); };
            prior[cKick][(size_t) k]   = gauss (lf, std::log2 (58.0), 0.55) + 0.25 * gauss (lf, std::log2 (110.0), 0.5) + 0.03 * band (2000, 6000);
            prior[cSnare][(size_t) k]  = 0.8 * gauss (lf, std::log2 (210.0), 0.45) + 0.45 * band (700, 9000) + 0.2 * gauss (lf, std::log2 (5000.0), 1.0);
            prior[cTomLo][(size_t) k]  = gauss (lf, std::log2 (85.0), 0.3) + 0.05 * band (1000, 5000);
            prior[cTomMid][(size_t) k] = gauss (lf, std::log2 (125.0), 0.3) + 0.05 * band (1000, 5000);
            prior[cTomHi][(size_t) k]  = gauss (lf, std::log2 (185.0), 0.3) + 0.05 * band (1000, 5000);
            prior[cHihat][(size_t) k]  = band (6500, 18000, 0.4) + 0.15 * band (3500, 6500);
            prior[cCym][(size_t) k]    = band (2500, 16000, 0.9) * (0.6 + 0.4 * gauss (lf, std::log2 (5000.0), 1.2));
            prior[cRoom][(size_t) k]   = band (120, 7000, 1.2) / std::sqrt (f / 500.0 + 0.3);
        }
        for (auto& t : prior) normalise (t);
    }

    Frame& slot (long f) { return ring[(size_t) (((f % kRing) + kRing) % kRing)]; }

    //--------------------------------------------------------------------------
    void processFrame()
    {
        Frame& cur = slot (frame);

        // 1) FFT (L und R gepackt), Betrag, Kohärenz
        for (int i = 0; i < N; ++i)
        {
            const int idx = (inPos + i) % N;
            spec[(size_t) i] = { inBuf[0][(size_t) idx] * win[(size_t) i], inBuf[1][(size_t) idx] * win[(size_t) i] };
        }
        fft.perform (spec.data(), false);
        double total = 1e-12;
        for (int k = 0; k < bins; ++k)
        {
            const FFT::C a = spec[(size_t) k], b = std::conj (spec[(size_t) ((N - k) % N)]);
            const FFT::C sum = a + b, dif = a - b;
            const FFT::C lk (sum.real() * 0.5, sum.imag() * 0.5), rk (dif.imag() * 0.5, -dif.real() * 0.5);
            cur.L[(size_t) k] = lk; cur.R[(size_t) k] = rk;
            const double pl = std::norm (lk), pr = std::norm (rk);
            cur.V[(size_t) k] = std::sqrt (pl + pr) + 1e-12;
            total += cur.V[(size_t) k];
            sxx[(size_t) k] += 0.25 * (pl - sxx[(size_t) k]);
            syy[(size_t) k] += 0.25 * (pr - syy[(size_t) k]);
            sxy[(size_t) k] += 0.25 * (lk * std::conj (rk) - sxy[(size_t) k]);
            cur.coh[(size_t) k] = std::clamp (std::abs (sxy[(size_t) k]) / std::sqrt (sxx[(size_t) k] * syy[(size_t) k] + 1e-30), 0.0, 1.0);
        }
        cur.onset.fill (false);

        const double frameLevel = total / bins;
        longLevel += 0.01 * (frameLevel - longLevel);
        const bool loudEnough = frameLevel > longLevel * 0.05;

        // 2) Anschlag erkennen: Leistungsanstieg in einem Oktavband gegenüber 4 Frames vorher
        if (frame >= 4)
        {
            const Frame& old = slot (frame - 4);
            std::array<double, kBands> inc {}, base {};
            double totalPow = 1e-30;
            for (int k = 1; k < bins; ++k)
            {
                const int b = bandOf[(size_t) k]; if (b < 0) continue;
                const double p = cur.V[(size_t) k] * cur.V[(size_t) k], po = old.V[(size_t) k] * old.V[(size_t) k];
                inc[(size_t) b] += std::max (0.0, p - po); base[(size_t) b] += po; totalPow += po;
            }
            double rise = 0.0;
            for (int b = 0; b < kBands; ++b) rise = std::max (rise, inc[(size_t) b] / (base[(size_t) b] + totalPow * 2e-3));
            if (refractory > 0) --refractory;
            if (loudEnough && rise > 3.0 && refractory == 0 && pendingAge < 0)
            {
                pendingFrame = frame; pendingAge = 0; refractory = 10;
                pendingRef = slot (frame - 1).V;   // Spektrum direkt vor dem Anschlag
            }
        }

        // 3) Nach kClassify Frames (ein volles Fenster): Zuwachs zerlegen -> wer hat angeschlagen?
        if (pendingAge >= 0 && ++pendingAge >= kClassify)
        {
            classify (cur);
            pendingAge = -1;
        }

        // 4) Trennung für den Frame, der kLook Frames zurückliegt
        if (frame >= kLook) separate (slot (frame - kLook));
        ++frame;
    }

    void classify (const Frame& now)
    {
        for (int k = 0; k < bins; ++k)
            D[(size_t) k] = std::max (0.0, now.V[(size_t) k] * now.V[(size_t) k] - pendingRef[(size_t) k] * pendingRef[(size_t) k]) + 1e-30;

        std::array<double, kComps> a {}, wsq {};
        for (int c = 0; c < cRoom; ++c)
        {
            double w = 1e-30; for (int k = 1; k < bins; ++k) w += W[(size_t) c][(size_t) k] * W[(size_t) c][(size_t) k];
            wsq[(size_t) c] = w; a[(size_t) c] = 1.0;
        }
        for (int it = 0; it < 30; ++it)
        {
            for (int k = 1; k < bins; ++k)
            {
                double sum = 1e-40;
                for (int c = 0; c < cRoom; ++c) sum += W[(size_t) c][(size_t) k] * W[(size_t) c][(size_t) k] * a[(size_t) c];
                lam[(size_t) k] = D[(size_t) k] / sum;
            }
            for (int c = 0; c < cRoom; ++c)
            {
                double num = 0.0;
                for (int k = 1; k < bins; ++k) num += W[(size_t) c][(size_t) k] * W[(size_t) c][(size_t) k] * lam[(size_t) k];
                a[(size_t) c] *= num / wsq[(size_t) c];
            }
        }
        std::array<double, kComps> share {};
        double tot = 1e-40;
        for (int c = 0; c < cRoom; ++c) { a[(size_t) c] *= wsq[(size_t) c]; tot += a[(size_t) c]; }
        Frame& target = slot (pendingFrame);
        for (int c = 0; c < cRoom; ++c)
        {
            share[(size_t) c] = a[(size_t) c] / tot;
            target.onset[(size_t) c] = share[(size_t) c] > (c == cCym ? 0.2 : 0.08);
        }
        // Toms direkt nach einer Kick sind fast immer deren Ausklang (Pitch fällt) -> ignorieren
        const bool afterKick = pendingFrame - lastKickFrame < 22;
        for (int c : { (int) cTomLo, (int) cTomMid, (int) cTomHi })
            if (target.onset[(size_t) c] && afterKick && share[(size_t) c] < 0.85) target.onset[(size_t) c] = false;
        if (target.onset[cKick]) lastKickFrame = pendingFrame;
        // eine erneute Kick innerhalb von ~60 ms ist ein Nachzügler desselben Schlags
        if (target.onset[cKick] && pendingFrame - prevKickFrame < 12 && share[cKick] < 0.9) target.onset[cKick] = false;
        if (target.onset[cKick]) prevKickFrame = pendingFrame;
        double hiInc = 0.0, hiBase = 1e-30, allBase = 1e-30;
        for (int k = 1; k < bins; ++k)
        {
            const double po = pendingRef[(size_t) k] * pendingRef[(size_t) k];
            allBase += po;
            if (bandOf[(size_t) k] >= 8) { hiInc += D[(size_t) k]; hiBase += po; }
        }
        if (hiInc / (hiBase + allBase * 1e-4) > 2.0)
        {
            if (share[cHihat] >= share[cCym] * 0.6) target.onset[cHihat] = true; else target.onset[cCym] = true;
        }
        if (dbgShares) { dbgShares->push_back ((double) pendingFrame); for (int c = 0; c < kComps; ++c) dbgShares->push_back (share[(size_t) c]); }

        if (learnFrames > 0)
        {
            int best = -1; double bestV = 0.0, second = 0.0;
            for (int c : { (int) cKick, (int) cSnare, (int) cHihat })
            {
                const double v = share[(size_t) c];
                if (v > bestV) { second = bestV; bestV = v; best = c; } else second = std::max (second, v);
            }
            if (best >= 0 && bestV > 0.45 && bestV > 2.0 * second)
            {
                const int slotIdx = best == cKick ? 0 : (best == cSnare ? 1 : 2);
                for (int k = 0; k < bins; ++k) learnAcc[(size_t) slotIdx][(size_t) k] += std::sqrt (D[(size_t) k]);
                ++learnCount[(size_t) slotIdx];
            }
        }
    }

    void separate (Frame& f)
    {
        static constexpr double decayMs[kComps] = { 160, 180, 350, 350, 300, 90, 1600, 400 };
        static constexpr int growFrames = 9;

        for (int c = 0; c < cRoom; ++c) if (f.onset[(size_t) c]) grow[(size_t) c] = growFrames;

        std::array<double, kComps> wsum {}, cap {};
        for (int c = 0; c < kComps; ++c)
        {
            double w = 1e-30, proj = 0.0;
            for (int k = 1; k < bins; ++k) { w += W[(size_t) c][(size_t) k] * fw[(size_t) k]; proj += W[(size_t) c][(size_t) k] * fw[(size_t) k] * f.V[(size_t) k]; }
            wsum[(size_t) c] = w; proj /= w;
            const double dec = std::exp (-(double) hop / (fs * decayMs[c] * 0.001));
            cap[(size_t) c] = H[(size_t) c] * dec * 1.02 + 1e-15;
            if (c == cRoom) H[(size_t) c] = std::max (H[(size_t) c], proj * 0.3);
            else if (grow[(size_t) c] > 0) H[(size_t) c] = std::max (H[(size_t) c], proj * 0.5);
            else H[(size_t) c] = H[(size_t) c] * dec;
        }
        for (int it = 0; it < 10; ++it)
        {
            for (int k = 1; k < bins; ++k)
            {
                double s = 1e-30;
                for (int c = 0; c < kComps; ++c) s += W[(size_t) c][(size_t) k] * H[(size_t) c];
                ratio[(size_t) k] = fw[(size_t) k] * f.V[(size_t) k] / s;
            }
            for (int c = 0; c < kComps; ++c)
            {
                double num = 0.0;
                for (int k = 1; k < bins; ++k) num += W[(size_t) c][(size_t) k] * ratio[(size_t) k];
                H[(size_t) c] *= num / wsum[(size_t) c];
                if (c != cRoom && grow[(size_t) c] <= 0)
                    H[(size_t) c] = std::min (H[(size_t) c], c == cCym ? cap[(size_t) c] * 1.1 : cap[(size_t) c]);
            }
        }
        for (int c = 0; c < kComps; ++c) if (grow[(size_t) c] > 0) --grow[(size_t) c];

        for (int k = 0; k < bins; ++k)
        {
            std::array<double, kComps> e {};
            double sum = 1e-60;
            for (int c = 0; c < kComps; ++c)
            {
                double v = W[(size_t) c][(size_t) k] * H[(size_t) c];
                v *= c == cRoom ? 0.6 + 1.6 * (1.0 - f.coh[(size_t) k]) : 0.55 + 0.45 * f.coh[(size_t) k];
                v *= bandLimit[(size_t) c][(size_t) k];      // Kick hat oben nichts verloren, Toms auch nicht
                e[(size_t) c] = v * v; sum += e[(size_t) c];
            }
            for (int s = 0; s < kNumStems; ++s) mask[(size_t) s][(size_t) k] = 0.0;
            for (int c = 0; c < kComps; ++c) if (kCompStem[c] != kRoom) mask[(size_t) kCompStem[c]][(size_t) k] += e[(size_t) c] / sum;
            double acc = 0.0;
            for (int s = 0; s < kRoom; ++s) { auto& m = mask[(size_t) s][(size_t) k]; m = std::clamp (m, 0.0, 1.0); acc += m; }
            if (acc > 1.0) for (int s = 0; s < kRoom; ++s) mask[(size_t) s][(size_t) k] /= acc;
            double rest = 1.0;
            for (int s = 0; s < kRoom; ++s) rest -= mask[(size_t) s][(size_t) k];
            mask[kRoom][(size_t) k] = std::max (0.0, rest);
        }

        for (int c = 0; c < cRoom; ++c) if (f.onset[(size_t) c]) hit[(size_t) kCompStem[c]] = 1.0f;

        if (learnFrames > 0 && --learnFrames == 0) finishLearn();

        for (int s = 0; s < kNumStems; ++s)
        {
            for (int k = 0; k < bins; ++k)
            {
                const double m = mask[(size_t) s][(size_t) k];
                const FFT::C a = f.L[(size_t) k] * m, b = f.R[(size_t) k] * m;
                work[(size_t) k] = FFT::C (a.real() - b.imag(), a.imag() + b.real());
                if (k > 0 && k < N / 2) work[(size_t) (N - k)] = FFT::C (a.real() + b.imag(), -a.imag() + b.real());
            }
            fft.perform (work.data(), true);
            for (int i = 0; i < N; ++i)
            {
                const int idx = (outPos + i) % N;
                const double w = win[(size_t) i] / N;
                outAcc[(size_t) s][0][(size_t) idx] += work[(size_t) i].real() * w;
                outAcc[(size_t) s][1][(size_t) idx] += work[(size_t) i].imag() * w;
            }
        }
    }

    void finishLearn()
    {
        const int comps[3] = { cKick, cSnare, cHihat };
        for (int i = 0; i < 3; ++i)
        {
            if (learnCount[(size_t) i] < 3) continue;
            const auto& t = learnAcc[(size_t) i];
            std::vector<double> sm ((size_t) bins);
            for (int k = 0; k < bins; ++k)
            {
                double a = 0; int n = 0;
                for (int j = std::max (0, k - 2); j <= std::min (bins - 1, k + 2); ++j) { a += t[(size_t) j]; ++n; }
                sm[(size_t) k] = a / n;
            }
            normalise (sm);
            for (int k = 0; k < bins; ++k) sm[(size_t) k] = 0.8 * sm[(size_t) k] + 0.2 * prior[(size_t) comps[i]][(size_t) k];
            normalise (sm);
            W[(size_t) comps[i]] = sm;
        }
        learned = true;
    }

    double fs = 48000.0;
    int order = 11, N = 2048, hop = 256, bins = 1025;
    FFT fft;
    std::vector<double> win;

    std::vector<double> inBuf[2];
    std::array<std::array<std::vector<double>, 2>, kNumStems> outAcc;
    int inPos = 0, outPos = 0, fill = 0;
    long frame = 0;

    std::vector<FFT::C> spec, work, sxy;
    std::vector<double> sxx, syy;
    std::array<Frame, kRing> ring;
    std::array<std::vector<double>, kNumStems> mask;
    std::vector<int> bandOf;
    std::vector<double> lam, ratio, D, fw;

    std::array<std::vector<double>, kComps> prior, W, bandLimit;
    std::array<double, kComps> H {};
    std::array<int, kComps> grow {};
    double longLevel = 1e-6;

    long pendingFrame = 0; int pendingAge = -1, refractory = 0;
    long lastKickFrame = -1000, prevKickFrame = -1000;
    std::vector<double> pendingRef;

    int learnFrames = 0, learnTotal = 0;
    std::array<std::vector<double>, 3> learnAcc;
    std::array<int, 3> learnCount {};
    bool learned = false;
};
} // namespace dm
