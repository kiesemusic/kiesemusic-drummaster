// KieseMusic Drummaster – Audio-Prozessor
#pragma once
#include <JuceHeader.h>
#include "dsp/DMPresets.h"

namespace dmid
{
    inline const juce::String punch = "punch", tone = "tone", lowShelf = "lowShelf", highShelf = "highShelf",
        sub = "sub", tight = "tight", lowFreq = "lowFreq",
        glue = "glue", glueAtt = "glueAtt", glueRel = "glueRel", glueRatio = "glueRatio", glueScHp = "glueScHp",
        parDrive = "parDrive", parMix = "parMix", smash = "smash",
        ceiling = "ceiling", output = "output", autoGain = "autoGain", limiter = "limiter";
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

    // A/B-Vergleich
    int  activeSlot() const { return slot; }
    void switchSlot (int newSlot);
    void copyToOtherSlot();

    // Meter (vom Audio-Thread geschrieben, von der Oberfläche gelesen)
    std::atomic<float> mInPeak { 0.0f }, mOutPeak { 0.0f }, mGrGlue { 0.0f }, mGrSmash { 0.0f }, mGrLim { 0.0f }, mAutoGain { 0.0f };

private:
    dm::BusParams readParams() const;

    dm::DrumBus bus;
    std::array<juce::ValueTree, 2> slots;
    int slot = 0;

    std::atomic<float>* p[19] {};
    enum Idx { iPunch, iTone, iLowS, iHighS, iSub, iTight, iLowF, iGlue, iGlueAtt, iGlueRel, iGlueRatio, iGlueScHp,
               iParDrive, iParMix, iSmash, iCeiling, iOutput, iAutoGain, iLimiter };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KMDrummasterProcessor)
};
