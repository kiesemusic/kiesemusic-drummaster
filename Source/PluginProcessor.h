// KieseMusic Drummaster – Audio-Prozessor
#pragma once
#include <JuceHeader.h>
#include "dsp/DMPresets.h"

namespace dmid
{
    // Drum Engine
    inline const juce::String compress = "compress", punch = "punch", glue = "glue", density = "density",
        attack = "attack", release = "release", character = "character", drive = "drive", mix = "mix",
        tProtect = "tProtect", cProtect = "cProtect", antiPump = "antiPump", adaptSC = "adaptSC", stereoLock = "stereoLock";
    // Stems
    inline const juce::String modern = "modern";
    inline juce::String stemLevel (int s) { return "stemLvl" + juce::String (s); }
    inline juce::String stemMute (int s)  { return "stemMute" + juce::String (s); }
    inline juce::String stemSolo (int s)  { return "stemSolo" + juce::String (s); }
    // Tone / Low-End / Peak
    inline const juce::String tone = "tone", lowShelf = "lowShelf", highShelf = "highShelf",
        sub = "sub", tight = "tight", lowFreq = "lowFreq",
        clip = "clip", ceiling = "ceiling", output = "output", limiter = "limiter", autoGain = "autoGain";
}

class KMDrummasterProcessor : public juce::AudioProcessor
{
public:
    KMDrummasterProcessor();
    ~KMDrummasterProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "KieseMusic Drummaster"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Presets
    void applyPreset (int index);
    int  currentPreset = 0;

    // A/B
    int  activeSlot() const { return slot; }
    void switchSlot (int newSlot);
    void copyToOtherSlot();

    // LEARN
    void requestLearn() { learnRequest = true; }
    void requestLearnReset() { learnResetRequest = true; }
    std::atomic<float> learnProgress { 1.0f };
    std::atomic<bool>  learning { false }, learned { false };

    // Meter (Audio-Thread schreibt, Oberfläche liest)
    std::atomic<float> mInPeak { 0 }, mOutPeak { 0 }, mGr { 0 }, mDensity { 0 }, mPeakGr { 0 }, mAutoGain { 0 };
    std::array<std::atomic<float>, dm::kNumStems> mHit {};
    std::atomic<int> mVelKick { 0 }, mVelSnare { 0 };
    int latencyMs() const { return latencyMsValue; }

private:
    dm::ChainParams readParams() const;
    void loadSampleBanks();

    dm::DrumChain chain;
    std::array<juce::ValueTree, 2> slots;
    int slot = 0;
    int latencyMsValue = 0;

    std::atomic<bool> learnRequest { false }, learnResetRequest { false };
    juce::SpinLock templLock;
    std::vector<float> templShared;            // gelernte Spektren (für den Zustand)
    std::vector<float> templPending; bool templPendingSet = false;
    bool wasLearning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KMDrummasterProcessor)
};
