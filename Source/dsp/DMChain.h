// KieseMusic Drummaster – komplette Signalkette (JUCE-frei, offline testbar)
//
//   Eingang -> STEM-ENGINE (6 Stems) -> MODERN (Kick/Snare-Samples) -> Stem-Pegel/Solo/Mute
//           -> ADAPTIVE DRUM DYNAMICS ENGINE (+ Character, Mix) -> TONE -> LOW-END
//           -> AUTO-GAIN -> OUTPUT -> PEAK CONTROL (Soft-Clip + Limiter)
//
// Neutral (alles aus) = Eingang, nur um die feste Latenz verzögert (Stem-Summe ist exakt, Rest bitgenau).
#pragma once
#include "DMStems.h"
#include "DMModern.h"
#include "DMEngine.h"
#include "DMTone.h"
#include "DMPeak.h"

namespace dm
{
struct ChainParams
{
    EngineParams eng;
    double modern = 0.0;
    std::array<double, kNumStems> stemDb {};
    std::array<bool, kNumStems> mute {}, solo {};
    double tone = 0.0, lowShelfDb = 0.0, highShelfDb = 0.0;
    double sub = 0.0, tight = 0.0, lowFreq = 60.0;
    double clipDb = 0.0, ceilingDb = -0.3, outputDb = 0.0;
    bool limiter = true, autoGain = true;
};

class DrumChain
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        stems.prepare (fs);
        modKick.prepare (fs, 65.0, 5000.0); modSnare.prepare (fs, 60.0, 12000.0);
        modKick.setLayers (kickLayersAtFs()); modSnare.setLayers (snareLayersAtFs());
        if (! kickBank.empty()) stems.setTemplateFromAudio (StemEngine::cKick, loudestMono (kickBank).data(), (int) loudestMono (kickBank).size());
        if (! snareBank.empty()) stems.setTemplateFromAudio (StemEngine::cSnare, loudestMono (snareBank).data(), (int) loudestMono (snareBank).size());
        if (! savedTemplates.empty()) stems.importTemplates (savedTemplates);
        const int md = modKick.latencySamples();
        for (auto& d : otherDelay) { d[0].prepare (md + 8); d[1].prepare (md + 8); }
        engine.prepare (fs); tone.prepare (fs); low.prepare (fs); peak.prepare (fs); ag.prepare (fs);
        refDelay[0].prepare (preAgLatency() + 8); refDelay[1].prepare (preAgLatency() + 8);
        for (auto& g : stemGain) g.prepare (fs, 20.0);
        sOut.prepare (fs, 25.0);
        first = true;
    }

    void reset()
    {
        stems.reset(); modKick.reset(); modSnare.reset(); engine.reset(); tone.reset(); low.reset(); peak.reset(); ag.reset();
        for (auto& d : otherDelay) { d[0].reset(); d[1].reset(); }
        refDelay[0].reset(); refDelay[1].reset();
        first = true;   // nächste Parameter werden ohne Gleitfahrt übernommen
    }

    int preAgLatency() const { return stems.latencySamples() + modKick.latencySamples() + engine.latencySamples(); }
    int latencySamples() const { return preAgLatency() + peak.latencySamples(); }

    // Samples für MODERN (48 kHz, Stereo, je Velocity ein Layer) – vor prepare() setzen
    void setSampleBanks (std::vector<SampleLayer> kick, std::vector<SampleLayer> snare, double bankRate)
    {
        kickBank = std::move (kick); snareBank = std::move (snare); bankFs = bankRate;
    }

    void setParams (const ChainParams& p)
    {
        prm = p;
        engine.setParams (p.eng);
        tone.set (p.tone, p.lowShelfDb, p.highShelfDb);
        low.set (p.sub, p.tight, p.lowFreq);
        bool anySolo = false;
        for (bool s : p.solo) anySolo |= s;
        for (int s = 0; s < kNumStems; ++s)
        {
            double g = p.mute[(size_t) s] ? 0.0 : dbToGain (p.stemDb[(size_t) s]);
            if (anySolo && ! p.solo[(size_t) s]) g = 0.0;
            stemGain[(size_t) s].target = g;
        }
        sOut.target = dbToGain (p.outputDb);
        if (first) { for (auto& g : stemGain) g.snap (g.target); sOut.snap (sOut.target); first = false; }
    }

    // LEARN
    void startLearn (double seconds = 12.0) { stems.startLearn (seconds); }
    float learnProgress() const { return stems.learnProgress(); }
    bool learning() const { return stems.learning(); }
    bool hasLearned() const { return stems.hasLearned(); }
    std::vector<float> exportTemplates() const { return stems.exportTemplates(); }
    void setSavedTemplates (std::vector<float> t) { savedTemplates = std::move (t); stems.importTemplates (savedTemplates); }
    void resetLearn() { savedTemplates.clear(); stems.resetTemplates(); }

    // Meter
    StemEngine& stemEngine() { return stems; }
    double meterGr() const { return engine.meterGr; }
    double meterDensity() const { return engine.meterDensity; }
    double meterAutoGain() const { return ag.db; }
    double takePeakGr() { const double g = peak.grDb; peak.grDb = 0.0; return g; }
    int modernVelocity (int which) const { return which == 0 ? modKick.lastVelocity.load() : modSnare.lastVelocity.load(); }

    void process (float* const* ch, int numCh, int n)
    {
        numCh = std::min (numCh, 2);
        if (numCh <= 0) return;
        const int preLat = preAgLatency();
        for (int i = 0; i < n; ++i)
        {
            const double inL = ch[0][i], inR = numCh > 1 ? ch[1][i] : inL;

            double sL[kNumStems], sR[kNumStems];
            stems.process (inL, inR, sL, sR);

            // MODERN auf Kick und Snare, die übrigen Stems gleich verzögern
            modKick.process (sL[kKick], sR[kKick], prm.modern);
            modSnare.process (sL[kSnare], sR[kSnare], prm.modern);
            const int md = modKick.latencySamples();
            for (int s = 0; s < kNumStems; ++s)
            {
                if (s == kKick || s == kSnare) continue;
                otherDelay[(size_t) s][0].push (sL[s]); otherDelay[(size_t) s][1].push (sR[s]);
                sL[s] = otherDelay[(size_t) s][0].readInt (md); sR[s] = otherDelay[(size_t) s][1].readInt (md);
            }
            for (int s = 0; s < kNumStems; ++s) { const double g = stemGain[(size_t) s].next(); sL[s] *= g; sR[s] *= g; }

            double l, r;
            engine.process (sL, sR, l, r);
            tone.process (l, r, i);
            low.process (l, r);

            refDelay[0].push (inL); refDelay[1].push (inR);
            ag.process (refDelay[0].readInt (preLat), refDelay[1].readInt (preLat), l, r, prm.autoGain);
            const double og = sOut.next(); l *= og; r *= og;

            peak.process (l, r, prm.clipDb, prm.ceilingDb, prm.limiter);
            ch[0][i] = (float) l;
            if (numCh > 1) ch[1][i] = (float) r;
        }
    }

private:
    std::vector<SampleLayer> atFs (const std::vector<SampleLayer>& bank) const
    {
        std::vector<SampleLayer> out;
        for (const auto& b : bank)
        {
            SampleLayer s; s.velocity = b.velocity;
            s.L = resampleHermite (b.L, fs / bankFs); s.R = resampleHermite (b.R, fs / bankFs);
            s.mono.resize (s.L.size());
            for (size_t i = 0; i < s.L.size(); ++i) s.mono[i] = 0.5f * (s.L[i] + s.R[i]);
            out.push_back (std::move (s));
        }
        return out;
    }
    std::vector<SampleLayer> kickLayersAtFs() const { return atFs (kickBank); }
    std::vector<SampleLayer> snareLayersAtFs() const { return atFs (snareBank); }
    std::vector<float> loudestMono (const std::vector<SampleLayer>& bank) const
    {
        const auto& b = bank.back();
        auto m = resampleHermite (b.L, fs / bankFs); auto r = resampleHermite (b.R, fs / bankFs);
        for (size_t i = 0; i < m.size() && i < r.size(); ++i) m[i] = 0.5f * (m[i] + r[i]);
        return m;
    }

    double fs = 48000.0, bankFs = 48000.0;
    ChainParams prm;
    bool first = true;
    StemEngine stems;
    ModernLayer modKick, modSnare;
    std::array<std::array<DelayLine, 2>, kNumStems> otherDelay;
    std::array<Smooth, kNumStems> stemGain;
    DrumEngine engine;
    ToneEQ tone;
    LowEnd low;
    AutoGain ag;
    DelayLine refDelay[2];
    Smooth sOut;
    PeakControl peak;
    std::vector<SampleLayer> kickBank, snareBank;
    std::vector<float> savedTemplates;
};
} // namespace dm
